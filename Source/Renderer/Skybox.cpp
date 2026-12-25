#include "Skybox.h"

#include "Camera.h"
#include "DebugRenderer.h"

#include <Windows.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	struct SkyboxVertex final
	{
		DirectX::XMFLOAT3 position;
	};

	struct SkyboxBuffer final
	{
		DirectX::XMFLOAT4X4 viewProjection;
		DirectX::XMFLOAT3 lightDirection;
		float pad0 = 0.0f;
	};
	static_assert(sizeof(SkyboxBuffer) % 16 == 0);

	std::wstring ResolveShaderPath(const wchar_t* shaderPath)
	{
		const std::filesystem::path requestedPath(shaderPath);
		if (requestedPath.is_absolute() && std::filesystem::exists(requestedPath))
		{
			return requestedPath.lexically_normal().wstring();
		}

		std::vector<std::filesystem::path> searchRoots;
		std::error_code error;
		searchRoots.emplace_back(std::filesystem::current_path(error));

		std::vector<wchar_t> executablePath(MAX_PATH);
		DWORD length = GetModuleFileNameW(nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
		while (length == executablePath.size())
		{
			executablePath.resize(executablePath.size() * 2);
			length = GetModuleFileNameW(nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
		}
		if (length != 0)
		{
			searchRoots.emplace_back(std::filesystem::path(std::wstring(executablePath.data(), length)).parent_path());
		}

		for (const std::filesystem::path& searchRoot : searchRoots)
		{
			for (std::filesystem::path directory = searchRoot; !directory.empty(); directory = directory.parent_path())
			{
				const std::filesystem::path candidate = directory / requestedPath;
				if (std::filesystem::exists(candidate, error))
				{
					return candidate.lexically_normal().wstring();
				}
			}
		}

		return requestedPath.lexically_normal().wstring();
	}

	Microsoft::WRL::ComPtr<ID3DBlob> CompileShader(const wchar_t* shaderPath, const char* entryPoint, const char* target)
	{
		Microsoft::WRL::ComPtr<ID3DBlob> shaderBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		const std::wstring resolvedShaderPath = ResolveShaderPath(shaderPath);
		const HRESULT result = D3DCompileFromFile(
			resolvedShaderPath.c_str(),
			nullptr,
			D3D_COMPILE_STANDARD_FILE_INCLUDE,
			entryPoint,
			target,
			0,
			0,
			shaderBlob.GetAddressOf(),
			errorBlob.GetAddressOf());

		if (FAILED(result))
		{
			std::ostringstream message;
			message << "Failed to compile " << target << " shader entry point " << entryPoint << ".";
			if (errorBlob)
			{
				message << '\n' << static_cast<const char*>(errorBlob->GetBufferPointer());
			}
			else
			{
				message << " HRESULT 0x" << std::hex << static_cast<unsigned long>(result);
			}
			throw std::runtime_error(message.str());
		}

		return shaderBlob;
	}

	void CheckHR(HRESULT result, const char* operation)
	{
		if (FAILED(result))
		{
			std::ostringstream message;
			message << operation << " failed with HRESULT 0x" << std::hex << std::uppercase
				<< static_cast<unsigned long>(result);
			throw std::runtime_error(message.str());
		}
	}
}

void Skybox::Initialize(ID3D11Device* device, const wchar_t* shaderPath)
{
	if (device == nullptr || shaderPath == nullptr)
	{
		throw std::invalid_argument("Skybox initialization requires a device and a shader file path.");
	}

	const Microsoft::WRL::ComPtr<ID3DBlob> vertexBytecode = CompileShader(shaderPath, "VSMain", "vs_5_0");
	const Microsoft::WRL::ComPtr<ID3DBlob> pixelBytecode = CompileShader(shaderPath, "PSMain", "ps_5_0");
	CheckHR(
		device->CreateVertexShader(vertexBytecode->GetBufferPointer(), vertexBytecode->GetBufferSize(), nullptr, m_vertexShader.GetAddressOf()),
		"ID3D11Device::CreateVertexShader for skybox");
	CheckHR(
		device->CreatePixelShader(pixelBytecode->GetBufferPointer(), pixelBytecode->GetBufferSize(), nullptr, m_pixelShader.GetAddressOf()),
		"ID3D11Device::CreatePixelShader for skybox");

	constexpr D3D11_INPUT_ELEMENT_DESC inputElement{
		"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0
	};
	CheckHR(
		device->CreateInputLayout(
			&inputElement,
			1,
			vertexBytecode->GetBufferPointer(),
			vertexBytecode->GetBufferSize(),
			m_inputLayout.GetAddressOf()),
		"ID3D11Device::CreateInputLayout for skybox");

	constexpr std::array vertices{
		SkyboxVertex{ { -1.0f, -1.0f, -1.0f } },
		SkyboxVertex{ { -1.0f,  1.0f, -1.0f } },
		SkyboxVertex{ {  1.0f,  1.0f, -1.0f } },
		SkyboxVertex{ {  1.0f, -1.0f, -1.0f } },
		SkyboxVertex{ { -1.0f, -1.0f,  1.0f } },
		SkyboxVertex{ { -1.0f,  1.0f,  1.0f } },
		SkyboxVertex{ {  1.0f,  1.0f,  1.0f } },
		SkyboxVertex{ {  1.0f, -1.0f,  1.0f } }
	};
	constexpr std::array<std::uint32_t, 36> indices{
		0, 1, 2, 0, 2, 3,
		4, 7, 6, 4, 6, 5,
		0, 4, 5, 0, 5, 1,
		3, 2, 6, 3, 6, 7,
		1, 5, 6, 1, 6, 2,
		0, 3, 7, 0, 7, 4
	};

	D3D11_BUFFER_DESC bufferDesc{};
	bufferDesc.ByteWidth = static_cast<UINT>(sizeof(vertices));
	bufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
	bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	D3D11_SUBRESOURCE_DATA initialData{};
	initialData.pSysMem = vertices.data();
	CheckHR(device->CreateBuffer(&bufferDesc, &initialData, m_vertexBuffer.GetAddressOf()), "ID3D11Device::CreateBuffer for skybox vertices");

	bufferDesc.ByteWidth = static_cast<UINT>(sizeof(indices));
	bufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	initialData.pSysMem = indices.data();
	CheckHR(device->CreateBuffer(&bufferDesc, &initialData, m_indexBuffer.GetAddressOf()), "ID3D11Device::CreateBuffer for skybox indices");

	bufferDesc = {};
	bufferDesc.ByteWidth = static_cast<UINT>(sizeof(SkyboxBuffer));
	bufferDesc.Usage = D3D11_USAGE_DEFAULT;
	bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	CheckHR(device->CreateBuffer(&bufferDesc, nullptr, m_constantBuffer.GetAddressOf()), "ID3D11Device::CreateBuffer for skybox constants");

	D3D11_DEPTH_STENCIL_DESC depthStencilDesc{};
	depthStencilDesc.DepthEnable = TRUE;
	depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	CheckHR(device->CreateDepthStencilState(&depthStencilDesc, m_depthStencilState.GetAddressOf()), "ID3D11Device::CreateDepthStencilState for skybox");

	D3D11_RASTERIZER_DESC rasterizerDesc{};
	rasterizerDesc.FillMode = D3D11_FILL_SOLID;
	rasterizerDesc.CullMode = D3D11_CULL_FRONT;
	rasterizerDesc.DepthClipEnable = TRUE;
	CheckHR(device->CreateRasterizerState(&rasterizerDesc, m_rasterizerState.GetAddressOf()), "ID3D11Device::CreateRasterizerState for skybox");

	m_indexCount = static_cast<std::uint32_t>(indices.size());
}

void Skybox::Render(ID3D11DeviceContext* context, const Camera& camera, const DirectX::XMFLOAT3& lightDirection) const
{
	if (context == nullptr || !m_vertexBuffer || !m_indexBuffer || !m_constantBuffer)
	{
		throw std::logic_error("Skybox must be initialized with a valid device context before rendering.");
	}

	DirectX::XMFLOAT4X4 view;
	DirectX::XMStoreFloat4x4(&view, camera.GetViewMatrix());
	view._41 = 0.0f;
	view._42 = 0.0f;
	view._43 = 0.0f;
	const DirectX::XMMATRIX viewMatrix = DirectX::XMLoadFloat4x4(&view);
	SkyboxBuffer constants{};
	DirectX::XMStoreFloat4x4(
		&constants.viewProjection,
		DirectX::XMMatrixTranspose(viewMatrix * camera.GetProjectionMatrix()));
	constants.lightDirection = lightDirection;
	context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &constants, 0, 0);

	constexpr UINT stride = sizeof(SkyboxVertex);
	constexpr UINT offset = 0;
	ID3D11Buffer* vertexBuffer = m_vertexBuffer.Get();
	context->IASetInputLayout(m_inputLayout.Get());
	context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
	context->IASetIndexBuffer(m_indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
	context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
	ID3D11Buffer* constantBuffer = m_constantBuffer.Get();
	context->VSSetConstantBuffers(0, 1, &constantBuffer);
	context->PSSetConstantBuffers(0, 1, &constantBuffer);
	context->RSSetState(m_rasterizerState.Get());
	context->OMSetDepthStencilState(m_depthStencilState.Get(), 0);
	context->DrawIndexed(m_indexCount, 0, 0);
}

namespace
{
struct DebugConstants final
{
	DirectX::XMFLOAT4X4 viewProjection;
};
static_assert(sizeof(DebugConstants) % 16 == 0);

constexpr char DebugShaderSource[] = R"(
cbuffer DebugConstants : register(b0)
{
	float4x4 ViewProjection;
};

struct VertexInput
{
	float3 Position : POSITION;
	float4 Color : COLOR;
};

struct PixelInput
{
	float4 Position : SV_POSITION;
	float4 Color : COLOR;
};

PixelInput VSMain(VertexInput input)
{
	PixelInput output;
	output.Position = mul(float4(input.Position, 1.0f), ViewProjection);
	output.Color = input.Color;
	return output;
}

float4 PSMain(PixelInput input) : SV_TARGET
{
	return input.Color;
}
)";

Microsoft::WRL::ComPtr<ID3DBlob> CompileDebugShader(const char* entryPoint, const char* target)
{
	Microsoft::WRL::ComPtr<ID3DBlob> bytecode;
	Microsoft::WRL::ComPtr<ID3DBlob> errors;
	const HRESULT result = D3DCompile(
		DebugShaderSource,
		sizeof(DebugShaderSource) - 1,
		"DebugRenderer",
		nullptr,
		nullptr,
		entryPoint,
		target,
		D3DCOMPILE_ENABLE_STRICTNESS,
		0,
		bytecode.GetAddressOf(),
		errors.GetAddressOf());
	if (FAILED(result))
	{
		std::string message = std::string("Failed to compile the debug line ") + target + " shader.";
		if (errors)
		{
			message += "\n";
			message += static_cast<const char*>(errors->GetBufferPointer());
		}
		throw std::runtime_error(message);
	}
	return bytecode;
}

void CheckDebugResult(HRESULT result, const char* operation)
{
	if (FAILED(result))
	{
		throw std::runtime_error(std::string("Failed to ") + operation + ".");
	}
}
}

