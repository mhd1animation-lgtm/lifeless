#include "DebugUI.h"

#include "../Assets/ModelLoader.h"
#include "../Audio/AudioEngine.h"
#include "../Core/Console.h"
#include "../Core/Logger.h"
#include "../Core/Window.h"
#include "../Player/PlayerController.h"
#include "../Renderer/Camera.h"
#include "../Renderer/DX11Context.h"
#include "../Game/Health.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"
#include "../Physics/PhysicsWorld.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

namespace
{
	bool g_win32Initialized = false;
	bool g_dx11Initialized = false;
	std::size_t g_selectedEntityIndex = 0;
	bool g_showAllLogs = true;
	bool g_showInfoLogs = true;
	bool g_showSuccessLogs = true;
	bool g_showWarnLogs = true;
	bool g_showErrorLogs = true;
	bool g_showDebugLogs = true;
	bool g_autoScrollLogs = true;
	char g_entitySearch[128]{};
	char g_sceneName[128] = "Level1.json";
	char g_sceneStatus[128] = "No scene operation yet.";
	std::vector<std::string> g_sceneFiles;
	std::vector<std::string> g_modelFiles;
	int g_selectedSceneIndex = -1;
	std::string g_activeSceneName;
	char g_logSearch[256]{};
	char g_commandInput[256]{};
	int g_commandHistoryPosition = -1;
	std::string g_commandHistoryDraft;
	bool g_commandInputFocusRequested = false;
	bool g_consoleOpen = false;
	bool g_consoleWindowFocusRequested = false;
	float g_consoleAnim = 0.0f;
	bool g_builtInCommandsRegistered = false;

	void RefreshSceneList()
	{
		g_sceneFiles.clear();
		const std::filesystem::path scenesDirectory("Assets/Scenes");
		std::error_code error;
		std::filesystem::create_directories(scenesDirectory, error);
		if (error)
		{
			std::snprintf(g_sceneStatus, sizeof(g_sceneStatus), "Failed to access Scenes folder");
			return;
		}

		for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(scenesDirectory, error))
		{
			if (!error && entry.is_regular_file(error) && entry.path().extension() == ".json")
			{
				g_sceneFiles.push_back(entry.path().filename().string());
			}
		}
		std::sort(g_sceneFiles.begin(), g_sceneFiles.end(), [](const std::string& a, const std::string& b)
		{
			return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char left, char right)
			{
				return std::tolower(static_cast<unsigned char>(left)) < std::tolower(static_cast<unsigned char>(right));
			});
		});

		if (g_selectedSceneIndex >= static_cast<int>(g_sceneFiles.size()))
		{
			g_selectedSceneIndex = g_sceneFiles.empty() ? -1 : 0;
		}
	}

	void RefreshModelList()
	{
		g_modelFiles.clear();
		const std::filesystem::path modelsDirectory("Assets/Models");
		std::error_code error;
		std::filesystem::create_directories(modelsDirectory, error);
		if (error)
		{
			LOG_ERROR("Failed to access Models folder '{}': {}", modelsDirectory.string(), error.message());
			return;
		}

		std::filesystem::recursive_directory_iterator iterator(
			modelsDirectory, std::filesystem::directory_options::skip_permission_denied, error);
		const std::filesystem::recursive_directory_iterator end;
		while (!error && iterator != end)
		{
			std::error_code statusError;
			if (iterator->is_regular_file(statusError) && !statusError)
			{
				std::string extension = iterator->path().extension().string();
				std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character)
				{
					return static_cast<char>(std::tolower(character));
				});
				if (extension == ".glb")
				{
					g_modelFiles.push_back((modelsDirectory / iterator->path().lexically_relative(modelsDirectory)).generic_string());
				}
			}
			iterator.increment(error);
		}
		if (error)
		{
			LOG_WARN("Failed while scanning Models folder '{}': {}", modelsDirectory.string(), error.message());
		}
		std::sort(g_modelFiles.begin(), g_modelFiles.end());
	}

	std::string ResolveScenePath(const char* sceneName)
	{
		std::filesystem::path path(sceneName == nullptr ? "" : sceneName);
		if (path.filename().empty())
		{
			path = "Level1.json";
		}
		if (path.extension() != ".json")
		{
			path.replace_extension(".json");
		}
		if (path.parent_path().empty())
		{
			path = std::filesystem::path("Assets/Scenes") / path.filename();
		}
		return path.lexically_normal().string();
	}

	int CommandHistoryCallback(ImGuiInputTextCallbackData* data)
	{
		if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
		{
			return data->EventChar == '`' || data->EventChar == '~' ? 1 : 0;
		}
		if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion)
		{
			const int cursorPosition = std::clamp(data->CursorPos, 0, data->BufTextLen);
			int wordStart = cursorPosition;
			while (wordStart > 0 && data->Buf[wordStart - 1] != ' ' && data->Buf[wordStart - 1] != '\t')
			{
				--wordStart;
			}
			int wordEnd = cursorPosition;
			while (wordEnd < data->BufTextLen && data->Buf[wordEnd] != ' ' && data->Buf[wordEnd] != '\t')
			{
				++wordEnd;
			}

			const std::string prefix(data->Buf + wordStart, static_cast<std::size_t>(cursorPosition - wordStart));
			const std::vector<std::string> suggestions = Console::GetSuggestions(prefix);
			if (suggestions.size() == 1)
			{
				const std::string replacement = suggestions.front() + ' ';
				data->DeleteChars(wordStart, wordEnd - wordStart);
				data->InsertChars(wordStart, replacement.c_str());
			}
			else if (suggestions.size() > 1)
			{
				std::string commonPrefix = suggestions.front();
				for (std::size_t index = 1; index < suggestions.size(); ++index)
				{
					std::size_t matchingCharacters = 0;
					while (matchingCharacters < commonPrefix.size()
						&& matchingCharacters < suggestions[index].size()
						&& commonPrefix[matchingCharacters] == suggestions[index][matchingCharacters])
					{
						++matchingCharacters;
					}
					commonPrefix.resize(matchingCharacters);
				}
				if (commonPrefix.size() > prefix.size())
				{
					data->DeleteChars(wordStart, wordEnd - wordStart);
					data->InsertChars(wordStart, commonPrefix.c_str());
				}

				std::string matchingCommands;
				for (const std::string& suggestion : suggestions)
				{
					if (!matchingCommands.empty())
					{
						matchingCommands += ", ";
					}
					matchingCommands += suggestion;
				}
				LOG_INFO("Matches: {}", matchingCommands);
			}
			return 0;
		}

		const std::vector<std::string>& history = Console::GetHistory();
		if (history.empty())
		{
			return 0;
		}

		if (data->EventKey == ImGuiKey_UpArrow)
		{
			if (g_commandHistoryPosition < 0)
			{
				g_commandHistoryDraft = data->Buf;
				g_commandHistoryPosition = static_cast<int>(history.size()) - 1;
			}
			else if (g_commandHistoryPosition > 0)
			{
				--g_commandHistoryPosition;
			}
		}
		else if (data->EventKey == ImGuiKey_DownArrow && g_commandHistoryPosition >= 0)
		{
			++g_commandHistoryPosition;
			if (g_commandHistoryPosition >= static_cast<int>(history.size()))
			{
				g_commandHistoryPosition = -1;
			}
		}

		const std::string& value = g_commandHistoryPosition < 0
			? g_commandHistoryDraft
			: history[static_cast<std::size_t>(g_commandHistoryPosition)];
		data->DeleteChars(0, data->BufTextLen);
		data->InsertChars(0, value.c_str());
		return 0;
	}

	void RunConsoleCommand()
	{
		const std::string commandLine = g_commandInput;
		if (Console::Execute(commandLine))
		{
			LOG_DEBUG("> {}", commandLine);
		}
		g_commandInput[0] = '\0';
		g_commandHistoryPosition = -1;
		g_commandHistoryDraft.clear();
		g_commandInputFocusRequested = true;
	}

	void DrawConsolePanel(ImVec2 position, ImVec2 size, bool overlay)
	{
		if (overlay)
		{
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.035f, 0.075f, 0.10f, 0.90f));
			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.025f, 0.055f, 0.075f, 0.88f));
		}

		ImGui::SetNextWindowPos(position);
		ImGui::SetNextWindowSize(size);
		if (overlay && g_consoleWindowFocusRequested)
		{
			ImGui::SetNextWindowFocus();
			g_consoleWindowFocusRequested = false;
		}
		ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar
			| ImGuiWindowFlags_NoResize
			| ImGuiWindowFlags_NoMove
			| ImGuiWindowFlags_NoCollapse
			| ImGuiWindowFlags_NoSavedSettings;
