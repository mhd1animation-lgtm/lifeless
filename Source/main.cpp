#include "Core/Input.h"
#include "Core/Time.h"
#include "Core/Window.h"
#include "Renderer/Camera.h"
#include "Renderer/DX11Context.h"
#include "Renderer/Shader.h"

#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <string>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace
{
	struct Vertex
	{
		DirectX::XMFLOAT3 position;
		DirectX::XMFLOAT4 color;
	};

	struct TransformBuffer
	{
		DirectX::XMFLOAT4X4 worldViewProjection;
	};
}

int main()
{
	try
	{
		Window window(1280, 720, L"lifeless");
		DX11Context graphics;
		graphics.Initialize(window.GetHWND(), window.GetWidth(), window.GetHeight());

		ID3D11Device* device = graphics.GetDevice();
		ID3D11DeviceContext* context = graphics.GetDeviceContext();
		Shader shader;
		shader.Initialize(device, L"Shaders\\BasicColor.hlsl");

		const Vertex vertices[]{
			{ { -1.0f, -1.0f, -1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } },
			{ { -1.0f,  1.0f, -1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } },
			{ {  1.0f,  1.0f, -1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } },
			{ {  1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } },
			{ { -1.0f, -1.0f,  1.0f }, { 1.0f, 0.0f, 1.0f, 1.0f } },
			{ { -1.0f,  1.0f,  1.0f }, { 0.0f, 1.0f, 1.0f, 1.0f } },
			{ {  1.0f,  1.0f,  1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } },
			{ {  1.0f, -1.0f,  1.0f }, { 1.0f, 0.5f, 0.0f, 1.0f } }
		};
		const std::uint16_t indices[]{
			0, 1, 2, 0, 2, 3,
			4, 7, 6, 4, 6, 5,
			0, 4, 5, 0, 5, 1,
			3, 2, 6, 3, 6, 7,
			1, 5, 6, 1, 6, 2,
			0, 3, 7, 0, 7, 4
		};

		D3D11_BUFFER_DESC vertexBufferDesc{};
		vertexBufferDesc.ByteWidth = static_cast<UINT>(sizeof(vertices));
		vertexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		D3D11_SUBRESOURCE_DATA vertexData{};
		vertexData.pSysMem = vertices;
		Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
		if (FAILED(device->CreateBuffer(&vertexBufferDesc, &vertexData, vertexBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the cube vertex buffer.");
		}

		D3D11_BUFFER_DESC indexBufferDesc{};
		indexBufferDesc.ByteWidth = static_cast<UINT>(sizeof(indices));
		indexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
		D3D11_SUBRESOURCE_DATA indexData{};
		indexData.pSysMem = indices;
		Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
		if (FAILED(device->CreateBuffer(&indexBufferDesc, &indexData, indexBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the cube index buffer.");
		}

		std::vector<Vertex> groundVertices;
		std::vector<std::uint16_t> groundIndices;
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

				const std::uint16_t firstIndex = static_cast<std::uint16_t>(groundVertices.size());
				groundVertices.push_back({ { minX, -1.0f, minZ }, color });
				groundVertices.push_back({ { minX, -1.0f, maxZ }, color });
				groundVertices.push_back({ { maxX, -1.0f, minZ }, color });
				groundVertices.push_back({ { maxX, -1.0f, maxZ }, color });
				groundIndices.push_back(firstIndex);
				groundIndices.push_back(static_cast<std::uint16_t>(firstIndex + 1));
				groundIndices.push_back(static_cast<std::uint16_t>(firstIndex + 2));
				groundIndices.push_back(static_cast<std::uint16_t>(firstIndex + 1));
				groundIndices.push_back(static_cast<std::uint16_t>(firstIndex + 3));
				groundIndices.push_back(static_cast<std::uint16_t>(firstIndex + 2));
			}
		}

		D3D11_BUFFER_DESC groundVertexBufferDesc{};
		groundVertexBufferDesc.ByteWidth = static_cast<UINT>(groundVertices.size() * sizeof(Vertex));
		groundVertexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		groundVertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		D3D11_SUBRESOURCE_DATA groundVertexData{};
		groundVertexData.pSysMem = groundVertices.data();
		Microsoft::WRL::ComPtr<ID3D11Buffer> groundVertexBuffer;
		if (FAILED(device->CreateBuffer(&groundVertexBufferDesc, &groundVertexData, groundVertexBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the ground vertex buffer.");
		}

		D3D11_BUFFER_DESC groundIndexBufferDesc{};
		groundIndexBufferDesc.ByteWidth = static_cast<UINT>(groundIndices.size() * sizeof(std::uint16_t));
		groundIndexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		groundIndexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
		D3D11_SUBRESOURCE_DATA groundIndexData{};
		groundIndexData.pSysMem = groundIndices.data();
		Microsoft::WRL::ComPtr<ID3D11Buffer> groundIndexBuffer;
		if (FAILED(device->CreateBuffer(&groundIndexBufferDesc, &groundIndexData, groundIndexBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the ground index buffer.");
		}

		D3D11_BUFFER_DESC transformBufferDesc{};
		transformBufferDesc.ByteWidth = static_cast<UINT>(sizeof(TransformBuffer));
		transformBufferDesc.Usage = D3D11_USAGE_DEFAULT;
		transformBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		Microsoft::WRL::ComPtr<ID3D11Buffer> transformBuffer;
		if (FAILED(device->CreateBuffer(&transformBufferDesc, nullptr, transformBuffer.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create the cube transform constant buffer.");
		}

		std::uint32_t renderWidth = window.GetWidth();
		std::uint32_t renderHeight = window.GetHeight();
		Camera camera(static_cast<float>(renderWidth) / static_cast<float>(renderHeight));
		Time time;
		Input& input = window.GetInput();
		bool cursorLocked = true;
		input.SetCursorLocked(cursorLocked, window.GetHWND());

		const UINT vertexStride = static_cast<UINT>(sizeof(Vertex));
		constexpr UINT vertexOffset = 0;
		context->IASetVertexBuffers(0, 1, vertexBuffer.GetAddressOf(), &vertexStride, &vertexOffset);
		context->IASetIndexBuffer(indexBuffer.Get(), DXGI_FORMAT_R16_UINT, 0);
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		context->VSSetConstantBuffers(0, 1, transformBuffer.GetAddressOf());
		shader.Bind(context);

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
				input.ResetFrameDeltas();
				Sleep(10);
				continue;
			}

			if (input.IsKeyPressed(VK_TAB))
			{
				cursorLocked = !cursorLocked;
				input.SetCursorLocked(cursorLocked, window.GetHWND());
			}

			camera.Update(time.GetDeltaTime(), input);

			if (width != renderWidth || height != renderHeight)
			{
				graphics.Resize(width, height);
				camera.SetAspectRatio(static_cast<float>(width) / static_cast<float>(height));
				renderWidth = width;
				renderHeight = height;
			}

			rotation = std::fmod(rotation + time.GetDeltaTime(), DirectX::XM_2PI);
			const DirectX::XMMATRIX world = DirectX::XMMatrixRotationY(rotation);
			const DirectX::XMMATRIX worldViewProjection = world * camera.GetViewProjectionMatrix();
			TransformBuffer transforms{};

			graphics.BeginFrame(0.06f, 0.12f, 0.18f, 1.0f);

			context->IASetVertexBuffers(0, 1, groundVertexBuffer.GetAddressOf(), &vertexStride, &vertexOffset);
			context->IASetIndexBuffer(groundIndexBuffer.Get(), DXGI_FORMAT_R16_UINT, 0);
			DirectX::XMStoreFloat4x4(
				&transforms.worldViewProjection,
				DirectX::XMMatrixTranspose(DirectX::XMMatrixIdentity() * camera.GetViewProjectionMatrix()));
			context->UpdateSubresource(transformBuffer.Get(), 0, nullptr, &transforms, 0, 0);
			context->DrawIndexed(static_cast<UINT>(groundIndices.size()), 0, 0);

			context->IASetVertexBuffers(0, 1, vertexBuffer.GetAddressOf(), &vertexStride, &vertexOffset);
			context->IASetIndexBuffer(indexBuffer.Get(), DXGI_FORMAT_R16_UINT, 0);
			DirectX::XMStoreFloat4x4(
				&transforms.worldViewProjection,
				DirectX::XMMatrixTranspose(worldViewProjection));
			context->UpdateSubresource(transformBuffer.Get(), 0, nullptr, &transforms, 0, 0);
			context->DrawIndexed(static_cast<UINT>(std::size(indices)), 0, 0);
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
