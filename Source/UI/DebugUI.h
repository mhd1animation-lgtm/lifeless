#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "../Game/GameState.h"

#include <cstddef>
#include <cstdint>
#include <string>

class AudioEngine;
class Camera;
class DX11Context;
class Health;
class PhysicsWorld;
class PlayerController;
class Scene;
class Window;
enum class ControlMode;

namespace DebugUI
{
	struct SceneSettings final
	{
		float cubeRotationSpeed = 1.0f;
		float clearColor[4]{ 0.06f, 0.12f, 0.18f, 1.0f };
		float lightDirection[3]{ -0.4f, 0.8f, -0.5f };
		float lightColor[3]{ 1.0f, 0.96f, 0.90f };
		float lightIntensity = 4.0f;
		float ambientIntensity = 0.15f;
		float iblIntensity = 0.7f;
		float shadowBias = 0.002f;
		float shadowDistance = 30.0f;
		bool useNormalMap = true;
		bool enableSkybox = true;
		bool enableShadows = true;
	};

	struct PhysicsSettings final
	{
		bool simulatePhysics = true;
	};

	struct InteractionSettings final
	{
		float interactDistance = 15.0f;
		float impulseStrength = 10.0f;
	};

	void Init(const Window& window, const DX11Context& graphics);
	void Shutdown() noexcept;
	void ToggleConsole() noexcept;
	bool IsConsoleOpen() noexcept;
	bool EnterFpsMode(Camera& camera, PlayerController& playerController, ControlMode& controlMode);
	bool ExitFpsMode(Camera& camera, PlayerController& playerController, ControlMode& controlMode);
	void SetActiveSceneName(const std::string& scenePath);
	std::string GetActiveSceneName();
	void BeginFrame(
		GameState& currentGameState,
		AudioEngine& audioEngine,
		Camera& camera,
		Scene& scene,
		PhysicsWorld& physicsWorld,
		PhysicsSettings& physicsSettings,
		bool& showColliders,
		PlayerController& playerController,
		Health& playerHealth,
		ControlMode& controlMode,
		float fps,
		float frameTimeMilliseconds,
		SceneSettings& sceneSettings,
		bool cursorLocked,
		const char* targetName,
		float targetDistance,
		InteractionSettings& interactionSettings,
		const char* modelStatus,
		std::size_t meshCount,
		std::size_t triangleCount,
		std::size_t baseColorTextureCount,
		std::size_t normalTextureCount,
		std::size_t metallicRoughnessTextureCount);
	bool SelectEntityByPhysicsBodyId(Scene& scene, std::uint32_t bodyId);
	std::size_t GetSelectedEntityIndex() noexcept;
	void DrawCrosshair(bool dynamicTarget);
	void Render();
	bool ProcessWin32Message(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
}
