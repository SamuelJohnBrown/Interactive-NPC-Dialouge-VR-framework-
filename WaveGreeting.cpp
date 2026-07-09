#include "WaveGreeting.h"

#include "config.h"
#include "Engine.h"
#include "skse64/GameForms.h"
#include "skse64/GameReferences.h"
#include "skse64/GameRTTI.h"
#include "skse64/gamethreads.h"
#include "skse64_common/Relocation.h"

#include <deque>
#include <cmath>

namespace InteractiveNPCGreetings
{
	namespace
	{
		struct ProcessListsLayout
		{
			std::uint8_t pad001[0x30];
			tArray<UInt32> highActorHandles;
			tArray<UInt32> middleHighActorHandles;
			tArray<UInt32> middleLowActorHandles;
		};

		typedef bool (*TESObjectREFR_Activate_t)(TESObjectREFR*, TESObjectREFR*, UInt32, UInt32, UInt32, bool);
		static RelocAddr<TESObjectREFR_Activate_t> TESObjectREFR_Activate(0x002A8300);

		static bool g_waveFrameRegistered = false;
		static std::deque<float> g_lateralHistory;
		static int g_lastLateralSign = 0;
		static int g_lateralReversals = 0;
		static UInt32 g_lastActivateTick = 0;
		static UInt32 g_lastDebugNpcFormId = 0;
		static bool g_wasRaised = false;
		static bool g_waveGestureTriggered = false;

		ProcessListsLayout* GetProcessLists()
		{
			static RelocPtr<ProcessListsLayout*> singleton(0x01F831B0);
			return singleton ? *singleton : nullptr;
		}

		bool IsNpcRef(TESObjectREFR* ref)
		{
			if (!ref || !ref->baseForm)
				return false;

			if (ref->baseForm->formType != kFormType_NPC)
				return false;

			Actor* actor = DYNAMIC_CAST(ref, TESObjectREFR, Actor);
			if (!actor || actor->IsPlayerRef())
				return false;

			return true;
		}

		Actor* ResolveActor(UInt32 handle)
		{
			if (handle == *g_invalidRefHandle)
				return nullptr;

			NiPointer<TESObjectREFR> refr;
			UInt32 mutableHandle = handle;
			if (!LookupREFRByHandle(mutableHandle, refr) || !refr)
				return nullptr;

			return DYNAMIC_CAST(refr, TESObjectREFR, Actor);
		}

		NiPoint3 Flatten(const NiPoint3& v)
		{
			return NiPoint3(v.x, v.y, 0.0f);
		}

		NiPoint3 NormalizeSafe(const NiPoint3& v)
		{
			const float len = magnitude(v);
			if (len < 0.0001f)
				return NiPoint3(0.0f, 0.0f, 0.0f);
			return v / len;
		}

		bool GetPlayerFacing(PlayerCharacter* player, NiPoint3& outForward, NiPoint3& outRight, NiPoint3& outHeadPos)
		{
			NiAVObject* hmd = player->nodeList[PlayerCharacter::kNode_UprightHmdNode];
			if (!hmd)
				hmd = player->nodeList[PlayerCharacter::kNode_HmdNode];
			if (!hmd)
				return false;

			outHeadPos = hmd->m_worldTransform.pos;
			outForward = NormalizeSafe(Flatten(hmd->m_worldTransform.rot * NiPoint3(0.0f, 1.0f, 0.0f)));
			outRight = NormalizeSafe(Flatten(hmd->m_worldTransform.rot * NiPoint3(1.0f, 0.0f, 0.0f)));

			if (magnitude2d(outForward) < 0.1f)
				return false;

			return true;
		}

		bool IsNpcInFront(Actor* npc, const NiPoint3& playerPos, const NiPoint3& forward, float maxDistance, float coneDot)
		{
			if (!npc || npc->IsDead(1) || npc->IsInCombat())
				return false;

			const NiPoint3 toNpc = npc->pos - playerPos;
			const float dist = magnitude(toNpc);
			if (dist > maxDistance || dist < 10.0f)
				return false;

			const NiPoint3 flatToNpc = NormalizeSafe(Flatten(toNpc));
			if (magnitude2d(flatToNpc) < 0.1f)
				return false;

			return dot(flatToNpc, forward) >= coneDot;
		}