void DebugRenderer::Initialize(ID3D11Device* device)
{
	if (device == nullptr)
	{
		throw std::invalid_argument("DebugRenderer initialization requires a Direct3D device.");
	}

	const Microsoft::WRL::ComPtr<ID3DBlob> vertexBytecode = CompileDebugShader("VSMain", "vs_5_0");
	const Microsoft::WRL::ComPtr<ID3DBlob> pixelBytecode = CompileDebugShader("PSMain", "ps_5_0");
	CheckDebugResult(device->CreateVertexShader(
		vertexBytecode->GetBufferPointer(), vertexBytecode->GetBufferSize(), nullptr, m_vertexShader.GetAddressOf()),
		"create the debug line vertex shader");
	CheckDebugResult(device->CreatePixelShader(
		pixelBytecode->GetBufferPointer(), pixelBytecode->GetBufferSize(), nullptr, m_pixelShader.GetAddressOf()),
		"create the debug line pixel shader");

	constexpr D3D11_INPUT_ELEMENT_DESC inputElements[]{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, static_cast<UINT>(offsetof(Vertex, position)), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(Vertex, color)), D3D11_INPUT_PER_VERTEX_DATA, 0 }
	};
	CheckDebugResult(device->CreateInputLayout(
		inputElements,
		static_cast<UINT>(std::size(inputElements)),
		vertexBytecode->GetBufferPointer(),
		vertexBytecode->GetBufferSize(),
		m_inputLayout.GetAddressOf()),
		"create the debug line input layout");

	D3D11_BUFFER_DESC bufferDesc{};
	bufferDesc.ByteWidth = sizeof(DebugConstants);
	bufferDesc.Usage = D3D11_USAGE_DEFAULT;
	bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	CheckDebugResult(device->CreateBuffer(&bufferDesc, nullptr, m_constantBuffer.GetAddressOf()), "create the debug line constant buffer");
	EnsureVertexCapacity(device, 256);

	D3D11_DEPTH_STENCIL_DESC depthDesc{};
	depthDesc.DepthEnable = TRUE;
	depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	depthDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	CheckDebugResult(device->CreateDepthStencilState(&depthDesc, m_depthTestState.GetAddressOf()), "create the debug line depth state");

	depthDesc.DepthEnable = FALSE;
	CheckDebugResult(device->CreateDepthStencilState(&depthDesc, m_xRayState.GetAddressOf()), "create the debug line x-ray state");

	D3D11_RASTERIZER_DESC rasterizerDesc{};
	rasterizerDesc.FillMode = D3D11_FILL_SOLID;
	rasterizerDesc.CullMode = D3D11_CULL_NONE;
	rasterizerDesc.DepthClipEnable = TRUE;
	CheckDebugResult(device->CreateRasterizerState(&rasterizerDesc, m_rasterizerState.GetAddressOf()), "create the debug line rasterizer state");
}

