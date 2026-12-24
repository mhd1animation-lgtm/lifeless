#include "DebugUI.h"

#include "../Core/Logger.h"
#include "../Core/Window.h"
#include "../Player/PlayerController.h"
#include "../Renderer/Camera.h"
#include "../Renderer/DX11Context.h"
#include "../Scene/Scene.h"
#include "../Physics/PhysicsWorld.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <stdexcept>
#include <utility>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace
{
	bool g_win32Initialized = false;
	bool g_dx11Initialized = false;
	std::size_t g_selectedEntityIndex = 0;
	bool g_showInfoLogs = true;
	bool g_showSuccessLogs = true;
	bool g_showWarnLogs = true;
	bool g_showErrorLogs = true;
	bool g_showDebugLogs = true;
	bool g_autoScrollLogs = true;

	void ApplyPetroleumBlueStyle()
	{
		ImGui::StyleColorsDark();
		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 6.0f;
		style.FrameRounding = 4.0f;
		style.GrabRounding = 4.0f;
		style.ScrollbarRounding = 4.0f;

		ImVec4* colors = style.Colors;
		colors[ImGuiCol_WindowBg] = ImVec4(0.035f, 0.075f, 0.105f, 0.96f);
		colors[ImGuiCol_ChildBg] = ImVec4(0.045f, 0.090f, 0.125f, 1.0f);
		colors[ImGuiCol_Border] = ImVec4(0.16f, 0.30f, 0.36f, 0.65f);
		colors[ImGuiCol_FrameBg] = ImVec4(0.075f, 0.15f, 0.19f, 1.0f);
		colors[ImGuiCol_FrameBgHovered] = ImVec4(0.10f, 0.25f, 0.30f, 1.0f);
		colors[ImGuiCol_FrameBgActive] = ImVec4(0.11f, 0.32f, 0.38f, 1.0f);
		colors[ImGuiCol_TitleBg] = ImVec4(0.035f, 0.075f, 0.105f, 1.0f);
		colors[ImGuiCol_TitleBgActive] = ImVec4(0.055f, 0.14f, 0.18f, 1.0f);
		colors[ImGuiCol_Header] = ImVec4(0.08f, 0.22f, 0.27f, 1.0f);
		colors[ImGuiCol_HeaderHovered] = ImVec4(0.10f, 0.31f, 0.37f, 1.0f);
		colors[ImGuiCol_HeaderActive] = ImVec4(0.12f, 0.38f, 0.44f, 1.0f);
		colors[ImGuiCol_Button] = ImVec4(0.08f, 0.22f, 0.27f, 1.0f);
		colors[ImGuiCol_ButtonHovered] = ImVec4(0.10f, 0.31f, 0.37f, 1.0f);
		colors[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.38f, 0.44f, 1.0f);
		colors[ImGuiCol_CheckMark] = ImVec4(0.30f, 0.78f, 0.78f, 1.0f);
		colors[ImGuiCol_SliderGrab] = ImVec4(0.20f, 0.58f, 0.62f, 1.0f);
		colors[ImGuiCol_SliderGrabActive] = ImVec4(0.30f, 0.78f, 0.78f, 1.0f);
	}
}

namespace DebugUI
{
	void Init(const Window& window, const DX11Context& graphics)
	{
		if (ImGui::GetCurrentContext() != nullptr)
		{
			throw std::logic_error("DebugUI is already initialized.");
		}

		if (ImGui::CreateContext() == nullptr)
		{
			throw std::runtime_error("Failed to create the Dear ImGui context.");
		}
		ApplyPetroleumBlueStyle();

		if (!ImGui_ImplWin32_Init(window.GetHWND()))
		{
			ImGui::DestroyContext();
			throw std::runtime_error("Failed to initialize the Dear ImGui Win32 backend.");
		}
		g_win32Initialized = true;

		if (!ImGui_ImplDX11_Init(graphics.GetDevice(), graphics.GetDeviceContext()))
		{
			ImGui_ImplWin32_Shutdown();
			g_win32Initialized = false;
			ImGui::DestroyContext();
			throw std::runtime_error("Failed to initialize the Dear ImGui DirectX 11 backend.");
		}
		g_dx11Initialized = true;
	}

	void Shutdown() noexcept
	{
		if (g_dx11Initialized)
		{
			ImGui_ImplDX11_Shutdown();
			g_dx11Initialized = false;
		}
		if (g_win32Initialized)
		{
			ImGui_ImplWin32_Shutdown();
			g_win32Initialized = false;
		}
		if (ImGui::GetCurrentContext() != nullptr)
		{
			ImGui::DestroyContext();
		}
	}