		Actor* FindNearestNpcInFront(PlayerCharacter* player, float maxDistance, float coneDot)
		{
			NiPoint3 forward;
			NiPoint3 right;
			NiPoint3 headPos;
			if (!GetPlayerFacing(player, forward, right, headPos))
				return nullptr;

			ProcessListsLayout* processLists = GetProcessLists();
			if (!processLists)
				return nullptr;

			const tArray<UInt32>* actorLists[] = {
				&processLists->highActorHandles,
				&processLists->middleHighActorHandles,
				&processLists->middleLowActorHandles,
			};

			Actor* bestNpc = nullptr;
			float bestDist = maxDistance + 1.0f;

			for (const tArray<UInt32>* actorList : actorLists)
			{
				if (!actorList || !actorList->entries || actorList->count == 0)
					continue;

				for (UInt32 i = 0; i < actorList->count; ++i)
				{
					Actor* actor = ResolveActor(actorList->entries[i]);
					if (!actor || !IsNpcRef(actor))
						continue;

					if (!IsNpcInFront(actor, player->pos, forward, maxDistance, coneDot))
						continue;

					const float dist = distance(player->pos, actor->pos);
					if (dist < bestDist)
					{
						bestDist = dist;
						bestNpc = actor;
					}
				}
			}

			return bestNpc;
		}

		NiAVObject* GetMainHandNode(PlayerCharacter* player)
		{
			const bool useLeft = (leftHandedMode != 0);
			NiAVObject* hand = player->nodeList[useLeft ? PlayerCharacter::kNode_LeftWandNode : PlayerCharacter::kNode_RightWandNode];
			if (!hand)
				hand = player->nodeList[useLeft ? PlayerCharacter::kNode_LeftHandBone : PlayerCharacter::kNode_RightHandBone];
			return hand;
		}

		void ResetWaveTracker()
		{
			g_lateralHistory.clear();
			g_lastLateralSign = 0;
			g_lateralReversals = 0;
			g_wasRaised = false;
			g_waveGestureTriggered = false;
		}

		bool IsHandRaised(const NiPoint3& handPos, const NiPoint3& playerPos, const NiPoint3& forward, float minRaiseHeight)
		{
			if (handPos.z < playerPos.z + minRaiseHeight)
				return false;

			const NiPoint3 toHand = Flatten(handPos - playerPos);
			if (magnitude2d(toHand) < 5.0f)
				return false;

			return dot(NormalizeSafe(toHand), forward) > 0.0f;
		}

		bool UpdateWaveTracker(const NiPoint3& handPos, const NiPoint3& headPos, const NiPoint3& right, float minSwingAmplitude, int minSwingReversals)
		{
			const float lateral = dot(handPos - headPos, right);

			if (g_lateralHistory.empty())
			{
				g_lateralHistory.push_back(lateral);
				return false;
			}

			const float delta = lateral - g_lateralHistory.back();
			if (std::fabs(delta) >= waveMinSwingStep)
			{
				const int sign = (delta > 0.0f) ? 1 : -1;
				if (g_lastLateralSign != 0 && sign != g_lastLateralSign)
				{
					g_lateralReversals++;
					LOG_INFO("Wave debug: lateral reversal #%d (lateral=%.1f delta=%.1f).", g_lateralReversals, lateral, delta);
				}
				g_lastLateralSign = sign;
			}

			g_lateralHistory.push_back(lateral);
			while (g_lateralHistory.size() > static_cast<size_t>(waveSampleCount))
				g_lateralHistory.pop_front();

			float minLateral = lateral;
			float maxLateral = lateral;
			for (float sample : g_lateralHistory)
			{
				if (sample < minLateral)
					minLateral = sample;
				if (sample > maxLateral)
					maxLateral = sample;
			}

			const float amplitude = maxLateral - minLateral;
			if (g_lateralReversals >= minSwingReversals && amplitude >= minSwingAmplitude)
			{
				LOG_INFO("Wave debug: gesture detected (reversals=%d amplitude=%.1f).", g_lateralReversals, amplitude);
				return true;
			}

			return false;
		}

		bool IsDialogueMenuOpen()
		{
			MenuManager* menuManager = MenuManager::GetSingleton();
			if (!menuManager)
				return false;

			static BSFixedString dialogueMenuName("Dialogue Menu");
			return menuManager->IsMenuOpen(&dialogueMenuName);
		}

