#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <cstdint>

class DX11Context final
{
public:
	~DX11Context() noexcept;

	void Initialize(HWND hwnd, std::uint32_t width, std::uint32_t height);
	void Shutdown() noexcept;
	void Resize(std::uint32_t width, std::uint32_t height);
	void BindMainRenderTargets();
	void BeginFrame(float r, float g, float b, float a);
	void EndFrame(bool vsync = true);

	ID3D11Device* GetDevice() const noexcept;
	ID3D11DeviceContext* GetDeviceContext() const noexcept;

private:
	static void CheckHR(HRESULT result, const char* operation);
	void CreateRenderTarget();
	void CreateDepthStencil();

	Microsoft::WRL::ComPtr<ID3D11Device> m_device;
	Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_deviceContext;
	Microsoft::WRL::ComPtr<IDXGISwapChain> m_swapChain;
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_renderTargetView;
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizerState;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthStencilState;
	Microsoft::WRL::ComPtr<ID3D11Texture2D> m_depthStencilBuffer;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_depthStencilView;
	std::uint32_t m_width = 0;
	std::uint32_t m_height = 0;
};
