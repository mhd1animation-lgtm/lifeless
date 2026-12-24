#include "Core/Input.h"
#include "Core/Time.h"
#include "Core/Window.h"
#include "Assets/ModelLoader.h"
#include "Renderer/Camera.h"
#include "Renderer/DX11Context.h"
#include "Renderer/Shader.h"
#include "Renderer/Skybox.h"
#include "UI/DebugUI.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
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
	};
	static_assert(sizeof(MaterialLightingBuffer) % 16 == 0);

	struct DebugUIShutdownGuard final
	{
		~DebugUIShutdownGuard()
		{
			DebugUI::Shutdown();
		}
	};
}

int main()
{
	try
	{
		Window window(1280, 720, L"lifeless");
		DX11Context graphics;
		graphics.Initialize(window.GetHWND(), window.GetWidth(), window.GetHeight());
		DebugUI::Init(window, graphics);
		DebugUIShutdownGuard debugUIShutdownGuard;

		ID3D11Device* device = graphics.GetDevice();
		ID3D11DeviceContext* context = graphics.GetDeviceContext();
		Shader shader;
		shader.Initialize(device, L"Shaders\\BasicColor.hlsl");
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
				groundVertices.push_back({ { minX, -1.0f, minZ }, { 0.0f, 1.0f, 0.0f }, { minX, minZ }, color });
				groundVertices.push_back({ { minX, -1.0f, maxZ }, { 0.0f, 1.0f, 0.0f }, { minX, maxZ }, color });
				groundVertices.push_back({ { maxX, -1.0f, minZ }, { 0.0f, 1.0f, 0.0f }, { maxX, minZ }, color });
				groundVertices.push_back({ { maxX, -1.0f, maxZ }, { 0.0f, 1.0f, 0.0f }, { maxX, maxZ }, color });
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
		const std::filesystem::path modelPath = "Assets/test_model.glb";
		Model model;
		bool modelLoaded = false;
		std::string modelStatus;
		std::error_code modelFileError;
		if (std::filesystem::exists(modelPath, modelFileError))
		{
			try
			{
				model = LoadModel(modelPath, device);
				modelLoaded = true;
				modelStatus = "Assets/test_model.glb loaded";
			}
			catch (const std::exception& exception)
			{
				modelStatus = "Using fallback cube (model load failed)";
				std::cerr << modelStatus << ": " << exception.what() << '\n';
			}
		}
		else if (modelFileError)
		{
			modelStatus = "Using fallback cube (asset check failed)";
			std::cerr << modelStatus << ": " << modelFileError.message() << '\n';
		}
		else
		{
			modelStatus = "Using fallback cube (file not found)";
		}
		const std::size_t meshCount = modelLoaded ? model.meshes.size() : 1;
		std::size_t triangleCount = modelLoaded ? 0 : cubeIndices.size() / 3;
		std::size_t baseColorTextureCount = 0;
		std::size_t normalTextureCount = 0;
		std::size_t metallicRoughnessTextureCount = 0;
		for (const Mesh& mesh : model.meshes)
		{
			triangleCount += mesh.GetIndexCount() / 3;
			baseColorTextureCount += mesh.HasBaseColorTexture() ? 1U : 0U;
			normalTextureCount += mesh.HasNormalTexture() ? 1U : 0U;
			metallicRoughnessTextureCount += mesh.HasMetallicRoughnessTexture() ? 1U : 0U;
		}

		bool cursorLocked = false;
		input.SetCursorLocked(false, window.GetHWND());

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
			context->UpdateSubresource(materialBuffer.Get(), 0, nullptr, &material, 0, 0);
			mesh.Draw(context);
		};

		float rotation = 0.0f;
		while (window.ProcessMessages())
		{
			time.Update();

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

			DebugUI::BeginFrame(
				camera,
				time.GetFPS(),
				time.GetDeltaTime() * 1000.0f,
				sceneSettings,
				cursorLocked,
				modelStatus.c_str(),
				meshCount,
				triangleCount,
				baseColorTextureCount,
				normalTextureCount,
				metallicRoughnessTextureCount);
			const bool allowMouseLook = input.IsKeyDown(VK_RBUTTON) && !ImGui::GetIO().WantCaptureMouse;
			if (cursorLocked != allowMouseLook)
			{
				cursorLocked = allowMouseLook;
				input.SetCursorLocked(cursorLocked, window.GetHWND());
			}
			camera.Update(time.GetDeltaTime(), input, allowMouseLook);

			if (width != renderWidth || height != renderHeight)
			{
				graphics.Resize(width, height);
				camera.SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
				renderWidth = width;
				renderHeight = height;
			}

			rotation = std::fmod(rotation + time.GetDeltaTime() * sceneSettings.cubeRotationSpeed, DirectX::XM_2PI);
			const DirectX::XMMATRIX world = modelLoaded
				? DirectX::XMMatrixIdentity()
				: DirectX::XMMatrixRotationY(rotation);
			const DirectX::XMMATRIX viewProjection = camera.GetViewProjectionMatrix();
			TransformBuffer transforms{};

			graphics.BeginFrame(
				sceneSettings.clearColor[0],
				sceneSettings.clearColor[1],
				sceneSettings.clearColor[2],
				sceneSettings.clearColor[3]);

			context->VSSetConstantBuffers(0, 1, transformBuffer.GetAddressOf());
			context->PSSetConstantBuffers(1, 1, materialBuffer.GetAddressOf());
			shader.Bind(context);

			const DirectX::XMMATRIX groundWorld = DirectX::XMMatrixIdentity();
			DirectX::XMStoreFloat4x4(
				&transforms.worldViewProjection,
				DirectX::XMMatrixTranspose(groundWorld * viewProjection));
			DirectX::XMStoreFloat4x4(&transforms.world, DirectX::XMMatrixTranspose(groundWorld));
			context->UpdateSubresource(transformBuffer.Get(), 0, nullptr, &transforms, 0, 0);
			drawWithMaterial(groundMesh);

			DirectX::XMStoreFloat4x4(
				&transforms.worldViewProjection,
				DirectX::XMMatrixTranspose(world * viewProjection));
			DirectX::XMStoreFloat4x4(&transforms.world, DirectX::XMMatrixTranspose(world));
			context->UpdateSubresource(transformBuffer.Get(), 0, nullptr, &transforms, 0, 0);
			if (modelLoaded)
			{
				for (const Mesh& mesh : model.meshes)
				{
					drawWithMaterial(mesh);
				}
			}
			else
			{
				drawWithMaterial(fallbackCube);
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
