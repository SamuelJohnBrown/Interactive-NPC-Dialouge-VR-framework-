#include "config.h"

namespace InteractiveNPCGreetings {

	int logging = 0;
	int leftHandedMode = 0;

	int wristUIEnabled = 1;
	int wristUIHandMode = 0;
	int wristUIAttachNode = 1;
	int hideNpcPrompt = 1;

	int waveGreetingEnabled = 1;
	float waveMaxDistance = 150.0f;
	float waveMinRaiseHeight = 35.0f;
	float waveMinSwingAmplitude = 20.0f;
	int waveMinSwingReversals = 2;
	float waveMinSwingStep = 3.0f;
	int waveSampleCount = 30;
	float waveForwardConeDegrees = 70.0f;
	int waveCooldownMs = 3000;

	WristUISettings wristUISettings;

	static void ApplyWristSetting(const std::string& variableName, const std::string& variableValueStr)
	{
		if (variableName == "Scale")
			wristUISettings.scale = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "PosX")
			wristUISettings.posX = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "PosY")
			wristUISettings.posY = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "PosZ")
			wristUISettings.posZ = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "RotHeading")
			wristUISettings.rotHeading = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "RotAttitude")
			wristUISettings.rotAttitude = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "RotBank")
			wristUISettings.rotBank = strtof(variableValueStr.c_str(), 0);
	}

	static void ApplyLegacyWristSetting(const std::string& variableName, const std::string& variableValueStr)
	{
		// Backward compatibility for older flat ini keys under [Settings].
		if (variableName == "WristUIEnabled")
			wristUIEnabled = std::stoi(variableValueStr);
		else if (variableName == "WristUIUseOffHand")
			wristUIHandMode = std::stoi(variableValueStr) != 0 ? 1 : 0;
		else if (variableName == "WristUIScale")
			wristUISettings.scale = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "WristUIPosX")
			wristUISettings.posX = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "WristUIPosY")
			wristUISettings.posY = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "WristUIPosZ")
			wristUISettings.posZ = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "WristUIRotHeading")
			wristUISettings.rotHeading = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "WristUIRotAttitude")
			wristUISettings.rotAttitude = strtof(variableValueStr.c_str(), 0);
		else if (variableName == "WristUIRotBank")
			wristUISettings.rotBank = strtof(variableValueStr.c_str(), 0);
	}

	void loadConfig()
	{
		std::string runtimeDirectory = GetRuntimeDirectory();

		if (!runtimeDirectory.empty())
		{
			std::string filepath = runtimeDirectory + "Data\\SKSE\\Plugins\\InteractiveNPCGreetings.ini";
			std::ifstream file(filepath);

			if (!file.is_open())
			{
				transform(filepath.begin(), filepath.end(), filepath.begin(), ::tolower);
				file.open(filepath);
			}

			if (file.is_open())
			{
				std::string line;
				std::string currentSection;

				while (std::getline(file, line))
				{
					trim(line);
					skipComments(line);

					if (line.empty()) continue;

					if (line[0] == '[')
					{
						size_t endBracket = line.find(']');
						if (endBracket != std::string::npos)
						{
							currentSection = line.substr(1, endBracket - 1);
							trim(currentSection);
						}
					}
					else
					{
						std::string variableName;
						std::string variableValueStr = GetConfigSettingsStringValue(line, variableName);

						if (currentSection == "Settings")
						{
							if (variableName == "Logging")
								logging = std::stoi(variableValueStr);
							else
								ApplyLegacyWristSetting(variableName, variableValueStr);
						}
						else if (currentSection == "WristUI")
						{
							if (variableName == "Enabled")
								wristUIEnabled = std::stoi(variableValueStr);
							else if (variableName == "Hand")
								wristUIHandMode = std::stoi(variableValueStr);
							else if (variableName == "AttachNode")
								wristUIAttachNode = std::stoi(variableValueStr);
						}
						else if (currentSection == "ActivatorText")
						{
							if (variableName == "HideNpcPrompt")
								hideNpcPrompt = std::stoi(variableValueStr);
						}
						else if (currentSection == "WaveGreeting")
						{
							if (variableName == "Enabled")
								waveGreetingEnabled = std::stoi(variableValueStr);
							else if (variableName == "MaxDistance")
								waveMaxDistance = strtof(variableValueStr.c_str(), 0);
							else if (variableName == "MinRaiseHeight")
								waveMinRaiseHeight = strtof(variableValueStr.c_str(), 0);
							else if (variableName == "MinSwingAmplitude")
								waveMinSwingAmplitude = strtof(variableValueStr.c_str(), 0);
							else if (variableName == "MinSwingReversals")
								waveMinSwingReversals = std::stoi(variableValueStr);
							else if (variableName == "MinSwingStep")
								waveMinSwingStep = strtof(variableValueStr.c_str(), 0);
							else if (variableName == "SampleCount")
								waveSampleCount = std::stoi(variableValueStr);
							else if (variableName == "ForwardConeDegrees")
								waveForwardConeDegrees = strtof(variableValueStr.c_str(), 0);
							else if (variableName == "CooldownSeconds")
								waveCooldownMs = static_cast<int>(strtof(variableValueStr.c_str(), 0) * 1000.0f);
						}
						else if (currentSection == "Wrist" || currentSection == "LeftWrist" || currentSection == "RightWrist")
						{
							ApplyWristSetting(variableName, variableValueStr);
						}
					}
				}
			}
			_MESSAGE("Config file is loaded successfully.");
			return;
		}
		return;
	}

	void Log(const int msgLogLevel, const char* fmt, ...)
	{
		if (msgLogLevel > logging)
		{
			return;
		}

		va_list args;
		char logBuffer[4096];

		va_start(args, fmt);
		vsprintf_s(logBuffer, sizeof(logBuffer), fmt, args);
		va_end(args);

		_MESSAGE(logBuffer);
	}

}
