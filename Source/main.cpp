#include "Core/Input.h"
#include "Core/Logger.h"
#include "Audio/AudioEngine.h"
#include "Core/Time.h"
#include "Core/Window.h"
#include "Assets/ModelLoader.h"
#include "Assets/TextureLoader.h"
#include "Renderer/Camera.h"
#include "Renderer/DebugRenderer.h"
#include "Renderer/DX11Context.h"
#include "Renderer/Shader.h"
#include "Renderer/Skybox.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Physics/PhysicsWorld.h"
#include "Game/Enemy.h"
#include "Game/Health.h"
#include "Player/PlayerController.h"
#include "UI/DebugUI.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace
{
	struct TransformBuffer
	{
		DirectX::XMFLOAT4X4 worldViewProjection;
		DirectX::XMFLOAT4X4 world;
		DirectX::XMFLOAT4X4 lightWorldViewProj;
	};

	struct MaterialLightingBuffer
	{
		DirectX::XMFLOAT3 lightDirection;
		float lightIntensity;
		DirectX::XMFLOAT3 lightColor;
		float ambientIntensity;
		DirectX::XMFLOAT3 cameraPosition;
		float pad0;
		DirectX::XMFLOAT4 baseColorFactor;
		float metallicFactor;
		float roughnessFactor;
		float useNormalMap;
		float iblIntensity;
		float shadowBias;
		float enableShadows;
		float pad1[2]{};
	};
	static_assert(sizeof(MaterialLightingBuffer) % 16 == 0);

	bool IsFinite(const DirectX::XMFLOAT3& value) noexcept
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	bool IsFinite(const DirectX::XMFLOAT4X4& value) noexcept
	{
		for (const auto& row : value.m)
		{
			for (const float component : row)
			{
				if (!std::isfinite(component))
				{
					return false;
				}
			}
		}
		return true;
	}

	struct LoggerShutdownGuard final
	{
		~LoggerShutdownGuard()
		{
			Logger::Shutdown();
		}
	};

	struct DebugUIShutdownGuard final
	{
		~DebugUIShutdownGuard()
		{
			DebugUI::Shutdown();
		}
	};

	struct DX11ContextShutdownGuard final
	{
		DX11Context& graphics;
		~DX11ContextShutdownGuard()
		{
			graphics.Shutdown();
		}
	};

	struct SceneResourceShutdownGuard final
	{
		Scene& scene;
		ID3D11Device* device;
		ID3D11DeviceContext* context;

		~SceneResourceShutdownGuard()
		{
			DebugUI::Shutdown();
			scene.Clear();
			TextureLoader::ClearFallbackTextureCache();
			context->ClearState();
			context->Flush();

			Microsoft::WRL::ComPtr<ID3D11Debug> debugDevice;
			if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(debugDevice.GetAddressOf()))))
			{
				debugDevice->ReportLiveDeviceObjects(
					D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);
			}
		}
	};

	struct AudioEngineShutdownGuard final
	{
		AudioEngine& audioEngine;
		~AudioEngineShutdownGuard()
		{
			audioEngine.Shutdown();
		}
	};

	bool IsInsideUnobstructedViewport(const ImVec2& point, const ImGuiViewport& viewport)
	{
		const float toolbarHeight = 38.0f;
		const float consoleHeight = std::min(viewport.Size.y, std::min(180.0f, std::max(120.0f, viewport.Size.y * 0.25f)));
		const float leftWidth = std::min(220.0f, viewport.Size.x * 0.24f);
		const float rightWidth = std::min(300.0f, viewport.Size.x * 0.30f);
		return point.x >= viewport.Pos.x + leftWidth
			&& point.x < viewport.Pos.x + viewport.Size.x - rightWidth
			&& point.y >= viewport.Pos.y + toolbarHeight
			&& point.y < viewport.Pos.y + viewport.Size.y - consoleHeight;
	}
}

