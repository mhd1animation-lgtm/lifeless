#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>

class Shader final
{
public:
	void Initialize(ID3D11Device* device, const wchar_t* shaderPath);
	void InitializeDepthOnly(ID3D11Device* device, const wchar_t* shaderPath);
	void Bind(ID3D11DeviceContext* context) const;

private:
	Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;
};
