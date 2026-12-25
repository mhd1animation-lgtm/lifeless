#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

class AudioEngine;
class Health;
class PhysicsWorld;
class PlayerController;
class Scene;
enum class ControlMode;

namespace DebugUI
{
	struct SceneSettings;
}

namespace Console
{
	using CommandCallback = std::function<void(const std::vector<std::string>& args)>;

	struct Command final
	{
		CommandCallback callback;
		std::string description;
	};

	void Register(std::string name, std::string description, CommandCallback callback);
	bool Execute(const std::string& input);
	std::vector<std::string> GetSuggestions(std::string_view prefix);
	const std::map<std::string, Command>& GetCommands() noexcept;
	const std::vector<std::string>& GetHistory() noexcept;

	void RegisterBuiltInCommands(
		AudioEngine& audioEngine,
		Scene& scene,
		PhysicsWorld& physicsWorld,
		PlayerController& playerController,
		Health& playerHealth,
		DebugUI::SceneSettings& sceneSettings,
		std::function<bool(ControlMode)> switchControlMode,
		std::function<void()> resetEntities);
}
