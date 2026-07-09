#pragma once
#include <iostream>
#include <string>
#include <fstream>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <skse64/NiProperties.h>
#include <skse64/NiNodes.h>

#include "skse64\GameSettings.h"
#include "Utility.hpp"

#include <skse64/GameData.h>

#include "higgsinterface001.h"
#include "vrikinterface001.h"
#include "SkyrimVRESLAPI.h"

namespace InteractiveNPCGreetings {

	const UInt32 MOD_VERSION = 0x10000;
	const std::string MOD_VERSION_STR = "1.0.0";
	extern int leftHandedMode;

	extern int logging;

	// Wrist dialogue UI placement (shared by both hands)
	struct WristUISettings
	{
		float scale = 0.15f;
		float posX = 0.0f;
		float posY = -6.0f;
		float posZ = -4.0f;
		float rotHeading = 180.0f;
		float rotAttitude = 0.0f;
		float rotBank = 180.0f;
	};

	extern int wristUIEnabled;
	// 0 = main hand, 1 = off hand, 2 = left, 3 = right
	extern int wristUIHandMode;
	// 0 = controller wand node, 1 = VRIK hand bone (fallback to wand), 2 = hand bone only
	extern int wristUIAttachNode;

	extern int hideNpcPrompt;

	extern int waveGreetingEnabled;
	extern float waveMaxDistance;
	extern float waveMinRaiseHeight;
	extern float waveMinSwingAmplitude;
	extern int waveMinSwingReversals;
	extern float waveMinSwingStep;
	extern int waveSampleCount;
	extern float waveForwardConeDegrees;
	extern int waveCooldownMs;

	extern WristUISettings wristUISettings;
    

	void loadConfig();
	
	void Log(const int msgLogLevel, const char* fmt, ...);
	enum eLogLevels
	{
		LOGLEVEL_ERR = 0,
		LOGLEVEL_WARN,
		LOGLEVEL_INFO,
	};


#define LOG(fmt, ...) Log(LOGLEVEL_WARN, fmt, ##__VA_ARGS__)
#define LOG_ERR(fmt, ...) Log(LOGLEVEL_ERR, fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...) Log(LOGLEVEL_INFO, fmt, ##__VA_ARGS__)


}