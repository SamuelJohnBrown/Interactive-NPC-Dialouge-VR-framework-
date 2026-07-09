#include "ActivatorTextHider.h"

#include "config.h"
#include "skse64/GameEvents.h"
#include "skse64/GameMenus.h"
#include "skse64/GameReferences.h"
#include "skse64/GameRTTI.h"
#include "skse64/PapyrusEvents.h"
#include "skse64/ScaleformMovie.h"
#include "skse64_common/SafeWrite.h"

namespace InteractiveNPCGreetings
{
	// ------------------------------------------------------------------
	// NPC activate rollover text hider (display only)
	//
	// Skyrim VR draws the floating "Talk to ..." prompt via the
	// WSActivateRollover Scaleform menu. We patch IMenu::ProcessMessage
	// and use SKSE's crosshair ref event to know when the player is
	// pointing at an NPC. Activation itself is untouched.
	// ------------------------------------------------------------------

	typedef UInt32(*WSRollover_ProcessMessage_t)(IMenu* menu, UIMessage* message);

	static WSRollover_ProcessMessage_t g_origWSRolloverProcessMessage = nullptr;
	static bool g_npcActivateTextHookInstalled = false;
	static bool g_crosshairTargetIsNpc = false;

	static bool IsNpcActivateTarget(TESObjectREFR* ref)
	{
		if (!ref || !ref->baseForm)
			return false;

		if (ref->baseForm->formType != kFormType_NPC)
			return false;

		Actor* actor = DYNAMIC_CAST(ref, TESObjectREFR, Actor);
		if (!actor)
			return false;

		return !actor->IsPlayerRef();
	}

	class CrosshairNpcTracker : public BSTEventSink<SKSECrosshairRefEvent>
	{
	public:
		virtual EventResult ReceiveEvent(SKSECrosshairRefEvent* evn, EventDispatcher<SKSECrosshairRefEvent>* dispatcher) override
		{
			TESObjectREFR* ref = evn ? evn->crosshairRef : nullptr;

			// VR fires per device; don't clear the flag when one hand points at nothing.
			if (ref && ref->baseForm)
			{
				g_crosshairTargetIsNpc = IsNpcActivateTarget(ref);
				LOG_INFO("Crosshair ref changed: formType=%d npc=%d", (int)ref->baseForm->formType, (int)g_crosshairTargetIsNpc);
			}

			return kEvent_Continue;
		}
	};

	static CrosshairNpcTracker g_crosshairNpcTracker;

	static UInt32 WSActivateRollover_ProcessMessage_Hook(IMenu* menu, UIMessage* message)
	{
		if (hideNpcPrompt == 0)
			return g_origWSRolloverProcessMessage(menu, message);

		if (g_crosshairTargetIsNpc && message && message->message == UIMessage::kMessage_Data && message->objData)
		{
			BSUIMessageData* data = DYNAMIC_CAST(message->objData, IUIMessageData, BSUIMessageData);
			UIStringHolder* stringHolder = UIStringHolder::GetSingleton();

			if (data && stringHolder && data->unk18.data && data->unk18.data == stringHolder->showText.data)
			{
				LOG_INFO("Swallowed NPC 'Show Text' message");

				if (menu && menu->view)
					menu->view->SetVisible(false);

				return GFxMovieView::kProcessed;
			}
		}

		const UInt32 result = g_origWSRolloverProcessMessage(menu, message);

		if (menu && menu->view)
			menu->view->SetVisible(!g_crosshairTargetIsNpc);

		return result;
	}

	static void TryInstallNpcActivateTextHook()
	{
		if (g_npcActivateTextHookInstalled || hideNpcPrompt == 0)
			return;

		MenuManager* menuManager = MenuManager::GetSingleton();
		if (!menuManager)
			return;

		BSFixedString menuName("WSActivateRollover");
		IMenu* menu = menuManager->GetMenu(&menuName);
		if (!menu)
			return;

		uintptr_t* vtable = *reinterpret_cast<uintptr_t**>(menu);

		g_origWSRolloverProcessMessage = reinterpret_cast<WSRollover_ProcessMessage_t>(vtable[4]);
		SafeWrite64(reinterpret_cast<uintptr_t>(&vtable[4]), reinterpret_cast<UInt64>(&WSActivateRollover_ProcessMessage_Hook));

		g_npcActivateTextHookInstalled = true;
		_MESSAGE("WSActivateRollover hooked: NPC activate prompt hidden (activation untouched).");
	}

	class NpcActivateTextMenuEventHandler : public BSTEventSink<MenuOpenCloseEvent>
	{
	public:
		virtual EventResult ReceiveEvent(MenuOpenCloseEvent* evn, EventDispatcher<MenuOpenCloseEvent>* dispatcher) override
		{
			TryInstallNpcActivateTextHook();
			return kEvent_Continue;
		}
	};

	static NpcActivateTextMenuEventHandler g_npcActivateTextMenuEventHandler;

	static void RegisterNpcActivateTextSinks(SKSEMessagingInterface* messaging)
	{
		if (hideNpcPrompt == 0 || !messaging)
			return;

		auto* crosshairDispatcher = static_cast<EventDispatcher<SKSECrosshairRefEvent>*>(
			messaging->GetEventDispatcher(SKSEMessagingInterface::kDispatcher_CrosshairEvent));

		if (crosshairDispatcher)
		{
			crosshairDispatcher->AddEventSink(&g_crosshairNpcTracker);
			_MESSAGE("Crosshair ref event sink registered (NPC prompt tracking).");
		}
		else
		{
			_ERROR("Couldn't get SKSE crosshair event dispatcher, NPC prompt hiding unavailable.");
		}
	}

	void InitNpcActivateTextHider(SKSEMessagingInterface* messaging)
	{
		if (hideNpcPrompt == 0)
		{
			_MESSAGE("HideNpcPrompt is disabled in the ini, NPC activate text left untouched.");
			return;
		}

		RegisterNpcActivateTextSinks(messaging);
		TryInstallNpcActivateTextHook();

		if (!g_npcActivateTextHookInstalled)
		{
			MenuManager* menuManager = MenuManager::GetSingleton();
			if (menuManager)
			{
				menuManager->MenuOpenCloseEventDispatcher()->AddEventSink(&g_npcActivateTextMenuEventHandler);
				_MESSAGE("Waiting for WSActivateRollover menu to be created (NPC prompt hider).");
			}
			else
			{
				_ERROR("MenuManager not available, cannot hide NPC activate prompt.");
			}
		}
	}
}