	void BeginFrame(
		Camera& camera,
		Scene& scene,
		PhysicsWorld& physicsWorld,
		PhysicsSettings& physicsSettings,
		PlayerController& playerController,
		ControlMode& controlMode,
		float fps,
		float frameTimeMilliseconds,
		SceneSettings& sceneSettings,
		bool cursorLocked,
		const char* modelStatus,
		std::size_t meshCount,
		std::size_t triangleCount,
		std::size_t baseColorTextureCount,
		std::size_t normalTextureCount,
		std::size_t metallicRoughnessTextureCount)
	{
		if (!g_win32Initialized || !g_dx11Initialized)
		{
			throw std::logic_error("DebugUI must be initialized before beginning a frame.");
		}

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(360.0f, 470.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Engine Debug");
		ImGui::Text("FPS: %.1f", fps);
		ImGui::Text("Frame time: %.3f ms", frameTimeMilliseconds);
		ImGui::Separator();

		float moveSpeed = camera.GetMoveSpeed();
		if (ImGui::SliderFloat("Camera move speed", &moveSpeed, 0.1f, 20.0f, "%.1f m/s"))
		{
			camera.SetMoveSpeed(moveSpeed);
		}

		ImGui::SliderFloat("Fallback cube rotation speed", &sceneSettings.cubeRotationSpeed, 0.0f, 4.0f, "%.2f rad/s");
		ImGui::ColorEdit4("Clear/background color", sceneSettings.clearColor);
		ImGui::Separator();
		if (ImGui::CollapsingHeader("Console / Log"))
		{
			ImGui::Checkbox("Info", &g_showInfoLogs);
			ImGui::SameLine();
			ImGui::Checkbox("Success", &g_showSuccessLogs);
			ImGui::SameLine();
			ImGui::Checkbox("Warn", &g_showWarnLogs);
			ImGui::SameLine();
			ImGui::Checkbox("Error", &g_showErrorLogs);
			ImGui::SameLine();
			ImGui::Checkbox("Debug", &g_showDebugLogs);
			if (ImGui::Button("Clear"))
			{
				Logger::Clear();
			}
			ImGui::SameLine();
			ImGui::Checkbox("Auto-scroll", &g_autoScrollLogs);

			if (ImGui::BeginChild("LogEntries", ImVec2(0.0f, 150.0f), true))
			{
				const bool wasAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
				bool hasVisibleEntries = false;
				for (const LogEntry& entry : Logger::GetEntries())
				{
					ImVec4 color;
					const char* levelName;
					switch (entry.level)
					{
					case LogLevel::Info:
						if (!g_showInfoLogs)
						{
							continue;
						}
						color = ImVec4(0.85f, 0.88f, 0.92f, 1.0f);
						levelName = "INFO";
						break;
					case LogLevel::Success:
						if (!g_showSuccessLogs)
						{
							continue;
						}
						color = ImVec4(0.28f, 0.86f, 0.45f, 1.0f);
						levelName = "SUCCESS";
						break;
					case LogLevel::Warn:
						if (!g_showWarnLogs)
						{
							continue;
						}
						color = ImVec4(0.98f, 0.80f, 0.20f, 1.0f);
						levelName = "WARN";
						break;
					case LogLevel::Error:
						if (!g_showErrorLogs)
						{
							continue;
						}
						color = ImVec4(0.98f, 0.30f, 0.30f, 1.0f);
						levelName = "ERROR";
						break;
					case LogLevel::Debug:
						if (!g_showDebugLogs)
						{
							continue;
						}
						color = ImVec4(0.25f, 0.82f, 0.90f, 1.0f);
						levelName = "DEBUG";
						break;
					default:
						continue;
					}

					hasVisibleEntries = true;
					ImGui::PushStyleColor(ImGuiCol_Text, color);
					ImGui::Text("[%s] [%s] %s", entry.timestamp.c_str(), levelName, entry.message.c_str());
					ImGui::PopStyleColor();
				}
				if (!hasVisibleEntries)
				{
					ImGui::TextDisabled("No log entries.");
				}
				if (g_autoScrollLogs && wasAtBottom)
				{
					ImGui::SetScrollHereY(1.0f);
				}
			}
			ImGui::EndChild();
		}
		if (ImGui::CollapsingHeader("Scene Hierarchy", ImGuiTreeNodeFlags_DefaultOpen))
		{
			std::vector<Entity>& entities = scene.GetEntities();
			if (g_selectedEntityIndex >= entities.size())
			{
				g_selectedEntityIndex = 0;
			}

			if (ImGui::BeginChild("SceneEntityList", ImVec2(0.0f, 100.0f), true))
			{
				for (std::size_t index = 0; index < entities.size(); ++index)
				{
					ImGui::PushID(static_cast<int>(index));
					if (ImGui::Selectable(entities[index].name.c_str(), g_selectedEntityIndex == index))
					{
						g_selectedEntityIndex = index;
					}
					ImGui::PopID();
				}
			}
			ImGui::EndChild();

			if (!entities.empty())
			{
				Entity& selectedEntity = entities[g_selectedEntityIndex];
				ImGui::Checkbox("Visible", &selectedEntity.visible);
				ImGui::Checkbox("Cast Shadows", &selectedEntity.castShadows);
				ImGui::Text("Has Physics: %s", selectedEntity.hasPhysics ? "Yes" : "No");
				ImGui::Text("Is Static: %s", selectedEntity.isStatic ? "Yes" : "No");
				ImGui::DragFloat3("Collider Half Extents", &selectedEntity.colliderHalfExtents.x, 0.05f, 0.05f, 100.0f);
				const bool colliderOffsetChanged = ImGui::DragFloat3("Collider Offset", &selectedEntity.colliderOffset.x, 0.05f);

				DirectX::XMFLOAT3 previousPosition = selectedEntity.transform.position;
				ImGui::DragFloat3("Position", &selectedEntity.transform.position.x, 0.1f);
				if (selectedEntity.hasPhysics && !selectedEntity.isStatic
					&& (previousPosition.x != selectedEntity.transform.position.x
						|| previousPosition.y != selectedEntity.transform.position.y
						|| previousPosition.z != selectedEntity.transform.position.z))
				{
					physicsWorld.SetBodyTransform(
						selectedEntity.physicsBodyId,
						selectedEntity.GetPhysicsBodyPosition(),
						selectedEntity.transform.rotation);
				}
				if (selectedEntity.hasPhysics && !selectedEntity.isStatic && colliderOffsetChanged)
				{
					physicsWorld.SetBodyTransform(
						selectedEntity.physicsBodyId,
						selectedEntity.GetPhysicsBodyPosition(),
						selectedEntity.transform.rotation);
				}
				DirectX::XMFLOAT3 previousRotation = selectedEntity.transform.rotation;
				ImGui::DragFloat3("Rotation (deg)", &selectedEntity.transform.rotation.x, 0.5f);
				if (selectedEntity.hasPhysics && !selectedEntity.isStatic
					&& (previousRotation.x != selectedEntity.transform.rotation.x
						|| previousRotation.y != selectedEntity.transform.rotation.y
						|| previousRotation.z != selectedEntity.transform.rotation.z))
				{
					physicsWorld.SetBodyTransform(
						selectedEntity.physicsBodyId,
						selectedEntity.GetPhysicsBodyPosition(),
						selectedEntity.transform.rotation);
				}
				ImGui::DragFloat3("Scale", &selectedEntity.transform.scale.x, 0.05f);
				if (ImGui::Button("Duplicate Selected"))
				{
					Entity duplicate = selectedEntity;
					duplicate.name += " Copy";
					duplicate.hasPhysics = false;
					duplicate.isStatic = false;
					duplicate.physicsBodyId = 0xFFFFFFFFu;
					scene.AddEntity(std::move(duplicate));
					g_selectedEntityIndex = entities.size() - 1;
				}
			}
		}
		ImGui::Separator();
		if (ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Checkbox("Simulate Physics", &physicsSettings.simulatePhysics);
			if (ImGui::Button("Drop / Reset Entities"))
			{
				std::vector<Entity>& entities = scene.GetEntities();
				std::size_t physicsIndex = 0;
				for (Entity& entity : entities)
				{
					if (!entity.hasPhysics || entity.isStatic)
					{
						continue;
					}

					entity.transform.position.y = 2.0f + static_cast<float>(physicsIndex) * 1.5f;
					entity.transform.rotation = { 0.0f, 0.0f, 0.0f };
					physicsWorld.SetBodyTransform(
						entity.physicsBodyId,
						entity.GetPhysicsBodyPosition(),
						entity.transform.rotation);
					++physicsIndex;
				}
			}
			if (ImGui::Button("Impulse Selected Up") && g_selectedEntityIndex < scene.GetEntities().size())
			{
				Entity& selectedEntity = scene.GetEntities()[g_selectedEntityIndex];
				if (selectedEntity.hasPhysics && !selectedEntity.isStatic)
				{
					physicsWorld.AddImpulse(selectedEntity.physicsBodyId, { 0.0f, 5.0f, 0.0f });
				}
			}
		}
		ImGui::Separator();
		if (ImGui::CollapsingHeader("Player Controller", ImGuiTreeNodeFlags_DefaultOpen))
		{
			if (ImGui::RadioButton("Free Fly", controlMode == ControlMode::FreeFly))
			{
				controlMode = ControlMode::FreeFly;
			}
			ImGui::SameLine();
			if (ImGui::RadioButton("FPS Mode", controlMode == ControlMode::FPS))
			{
				controlMode = ControlMode::FPS;
			}

			PlayerController::Settings& settings = playerController.GetSettings();
			ImGui::DragFloat("Walk Speed", &settings.walkSpeed, 0.1f, 0.0f, 20.0f, "%.1f m/s");
			ImGui::DragFloat("Sprint Speed", &settings.sprintSpeed, 0.1f, 0.0f, 30.0f, "%.1f m/s");
			ImGui::DragFloat("Jump Velocity", &settings.jumpVelocity, 0.1f, 0.0f, 20.0f, "%.1f m/s");
			ImGui::DragFloat("Gravity", &settings.gravity, 0.1f, -50.0f, 0.0f, "%.1f m/s^2");
			ImGui::DragFloat("Eye Height", &settings.eyeHeight, 0.01f, 0.5f, 2.5f, "%.2f m");
			if (ImGui::Button("Reset Position"))
			{
				playerController.SetPosition({ 0.0f, 1.0f, 5.0f });
			}

			const DirectX::XMFLOAT3 playerPosition = playerController.GetPosition();
			ImGui::Text("Grounded: %s", playerController.IsGrounded() ? "Yes" : "No");
			ImGui::Text("Position (X, Y, Z): %.2f, %.2f, %.2f", playerPosition.x, playerPosition.y, playerPosition.z);
			ImGui::Text("Ground State: %s", JPH::CharacterBase::sToString(playerController.GetGroundState()));
		}
		ImGui::Separator();
		ImGui::TextUnformatted("PBR Lighting");
		ImGui::SliderFloat3("Light direction", sceneSettings.lightDirection, -1.0f, 1.0f);
		ImGui::ColorEdit3("Light color", sceneSettings.lightColor);
		ImGui::SliderFloat("Light intensity", &sceneSettings.lightIntensity, 0.0f, 20.0f);
		ImGui::SliderFloat("Ambient intensity", &sceneSettings.ambientIntensity, 0.0f, 2.0f);
		ImGui::SliderFloat("IBL Intensity", &sceneSettings.iblIntensity, 0.0f, 2.0f);
		ImGui::Checkbox("Enable Shadows", &sceneSettings.enableShadows);
		ImGui::SliderFloat("Shadow Bias", &sceneSettings.shadowBias, 0.0001f, 0.02f, "%.4f");
		ImGui::Checkbox("Enable Skybox", &sceneSettings.enableSkybox);
		ImGui::Checkbox("Use Normal Map", &sceneSettings.useNormalMap);
		ImGui::Separator();
		ImGui::Text("Model: %s", modelStatus);
		ImGui::Text("Meshes: %zu | Triangles: %zu", meshCount, triangleCount);
		ImGui::Text("Base color textures: %zu", baseColorTextureCount);
		ImGui::Text("Normal textures: %zu", normalTextureCount);
		ImGui::Text("Metallic/roughness textures: %zu", metallicRoughnessTextureCount);
		ImGui::Separator();
		ImGui::TextDisabled("Mouse look: %s", cursorLocked ? "locked" : "unlocked");
		ImGui::TextDisabled("Hold Right-Click to look around (WASD to move)");
		ImGui::End();
	}

	void Render()
	{
		if (!g_dx11Initialized)
		{
			throw std::logic_error("DebugUI must be initialized before rendering.");
		}

		ImGui::Render();
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	}

	bool ProcessWin32Message(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
	{
		if (!g_win32Initialized || ImGui::GetCurrentContext() == nullptr)
		{
			return false;
		}

		return ImGui_ImplWin32_WndProcHandler(hwnd, message, wParam, lParam);
	}
}