void DebugRenderer::Clear() noexcept
{
	m_vertices.clear();
}

std::size_t DebugRenderer::GetLineCount() const noexcept
{
	return m_vertices.size() / 2;
}

void DebugRenderer::DrawLine(
	const DirectX::XMFLOAT3& start,
	const DirectX::XMFLOAT3& end,
	const DirectX::XMFLOAT4& color)
{
	m_vertices.push_back({ start, color });
	m_vertices.push_back({ end, color });
}

void DebugRenderer::DrawWireBox(
	const DirectX::XMFLOAT3& center,
	const DirectX::XMFLOAT3& halfExtents,
	const DirectX::XMFLOAT3& rotationDegrees,
	const DirectX::XMFLOAT4& color)
{
	const DirectX::XMVECTOR rotation = DirectX::XMQuaternionRotationRollPitchYaw(
		DirectX::XMConvertToRadians(rotationDegrees.x),
		DirectX::XMConvertToRadians(rotationDegrees.y),
		DirectX::XMConvertToRadians(rotationDegrees.z));
	const std::array<DirectX::XMFLOAT3, 8> localCorners{{
		{ -halfExtents.x, -halfExtents.y, -halfExtents.z },
		{ halfExtents.x, -halfExtents.y, -halfExtents.z },
		{ halfExtents.x, halfExtents.y, -halfExtents.z },
		{ -halfExtents.x, halfExtents.y, -halfExtents.z },
		{ -halfExtents.x, -halfExtents.y, halfExtents.z },
		{ halfExtents.x, -halfExtents.y, halfExtents.z },
		{ halfExtents.x, halfExtents.y, halfExtents.z },
		{ -halfExtents.x, halfExtents.y, halfExtents.z }
	}};
	std::array<DirectX::XMFLOAT3, 8> corners{};
	for (std::size_t index = 0; index < localCorners.size(); ++index)
	{
		DirectX::XMFLOAT3 rotated{};
		DirectX::XMStoreFloat3(
			&rotated,
			DirectX::XMVector3Rotate(DirectX::XMLoadFloat3(&localCorners[index]), rotation));
		corners[index] = { rotated.x + center.x, rotated.y + center.y, rotated.z + center.z };
	}

	constexpr std::array<std::array<std::uint8_t, 2>, 12> edges{{
		{{ 0, 1 }}, {{ 1, 2 }}, {{ 2, 3 }}, {{ 3, 0 }},
		{{ 4, 5 }}, {{ 5, 6 }}, {{ 6, 7 }}, {{ 7, 4 }},
		{{ 0, 4 }}, {{ 1, 5 }}, {{ 2, 6 }}, {{ 3, 7 }}
	}};
	for (const auto& edge : edges)
	{
		DrawLine(corners[edge[0]], corners[edge[1]], color);
	}
}

