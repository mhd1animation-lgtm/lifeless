#include "Console.h"

#include "Logger.h"
#include "../Audio/AudioEngine.h"
#include "../Physics/PhysicsWorld.h"
#include "../Player/PlayerController.h"
#include "../Game/Health.h"
#include "../UI/DebugUI.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace
{
	constexpr std::size_t MaxCommandHistory = 50;
	std::map<std::string, Console::Command> g_commands;
	std::vector<std::string> g_history;

	std::string Trim(std::string_view value)
	{
		const std::size_t first = value.find_first_not_of(" \t\n\r\f\v");
		if (first == std::string_view::npos)
		{
			return {};
		}
		const std::size_t last = value.find_last_not_of(" \t\n\r\f\v");
		return std::string(value.substr(first, last - first + 1));
	}

	std::string ToLower(std::string value)
	{
		for (char& character : value)
		{
			if (character >= 'A' && character <= 'Z')
			{
				character = static_cast<char>(character - 'A' + 'a');
			}
		}
		return value;
	}

	bool HasArgumentCount(const std::vector<std::string>& args, std::size_t expected, const char* usage)
	{
		if (args.size() == expected)
		{
			return true;
		}
		LOG_WARN("Usage: {}", usage);
		return false;
	}

	bool ParseFloat(const std::string& value, float& result)
	{
		const char* const begin = value.data();
		const char* const end = begin + value.size();
		const std::from_chars_result parsed = std::from_chars(begin, end, result);
		return parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(result);
	}
}

namespace Console
{
	void Register(std::string name, std::string description, CommandCallback callback)
	{
		name = ToLower(Trim(name));
		if (name.empty() || !callback)
		{
			throw std::invalid_argument("Console commands require a name and callback.");
		}
		g_commands.insert_or_assign(std::move(name), Command{ std::move(callback), std::move(description) });
	}

	bool Execute(const std::string& input)
	{
		const std::string trimmedInput = Trim(input);
		if (trimmedInput.empty())
		{
			return false;
		}

		std::vector<std::string> tokens;
		std::size_t tokenStart = 0;
		while (tokenStart < trimmedInput.size())
		{
			tokenStart = trimmedInput.find_first_not_of(" \t\n\r\f\v", tokenStart);
			if (tokenStart == std::string::npos)
			{
				break;
			}
			const std::size_t tokenEnd = trimmedInput.find_first_of(" \t\n\r\f\v", tokenStart);
			tokens.emplace_back(trimmedInput.substr(tokenStart, tokenEnd - tokenStart));
			tokenStart = tokenEnd == std::string::npos ? trimmedInput.size() : tokenEnd;
		}

		if (g_history.empty() || g_history.back() != trimmedInput)
		{
			g_history.push_back(trimmedInput);
			if (g_history.size() > MaxCommandHistory)
			{
				g_history.erase(g_history.begin());
			}
		}

		const std::string commandName = ToLower(std::move(tokens.front()));
		const auto command = g_commands.find(commandName);
		if (command == g_commands.end())
		{
			LOG_WARN("Unknown command: '{}'. Type 'help' for a list of commands.", commandName);
			return true;
		}

		tokens.erase(tokens.begin());
		command->second.callback(tokens);
		return true;
	}

	std::vector<std::string> GetSuggestions(std::string_view prefix)
	{
		const std::string normalizedPrefix = ToLower(std::string(prefix));
		std::vector<std::string> suggestions;
		for (const auto& [name, command] : g_commands)
		{
			if (name.compare(0, normalizedPrefix.size(), normalizedPrefix) == 0)
			{
				suggestions.push_back(name);
			}
		}
		std::sort(suggestions.begin(), suggestions.end());
		return suggestions;
	}

	const std::map<std::string, Command>& GetCommands() noexcept
	{
		return g_commands;
	}

	const std::vector<std::string>& GetHistory() noexcept
	{
		return g_history;
	}

