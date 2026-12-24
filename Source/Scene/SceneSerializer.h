#pragma once

#include "../UI/DebugUI.h"

#include <filesystem>

class PhysicsWorld;
class PlayerController;
class Scene;

namespace SceneSerializer
{
	inline const std::filesystem::path DefaultPath = "Assets/Scenes/default_scene.json";

	bool Save(
		const Scene& scene,
		const DebugUI::SceneSettings& settings,
		const PlayerController& playerController,
		const std::filesystem::path& path = DefaultPath);
	bool Load(
		Scene& scene,
		PhysicsWorld& physicsWorld,
		DebugUI::SceneSettings& settings,
		PlayerController& playerController,
		const std::filesystem::path& path = DefaultPath);
}
