#include "Engine.h"

#include "WaveGreeting.h"

#include <skse64/PapyrusActor.cpp>
#include "skse64/gamethreads.h"

namespace InteractiveNPCGreetings
{
	SKSETrampolineInterface* g_trampolineInterface = nullptr;

	HiggsPluginAPI::IHiggsInterface001* higgsInterface;
	vrikPluginApi::IVrikInterface001* vrikInterface;

	SkyrimVRESLPluginAPI::ISkyrimVRESLInterface001* skyrimVRESLInterface;

	static bool wasDialogueOpen = false;
	static bool g_frameUpdateRegistered = false;

	static void OnFrameUpdate();
	class WristUIUpdateTask;

	static NiAVObject* GetHandNode(PlayerCharacter* player, bool wantLeft)
	{
		NiAVObject* handBone = player->nodeList[wantLeft ? PlayerCharacter::kNode_LeftHandBone : PlayerCharacter::kNode_RightHandBone];
		NiAVObject* wandNode = player->nodeList[wantLeft ? PlayerCharacter::kNode_LeftWandNode : PlayerCharacter::kNode_RightWandNode];

		if (wristUIAttachNode == 0)
			return wandNode;

		if (wristUIAttachNode == 2)
			return handBone;

		// Default: prefer VRIK hand bone, fall back to controller wand node.
		return handBone ? handBone : wandNode;
	}

	static bool ResolveTargetHand(bool& useLeftHand)
	{
		switch (wristUIHandMode)
		{
		case 2:
			useLeftHand = true;
			return true;
		case 3:
			useLeftHand = false;
			return true;
		case 1:
			useLeftHand = (leftHandedMode != 0);
			useLeftHand = !useLeftHand;
			return true;
		case 0:
		default:
			useLeftHand = (leftHandedMode != 0);
			return true;
		}
	}

	void UpdateDialogueUIPosition()
	{
		if (!wristUIEnabled)
			return;

		PlayerCharacter* player = *g_thePlayer;
		if (!player || !player->loadedState)
			return;

		MenuManager* menuManager = MenuManager::GetSingleton();
		if (!menuManager)
			return;

		static BSFixedString dialogueMenuName("Dialogue Menu");
		if (!menuManager->IsMenuOpen(&dialogueMenuName))
		{
			wasDialogueOpen = false;
			return;
		}

		NiAVObject* uiNode = player->nodeList[PlayerCharacter::kNode_DialogueUINode];
		if (!uiNode || !uiNode->m_parent)
			return;

		bool useLeftHand = false;
		if (!ResolveTargetHand(useLeftHand))
			return;

		NiAVObject* hand = GetHandNode(player, useLeftHand);
		if (!hand)
			return;

		const WristUISettings& handSettings = wristUISettings;

		NiTransform offset;
		offset.rot.SetEulerAngles(
			DegreesToRadians(handSettings.rotHeading),
			DegreesToRadians(handSettings.rotAttitude),
			DegreesToRadians(handSettings.rotBank));
		offset.pos = NiPoint3(handSettings.posX, handSettings.posY, handSettings.posZ);
		offset.scale = handSettings.scale;

		NiTransform desiredWorld = hand->m_worldTransform * offset;

		// The game positions the dialogue UI node in its own parent space, so convert
		// the desired world transform into that space instead of reparenting the node.
		NiTransform parentInverse;
		uiNode->m_parent->m_worldTransform.Invert(parentInverse);
		uiNode->m_localTransform = parentInverse * desiredWorld;

		NiAVObject::ControllerUpdateContext ctx;
		ctx.delta = 0.0f;
		ctx.flags = 0;
		CALL_MEMBER_FN(uiNode, UpdateNode)(&ctx);

		if (!wasDialogueOpen)
		{
			wasDialogueOpen = true;
			LOG("Dialogue menu opened - attaching dialogue UI to %s wrist (scale %.3f, pos %.1f %.1f %.1f, rot %.1f %.1f %.1f).",
				useLeftHand ? "left" : "right",
				handSettings.scale,
				handSettings.posX, handSettings.posY, handSettings.posZ,
				handSettings.rotHeading, handSettings.rotAttitude, handSettings.rotBank);
		}
	}

	static void OnFrameUpdate()
	{
		UpdateDialogueUIPosition();
	}

	// Fallback frame driver when HIGGS isn't installed: SKSE tasks run on the main
	// thread once per frame, so the task re-queues itself forever.
	class WristUIUpdateTask : public TaskDelegate
	{
	public:
		virtual void Run() override
		{
			UpdateDialogueUIPosition();
			if (g_task)
				g_task->AddTask(new WristUIUpdateTask());
		}

		virtual void Dispose() override
		{
			delete this;
		}
	};

	static void RegisterFrameUpdate()
	{
		if (g_frameUpdateRegistered)
			return;

		if (higgsInterface)
		{
			higgsInterface->AddPostVrikPostHiggsCallback(OnFrameUpdate);
			g_frameUpdateRegistered = true;
			_MESSAGE("WristUI: per-frame update registered via HIGGS PostVrikPostHiggs callback.");
		}
		else if (g_task)
		{
			g_task->AddTask(new WristUIUpdateTask());
			g_frameUpdateRegistered = true;
			_MESSAGE("WristUI: HIGGS not found, per-frame update registered via SKSE task interface.");
		}
		else
		{
			_ERROR("WristUI: neither HIGGS nor the SKSE task interface is available - dialogue UI cannot be moved.");
		}
	}

	void StartMod()
	{
		if (!wristUIEnabled)
			_MESSAGE("WristUI: disabled in ini, dialogue UI left at vanilla position.");
		else
			_MESSAGE("WristUI: enabled in ini.");
	}

	void OnPostPostLoad()
	{
		RegisterFrameUpdate();
		InitWaveGreeting();
	}
}