	void RegisterBuiltInCommands(
		AudioEngine& audioEngine,
		Scene& scene,
		PhysicsWorld& physicsWorld,
		PlayerController& playerController,
		Health& playerHealth,
		DebugUI::SceneSettings& sceneSettings,
		std::function<bool(ControlMode)> switchControlMode,
		std::function<void()> resetEntities)
	{
		if (!switchControlMode || !resetEntities)
		{
			throw std::invalid_argument("Built-in commands require mode-switch and reset callbacks.");
		}

		Register("help", "List available commands", [](const std::vector<std::string>& args)
		{
			if (!args.empty())
			{
				LOG_WARN("Usage: help");
				return;
			}
			for (const auto& [name, command] : GetCommands())
			{
				LOG_INFO("{} - {}", name, command.description);
			}
		});
		Register("clear", "Clear the log", [](const std::vector<std::string>& args)
		{
			if (HasArgumentCount(args, 0, "clear"))
			{
				Logger::Clear();
			}
		});
		Register("mode", "Switch control mode: mode <fps|free>", [switchControlMode = std::move(switchControlMode)](const std::vector<std::string>& args)
		{
			if (!HasArgumentCount(args, 1, "mode <fps|free>"))
			{
				return;
			}
			const std::string requestedMode = ToLower(args[0]);
			if (requestedMode == "fps")
			{
				switchControlMode(ControlMode::FPS);
			}
			else if (requestedMode == "free")
			{
				switchControlMode(ControlMode::FreeFly);
			}
			else
			{
				LOG_WARN("Usage: mode <fps|free>");
			}
		});
		Register("gravity", "Set player gravity: gravity <value>", [&playerController](const std::vector<std::string>& args)
		{
			float value = 0.0f;
			if (!HasArgumentCount(args, 1, "gravity <value>") || !ParseFloat(args[0], value))
			{
				if (args.size() == 1)
				{
					LOG_WARN("Gravity must be a finite number.");
				}
				return;
			}
			playerController.GetSettings().gravity = value;
			LOG_INFO("Gravity set to {} m/s^2", value);
		});
		Register("speed", "Set player walk speed: speed <value>", [&playerController](const std::vector<std::string>& args)
		{
			float value = 0.0f;
			if (!HasArgumentCount(args, 1, "speed <value>") || !ParseFloat(args[0], value))
			{
				if (args.size() == 1)
				{
					LOG_WARN("Speed must be a finite number.");
				}
				return;
			}
			if (value < 0.0f)
			{
				LOG_WARN("Speed cannot be negative.");
				return;
			}
			playerController.GetSettings().walkSpeed = value;
			LOG_INFO("Walk speed set to {} m/s", value);
		});
		Register("save", "Save the current scene", [&scene, &sceneSettings, &playerController, &audioEngine](const std::vector<std::string>& args)
		{
			if (HasArgumentCount(args, 0, "save") && args.empty())
			{
				SceneSerializer::SceneSettings serializedSettings;
				serializedSettings.lightDirection = { sceneSettings.lightDirection[0], sceneSettings.lightDirection[1], sceneSettings.lightDirection[2] };
				serializedSettings.lightColor = { sceneSettings.lightColor[0], sceneSettings.lightColor[1], sceneSettings.lightColor[2] };
				serializedSettings.lightIntensity = sceneSettings.lightIntensity;
				serializedSettings.ambientIntensity = sceneSettings.ambientIntensity;
				serializedSettings.iblIntensity = sceneSettings.iblIntensity;
				serializedSettings.enableShadows = sceneSettings.enableShadows;
				serializedSettings.shadowBias = sceneSettings.shadowBias;
				serializedSettings.shadowDistance = sceneSettings.shadowDistance;
				serializedSettings.enableSkybox = sceneSettings.enableSkybox;
				serializedSettings.useNormalMap = sceneSettings.useNormalMap;
				serializedSettings.playerSpawn = playerController.GetPosition();
				serializedSettings.gravity = playerController.GetSettings().gravity;
				serializedSettings.eyeHeight = playerController.GetSettings().eyeHeight;
				serializedSettings.masterVolume = audioEngine.GetMasterVolume();
				serializedSettings.mute = audioEngine.IsMuted();
				serializedSettings.clearColor = { sceneSettings.clearColor[0], sceneSettings.clearColor[1], sceneSettings.clearColor[2], sceneSettings.clearColor[3] };
				SceneSerializer::SaveScene(scene, "Assets/Scenes/Level1.json", serializedSettings);
			}
		});
		Register("load", "Load the saved scene", [&scene, &physicsWorld, &sceneSettings, &playerController, &playerHealth, &audioEngine](const std::vector<std::string>& args)
		{
			if (HasArgumentCount(args, 0, "load") && args.empty())
			{
				SceneSerializer::SceneSettings loadedSettings;
				if (SceneSerializer::LoadScene(scene, physicsWorld, "Assets/Scenes/Level1.json", loadedSettings))
				{
					sceneSettings.lightDirection[0] = loadedSettings.lightDirection.x;
					sceneSettings.lightDirection[1] = loadedSettings.lightDirection.y;
					sceneSettings.lightDirection[2] = loadedSettings.lightDirection.z;
					sceneSettings.lightColor[0] = loadedSettings.lightColor.x;
					sceneSettings.lightColor[1] = loadedSettings.lightColor.y;
					sceneSettings.lightColor[2] = loadedSettings.lightColor.z;
					sceneSettings.lightIntensity = loadedSettings.lightIntensity;
					sceneSettings.ambientIntensity = loadedSettings.ambientIntensity;
					sceneSettings.iblIntensity = loadedSettings.iblIntensity;
					sceneSettings.enableShadows = loadedSettings.enableShadows;
					sceneSettings.shadowBias = loadedSettings.shadowBias;
					sceneSettings.shadowDistance = loadedSettings.shadowDistance;
					sceneSettings.enableSkybox = loadedSettings.enableSkybox;
					sceneSettings.useNormalMap = loadedSettings.useNormalMap;
					sceneSettings.clearColor[0] = loadedSettings.clearColor.x;
					sceneSettings.clearColor[1] = loadedSettings.clearColor.y;
					sceneSettings.clearColor[2] = loadedSettings.clearColor.z;
					sceneSettings.clearColor[3] = loadedSettings.clearColor.w;
					playerController.GetSettings().gravity = loadedSettings.gravity;
					playerController.GetSettings().eyeHeight = loadedSettings.eyeHeight;
					audioEngine.SetMasterVolume(loadedSettings.masterVolume);
					audioEngine.SetMuted(loadedSettings.mute);
					playerController.SetPosition(loadedSettings.playerSpawn);
					playerHealth.Reset();
				}
			}
		});
		Register("reset", "Reset dynamic entities", [resetEntities = std::move(resetEntities)](const std::vector<std::string>& args)
		{
			if (HasArgumentCount(args, 0, "reset"))
			{
				resetEntities();
			}
		});
		Register("volume", "Set master volume: volume <0.0-1.0>", [&audioEngine](const std::vector<std::string>& args)
		{
			float value = 0.0f;
			if (!HasArgumentCount(args, 1, "volume <0.0-1.0>") || !ParseFloat(args[0], value))
			{
				if (args.size() == 1)
				{
					LOG_WARN("Volume must be a finite number between 0.0 and 1.0.");
				}
				return;
			}
			if (value < 0.0f || value > 1.0f)
			{
				LOG_WARN("Volume must be between 0.0 and 1.0.");
				return;
			}
			audioEngine.SetMasterVolume(value);
			LOG_INFO("Master volume set to {}", value);
		});
		Register("echo", "Print text to the log: echo <text>", [](const std::vector<std::string>& args)
		{
			std::string message;
			for (const std::string& arg : args)
			{
				if (!message.empty())
				{
					message += ' ';
				}
				message += arg;
			}
			LOG_INFO("{}", message);
		});
	}
}