#ifdef IMGUI_HAS_DOCK
		flags |= ImGuiWindowFlags_NoDocking;
#endif
		ImGui::Begin("Console / Log", nullptr, flags);
		if (ImGui::Checkbox("All", &g_showAllLogs))
		{
			g_showInfoLogs = g_showSuccessLogs = g_showWarnLogs = g_showErrorLogs = g_showDebugLogs = g_showAllLogs;
		}
		ImGui::SameLine();
		ImGui::Checkbox("Info", &g_showInfoLogs);
		ImGui::SameLine();
		ImGui::Checkbox("Success", &g_showSuccessLogs);
		ImGui::SameLine();
		ImGui::Checkbox("Warn", &g_showWarnLogs);
		ImGui::SameLine();
		ImGui::Checkbox("Error", &g_showErrorLogs);
		ImGui::SameLine();
		ImGui::Checkbox("Debug", &g_showDebugLogs);
		g_showAllLogs = g_showInfoLogs && g_showSuccessLogs && g_showWarnLogs && g_showErrorLogs && g_showDebugLogs;
		ImGui::SameLine(0.0f, 8.0f);
		if (ImGui::Button("Clear"))
		{
			Logger::Clear();
		}
		ImGui::SameLine(0.0f, 10.0f);
		ImGui::TextUnformatted("Search");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(150.0f);
		ImGui::InputText("##LogSearch", g_logSearch, sizeof(g_logSearch));
		ImGui::SameLine();
		ImGui::Checkbox("Auto-scroll", &g_autoScrollLogs);

		const float logAreaHeight = std::max(0.0f, ImGui::GetContentRegionAvail().y - 34.0f);
		if (ImGui::BeginChild("LogEntries", ImVec2(0.0f, logAreaHeight), true))
		{
			const bool wasAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
			bool hasVisibleEntries = false;
			for (const LogEntry& entry : Logger::GetEntries())
			{
				ImVec4 color;
				const char* levelName;
				bool showEntry = false;
				switch (entry.level)
				{
				case LogLevel::Info:
					showEntry = g_showInfoLogs;
					color = ImVec4(0.83f, 0.88f, 0.93f, 1.0f);
					levelName = "INFO";
					break;
				case LogLevel::Success:
					showEntry = g_showSuccessLogs;
					color = ImVec4(0.30f, 0.82f, 0.48f, 1.0f);
					levelName = "SUCCESS";
					break;
				case LogLevel::Warn:
					showEntry = g_showWarnLogs;
					color = ImVec4(0.96f, 0.76f, 0.25f, 1.0f);
					levelName = "WARN";
					break;
				case LogLevel::Error:
					showEntry = g_showErrorLogs;
					color = ImVec4(0.96f, 0.34f, 0.36f, 1.0f);
					levelName = "ERROR";
					break;
				case LogLevel::Debug:
					showEntry = g_showDebugLogs;
					color = ImVec4(0.32f, 0.76f, 0.86f, 1.0f);
					levelName = "DEBUG";
					break;
				default:
					continue;
				}
				if (!showEntry || (g_logSearch[0] != '\0' && entry.message.find(g_logSearch) == std::string::npos))
				{
					continue;
				}

				hasVisibleEntries = true;
				ImGui::PushStyleColor(ImGuiCol_Text, color);
				ImGui::Text("[%s] [%s] %s", entry.timestamp.c_str(), levelName, entry.message.c_str());
				ImGui::PopStyleColor();
			}
			if (!hasVisibleEntries)
			{
				ImGui::TextDisabled("No log entries match the current filters.");
			}
			if (g_autoScrollLogs && wasAtBottom)
			{
				ImGui::SetScrollHereY(1.0f);
			}
		}
		ImGui::EndChild();
		if (g_commandInputFocusRequested)
		{
			ImGui::SetKeyboardFocusHere();
			g_commandInputFocusRequested = false;
		}
		ImGui::SetNextItemWidth(-70.0f);
		const bool commandSubmitted = ImGui::InputTextWithHint(
			"##CommandInput",
			"Enter a command...",
			g_commandInput,
			sizeof(g_commandInput),
			ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory
				| ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackCharFilter,
			CommandHistoryCallback);
		if (commandSubmitted)
		{
			RunConsoleCommand();
		}
		ImGui::SameLine();
		if (ImGui::Button("Run"))
		{
			RunConsoleCommand();
		}
		ImGui::End();

		if (overlay)
		{
			ImGui::PopStyleColor(2);
		}
	}

	bool SetControlMode(Camera& camera, PlayerController& playerController, ControlMode& controlMode, ControlMode requestedMode)
	{
		if (controlMode == requestedMode)
		{
			return true;
		}

		if (requestedMode == ControlMode::FPS)
		{
			const DirectX::XMFLOAT3& cameraPosition = camera.GetPosition();
			const float playerHeight = cameraPosition.y - playerController.GetSettings().eyeHeight;
			if (!std::isfinite(cameraPosition.x) || !std::isfinite(cameraPosition.y)
				|| !std::isfinite(cameraPosition.z) || !std::isfinite(playerHeight))
			{
				LOG_ERROR("Cannot switch to FPS mode because the camera position is not finite.");
				return false;
			}

			if (!playerController.SetPosition({ cameraPosition.x, std::max(playerHeight, 0.1f), cameraPosition.z }))
			{
				return false;
			}
			playerController.SyncCamera(camera);
		}

		controlMode = requestedMode;
		LOG_INFO("Switched control mode to {}", requestedMode == ControlMode::FPS ? "FPS" : "Free Fly");
		return true;
	}

	void DrawGameStateOverlay(GameState& currentGameState)
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const bool mainMenu = currentGameState == GameState::MainMenu;
		const ImVec2 windowSize(360.0f, mainMenu ? 270.0f : 220.0f);
		ImGui::SetNextWindowPos(
			ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
				viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
			ImGuiCond_Always,
			ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(windowSize, ImGuiCond_Always);
		ImGui::SetNextWindowBgAlpha(0.97f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration
			| ImGuiWindowFlags_NoMove
			| ImGuiWindowFlags_NoSavedSettings;
		ImGui::Begin(mainMenu ? "##MainMenuOverlay" : "##PauseOverlay", nullptr, flags);
		ImGui::SetCursorPosY(mainMenu ? 34.0f : 22.0f);
		ImGui::SetWindowFontScale(1.5f);
		ImGui::SetCursorPosX((windowSize.x - ImGui::CalcTextSize("LIFELESS").x * 1.5f) * 0.5f);
		ImGui::TextColored(ImVec4(0.40f, 0.78f, 0.82f, 1.0f), "LIFELESS");
		ImGui::SetWindowFontScale(1.0f);
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
		if (mainMenu)
		{
			if (ImGui::Button("Start Game", ImVec2(-FLT_MIN, 40.0f)))
			{
				currentGameState = GameState::Playing;
			}
			if (ImGui::Button("Open Editor", ImVec2(-FLT_MIN, 40.0f)))
			{
				currentGameState = GameState::Editor;
			}
		}
		else
		{
			if (ImGui::Button("Resume", ImVec2(-FLT_MIN, 40.0f)))
			{
				currentGameState = GameState::Playing;
			}
			if (ImGui::Button("Main Menu", ImVec2(-FLT_MIN, 40.0f)))
			{
				currentGameState = GameState::MainMenu;
			}
		}
		if (ImGui::Button("Quit", ImVec2(-FLT_MIN, 40.0f)))
		{
			PostQuitMessage(0);
		}
		ImGui::End();
		ImGui::PopStyleVar();
	}

	void ApplyPetroleumBlueStyle()
	{
		ImGui::StyleColorsDark();
		ImGuiStyle& style = ImGui::GetStyle();
		style.WindowRounding = 0.0f;
		style.ChildRounding = 3.0f;
		style.FrameRounding = 4.0f;
		style.GrabRounding = 4.0f;
		style.ScrollbarRounding = 4.0f;
		style.WindowPadding = ImVec2(10.0f, 8.0f);
		style.FramePadding = ImVec2(7.0f, 4.0f);
		style.ItemSpacing = ImVec2(8.0f, 6.0f);
		style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
		style.WindowBorderSize = 1.0f;
		style.FrameBorderSize = 0.0f;

		ImVec4* colors = style.Colors;
		colors[ImGuiCol_Text] = ImVec4(0.83f, 0.88f, 0.93f, 1.0f);
		colors[ImGuiCol_TextDisabled] = ImVec4(0.43f, 0.52f, 0.60f, 1.0f);
		colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.090f, 0.135f, 1.0f);
		colors[ImGuiCol_ChildBg] = ImVec4(0.045f, 0.075f, 0.115f, 1.0f);
		colors[ImGuiCol_Border] = ImVec4(0.14f, 0.22f, 0.30f, 0.8f);
		colors[ImGuiCol_FrameBg] = ImVec4(0.085f, 0.13f, 0.19f, 1.0f);
		colors[ImGuiCol_FrameBgHovered] = ImVec4(0.10f, 0.22f, 0.29f, 1.0f);
		colors[ImGuiCol_FrameBgActive] = ImVec4(0.11f, 0.29f, 0.35f, 1.0f);
		colors[ImGuiCol_TitleBg] = ImVec4(0.045f, 0.075f, 0.115f, 1.0f);
		colors[ImGuiCol_TitleBgActive] = ImVec4(0.055f, 0.105f, 0.15f, 1.0f);
		colors[ImGuiCol_Header] = ImVec4(0.085f, 0.19f, 0.25f, 1.0f);
		colors[ImGuiCol_HeaderHovered] = ImVec4(0.10f, 0.27f, 0.33f, 1.0f);
		colors[ImGuiCol_HeaderActive] = ImVec4(0.11f, 0.32f, 0.39f, 1.0f);
		colors[ImGuiCol_Button] = ImVec4(0.075f, 0.18f, 0.24f, 1.0f);
		colors[ImGuiCol_ButtonHovered] = ImVec4(0.09f, 0.27f, 0.33f, 1.0f);
		colors[ImGuiCol_ButtonActive] = ImVec4(0.10f, 0.33f, 0.39f, 1.0f);
		colors[ImGuiCol_CheckMark] = ImVec4(0.28f, 0.72f, 0.75f, 1.0f);
		colors[ImGuiCol_SliderGrab] = ImVec4(0.19f, 0.53f, 0.58f, 1.0f);
		colors[ImGuiCol_SliderGrabActive] = ImVec4(0.28f, 0.72f, 0.75f, 1.0f);
		colors[ImGuiCol_Separator] = ImVec4(0.16f, 0.25f, 0.33f, 1.0f);
	}

	void DrawVectorControl(const char* label, float& x, float& y, float& z, float speed, const char* format, float minValue, float maxValue)
	{
		ImGui::TextUnformatted(label);
		float* values[] = { &x, &y, &z };
		const char* axisNames[] = { "X", "Y", "Z" };
		const ImVec4 axisColors[] = {
			ImVec4(0.90f, 0.35f, 0.36f, 1.0f),
			ImVec4(0.35f, 0.78f, 0.48f, 1.0f),
			ImVec4(0.38f, 0.62f, 0.94f, 1.0f)
		};

		if (ImGui::BeginTable(label, 3, ImGuiTableFlags_SizingStretchSame))
		{
			for (int axis = 0; axis < 3; ++axis)
			{
				ImGui::TableNextColumn();
				ImGui::PushID(axis);
				ImGui::TextColored(axisColors[axis], "%s", axisNames[axis]);
				ImGui::SameLine(0.0f, 4.0f);
				ImGui::SetNextItemWidth(-FLT_MIN);
				ImGui::DragFloat("##value", values[axis], speed, minValue, maxValue, format);
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
	}

	void ResetDynamicEntities(Scene& scene, PhysicsWorld& physicsWorld)
	{
		std::size_t physicsIndex = 0;
		for (Entity& entity : scene.GetEntities())
		{
			if (!entity.hasPhysics
				|| (entity.type != EntityType::DynamicProp && entity.type != EntityType::Enemy))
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
		IMGUI_CHECKVERSION();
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
		RefreshSceneList();
		RefreshModelList();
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

	void ToggleConsole() noexcept
	{
		g_consoleOpen = !g_consoleOpen;
		if (g_consoleOpen)
		{
			g_commandInputFocusRequested = true;
			g_consoleWindowFocusRequested = true;
		}
	}

	bool IsConsoleOpen() noexcept
	{
		return g_consoleOpen;
	}

	void SetActiveSceneName(const std::string& scenePath)
	{
		if (scenePath.empty())
		{
			g_activeSceneName.clear();
			return;
		}
		g_activeSceneName = std::filesystem::path(scenePath).filename().string();
		std::snprintf(g_sceneName, sizeof(g_sceneName), "%s", g_activeSceneName.c_str());
	}

	std::string GetActiveSceneName()
	{
		return g_activeSceneName;
	}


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
		std::size_t			metallicRoughnessTextureCount)
	{
		if (!g_win32Initialized || !g_dx11Initialized)
		{
			throw std::logic_error("DebugUI must be initialized before beginning a frame.");
		}
		if (!g_builtInCommandsRegistered)
		{
			Console::RegisterBuiltInCommands(
				audioEngine,
				scene,
				physicsWorld,
				playerController,
				playerHealth,
				sceneSettings,
				[&camera, &playerController, &controlMode](ControlMode requestedMode)
				{
					return SetControlMode(camera, playerController, controlMode, requestedMode);
				},
				[&scene, &physicsWorld]
				{
					ResetDynamicEntities(scene, physicsWorld);
				});
			g_builtInCommandsRegistered = true;
		}

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		if (currentGameState != GameState::Editor)
		{
			const ImGuiViewport* stateViewport = ImGui::GetMainViewport();
			if (currentGameState == GameState::MainMenu || currentGameState == GameState::Paused)
			{
				DrawGameStateOverlay(currentGameState);
			}
			if (g_consoleOpen && currentGameState != GameState::MainMenu)
			{
				DrawConsolePanel(
					ImVec2(stateViewport->Pos.x, stateViewport->Pos.y + 38.0f),
					ImVec2(stateViewport->Size.x, stateViewport->Size.y * 0.42f),
					true);
			}
			return;
		}

		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const ImVec2 origin = viewport->Pos;
		const ImVec2 viewportSize = viewport->Size;
		const float toolbarHeight = 38.0f;
		const float consoleHeight = std::min(viewportSize.y, std::min(180.0f, std::max(120.0f, viewportSize.y * 0.25f)));
		const float animationStep = std::clamp(ImGui::GetIO().DeltaTime * 12.0f, 0.0f, 1.0f);
		g_consoleAnim += ((g_consoleOpen ? 1.0f : 0.0f) - g_consoleAnim) * animationStep;
		const float overlayHeight = viewportSize.y * 0.42f * g_consoleAnim;
		const bool consoleOverlayVisible = g_consoleOpen || g_consoleAnim > 0.001f;
		const float dockedConsoleHeight = consoleOverlayVisible ? 0.0f : consoleHeight;
		const float leftWidth = std::min(220.0f, viewportSize.x * 0.24f);
		const float rightWidth = std::clamp(viewportSize.x * 0.30f, 320.0f, 340.0f);
		const float panelHeight = std::max(0.0f, viewportSize.y - toolbarHeight - dockedConsoleHeight);
		const ImGuiWindowFlags panelFlags = ImGuiWindowFlags_NoTitleBar
			| ImGuiWindowFlags_NoResize
			| ImGuiWindowFlags_NoMove
			| ImGuiWindowFlags_NoCollapse
			| ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoBringToFrontOnFocus;
		const auto beginPanel = [panelFlags](const char* name, ImVec2 position, ImVec2 size)
		{
			ImGui::SetNextWindowPos(position);
			ImGui::SetNextWindowSize(size);
			ImGui::Begin(name, nullptr, panelFlags);
		};

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 3.0f));
		beginPanel("##EditorToolbar", origin, ImVec2(viewportSize.x, toolbarHeight));

		ImGui::TextColored(ImVec4(0.40f, 0.78f, 0.82f, 1.0f), "lifeless Engine");
		ImGui::SameLine(0.0f, 8.0f);
		ImGui::TextDisabled("| %s", g_activeSceneName.empty() ? "Unsaved" : g_activeSceneName.c_str());

		ImGui::SameLine(0.0f, 18.0f);
		const bool freeFlyButtonActive = controlMode == ControlMode::FreeFly;
		if (freeFlyButtonActive)
		{
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.32f, 0.38f, 1.0f));
		}
		if (ImGui::Button("Free Fly"))
		{
			SetControlMode(camera, playerController, controlMode, ControlMode::FreeFly);
		}
		if (freeFlyButtonActive)
		{
			ImGui::PopStyleColor();
		}
		ImGui::SameLine();
		const bool fpsButtonActive = controlMode == ControlMode::FPS;
		if (fpsButtonActive)
		{
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.32f, 0.38f, 1.0f));
		}
		if (ImGui::Button("FPS Mode"))
		{
			SetControlMode(camera, playerController, controlMode, ControlMode::FPS);
		}
		if (fpsButtonActive)
		{
			ImGui::PopStyleColor();
		}
		ImGui::SameLine(0.0f, 12.0f);
		ImGui::Checkbox("Simulate Physics", &physicsSettings.simulatePhysics);
		ImGui::SameLine(0.0f, 10.0f);
		ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.30f, 1.0f, 0.42f, 1.0f));
		ImGui::Checkbox("Show Colliders", &showColliders);
		ImGui::PopStyleColor();
		ImGui::SameLine();
		if (ImGui::Button("Drop / Reset Entities"))
		{
			ResetDynamicEntities(scene, physicsWorld);
		}
		ImGui::SameLine();
		const float badgeStart = ImGui::GetWindowWidth() - 330.0f;
		if (badgeStart > ImGui::GetCursorPosX() + 12.0f)
		{
			ImGui::SetCursorPosX(badgeStart);
		}
		ImGui::Text("FPS: %.0f", fps);
		ImGui::SameLine(0.0f, 14.0f);
		ImGui::Text("Frame Time: %.2f ms", frameTimeMilliseconds);
		ImGui::SameLine(0.0f, 14.0f);
		ImGui::TextDisabled("D3D11 x64");
		ImGui::End();
		ImGui::PopStyleVar();

		if (controlMode == ControlMode::FPS)
		{
			if (consoleOverlayVisible)
			{
				DrawConsolePanel(origin, ImVec2(viewportSize.x, overlayHeight), true);
			}
			return;
		}

		std::vector<Entity>& entities = scene.GetEntities();
		const auto recreateEntityPhysics = [&](Entity& entity)
		{
			if (!physicsWorld.RebuildEntityBody(entity, entity.model.get()))
			{
				LOG_ERROR("Failed to create physics body for entity '{}'.", entity.name);
			}
		};
		const auto addEntity = [&](EntityType type)
		{
			Entity entity;
			entity.modelPath = "primitive:cube";
			SetEntityType(entity, type);
			entity.colliderOffset = {};
			if (type != EntityType::TriggerBox)
			{
				entity.model = scene.LoadModel(entity.modelPath);
			}
			entity.name = std::string(EntityTypeToString(type)) + " " + std::to_string(entities.size() + 1);
			DirectX::XMFLOAT3 forward{};
			DirectX::XMStoreFloat3(&forward, camera.GetForwardVector());
			const DirectX::XMFLOAT3& cameraPosition = camera.GetPosition();
			entity.transform.position = {
				cameraPosition.x + forward.x * 2.0f,
				cameraPosition.y + forward.y * 2.0f,
				cameraPosition.z + forward.z * 2.0f};
			scene.AddEntity(std::move(entity));
			Entity& addedEntity = entities.back();
			recreateEntityPhysics(addedEntity);
			g_selectedEntityIndex = entities.size() - 1;
		};
		if (g_selectedEntityIndex >= entities.size())
		{
			g_selectedEntityIndex = entities.empty() ? 0 : entities.size() - 1;
		}

		beginPanel("Scene Hierarchy", ImVec2(origin.x, origin.y + toolbarHeight), ImVec2(leftWidth, panelHeight));
		ImGui::TextUnformatted("Scene Hierarchy");
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##EntitySearch", "Search entities...", g_entitySearch, sizeof(g_entitySearch));
		if (ImGui::BeginChild("SceneEntityList", ImVec2(0.0f, -80.0f), true))
		{
			bool hasFilteredEntities = false;
			for (std::size_t index = 0; index < entities.size(); ++index)
			{
				if (g_entitySearch[0] != '\0' && entities[index].name.find(g_entitySearch) == std::string::npos)
				{
					continue;
				}
				hasFilteredEntities = true;
				ImGui::PushID(static_cast<int>(index));
				ImGui::Checkbox("##visible", &entities[index].visible);
				ImGui::SameLine(0.0f, 5.0f);
				if (ImGui::Selectable(entities[index].name.c_str(), g_selectedEntityIndex == index))
				{
					g_selectedEntityIndex = index;
				}
				ImGui::PopID();
			}
			if (!hasFilteredEntities)
			{
				ImGui::TextDisabled(entities.empty() ? "No entities in scene." : "No matching entities.");
			}
		}
		ImGui::EndChild();
		if (!entities.empty())
		{
			if (ImGui::Button("Duplicate Selected", ImVec2(-FLT_MIN, 0.0f)))
			{
				Entity duplicate = entities[g_selectedEntityIndex];
				duplicate.name += " Copy";
				duplicate.physicsBodyId = 0xFFFFFFFFu;
				SetEntityType(duplicate, duplicate.type);
				scene.AddEntity(std::move(duplicate));
				g_selectedEntityIndex = entities.size() - 1;
				recreateEntityPhysics(entities.back());
			}
		}
		if (ImGui::Button("+ Add Entity", ImVec2(-FLT_MIN, 0.0f)))
		{
			ImGui::OpenPopup("AddEntityTypePopup");
		}
		if (ImGui::BeginPopup("AddEntityTypePopup"))
		{
			if (ImGui::MenuItem("Static Prop")) addEntity(EntityType::StaticProp);
			if (ImGui::MenuItem("Dynamic Prop")) addEntity(EntityType::DynamicProp);
			if (ImGui::MenuItem("Enemy")) addEntity(EntityType::Enemy);
			if (ImGui::MenuItem("Trigger Box")) addEntity(EntityType::TriggerBox);
			ImGui::EndPopup();
		}
		ImGui::End();

		beginPanel("Inspector", ImVec2(origin.x + viewportSize.x - rightWidth, origin.y + toolbarHeight), ImVec2(rightWidth, panelHeight));
		ImGui::PushItemWidth(-145.0f);
		if (entities.empty())
		{
			ImGui::TextUnformatted("Inspector");
			ImGui::TextDisabled("Select or add an entity to inspect it.");
		}
		else
		{
			Entity& selectedEntity = entities[g_selectedEntityIndex];
			ImGui::TextColored(ImVec4(0.45f, 0.78f, 0.82f, 1.0f), "%s", selectedEntity.name.c_str());
			ImGui::Separator();
			const char* entityTypeNames[]{ "Static Prop", "Dynamic Prop", "Enemy", "Trigger Box" };
			int entityTypeIndex = static_cast<int>(selectedEntity.type);
			if (ImGui::Combo("Entity Type", &entityTypeIndex, entityTypeNames, IM_ARRAYSIZE(entityTypeNames)))
			{
				SetEntityType(selectedEntity, static_cast<EntityType>(entityTypeIndex));
				if (selectedEntity.type != EntityType::TriggerBox && !selectedEntity.model
					&& !selectedEntity.modelPath.empty())
				{
					try
					{
						selectedEntity.model = scene.LoadModel(selectedEntity.modelPath);
					}
					catch (const std::exception& exception)
					{
						LOG_ERROR("Failed to load model '{}' for entity '{}': {}", selectedEntity.modelPath, selectedEntity.name, exception.what());
					}
				}
				recreateEntityPhysics(selectedEntity);
			}
			if (selectedEntity.type == EntityType::TriggerBox)
			{
				selectedEntity.hasVisual = false;
				ImGui::TextDisabled("Has Visual: No (Trigger Box)");
			}
			else
			{
				ImGui::Checkbox("Has Visual", &selectedEntity.hasVisual);
			}

			if (selectedEntity.type != EntityType::TriggerBox
				&& ImGui::CollapsingHeader("Mesh / Model", ImGuiTreeNodeFlags_DefaultOpen))
			{
				if (ImGui::Button("Refresh Models", ImVec2(-FLT_MIN, 0.0f)))
				{
					RefreshModelList();
				}
				std::string requestedModelPath;
				ImGui::PushItemWidth(-FLT_MIN);
				if (ImGui::BeginCombo("Model##ModelPathCombo", selectedEntity.modelPath.c_str()))
				{
					const char* primitivePaths[]{ "primitive:cube", "primitive:plane" };
					for (const char* path : primitivePaths)
					{
						if (ImGui::Selectable(path, selectedEntity.modelPath == path))
						{
							requestedModelPath = path;
						}
					}
					for (const std::string& path : g_modelFiles)
					{
						if (ImGui::Selectable(path.c_str(), selectedEntity.modelPath == path))
						{
							requestedModelPath = path;
						}
					}
					ImGui::EndCombo();
				}
				ImGui::PopItemWidth();
				if (!requestedModelPath.empty() && requestedModelPath != selectedEntity.modelPath)
				{
					try
					{
						std::shared_ptr<Model> selectedModel = scene.LoadModel(requestedModelPath);
						selectedEntity.modelPath = requestedModelPath;
						selectedEntity.model = std::move(selectedModel);
						if (!physicsWorld.RebuildEntityBody(selectedEntity, selectedEntity.model.get()))
						{
							LOG_ERROR("Failed to rebuild physics for entity '{}' after selecting model '{}'.", selectedEntity.name, requestedModelPath);
						}
						else
						{
							LOG_INFO("Entity '{}' model changed to '{}'.", selectedEntity.name, requestedModelPath);
						}
					}
					catch (const std::exception& exception)
					{
						LOG_ERROR("Failed to select model '{}' for entity '{}': {}", requestedModelPath, selectedEntity.name, exception.what());
					}
				}
			}

			if (selectedEntity.type == EntityType::TriggerBox)
			{
				ImGui::TextUnformatted("Trigger Size");
				ImGui::SetNextItemWidth(-1.0f);
				if (ImGui::DragFloat3("##TriggerSize", &selectedEntity.triggerSize.x, 0.1f, 0.1f, 100.0f))
				{
					recreateEntityPhysics(selectedEntity);
				}
				const char* triggerActions[]{ "None", "KillPlayer", "PlaySound", "LogMessage", "LoadLevel:Level2.json" };
				if (ImGui::BeginCombo("Action Preset", selectedEntity.triggerAction.c_str()))
				{
					for (const char* action : triggerActions)
					{
						if (ImGui::Selectable(action, selectedEntity.triggerAction == action))
						{
							selectedEntity.triggerAction = action;
							recreateEntityPhysics(selectedEntity);
						}
					}
					ImGui::EndCombo();
				}
				char triggerActionBuffer[256]{};
				std::snprintf(triggerActionBuffer, sizeof(triggerActionBuffer), "%s", selectedEntity.triggerAction.c_str());
				ImGui::TextUnformatted("Trigger Action");
				ImGui::SetNextItemWidth(-1.0f);
				if (ImGui::InputText("##TriggerAction", triggerActionBuffer, sizeof(triggerActionBuffer)))
				{
					selectedEntity.triggerAction = triggerActionBuffer;
					recreateEntityPhysics(selectedEntity);
				}
			}
			else if (selectedEntity.type == EntityType::Enemy)
			{
				ImGui::DragFloat("Health", &selectedEntity.health, 1.0f, 0.0f, 10000.0f);
				ImGui::DragFloat("Damage", &selectedEntity.damage, 0.5f, 0.0f, 1000.0f);
				ImGui::DragFloat("Move Speed", &selectedEntity.moveSpeed, 0.1f, 0.0f, 100.0f);
			}

			if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
			{
				const DirectX::XMFLOAT3 previousPosition = selectedEntity.transform.position;
				const DirectX::XMFLOAT3 previousRotation = selectedEntity.transform.rotation;
				const DirectX::XMFLOAT3 previousScale = selectedEntity.transform.scale;
				DrawVectorControl("Position", selectedEntity.transform.position.x, selectedEntity.transform.position.y, selectedEntity.transform.position.z, 0.1f, "%.2f", 0.0f, 0.0f);
				DrawVectorControl("Rotation (deg)", selectedEntity.transform.rotation.x, selectedEntity.transform.rotation.y, selectedEntity.transform.rotation.z, 0.5f, "%.1f", 0.0f, 0.0f);
				DrawVectorControl("Scale", selectedEntity.transform.scale.x, selectedEntity.transform.scale.y, selectedEntity.transform.scale.z, 0.05f, "%.2f", 0.0f, 0.0f);
				const bool scaleChanged = previousScale.x != selectedEntity.transform.scale.x
					|| previousScale.y != selectedEntity.transform.scale.y
					|| previousScale.z != selectedEntity.transform.scale.z;
				const bool transformChanged = previousPosition.x != selectedEntity.transform.position.x
					|| previousPosition.y != selectedEntity.transform.position.y
					|| previousPosition.z != selectedEntity.transform.position.z
					|| previousRotation.x != selectedEntity.transform.rotation.x
					|| previousRotation.y != selectedEntity.transform.rotation.y
					|| previousRotation.z != selectedEntity.transform.rotation.z;
				if (selectedEntity.hasPhysics && scaleChanged)
				{
					if (selectedEntity.type != EntityType::TriggerBox && !selectedEntity.model)
					{
						constexpr float MinimumHalfExtent = 0.05f;
						const auto getScaleRatio = [](float previous, float current)
						{
							const float previousMagnitude = std::abs(previous);
							return previousMagnitude > 1.0e-6f
								? std::abs(current) / previousMagnitude
								: std::abs(current);
						};
						const auto getOffsetScaleRatio = [](float previous, float current)
						{
							return std::abs(previous) > 1.0e-6f ? current / previous : current;
						};
						selectedEntity.colliderHalfExtents = {
							std::max(selectedEntity.colliderHalfExtents.x * getScaleRatio(previousScale.x, selectedEntity.transform.scale.x), MinimumHalfExtent),
							std::max(selectedEntity.colliderHalfExtents.y * getScaleRatio(previousScale.y, selectedEntity.transform.scale.y), MinimumHalfExtent),
							std::max(selectedEntity.colliderHalfExtents.z * getScaleRatio(previousScale.z, selectedEntity.transform.scale.z), MinimumHalfExtent)};
						selectedEntity.colliderOffset = {
							selectedEntity.colliderOffset.x * getOffsetScaleRatio(previousScale.x, selectedEntity.transform.scale.x),
							selectedEntity.colliderOffset.y * getOffsetScaleRatio(previousScale.y, selectedEntity.transform.scale.y),
							selectedEntity.colliderOffset.z * getOffsetScaleRatio(previousScale.z, selectedEntity.transform.scale.z)};
					}
					recreateEntityPhysics(selectedEntity);
				}
				else if (selectedEntity.hasPhysics && transformChanged)
				{
					if (selectedEntity.type == EntityType::TriggerBox)
					{
						recreateEntityPhysics(selectedEntity);
					}
					else
					{
						physicsWorld.SetBodyTransform(
							selectedEntity.physicsBodyId,
							selectedEntity.GetPhysicsBodyPosition(),
							selectedEntity.transform.rotation);
					}
				}
			}

			if (ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::Checkbox("Visible", &selectedEntity.visible);
				ImGui::Checkbox("Cast Shadows", &selectedEntity.castShadows);
				ImGui::Text("Has Physics: %s", selectedEntity.hasPhysics ? "Yes" : "No");
				ImGui::Text("Is Static: %s", selectedEntity.isStatic ? "Yes" : "No");
				const DirectX::XMFLOAT3 previousColliderHalfExtents = selectedEntity.colliderHalfExtents;
				DrawVectorControl("Collider Half Extents", selectedEntity.colliderHalfExtents.x, selectedEntity.colliderHalfExtents.y, selectedEntity.colliderHalfExtents.z, 0.05f, "%.2f", 0.05f, 100.0f);
				if (selectedEntity.hasPhysics
					&& (previousColliderHalfExtents.x != selectedEntity.colliderHalfExtents.x
						|| previousColliderHalfExtents.y != selectedEntity.colliderHalfExtents.y
						|| previousColliderHalfExtents.z != selectedEntity.colliderHalfExtents.z)
					&& !physicsWorld.RebuildEntityBody(selectedEntity))
				{
					LOG_ERROR("Failed to rebuild physics body for entity '{}' after collider editing.", selectedEntity.name);
				}
				const DirectX::XMFLOAT3 previousColliderOffset = selectedEntity.colliderOffset;
				DrawVectorControl("Collider Offset", selectedEntity.colliderOffset.x, selectedEntity.colliderOffset.y, selectedEntity.colliderOffset.z, 0.05f, "%.2f", 0.0f, 0.0f);
				if (selectedEntity.hasPhysics && selectedEntity.type != EntityType::TriggerBox
					&& (previousColliderOffset.x != selectedEntity.colliderOffset.x
						|| previousColliderOffset.y != selectedEntity.colliderOffset.y
						|| previousColliderOffset.z != selectedEntity.colliderOffset.z))
				{
					physicsWorld.SetBodyTransform(
						selectedEntity.physicsBodyId,
						selectedEntity.GetPhysicsBodyPosition(),
						selectedEntity.transform.rotation);
				}
				if (ImGui::Button("Impulse Selected Up"))
				{
					if (selectedEntity.hasPhysics
						&& (selectedEntity.type == EntityType::DynamicProp || selectedEntity.type == EntityType::Enemy))
					{
						physicsWorld.AddImpulse(selectedEntity.physicsBodyId, { 0.0f, 5.0f, 0.0f });
					}
				}
			}
		}

		if (ImGui::CollapsingHeader("Player Controller", ImGuiTreeNodeFlags_DefaultOpen))
		{
			if (ImGui::RadioButton("Free Fly", controlMode == ControlMode::FreeFly))
			{
				SetControlMode(camera, playerController, controlMode, ControlMode::FreeFly);
			}
			ImGui::SameLine();
			if (ImGui::RadioButton("FPS Mode", controlMode == ControlMode::FPS))
			{
				SetControlMode(camera, playerController, controlMode, ControlMode::FPS);
			}
			PlayerController::Settings& settings = playerController.GetSettings();
			ImGui::SliderFloat("Walk Speed", &settings.walkSpeed, 0.0f, 20.0f, "%.1f m/s");
			ImGui::SliderFloat("Sprint Speed", &settings.sprintSpeed, 0.0f, 30.0f, "%.1f m/s");
			ImGui::SliderFloat("Jump Velocity", &settings.jumpVelocity, 0.0f, 20.0f, "%.1f m/s");
			ImGui::SliderFloat("Gravity", &settings.gravity, -50.0f, 0.0f, "%.1f m/s^2");
			ImGui::SliderFloat("Eye Height", &settings.eyeHeight, 0.5f, 2.5f, "%.2f m");
			if (ImGui::Button("Reset Position"))
			{
				playerController.SetPosition({ 0.0f, 1.0f, 5.0f });
			}
			const DirectX::XMFLOAT3 playerPosition = playerController.GetPosition();
			ImGui::Text("Grounded: %s", playerController.IsGrounded() ? "Yes" : "No");
			ImGui::Text("Ground State: %s", JPH::CharacterBase::sToString(playerController.GetGroundState()));
			ImGui::Text("Position: %.2f, %.2f, %.2f", playerPosition.x, playerPosition.y, playerPosition.z);
			ImGui::Separator();
			ImGui::TextUnformatted("Interaction");
			if (targetName != nullptr && targetName[0] != '\0')
			{
				ImGui::Text("Target: %s (%.1f m)", targetName, targetDistance);
			}
			else
			{
				ImGui::TextUnformatted("Target: None");
			}
			ImGui::SliderFloat("Interact Distance", &interactionSettings.interactDistance, 1.0f, 50.0f, "%.1f m");
			ImGui::SliderFloat("Impulse Strength", &interactionSettings.impulseStrength, 0.0f, 25.0f, "%.1f");
		}

		if (ImGui::CollapsingHeader("Audio", ImGuiTreeNodeFlags_DefaultOpen))
		{
			float masterVolume = audioEngine.GetMasterVolume();
			if (ImGui::SliderFloat("Master Volume", &masterVolume, 0.0f, 1.0f, "%.2f"))
			{
				audioEngine.SetMasterVolume(masterVolume);
			}
			bool muted = audioEngine.IsMuted();
			if (ImGui::Checkbox("Mute", &muted))
			{
				audioEngine.SetMuted(muted);
			}
			if (ImGui::Button("Test Sound"))
			{
				audioEngine.PlayOneShot("Assets/Audio/test.wav");
			}
			ImGui::TextDisabled("Device: %s", audioEngine.IsInitialized() ? "Ready" : "Unavailable");
		}

		if (ImGui::CollapsingHeader("Lighting & PBR", ImGuiTreeNodeFlags_DefaultOpen))
		{
			DrawVectorControl("Light direction", sceneSettings.lightDirection[0], sceneSettings.lightDirection[1], sceneSettings.lightDirection[2], 0.01f, "%.2f", -1.0f, 1.0f);
			ImGui::TextUnformatted("Light color");
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::ColorEdit3("##LightColor", sceneSettings.lightColor);
			ImGui::SliderFloat("Light intensity", &sceneSettings.lightIntensity, 0.0f, 20.0f);
			ImGui::SliderFloat("Ambient intensity", &sceneSettings.ambientIntensity, 0.0f, 2.0f);
			ImGui::SliderFloat("IBL Intensity", &sceneSettings.iblIntensity, 0.0f, 2.0f);
			ImGui::Checkbox("Enable Shadows", &sceneSettings.enableShadows);
			ImGui::SliderFloat("Shadow Bias", &sceneSettings.shadowBias, 0.0001f, 0.005f, "%.4f");
			ImGui::SliderFloat("Shadow Distance", &sceneSettings.shadowDistance, 15.0f, 50.0f, "%.1f m");
			ImGui::Checkbox("Enable Skybox", &sceneSettings.enableSkybox);
			ImGui::Checkbox("Use Normal Map", &sceneSettings.useNormalMap);
		}

		if (ImGui::CollapsingHeader("Scene / Levels"))
		{
			const auto saveScene = [&](const char* sceneName)
			{
				const std::string filePath = ResolveScenePath(sceneName);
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
				serializedSettings.interactDistance = interactionSettings.interactDistance;
				serializedSettings.impulseStrength = interactionSettings.impulseStrength;
				serializedSettings.masterVolume = audioEngine.GetMasterVolume();
				serializedSettings.mute = audioEngine.IsMuted();
				serializedSettings.simulatePhysics = physicsSettings.simulatePhysics;
				serializedSettings.clearColor = { sceneSettings.clearColor[0], sceneSettings.clearColor[1], sceneSettings.clearColor[2], sceneSettings.clearColor[3] };
				if (SceneSerializer::SaveScene(scene, filePath, serializedSettings))
				{
					g_activeSceneName = std::filesystem::path(filePath).filename().string();
					std::snprintf(g_sceneName, sizeof(g_sceneName), "%s", g_activeSceneName.c_str());
					RefreshSceneList();
					std::snprintf(g_sceneStatus, sizeof(g_sceneStatus), "Saved %s", g_activeSceneName.c_str());
					return true;
				}
				std::snprintf(g_sceneStatus, sizeof(g_sceneStatus), "Failed to save");
				return false;
			};

			const auto loadScene = [&](const std::string& filePath)
			{
				SceneSerializer::SceneSettings loadedSettings;
				loadedSettings.lightDirection = { sceneSettings.lightDirection[0], sceneSettings.lightDirection[1], sceneSettings.lightDirection[2] };
				loadedSettings.lightColor = { sceneSettings.lightColor[0], sceneSettings.lightColor[1], sceneSettings.lightColor[2] };
				loadedSettings.lightIntensity = sceneSettings.lightIntensity;
				loadedSettings.ambientIntensity = sceneSettings.ambientIntensity;
				loadedSettings.iblIntensity = sceneSettings.iblIntensity;
				loadedSettings.enableShadows = sceneSettings.enableShadows;
				loadedSettings.shadowBias = sceneSettings.shadowBias;
				loadedSettings.shadowDistance = sceneSettings.shadowDistance;
				loadedSettings.enableSkybox = sceneSettings.enableSkybox;
				loadedSettings.useNormalMap = sceneSettings.useNormalMap;
				loadedSettings.playerSpawn = playerController.GetPosition();
				loadedSettings.gravity = playerController.GetSettings().gravity;
				loadedSettings.eyeHeight = playerController.GetSettings().eyeHeight;
				loadedSettings.interactDistance = interactionSettings.interactDistance;
				loadedSettings.impulseStrength = interactionSettings.impulseStrength;
				loadedSettings.masterVolume = audioEngine.GetMasterVolume();
				loadedSettings.mute = audioEngine.IsMuted();
				loadedSettings.simulatePhysics = physicsSettings.simulatePhysics;
				loadedSettings.clearColor = { sceneSettings.clearColor[0], sceneSettings.clearColor[1], sceneSettings.clearColor[2], sceneSettings.clearColor[3] };
				if (!SceneSerializer::LoadScene(scene, physicsWorld, filePath, loadedSettings))
				{
					std::snprintf(g_sceneStatus, sizeof(g_sceneStatus), "Failed to load");
					return false;
				}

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
				interactionSettings.interactDistance = loadedSettings.interactDistance;
				interactionSettings.impulseStrength = loadedSettings.impulseStrength;
				audioEngine.SetMasterVolume(loadedSettings.masterVolume);
				audioEngine.SetMuted(loadedSettings.mute);
				physicsSettings.simulatePhysics = loadedSettings.simulatePhysics;
				playerController.SetPosition(loadedSettings.playerSpawn);
				playerController.SyncCamera(camera);
				playerHealth.Reset();

				g_activeSceneName = std::filesystem::path(filePath).filename().string();
				std::snprintf(g_sceneName, sizeof(g_sceneName), "%s", g_activeSceneName.c_str());
				std::snprintf(g_sceneStatus, sizeof(g_sceneStatus), "Loaded %s", g_activeSceneName.c_str());
				return true;
			};

			ImGui::TextUnformatted("Scene Name");
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputText("##SceneName", g_sceneName, sizeof(g_sceneName));

			if (ImGui::BeginListBox("##SceneBrowser", ImVec2(-1.0f, 110.0f)))
			{
				for (int index = 0; index < static_cast<int>(g_sceneFiles.size()); ++index)
				{
					const bool isActive = g_sceneFiles[index] == g_activeSceneName;
					if (isActive)
					{
						ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.78f, 0.82f, 1.0f));
					}
					const bool selected = g_selectedSceneIndex == index;
					if (ImGui::Selectable(g_sceneFiles[index].c_str(), selected))
					{
						g_selectedSceneIndex = index;
						std::snprintf(g_sceneName, sizeof(g_sceneName), "%s", g_sceneFiles[index].c_str());
					}
					if (selected && ImGui::IsItemClicked(ImGuiMouseButton_Left))
					{
						std::snprintf(g_sceneName, sizeof(g_sceneName), "%s", g_sceneFiles[index].c_str());
					}
					if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
					{
						g_selectedSceneIndex = index;
						loadScene("Assets/Scenes/" + g_sceneFiles[index]);
					}
					if (isActive)
					{
						ImGui::PopStyleColor();
					}
				}
				ImGui::EndListBox();
			}

			if (ImGui::Button("Load Selected", ImVec2(-1.0f, 0.0f))
				&& g_selectedSceneIndex >= 0 && g_selectedSceneIndex < static_cast<int>(g_sceneFiles.size()))
			{
				loadScene("Assets/Scenes/" + g_sceneFiles[g_selectedSceneIndex]);
			}

			if (ImGui::Button("Save", ImVec2(-1.0f, 0.0f)))
			{
				saveScene(g_sceneName);
			}
			if (ImGui::Button("Save As", ImVec2(-1.0f, 0.0f)))
			{
				saveScene(g_sceneName);
			}
			if (ImGui::Button("Refresh", ImVec2(-1.0f, 0.0f)))
			{
				RefreshSceneList();
				std::snprintf(g_sceneStatus, sizeof(g_sceneStatus), "Found %zu scene(s)", g_sceneFiles.size());
			}
			ImGui::TextDisabled("%s", g_sceneStatus);
		}

		if (ImGui::CollapsingHeader("Scene & Renderer"))
		{
			float moveSpeed = camera.GetMoveSpeed();
			if (ImGui::SliderFloat("Camera Move Speed", &moveSpeed, 0.1f, 20.0f, "%.1f m/s"))
			{
				camera.SetMoveSpeed(moveSpeed);
			}
			ImGui::SliderFloat("Fallback Cube Rotation", &sceneSettings.cubeRotationSpeed, 0.0f, 4.0f, "%.2f rad/s");
			ImGui::TextUnformatted("Clear / Background Color");
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::ColorEdit4("##ClearBackgroundColor", sceneSettings.clearColor);
			ImGui::Separator();
			ImGui::Text("Model: %s", modelStatus);
			ImGui::Text("Meshes: %zu | Triangles: %zu", meshCount, triangleCount);
			ImGui::Text("Base color textures: %zu", baseColorTextureCount);
			ImGui::Text("Normal textures: %zu", normalTextureCount);
			ImGui::Text("Metallic/roughness textures: %zu", metallicRoughnessTextureCount);
			ImGui::Separator();
			ImGui::TextDisabled("Mouse look: %s", cursorLocked ? "locked" : "unlocked");
			ImGui::TextDisabled("FPS: click viewport to lock; Esc/Tab to unlock");
			ImGui::TextDisabled("Free Fly: hold Right-Click to look around");
		}
		ImGui::PopItemWidth();
		ImGui::End();

		if (consoleOverlayVisible)
		{
			DrawConsolePanel(
				ImVec2(origin.x, origin.y + toolbarHeight),
				ImVec2(viewportSize.x, overlayHeight),
				true);
		}
		else
		{
			DrawConsolePanel(
				ImVec2(origin.x, origin.y + viewportSize.y - consoleHeight),
				ImVec2(viewportSize.x, consoleHeight),
				false);
		}
	}

	bool EnterFpsMode(Camera& camera, PlayerController& playerController, ControlMode& controlMode)
	{
		return SetControlMode(camera, playerController, controlMode, ControlMode::FPS);
	}

	bool ExitFpsMode(Camera& camera, PlayerController& playerController, ControlMode& controlMode)
	{
		return SetControlMode(camera, playerController, controlMode, ControlMode::FreeFly);
	}

	bool SelectEntityByPhysicsBodyId(Scene& scene, std::uint32_t bodyId)
	{
		std::vector<Entity>& entities = scene.GetEntities();
		for (std::size_t index = 0; index < entities.size(); ++index)
		{
			if (entities[index].hasPhysics && entities[index].physicsBodyId == bodyId)
			{
				g_selectedEntityIndex = index;
				return true;
			}
		}
		return false;
	}

	std::size_t GetSelectedEntityIndex() noexcept
	{
		return g_selectedEntityIndex;
	}

	void DrawCrosshair(bool dynamicTarget)
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const ImVec2 center(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f);
		const ImU32 color = dynamicTarget ? IM_COL32(55, 220, 245, 235) : IM_COL32(225, 238, 240, 200);
		ImDrawList* drawList = ImGui::GetForegroundDrawList();
		drawList->AddLine(ImVec2(center.x - 7.0f, center.y), ImVec2(center.x - 2.5f, center.y), IM_COL32(0, 0, 0, 150), 3.0f);
		drawList->AddLine(ImVec2(center.x + 2.5f, center.y), ImVec2(center.x + 7.0f, center.y), IM_COL32(0, 0, 0, 150), 3.0f);
		drawList->AddLine(ImVec2(center.x, center.y - 7.0f), ImVec2(center.x, center.y - 2.5f), IM_COL32(0, 0, 0, 150), 3.0f);
		drawList->AddLine(ImVec2(center.x, center.y + 2.5f), ImVec2(center.x, center.y + 7.0f), IM_COL32(0, 0, 0, 150), 3.0f);
		drawList->AddLine(ImVec2(center.x - 7.0f, center.y), ImVec2(center.x - 2.5f, center.y), color, 1.0f);
		drawList->AddLine(ImVec2(center.x + 2.5f, center.y), ImVec2(center.x + 7.0f, center.y), color, 1.0f);
		drawList->AddLine(ImVec2(center.x, center.y - 7.0f), ImVec2(center.x, center.y - 2.5f), color, 1.0f);
		drawList->AddLine(ImVec2(center.x, center.y + 2.5f), ImVec2(center.x, center.y + 7.0f), color, 1.0f);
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
