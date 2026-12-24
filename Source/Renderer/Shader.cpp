#include "Shader.h"

#include <d3dcompiler.h>

#include <filesystem>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace
{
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

	Microsoft::WRL::ComPtr<ID3DBlob> CompileShader(
		const wchar_t* shaderPath,
		const char* entryPoint,
		const char* target)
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
}

void Shader::Initialize(ID3D11Device* device, const wchar_t* shaderPath)
{
	if (device == nullptr || shaderPath == nullptr)
	{
		throw std::invalid_argument("Shader initialization requires a device and a shader file path.");
	}

	const Microsoft::WRL::ComPtr<ID3DBlob> vertexBytecode = CompileShader(shaderPath, "VSMain", "vs_5_0");
	const Microsoft::WRL::ComPtr<ID3DBlob> pixelBytecode = CompileShader(shaderPath, "PSMain", "ps_5_0");

	Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;

	HRESULT result = device->CreateVertexShader(
		vertexBytecode->GetBufferPointer(),
		vertexBytecode->GetBufferSize(),
		nullptr,
		vertexShader.GetAddressOf());
	if (FAILED(result))
	{
		throw std::runtime_error("Failed to create the Direct3D vertex shader.");
	}

	result = device->CreatePixelShader(
		pixelBytecode->GetBufferPointer(),
		pixelBytecode->GetBufferSize(),
		nullptr,
		pixelShader.GetAddressOf());
	if (FAILED(result))
	{
		throw std::runtime_error("Failed to create the Direct3D pixel shader.");
	}

	constexpr D3D11_INPUT_ELEMENT_DESC inputElements[]{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 }
	};
	result = device->CreateInputLayout(
		inputElements,
		static_cast<UINT>(std::size(inputElements)),
		vertexBytecode->GetBufferPointer(),
		vertexBytecode->GetBufferSize(),
		inputLayout.GetAddressOf());
	if (FAILED(result))
	{
		throw std::runtime_error("Failed to create the Direct3D vertex input layout.");
	}

	m_vertexShader = std::move(vertexShader);
	m_pixelShader = std::move(pixelShader);
	m_inputLayout = std::move(inputLayout);
}

void Shader::InitializeDepthOnly(ID3D11Device* device, const wchar_t* shaderPath)
{
	if (device == nullptr || shaderPath == nullptr)
	{
		throw std::invalid_argument("Depth-only shader initialization requires a device and a shader file path.");
	}

	const Microsoft::WRL::ComPtr<ID3DBlob> vertexBytecode = CompileShader(shaderPath, "VSMain", "vs_5_0");
	Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;
	HRESULT result = device->CreateVertexShader(
		vertexBytecode->GetBufferPointer(),
		vertexBytecode->GetBufferSize(),
		nullptr,
		vertexShader.GetAddressOf());
	if (FAILED(result))
	{
		throw std::runtime_error("Failed to create the Direct3D depth-only vertex shader.");
	}

	constexpr D3D11_INPUT_ELEMENT_DESC positionElement{
		"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0
	};
	result = device->CreateInputLayout(
		&positionElement,
		1,
		vertexBytecode->GetBufferPointer(),
		vertexBytecode->GetBufferSize(),
		inputLayout.GetAddressOf());
	if (FAILED(result))
	{
		throw std::runtime_error("Failed to create the Direct3D depth-only vertex input layout.");
	}

	m_vertexShader = std::move(vertexShader);
	m_pixelShader.Reset();
	m_inputLayout = std::move(inputLayout);
}

void Shader::Bind(ID3D11DeviceContext* context) const
{
	if (context == nullptr)
	{
		throw std::invalid_argument("Shader binding requires a Direct3D device context.");
	}

	context->IASetInputLayout(m_inputLayout.Get());
	context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
	context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
}
