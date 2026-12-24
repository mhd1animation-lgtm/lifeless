#include "Skybox.h"

#include "Camera.h"

#include <Windows.h>
#include <d3dcompiler.h>

#include <array>
#include <filesystem>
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
		DirectX::XMFLOAT4X4 inverseView;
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
	DirectX::XMStoreFloat4x4(
		&constants.inverseView,
		DirectX::XMMatrixTranspose(DirectX::XMMatrixInverse(nullptr, viewMatrix)));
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