int main()
{
	try
	{
		Logger::Initialize();
		LoggerShutdownGuard loggerShutdownGuard;
		LOG_INFO("Engine initialized.");
		LOG_INFO("Startup color test: Info");
		LOG_SUCCESS("Startup color test: Success");
		LOG_WARN("Startup color test: Warn");
		LOG_ERROR("Startup color test: Error");
		LOG_DEBUG("Startup color test: Debug");

		AudioEngine audioEngine;
		audioEngine.Initialize();
		AudioEngineShutdownGuard audioEngineShutdownGuard{ audioEngine };

		Window window(1280, 720, L"lifeless");
		DX11Context graphics;
		graphics.Initialize(window.GetHWND(), window.GetWidth(), window.GetHeight());
		DX11ContextShutdownGuard graphicsShutdownGuard{ graphics };
		LOG_INFO("D3D11 device ready.");
		DebugUI::Init(window, graphics);
		DebugUIShutdownGuard debugUIShutdownGuard;

		ID3D11Device* device = graphics.GetDevice();
		ID3D11DeviceContext* context = graphics.GetDeviceContext();
		Scene scene(device);
		SceneResourceShutdownGuard sceneResourceShutdownGuard{ scene, device, context };
		Shader shader;
		shader.Initialize(device, L"Shaders\\BasicColor.hlsl");
		Shader shadowDepthShader;
		shadowDepthShader.InitializeDepthOnly(device, L"Shaders\\ShadowDepth.hlsl");
		DebugRenderer debugRenderer;
		debugRenderer.Initialize(device);
		LOG_INFO("Debug collider renderer initialized.");
		bool showColliders = true;
		bool loggedColliderLineCount = false;

		constexpr UINT shadowMapSize = 2048;
		D3D11_TEXTURE2D_DESC shadowTextureDesc{};
		shadowTextureDesc.Width = shadowMapSize;
		shadowTextureDesc.Height = shadowMapSize;
		shadowTextureDesc.MipLevels = 1;
		shadowTextureDesc.ArraySize = 1;
		shadowTextureDesc.Format = DXGI_FORMAT_R32_TYPELESS;
		shadowTextureDesc.SampleDesc.Count = 1;
		shadowTextureDesc.Usage = D3D11_USAGE_DEFAULT;
		shadowTextureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
		Microsoft::WRL::ComPtr<ID3D11Texture2D> shadowTexture;
		if (FAILED(device->CreateTexture2D(&shadowTextureDesc, nullptr, shadowTexture.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the directional shadow map texture.");
		}

		D3D11_DEPTH_STENCIL_VIEW_DESC shadowDepthViewDesc{};
		shadowDepthViewDesc.Format = DXGI_FORMAT_D32_FLOAT;
		shadowDepthViewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
		Microsoft::WRL::ComPtr<ID3D11DepthStencilView> shadowDepthStencilView;
		if (FAILED(device->CreateDepthStencilView(shadowTexture.Get(), &shadowDepthViewDesc, shadowDepthStencilView.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the directional shadow map depth-stencil view.");
		}

		D3D11_SHADER_RESOURCE_VIEW_DESC shadowResourceViewDesc{};
		shadowResourceViewDesc.Format = DXGI_FORMAT_R32_FLOAT;
		shadowResourceViewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		shadowResourceViewDesc.Texture2D.MipLevels = 1;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadowShaderResourceView;
		if (FAILED(device->CreateShaderResourceView(shadowTexture.Get(), &shadowResourceViewDesc, shadowShaderResourceView.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the directional shadow map shader-resource view.");
		}

		D3D11_SAMPLER_DESC shadowSamplerDesc{};
		shadowSamplerDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
		shadowSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
		shadowSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
		shadowSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
		shadowSamplerDesc.BorderColor[0] = 1.0f;
		shadowSamplerDesc.BorderColor[1] = 1.0f;
		shadowSamplerDesc.BorderColor[2] = 1.0f;
		shadowSamplerDesc.BorderColor[3] = 1.0f;
		shadowSamplerDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
		shadowSamplerDesc.MinLOD = 0.0f;
		shadowSamplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
		Microsoft::WRL::ComPtr<ID3D11SamplerState> shadowSampler;
		if (FAILED(device->CreateSamplerState(&shadowSamplerDesc, shadowSampler.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the directional shadow comparison sampler.");
		}

		D3D11_DEPTH_STENCIL_DESC shadowDepthStencilDesc{};
		shadowDepthStencilDesc.DepthEnable = TRUE;
		shadowDepthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		shadowDepthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
		Microsoft::WRL::ComPtr<ID3D11DepthStencilState> shadowDepthStencilState;
		if (FAILED(device->CreateDepthStencilState(&shadowDepthStencilDesc, shadowDepthStencilState.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the directional shadow depth-stencil state.");
		}

		D3D11_RASTERIZER_DESC shadowRasterizerDesc{};
		shadowRasterizerDesc.FillMode = D3D11_FILL_SOLID;
		shadowRasterizerDesc.CullMode = D3D11_CULL_NONE;
		shadowRasterizerDesc.DepthBias = 100;
		shadowRasterizerDesc.SlopeScaledDepthBias = 1.0f;
		shadowRasterizerDesc.DepthBiasClamp = 0.0001f;
		shadowRasterizerDesc.DepthClipEnable = TRUE;
		Microsoft::WRL::ComPtr<ID3D11RasterizerState> shadowRasterizerState;
		if (FAILED(device->CreateRasterizerState(&shadowRasterizerDesc, shadowRasterizerState.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the directional shadow rasterizer state.");
		}

		const D3D11_VIEWPORT shadowViewport{
			0.0f,
			0.0f,
			static_cast<float>(shadowMapSize),
			static_cast<float>(shadowMapSize),
			0.0f,
			1.0f
		};

		Skybox skybox;
		skybox.Initialize(device, L"Shaders\\Skybox.hlsl");

		const float cornerNormal = 0.577350269f;
		const std::vector<Vertex> cubeVertices{
			{ { -1.0f, -1.0f, -1.0f }, { -cornerNormal, -cornerNormal, -cornerNormal }, { 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
			{ { -1.0f,  1.0f, -1.0f }, { -cornerNormal,  cornerNormal, -cornerNormal }, { 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
			{ {  1.0f,  1.0f, -1.0f }, {  cornerNormal,  cornerNormal, -cornerNormal }, { 1.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } },
			{ {  1.0f, -1.0f, -1.0f }, {  cornerNormal, -cornerNormal, -cornerNormal }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } },
			{ { -1.0f, -1.0f,  1.0f }, { -cornerNormal, -cornerNormal,  cornerNormal }, { 0.0f, 0.0f }, { 1.0f, 0.0f, 1.0f, 1.0f } },
			{ { -1.0f,  1.0f,  1.0f }, { -cornerNormal,  cornerNormal,  cornerNormal }, { 0.0f, 1.0f }, { 0.0f, 1.0f, 1.0f, 1.0f } },
			{ {  1.0f,  1.0f,  1.0f }, {  cornerNormal,  cornerNormal,  cornerNormal }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
			{ {  1.0f, -1.0f,  1.0f }, {  cornerNormal, -cornerNormal,  cornerNormal }, { 1.0f, 0.0f }, { 1.0f, 0.5f, 0.0f, 1.0f } }
		};
		const std::vector<std::uint32_t> cubeIndices{
			0, 1, 2, 0, 2, 3,
			4, 7, 6, 4, 6, 5,
			0, 4, 5, 0, 5, 1,
			3, 2, 6, 3, 6, 7,
			1, 5, 6, 1, 6, 2,
			0, 3, 7, 0, 7, 4
		};
		Mesh fallbackCube;
		fallbackCube.Init(device, cubeVertices, cubeIndices);

		std::vector<Vertex> groundVertices;
		std::vector<std::uint32_t> groundIndices;
		constexpr float groundHalfSize = 50.0f;
		constexpr float groundCellSize = 5.0f;
		constexpr int groundCellCount = 20;
		groundVertices.reserve(groundCellCount * groundCellCount * 4);
		groundIndices.reserve(groundCellCount * groundCellCount * 6);
		for (int zIndex = 0; zIndex < groundCellCount; ++zIndex)
		{
			for (int xIndex = 0; xIndex < groundCellCount; ++xIndex)
			{
				const float minX = -groundHalfSize + static_cast<float>(xIndex) * groundCellSize;
				const float minZ = -groundHalfSize + static_cast<float>(zIndex) * groundCellSize;
				const float maxX = minX + groundCellSize;
				const float maxZ = minZ + groundCellSize;
				const bool alternate = ((xIndex + zIndex) & 1) != 0;
				const DirectX::XMFLOAT4 color = alternate
					? DirectX::XMFLOAT4{ 0.20f, 0.24f, 0.28f, 1.0f }
					: DirectX::XMFLOAT4{ 0.10f, 0.14f, 0.16f, 1.0f };

				const std::uint32_t firstIndex = static_cast<std::uint32_t>(groundVertices.size());
				groundVertices.push_back({ { minX, 0.0f, minZ }, { 0.0f, 1.0f, 0.0f }, { minX, minZ }, color });
				groundVertices.push_back({ { minX, 0.0f, maxZ }, { 0.0f, 1.0f, 0.0f }, { minX, maxZ }, color });
				groundVertices.push_back({ { maxX, 0.0f, minZ }, { 0.0f, 1.0f, 0.0f }, { maxX, minZ }, color });
				groundVertices.push_back({ { maxX, 0.0f, maxZ }, { 0.0f, 1.0f, 0.0f }, { maxX, maxZ }, color });
				groundIndices.push_back(firstIndex);
				groundIndices.push_back(firstIndex + 1);
				groundIndices.push_back(firstIndex + 2);
				groundIndices.push_back(firstIndex + 1);
				groundIndices.push_back(firstIndex + 3);
				groundIndices.push_back(firstIndex + 2);
			}
		}

		Mesh groundMesh;
		groundMesh.Init(device, groundVertices, groundIndices);

		D3D11_BUFFER_DESC transformBufferDesc{};
		transformBufferDesc.ByteWidth = static_cast<UINT>(sizeof(TransformBuffer));
		transformBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		transformBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		Microsoft::WRL::ComPtr<ID3D11Buffer> transformBuffer;
		if (FAILED(device->CreateBuffer(&transformBufferDesc, nullptr, transformBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the cube transform constant buffer.");
		}

		D3D11_BUFFER_DESC materialBufferDesc{};
		materialBufferDesc.ByteWidth = static_cast<UINT>(sizeof(MaterialLightingBuffer));
		materialBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		materialBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		Microsoft::WRL::ComPtr<ID3D11Buffer> materialBuffer;
		if (FAILED(device->CreateBuffer(&materialBufferDesc, nullptr, materialBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the material and lighting constant buffer.");
		}

		std::uint32_t renderWidth = window.GetWidth();
		std::uint32_t renderHeight = window.GetHeight();
		Camera camera(static_cast<float>(renderWidth) / static_cast<float>(renderHeight));
		DebugUI::SceneSettings sceneSettings;
		Time time;
		Input& input = window.GetInput();
		PhysicsWorld physicsWorld;
		physicsWorld.CreateStaticBox({ 0.0f, -0.5f, 0.0f }, { 50.0f, 0.5f, 50.0f });
		PlayerController playerController(physicsWorld, audioEngine);
		Health playerHealth{ 100 };
		LOG_INFO("Physics world ready.");
		DebugUI::PhysicsSettings physicsSettings;
		DebugUI::InteractionSettings interactionSettings;
		GameState currentGameState = GameState::MainMenu;
		ControlMode controlMode = ControlMode::FreeFly;
		const std::filesystem::path modelPath = "Assets/test_model.glb";
		std::shared_ptr<Model> sharedModel = scene.LoadModel("primitive:cube");
		std::string modelStatus = "Using built-in primitive cube";
		std::error_code modelFileError;
		if (std::filesystem::exists(modelPath, modelFileError))
		{
			try
			{
				sharedModel = scene.LoadModel(modelPath);
				modelStatus = "Assets/test_model.glb loaded";
			}
			catch (const std::exception& exception)
			{
				modelStatus = "Using built-in primitive cube (model load failed)";
				LOG_ERROR("{}: {}", modelStatus, exception.what());
			}
		}
		else if (modelFileError)
		{
			modelStatus = "Using built-in primitive cube (asset check failed)";
			LOG_ERROR("{}: {}", modelStatus, modelFileError.message());
		}
		else
		{
			modelStatus = "Using built-in primitive cube (file not found)";
		}

		const auto attachPhysicsBody = [&](Entity& entity)
		{
			SetEntityType(entity, EntityType::DynamicProp);
			if (!physicsWorld.RebuildEntityBody(entity, sharedModel.get()))
			{
				throw std::runtime_error("Failed to create an initial physics body for entity '" + entity.name + "'.");
			}
		};

		Transform centerTransform;
		centerTransform.position = { 0.0f, 5.0f, 0.0f };
		scene.AddEntity("King_Center", sharedModel, centerTransform);
		attachPhysicsBody(scene.GetEntities().back());

		Transform leftTransform;
		leftTransform.position = { -2.5f, 4.0f, 1.5f };
		leftTransform.rotation.y = -15.0f;
		scene.AddEntity("King_Left", sharedModel, leftTransform);
		attachPhysicsBody(scene.GetEntities().back());

		Transform rightTransform;
		rightTransform.position = { 2.5f, 3.0f, -1.0f };
		rightTransform.scale = { 0.9f, 0.9f, 0.9f };
		scene.AddEntity("King_Right", sharedModel, rightTransform);
		attachPhysicsBody(scene.GetEntities().back());
		Enemy enemy(scene, physicsWorld, { 0.0f, 1.0f, 0.0f });
		const auto restoreInitialEntityTransform = [&](const char* name, const Transform& transform)
		{
			const auto entity = std::find_if(
				scene.GetEntities().begin(),
				scene.GetEntities().end(),
				[name](const Entity& candidate) { return candidate.name == name; });
			if (entity == scene.GetEntities().end())
			{
				return;
			}

			entity->transform = transform;
			if (entity->hasPhysics
				&& !physicsWorld.SetBodyTransform(
					entity->physicsBodyId,
					entity->GetPhysicsBodyPosition(),
					entity->transform.rotation))
			{
				throw std::runtime_error("Scene respawn failed because an entity physics body could not be repositioned.");
			}
		};
		LOG_INFO("Scene loaded with {} entities.", scene.GetEntities().size());

		const std::size_t meshCount = sharedModel ? sharedModel->meshes.size() : 1;
		std::size_t triangleCount = sharedModel ? 0 : cubeIndices.size() / 3;
		std::size_t baseColorTextureCount = 0;
		std::size_t normalTextureCount = 0;
		std::size_t metallicRoughnessTextureCount = 0;
		if (sharedModel)
		{
			for (const Mesh& mesh : sharedModel->meshes)
			{
				triangleCount += mesh.GetIndexCount() / 3;
				baseColorTextureCount += mesh.HasBaseColorTexture() ? 1U : 0U;
				normalTextureCount += mesh.HasNormalTexture() ? 1U : 0U;
				metallicRoughnessTextureCount += mesh.HasMetallicRoughnessTexture() ? 1U : 0U;
			}
		}

		bool cursorLocked = false;
		bool consoleRestoreCursorLock = false;
		float shotCooldown = 0.0f;
		input.SetCursorLocked(false, window.GetHWND());

		const auto loadFirstLevel = [&]()
		{
			SceneSerializer::SceneSettings loadedSettings;
			loadedSettings.playerSpawn = playerController.GetPosition();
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
			loadedSettings.gravity = playerController.GetSettings().gravity;
			loadedSettings.eyeHeight = playerController.GetSettings().eyeHeight;
			loadedSettings.interactDistance = interactionSettings.interactDistance;
			loadedSettings.impulseStrength = interactionSettings.impulseStrength;
			loadedSettings.masterVolume = audioEngine.GetMasterVolume();
			loadedSettings.mute = audioEngine.IsMuted();
			loadedSettings.simulatePhysics = physicsSettings.simulatePhysics;
			loadedSettings.clearColor = { sceneSettings.clearColor[0], sceneSettings.clearColor[1], sceneSettings.clearColor[2], sceneSettings.clearColor[3] };
			if (!SceneSerializer::LoadScene(scene, physicsWorld, "Assets/Scenes/default_scene.json", loadedSettings))
			{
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
			if (!playerController.SetPosition(loadedSettings.playerSpawn))
			{
				LOG_ERROR("Failed to place the player at the default scene spawn.");
				return false;
			}
			playerController.SyncCamera(camera);
			playerHealth.Reset();
			return true;
		};

		const auto applyGameStateTransition = [&](GameState previousState)
		{
			switch (currentGameState)
			{
			case GameState::MainMenu:
				cursorLocked = false;
				input.SetCursorLocked(false, window.GetHWND());
				if (DebugUI::IsConsoleOpen())
				{
					DebugUI::ToggleConsole();
				}
				consoleRestoreCursorLock = false;
				if (controlMode == ControlMode::FPS)
				{
					DebugUI::ExitFpsMode(camera, playerController, controlMode);
				}
				break;
			case GameState::Playing:
				if (previousState == GameState::MainMenu)
				{
					if (!loadFirstLevel())
					{
						currentGameState = GameState::MainMenu;
						cursorLocked = false;
						input.SetCursorLocked(false, window.GetHWND());
						return;
					}
					if (!DebugUI::EnterFpsMode(camera, playerController, controlMode))
					{
						currentGameState = GameState::MainMenu;
						cursorLocked = false;
						input.SetCursorLocked(false, window.GetHWND());
						return;
					}
				}
				cursorLocked = true;
				input.SetCursorLocked(true, window.GetHWND());
				break;
			case GameState::Editor:
				if (controlMode == ControlMode::FPS)
				{
					DebugUI::ExitFpsMode(camera, playerController, controlMode);
				}
				cursorLocked = false;
				input.SetCursorLocked(false, window.GetHWND());
				break;
			case GameState::Paused:
				cursorLocked = false;
				input.SetCursorLocked(false, window.GetHWND());
				break;
			}
			LOG_INFO("Game state changed to {}.", currentGameState == GameState::MainMenu ? "MainMenu"
				: currentGameState == GameState::Playing ? "Playing"
				: currentGameState == GameState::Editor ? "Editor" : "Paused");
		};

		const auto drawWithMaterial = [&](const Mesh& mesh)
		{
			const DirectX::XMFLOAT3& cameraPosition = camera.GetPosition();
			MaterialLightingBuffer material{};
			material.lightDirection = { sceneSettings.lightDirection[0], sceneSettings.lightDirection[1], sceneSettings.lightDirection[2] };
			material.lightIntensity = sceneSettings.lightIntensity;
			material.lightColor = { sceneSettings.lightColor[0], sceneSettings.lightColor[1], sceneSettings.lightColor[2] };
			material.ambientIntensity = sceneSettings.ambientIntensity;
			material.cameraPosition = cameraPosition;
			material.baseColorFactor = mesh.GetBaseColorFactor();
			material.metallicFactor = mesh.GetMetallicFactor();
			material.roughnessFactor = mesh.GetRoughnessFactor();
			material.useNormalMap = sceneSettings.useNormalMap ? 1.0f : 0.0f;
			material.iblIntensity = sceneSettings.iblIntensity;
			material.shadowBias = sceneSettings.shadowBias;
			material.enableShadows = sceneSettings.enableShadows ? 1.0f : 0.0f;
			context->UpdateSubresource(materialBuffer.Get(), 0, nullptr, &material, 0, 0);
			mesh.Draw(context);
		};

		TransformBuffer transforms{};
		std::string targetName;
		float targetDistance = 0.0f;
		bool targetIsDynamic = false;
		const auto updateTransforms = [&](const DirectX::XMMATRIX& objectWorld,
			const DirectX::XMMATRIX& viewProjection,
			const DirectX::XMMATRIX& lightViewProjection)
		{
			DirectX::XMStoreFloat4x4(
				&transforms.worldViewProjection,
				DirectX::XMMatrixTranspose(objectWorld * viewProjection));
			DirectX::XMStoreFloat4x4(&transforms.world, DirectX::XMMatrixTranspose(objectWorld));
			DirectX::XMStoreFloat4x4(
				&transforms.lightWorldViewProj,
				DirectX::XMMatrixTranspose(objectWorld * lightViewProjection));
			if (!IsFinite(transforms.worldViewProjection) || !IsFinite(transforms.world)
				|| !IsFinite(transforms.lightWorldViewProj))
			{
				throw std::runtime_error("Refusing to upload non-finite camera or shadow transform matrices.");
			}
			context->UpdateSubresource(transformBuffer.Get(), 0, nullptr, &transforms, 0, 0);
		};

		while (window.ProcessMessages())
		{
			time.Update();
			shotCooldown = std::max(0.0f, shotCooldown - time.GetDeltaTime());

			const std::uint32_t width = window.GetWidth();
			const std::uint32_t height = window.GetHeight();
			wchar_t title[64]{};
			swprintf(title, 64, L"lifeless | FPS: %.0f", time.GetFPS());
			SetWindowTextW(window.GetHWND(), title);

			if (width == 0 || height == 0)
			{
				if (cursorLocked)
				{
					cursorLocked = false;
					input.SetCursorLocked(false, window.GetHWND());
				}
				input.ResetFrameDeltas();
				Sleep(10);
				continue;
			}

			const GameState stateBeforeInput = currentGameState;
			const bool escapePressed = input.IsKeyPressed(VK_ESCAPE);
			bool consoleClosedThisFrame = false;
			if (input.IsKeyPressed(VK_OEM_3) && currentGameState != GameState::MainMenu)
			{
				if (DebugUI::IsConsoleOpen())
				{
					DebugUI::ToggleConsole();
					consoleClosedThisFrame = true;
					cursorLocked = consoleRestoreCursorLock && currentGameState == GameState::Playing;
					consoleRestoreCursorLock = false;
				}
				else
				{
					consoleRestoreCursorLock = currentGameState == GameState::Playing && cursorLocked;
					DebugUI::ToggleConsole();
				}
			}
			else if (escapePressed && DebugUI::IsConsoleOpen())
			{
				DebugUI::ToggleConsole();
				consoleClosedThisFrame = true;
				cursorLocked = consoleRestoreCursorLock && currentGameState == GameState::Playing;
				consoleRestoreCursorLock = false;
			}
			else if (escapePressed)
			{
				if (currentGameState == GameState::Playing)
				{
					currentGameState = GameState::Paused;
				}
				else if (currentGameState == GameState::Paused)
				{
					currentGameState = GameState::Playing;
				}
				else if (currentGameState == GameState::Editor && controlMode == ControlMode::FPS)
				{
					DebugUI::ExitFpsMode(camera, playerController, controlMode);
				}
			}
			if (currentGameState != stateBeforeInput)
			{
				applyGameStateTransition(stateBeforeInput);
			}
			const bool consoleOpen = DebugUI::IsConsoleOpen();

			const GameState stateBeforeUI = currentGameState;
			DebugUI::BeginFrame(
				currentGameState,
				audioEngine,
				camera,
				scene,
				physicsWorld,
				physicsSettings,
				showColliders,
				playerController,
				playerHealth,
				controlMode,
				time.GetFPS(),
				time.GetDeltaTime() * 1000.0f,
				sceneSettings,
				cursorLocked,
				targetName.c_str(),
				targetDistance,
				interactionSettings,
				modelStatus.c_str(),
				meshCount,
				triangleCount,
				baseColorTextureCount,
				normalTextureCount,
				metallicRoughnessTextureCount);
			if (currentGameState != stateBeforeUI)
			{
				applyGameStateTransition(stateBeforeUI);
			}
			const ImGuiIO& imguiIO = ImGui::GetIO();
			const bool unlockRequested = (input.IsKeyPressed(VK_TAB) && !consoleOpen)
				|| (controlMode == ControlMode::FPS && imguiIO.WantCaptureKeyboard && !consoleClosedThisFrame);
			const bool mousePressed = input.IsKeyPressed(VK_LBUTTON) || input.IsKeyPressed(VK_RBUTTON);
			bool justLocked = false;
			if (currentGameState == GameState::MainMenu || currentGameState == GameState::Paused || consoleOpen || unlockRequested)
			{
				cursorLocked = false;
			}
			else if (currentGameState == GameState::Editor && controlMode == ControlMode::FreeFly)
			{
				cursorLocked = input.IsKeyDown(VK_RBUTTON) && !imguiIO.WantCaptureMouse;
			}
			else if (currentGameState == GameState::Playing && !cursorLocked && mousePressed && !imguiIO.WantCaptureMouse
				&& IsInsideUnobstructedViewport(imguiIO.MousePos, *ImGui::GetMainViewport()))
			{
				cursorLocked = true;
				justLocked = true;
			}
			if (cursorLocked)
			{
				input.SetCursorLocked(true, window.GetHWND());
			}
			else if (input.IsCursorLocked())
			{
				input.SetCursorLocked(false, window.GetHWND());
			}
			const bool allowMouseLook = (currentGameState == GameState::Editor || currentGameState == GameState::Playing)
				&& cursorLocked && !justLocked && !consoleOpen && !imguiIO.WantCaptureMouse;
			if (currentGameState == GameState::Editor || currentGameState == GameState::Playing)
			{
				camera.Update(time.GetDeltaTime(), input, allowMouseLook,
					currentGameState == GameState::Editor && !consoleOpen && controlMode == ControlMode::FreeFly);
			}

			if (width != renderWidth || height != renderHeight)
			{
				graphics.Resize(width, height);
				camera.SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
				renderWidth = width;
				renderHeight = height;
			}

			std::string deferredLevelLoad;
			bool playerFell = false;
			const bool simulateWorld = currentGameState == GameState::Playing
				|| (currentGameState == GameState::Editor && physicsSettings.simulatePhysics);
			if (simulateWorld)
			{
				physicsWorld.Step(time.GetDeltaTime());
				if (currentGameState == GameState::Playing && controlMode == ControlMode::FPS)
				{
					const bool acceptInput = cursorLocked && !consoleOpen
						&& !imguiIO.WantCaptureMouse && !imguiIO.WantCaptureKeyboard;
					const bool sprint = acceptInput
						&& (input.IsKeyDown(VK_LSHIFT) || input.IsKeyDown(VK_SHIFT));
					playerFell = playerController.Update(
						time.GetDeltaTime(),
						camera,
						acceptInput && input.IsKeyDown('W'),
						acceptInput && input.IsKeyDown('S'),
						acceptInput && input.IsKeyDown('A'),
						acceptInput && input.IsKeyDown('D'),
						sprint,
						acceptInput && input.IsKeyPressed(VK_SPACE));

					if (playerFell)
					{
						playerHealth.TakeDamage(playerHealth.current);
					}
				}
				for (Entity& entity : scene.GetEntities())
				{
					if (entity.hasPhysics && (entity.type == EntityType::DynamicProp || entity.type == EntityType::Enemy))
					{
						DirectX::XMFLOAT3 bodyPosition{};
						DirectX::XMFLOAT3 bodyRotation{};
						if (physicsWorld.GetBodyTransform(entity.physicsBodyId, bodyPosition, bodyRotation))
						{
							entity.SetTransformFromPhysicsBody(bodyPosition, bodyRotation);
						}
					}
				}
			}
			for (const TriggerEvent& triggerEvent : physicsWorld.DrainTriggerEvents())
			{
				if (currentGameState != GameState::Playing)
				{
					continue;
				}
				if (triggerEvent.action == "KillPlayer")
				{
					playerHealth.TakeDamage(playerHealth.current);
				}
				else if (triggerEvent.action == "LogMessage")
				{
					LOG_INFO("Trigger '{}' activated.", triggerEvent.entityName);
				}
				else if (triggerEvent.action == "PlaySound")
				{
					audioEngine.PlayOneShot("Assets/Audio/test.wav");
				}
				else if (triggerEvent.action.rfind("LoadLevel:", 0) == 0)
				{
					deferredLevelLoad = triggerEvent.action.substr(std::string("LoadLevel:").size());
				}
			}
			if (currentGameState == GameState::Playing)
			{
				enemy.Update(
					scene,
					time.GetDeltaTime(),
					true,
					playerController.GetPosition(),
					playerHealth);
			}
			if (currentGameState == GameState::Playing && playerHealth.IsDead())
			{
				if (!playerController.SetPosition({ 0.0f, 1.0f, 5.0f }))
				{
					throw std::runtime_error("Player respawn failed because the physics character could not be repositioned.");
				}
				playerController.SyncCamera(camera);

				restoreInitialEntityTransform("King_Center", centerTransform);
				restoreInitialEntityTransform("King_Left", leftTransform);
				restoreInitialEntityTransform("King_Right", rightTransform);
				enemy.ResetToSpawn(scene);
				playerHealth.Reset();
				LOG_WARN("Player died and the level was reset.");
			}

			if (!deferredLevelLoad.empty())
			{
				std::filesystem::path levelFile = std::filesystem::path(deferredLevelLoad).filename();
				if (levelFile.extension() != ".json")
				{
					levelFile.replace_extension(".json");
				}
				const std::string levelPath = (std::filesystem::path("Assets/Scenes") / levelFile).string();
				SceneSerializer::SceneSettings loadedSettings;
				loadedSettings.playerSpawn = playerController.GetPosition();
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
				loadedSettings.gravity = playerController.GetSettings().gravity;
				loadedSettings.eyeHeight = playerController.GetSettings().eyeHeight;
				loadedSettings.interactDistance = interactionSettings.interactDistance;
				loadedSettings.impulseStrength = interactionSettings.impulseStrength;
				loadedSettings.masterVolume = audioEngine.GetMasterVolume();
				loadedSettings.mute = audioEngine.IsMuted();
				loadedSettings.simulatePhysics = physicsSettings.simulatePhysics;
				loadedSettings.clearColor = { sceneSettings.clearColor[0], sceneSettings.clearColor[1], sceneSettings.clearColor[2], sceneSettings.clearColor[3] };
				if (SceneSerializer::LoadScene(scene, physicsWorld, levelPath, loadedSettings))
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
					interactionSettings.interactDistance = loadedSettings.interactDistance;
					interactionSettings.impulseStrength = loadedSettings.impulseStrength;
					audioEngine.SetMasterVolume(loadedSettings.masterVolume);
					audioEngine.SetMuted(loadedSettings.mute);
					physicsSettings.simulatePhysics = loadedSettings.simulatePhysics;
					playerController.SetPosition(loadedSettings.playerSpawn);
					playerController.SyncCamera(camera);
					playerHealth.Reset();
				}
			}

			RaycastHit targetHit;
			Entity* targetedEntity = nullptr;
			targetName.clear();
			targetDistance = 0.0f;
			targetIsDynamic = false;
			if (currentGameState == GameState::Playing && controlMode == ControlMode::FPS)
			{
				DirectX::XMFLOAT3 forward{};
				DirectX::XMStoreFloat3(&forward, camera.GetForwardVector());
				targetHit = physicsWorld.Raycast(camera.GetPosition(), forward, interactionSettings.interactDistance);
				if (targetHit.hit)
				{
					const std::uint32_t hitBodyId = targetHit.bodyId.GetIndexAndSequenceNumber();
					for (Entity& entity : scene.GetEntities())
					{
						if (entity.hasPhysics && entity.physicsBodyId == hitBodyId)
						{
							targetedEntity = &entity;
							break;
						}
					}
					if (targetedEntity != nullptr)
					{
						targetName = targetedEntity->name;
						targetDistance = targetHit.distance;
						targetIsDynamic = targetedEntity->type == EntityType::DynamicProp || targetedEntity->type == EntityType::Enemy;
					}
				}
			}
			const bool canInteract = currentGameState == GameState::Playing && controlMode == ControlMode::FPS
				&& cursorLocked && !justLocked && !consoleOpen && !imguiIO.WantCaptureMouse;
			if (canInteract && input.IsKeyPressed(VK_LBUTTON) && shotCooldown <= 0.0f)
			{
				shotCooldown = 0.25f;
				DirectX::XMFLOAT3 forward{};
				DirectX::XMStoreFloat3(&forward, camera.GetForwardVector());
				const RaycastHit shotHit = physicsWorld.Raycast(camera.GetPosition(), forward, 50.0f);
				if (shotHit.hit && shotHit.bodyId.GetIndexAndSequenceNumber() == enemy.GetPhysicsBodyId())
				{
					enemy.TakeDamage(scene, 25);
				}
			}
			const bool impulseRequested = input.IsKeyPressed(VK_RBUTTON)
				|| (input.IsKeyPressed('E') && !imguiIO.WantCaptureKeyboard);
			if (canInteract && impulseRequested && targetedEntity != nullptr
				&& targetedEntity->hasPhysics
				&& (targetedEntity->type == EntityType::DynamicProp || targetedEntity->type == EntityType::Enemy))
			{
				DirectX::XMFLOAT3 forward{};
				DirectX::XMStoreFloat3(&forward, camera.GetForwardVector());
				const DirectX::XMVECTOR impulseDirection = DirectX::XMVector3Normalize(DirectX::XMVectorSet(
					forward.x,
					std::max(forward.y, 0.0f) + 0.25f,
					forward.z,
					0.0f));
				DirectX::XMFLOAT3 impulse{};
				DirectX::XMStoreFloat3(&impulse, DirectX::XMVectorScale(impulseDirection, interactionSettings.impulseStrength));
				if (physicsWorld.AddImpulse(targetedEntity->physicsBodyId, impulse))
				{
					audioEngine.PlayOneShot("Assets/Audio/hit.wav", 0.8f);
					LOG_DEBUG("Applied impulse to {}", targetedEntity->name);
				}
			}

			if (!IsFinite(camera.GetPosition()))
			{
				LOG_ERROR("Camera position became non-finite; restoring a safe render position.");
				camera.SetPosition({ 0.0f, 2.65f, 5.0f });
			}
			const DirectX::XMMATRIX viewProjection = camera.GetViewProjectionMatrix();
			const DirectX::XMFLOAT3 lightDirectionValues{
				sceneSettings.lightDirection[0],
				sceneSettings.lightDirection[1],
				sceneSettings.lightDirection[2]
			};
			DirectX::XMVECTOR lightDirection = DirectX::XMLoadFloat3(&lightDirectionValues);
			const float lightDirectionLengthSq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(lightDirection));
			if (!std::isfinite(lightDirectionValues.x) || !std::isfinite(lightDirectionValues.y)
				|| !std::isfinite(lightDirectionValues.z) || !std::isfinite(lightDirectionLengthSq)
				|| lightDirectionLengthSq < 1.0e-8f)
			{
				lightDirection = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
			}
			lightDirection = DirectX::XMVector3Normalize(lightDirection);
			const DirectX::XMVECTOR worldUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
			const DirectX::XMVECTOR lightUp = std::abs(DirectX::XMVectorGetX(DirectX::XMVector3Dot(lightDirection, worldUp))) > 0.99f
				? DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f)
				: worldUp;
			const float shadowDistance = std::isfinite(sceneSettings.shadowDistance)
				? std::clamp(sceneSettings.shadowDistance, 15.0f, 50.0f)
				: 30.0f;
			const float shadowTexelSize = 2.0f * shadowDistance / static_cast<float>(shadowMapSize);
			const DirectX::XMFLOAT3& cameraPosition = camera.GetPosition();
			const DirectX::XMVECTOR shadowTarget = DirectX::XMVectorSet(
				std::clamp(cameraPosition.x, -1000000.0f, 1000000.0f),
				0.0f,
				std::clamp(cameraPosition.z, -1000000.0f, 1000000.0f),
				0.0f);
			const DirectX::XMVECTOR lightForward = DirectX::XMVectorNegate(lightDirection);
			const DirectX::XMVECTOR lightRight = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(lightUp, lightForward));
			const DirectX::XMVECTOR lightViewUp = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(lightForward, lightRight));
			const float targetRight = DirectX::XMVectorGetX(DirectX::XMVector3Dot(shadowTarget, lightRight));
			const float targetUp = DirectX::XMVectorGetX(DirectX::XMVector3Dot(shadowTarget, lightViewUp));
			const float snappedRight = std::round(targetRight / shadowTexelSize) * shadowTexelSize;
			const float snappedUp = std::round(targetUp / shadowTexelSize) * shadowTexelSize;
			const DirectX::XMVECTOR snappedShadowTarget = DirectX::XMVectorAdd(
				shadowTarget,
				DirectX::XMVectorAdd(
					DirectX::XMVectorScale(lightRight, snappedRight - targetRight),
					DirectX::XMVectorScale(lightViewUp, snappedUp - targetUp)));
			const DirectX::XMVECTOR lightPosition = DirectX::XMVectorAdd(
				snappedShadowTarget,
				DirectX::XMVectorScale(lightDirection, 50.0f));
			const DirectX::XMMATRIX lightView = DirectX::XMMatrixLookAtLH(lightPosition, snappedShadowTarget, lightUp);
			const DirectX::XMMATRIX lightProjection = DirectX::XMMatrixOrthographicLH(
				2.0f * shadowDistance,
				2.0f * shadowDistance,
				0.1f,
				150.0f);
			const DirectX::XMMATRIX lightViewProjection = lightView * lightProjection;
			const DirectX::XMMATRIX groundWorld = DirectX::XMMatrixIdentity();

			graphics.BeginFrame(
				sceneSettings.clearColor[0],
				sceneSettings.clearColor[1],
				sceneSettings.clearColor[2],
				sceneSettings.clearColor[3]);

			ID3D11ShaderResourceView* nullShadowResource = nullptr;
			context->PSSetShaderResources(3, 1, &nullShadowResource);
			context->RSSetState(shadowRasterizerState.Get());
			context->OMSetDepthStencilState(shadowDepthStencilState.Get(), 0);
			context->OMSetRenderTargets(0, nullptr, shadowDepthStencilView.Get());
			context->ClearDepthStencilView(shadowDepthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
			context->RSSetViewports(1, &shadowViewport);
			context->VSSetConstantBuffers(0, 1, transformBuffer.GetAddressOf());
			shadowDepthShader.Bind(context);

			updateTransforms(groundWorld, viewProjection, lightViewProjection);
			groundMesh.Draw(context);
			for (const Entity& entity : scene.GetEntities())
			{
				if (!entity.visible || !entity.hasVisual || !entity.castShadows || entity.type == EntityType::TriggerBox)
				{
					continue;
				}

				const DirectX::XMMATRIX world = entity.transform.GetWorldMatrix();
				updateTransforms(world, viewProjection, lightViewProjection);
				if (entity.model)
				{
					for (const Mesh& mesh : entity.model->meshes)
					{
						mesh.Draw(context);
					}
				}
				else
				{
					fallbackCube.Draw(context);
				}
			}

			graphics.BindMainRenderTargets();
			context->PSSetShaderResources(3, 1, shadowShaderResourceView.GetAddressOf());
			context->PSSetSamplers(1, 1, shadowSampler.GetAddressOf());
			context->VSSetConstantBuffers(0, 1, transformBuffer.GetAddressOf());
			context->PSSetConstantBuffers(1, 1, materialBuffer.GetAddressOf());
			shader.Bind(context);

			updateTransforms(groundWorld, viewProjection, lightViewProjection);
			drawWithMaterial(groundMesh);

			for (const Entity& entity : scene.GetEntities())
			{
				if (!entity.visible || !entity.hasVisual || entity.type == EntityType::TriggerBox)
				{
					continue;
				}

				const DirectX::XMMATRIX world = entity.transform.GetWorldMatrix();
				updateTransforms(world, viewProjection, lightViewProjection);
				if (entity.model)
				{
					for (const Mesh& mesh : entity.model->meshes)
					{
						drawWithMaterial(mesh);
					}
				}
				else
				{
					drawWithMaterial(fallbackCube);
				}
			}
			if (sceneSettings.enableSkybox)
			{
				const DirectX::XMFLOAT3 lightDirection{
					sceneSettings.lightDirection[0],
					sceneSettings.lightDirection[1],
					sceneSettings.lightDirection[2]
				};
				skybox.Render(context, camera, lightDirection);
			}
			debugRenderer.Clear();
			if (showColliders && currentGameState == GameState::Editor && controlMode != ControlMode::FPS)
			{
				const std::size_t selectedEntityIndex = DebugUI::GetSelectedEntityIndex();
				const std::vector<Entity>& entities = scene.GetEntities();
				for (std::size_t index = 0; index < entities.size(); ++index)
				{
					const Entity& entity = entities[index];
					if (!entity.hasPhysics && entity.type != EntityType::TriggerBox)
					{
						continue;
					}

					DirectX::XMFLOAT3 colliderCenter{};
					DirectX::XMFLOAT3 colliderHalfExtents = entity.colliderHalfExtents;
					DirectX::XMFLOAT4 color{};
					if (entity.type == EntityType::TriggerBox)
					{
						colliderCenter = entity.transform.position;
						colliderHalfExtents = {
							entity.triggerSize.x * std::abs(entity.transform.scale.x) * 0.5f,
							entity.triggerSize.y * std::abs(entity.transform.scale.y) * 0.5f,
							entity.triggerSize.z * std::abs(entity.transform.scale.z) * 0.5f};
						color = { 1.0f, 0.1f, 0.8f, 1.0f };
					}
					else
					{
						colliderCenter = entity.GetPhysicsBodyPosition();
						if (entity.isStatic)
						{
							color = { 0.15f, 1.0f, 0.25f, 1.0f };
						}
						else if (entity.type == EntityType::Enemy)
						{
							color = { 1.0f, 0.9f, 0.1f, 1.0f };
						}
						else
						{
							color = { 0.0f, 0.9f, 1.0f, 1.0f };
						}
					}

					if (index == selectedEntityIndex)
					{
						color = { 1.0f, 1.0f, 1.0f, 1.0f };
					}
					debugRenderer.DrawWireBox(
						colliderCenter,
						colliderHalfExtents,
						entity.transform.rotation,
						color);
				}
				graphics.BindMainRenderTargets();
				debugRenderer.Render(context, viewProjection, true);
				graphics.BindMainRenderTargets();
				if (!loggedColliderLineCount)
				{
					LOG_INFO("Debug collider renderer submitted {} lines this frame.", debugRenderer.GetLineCount());
					loggedColliderLineCount = true;
				}
			}
			if (controlMode == ControlMode::FPS)
			{
				const ImGuiViewport* viewport = ImGui::GetMainViewport();
				ImDrawList* drawList = ImGui::GetForegroundDrawList();
				const float barWidth = 240.0f;
				const float barHeight = 16.0f;
				const float centerX = viewport->Pos.x + viewport->Size.x * 0.5f;
				const float barTop = viewport->Pos.y + viewport->Size.y - 40.0f;
				const ImVec2 barMin(centerX - barWidth * 0.5f, barTop);
				const ImVec2 barMax(centerX + barWidth * 0.5f, barTop + barHeight);
				const float healthFraction = playerHealth.max > 0
					? static_cast<float>(playerHealth.current) / static_cast<float>(playerHealth.max)
					: 0.0f;
				drawList->AddRectFilled(barMin, barMax, IM_COL32(20, 24, 28, 210), 4.0f);
				drawList->AddRectFilled(
					barMin,
					ImVec2(barMin.x + barWidth * healthFraction, barMax.y),
					IM_COL32(70, 205, 105, 235),
					4.0f);
				drawList->AddRect(barMin, barMax, IM_COL32(235, 240, 245, 220), 4.0f);
				char healthLabel[48]{};
				snprintf(healthLabel, sizeof(healthLabel), "Health: %d / %d", playerHealth.current, playerHealth.max);
				const ImVec2 labelSize = ImGui::CalcTextSize(healthLabel);
				drawList->AddText(
					ImVec2(centerX - labelSize.x * 0.5f, barTop - labelSize.y - 4.0f),
					IM_COL32(255, 255, 255, 235),
					healthLabel);
				if (cursorLocked && !consoleOpen)
				{
					DebugUI::DrawCrosshair(targetIsDynamic);
				}
			}
			DebugUI::Render();
			graphics.EndFrame();
			input.ResetFrameDeltas();
		}
	}
	catch (const std::exception& exception)
	{
		std::cerr << "lifeless failed: " << exception.what() << '\n';
		const std::string message = "lifeless failed: " + std::string(exception.what());
		MessageBoxA(nullptr, message.c_str(), "lifeless error", MB_OK | MB_ICONERROR);
		return 1;
	}

	return 0;
}