		bool ActivateNpc(Actor* npc, PlayerCharacter* player)
		{
			if (!npc || !player)
				return false;

			if (npc->IsInCombat())
			{
				LOG_INFO("Wave debug: skipped NPC 0x%08X (in combat).", npc->formID);
				return false;
			}

			const bool result = TESObjectREFR_Activate(npc, player, 0, 0, 1, false);
			LOG_INFO("Wave debug: activated NPC 0x%08X result=%d.", npc->formID, (int)result);
			return result;
		}

		void UpdateWaveGreeting()
		{
			if (!waveGreetingEnabled)
				return;

			PlayerCharacter* player = *g_thePlayer;
			if (!player || !player->loadedState || IsDialogueMenuOpen())
			{
				ResetWaveTracker();
				return;
			}

			const UInt32 now = GetTickCount();
			if (now - g_lastActivateTick < static_cast<UInt32>(waveCooldownMs))
				return;

			NiPoint3 forward;
			NiPoint3 right;
			NiPoint3 headPos;
			if (!GetPlayerFacing(player, forward, right, headPos))
				return;

			const float coneDot = std::cos(DegreesToRadians(waveForwardConeDegrees));

			Actor* targetNpc = FindNearestNpcInFront(player, waveMaxDistance, coneDot);
			if (!targetNpc)
			{
				if (g_lastDebugNpcFormId != 0)
				{
					LOG_INFO("Wave debug: no NPC in front within %.0f units.", waveMaxDistance);
					g_lastDebugNpcFormId = 0;
				}
				ResetWaveTracker();
				return;
			}

			if (targetNpc->formID != g_lastDebugNpcFormId)
			{
				g_lastDebugNpcFormId = targetNpc->formID;
				LOG_INFO("Wave debug: target NPC 0x%08X distance=%.1f.", targetNpc->formID, distance(player->pos, targetNpc->pos));
			}

			NiAVObject* hand = GetMainHandNode(player);
			if (!hand)
				return;

			const NiPoint3 handPos = hand->m_worldTransform.pos;
			const bool raised = IsHandRaised(handPos, player->pos, forward, waveMinRaiseHeight);

			if (!raised)
			{
				if (g_wasRaised)
					LOG_INFO("Wave debug: hand lowered, resetting tracker.");
				ResetWaveTracker();
				return;
			}

			if (!g_wasRaised)
			{
				g_wasRaised = true;
				LOG_INFO("Wave debug: raised hand detected, tracking wiper motion.");
			}

			if (g_waveGestureTriggered)
				return;

			if (UpdateWaveTracker(handPos, headPos, right, waveMinSwingAmplitude, waveMinSwingReversals))
			{
				g_waveGestureTriggered = true;
				if (ActivateNpc(targetNpc, player))
				{
					g_lastActivateTick = now;
					LOG_INFO("Wave greeting: activated dialogue with NPC 0x%08X.", targetNpc->formID);
				}
				else
				{
					LOG_ERR("Wave greeting: failed to activate NPC 0x%08X.", targetNpc->formID);
				}
				ResetWaveTracker();
			}
		}

		static void OnWaveFrameUpdate()
		{
			UpdateWaveGreeting();
		}

		class WaveGreetingUpdateTask : public TaskDelegate
		{
		public:
			virtual void Run() override
			{
				UpdateWaveGreeting();
				if (g_task)
					g_task->AddTask(new WaveGreetingUpdateTask());
			}

			virtual void Dispose() override
			{
				delete this;
			}
		};

		void RegisterWaveFrameUpdate()
		{
			if (g_waveFrameRegistered)
				return;

			if (higgsInterface)
			{
				higgsInterface->AddPostVrikPostHiggsCallback(OnWaveFrameUpdate);
				g_waveFrameRegistered = true;
				_MESSAGE("WaveGreeting: per-frame update registered via HIGGS.");
			}
			else if (g_task)
			{
				g_task->AddTask(new WaveGreetingUpdateTask());
				g_waveFrameRegistered = true;
				_MESSAGE("WaveGreeting: per-frame update registered via SKSE task interface.");
			}
			else
			{
				_ERROR("WaveGreeting: no HIGGS or SKSE task interface available.");
			}
		}
	}

	void InitWaveGreeting()
	{
		if (!waveGreetingEnabled)
		{
			_MESSAGE("WaveGreeting: disabled in ini.");
			return;
		}

		RegisterWaveFrameUpdate();
		_MESSAGE("WaveGreeting: enabled (distance=%.0f raise=%.0f swing=%.0f reversals=%d).",
			waveMaxDistance, waveMinRaiseHeight, waveMinSwingAmplitude, waveMinSwingReversals);
	}
}