void DebugRenderer::EnsureVertexCapacity(ID3D11Device* device, std::size_t vertexCount)
{
	if (vertexCount <= m_vertexCapacity)
	{
		return;
	}
	if (device == nullptr || vertexCount > std::numeric_limits<UINT>::max() / sizeof(Vertex))
	{
		throw std::length_error("Debug line vertex data exceeds Direct3D buffer limits.");
	}

	const std::uint32_t requiredCapacity = static_cast<std::uint32_t>(vertexCount);
	const std::uint32_t maximumCapacity = std::numeric_limits<UINT>::max() / static_cast<UINT>(sizeof(Vertex));
	std::uint32_t capacity = m_vertexCapacity == 0 ? std::min(256U, maximumCapacity) : m_vertexCapacity;
	while (capacity < requiredCapacity)
	{
		capacity = capacity > maximumCapacity / 2U ? requiredCapacity : capacity * 2U;
	}

	D3D11_BUFFER_DESC bufferDesc{};
	bufferDesc.ByteWidth = capacity * static_cast<UINT>(sizeof(Vertex));
	bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
	bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
	CheckDebugResult(device->CreateBuffer(&bufferDesc, nullptr, vertexBuffer.GetAddressOf()), "create the debug line vertex buffer");
	m_vertexBuffer = std::move(vertexBuffer);
	m_vertexCapacity = capacity;
}

