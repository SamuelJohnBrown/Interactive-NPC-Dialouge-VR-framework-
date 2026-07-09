#pragma once

#include "Helper.h"

namespace InteractiveNPCGreetings
{
	extern SKSETrampolineInterface* g_trampolineInterface;
	extern SKSETaskInterface* g_task;
	extern HiggsPluginAPI::IHiggsInterface001* higgsInterface;
	extern vrikPluginApi::IVrikInterface001* vrikInterface;
	extern SkyrimVRESLPluginAPI::ISkyrimVRESLInterface001* skyrimVRESLInterface;

	void UpdateDialogueUIPosition();
	void StartMod();
	void OnPostPostLoad();

}