void DebugRenderer::Render(
	ID3D11DeviceContext* context,
	const DirectX::XMMATRIX& viewProjection,
	bool xRay)
{
	if (context == nullptr)
	{
		throw std::invalid_argument("DebugRenderer rendering requires a Direct3D context.");
	}
	if (m_vertices.empty())
	{
		return;
	}
	if (!m_vertexBuffer || !m_constantBuffer || !m_vertexShader || !m_pixelShader || !m_inputLayout
		|| !m_rasterizerState || !m_depthTestState || !m_xRayState)
	{
		throw std::logic_error("DebugRenderer must be initialized before rendering.");
	}

	Microsoft::WRL::ComPtr<ID3D11Device> device;
	context->GetDevice(device.GetAddressOf());
	EnsureVertexCapacity(device.Get(), m_vertices.size());

	D3D11_MAPPED_SUBRESOURCE mapped{};
	CheckDebugResult(context->Map(m_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "map the debug line vertex buffer");
	std::copy(m_vertices.begin(), m_vertices.end(), static_cast<Vertex*>(mapped.pData));
	context->Unmap(m_vertexBuffer.Get(), 0);

	DebugConstants constants{};
	DirectX::XMStoreFloat4x4(&constants.viewProjection, DirectX::XMMatrixTranspose(viewProjection));
	context->UpdateSubresource(m_constantBuffer.Get(), 0, nullptr, &constants, 0, 0);

	constexpr UINT stride = sizeof(Vertex);
	constexpr UINT offset = 0;
	ID3D11Buffer* vertexBuffer = m_vertexBuffer.Get();
	ID3D11Buffer* constantBuffer = m_constantBuffer.Get();
	context->IASetInputLayout(m_inputLayout.Get());
	context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
	context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
	context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
	context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
	context->VSSetConstantBuffers(0, 1, &constantBuffer);
	context->RSSetState(m_rasterizerState.Get());
	context->OMSetDepthStencilState(xRay ? m_xRayState.Get() : m_depthTestState.Get(), 0);
	context->Draw(static_cast<UINT>(m_vertices.size()), 0);
}
