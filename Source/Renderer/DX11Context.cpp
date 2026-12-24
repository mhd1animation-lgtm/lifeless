#include "DX11Context.h"

#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>

void DX11Context::Initialize(HWND hwnd, std::uint32_t width, std::uint32_t height)
{
	if (hwnd == nullptr || width == 0 || height == 0)
	{
		throw std::invalid_argument("Direct3D initialization requires a valid window and non-zero size.");
	}

	DXGI_SWAP_CHAIN_DESC swapChainDesc{};
	swapChainDesc.BufferDesc.Width = width;
	swapChainDesc.BufferDesc.Height = height;
	swapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc.BufferDesc.RefreshRate.Numerator = 60;
	swapChainDesc.BufferDesc.RefreshRate.Denominator = 1;
	swapChainDesc.SampleDesc.Count = 1;
	swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc.BufferCount = 1;
	swapChainDesc.OutputWindow = hwnd;
	swapChainDesc.Windowed = TRUE;
	swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

	constexpr std::array featureLevels{ D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
	UINT creationFlags = 0;
#ifdef _DEBUG
	creationFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

	D3D_FEATURE_LEVEL featureLevel{};
	CheckHR(
		D3D11CreateDeviceAndSwapChain(
			nullptr,
			D3D_DRIVER_TYPE_HARDWARE,
			nullptr,
			creationFlags,
			featureLevels.data(),
			static_cast<UINT>(featureLevels.size()),
			D3D11_SDK_VERSION,
			&swapChainDesc,
			m_swapChain.GetAddressOf(),
			m_device.GetAddressOf(),
			&featureLevel,
			m_deviceContext.GetAddressOf()),
		"D3D11CreateDeviceAndSwapChain");

	m_width = width;
	m_height = height;
	CreateRenderTarget();
}

void DX11Context::Resize(std::uint32_t width, std::uint32_t height)
{
	if (width == 0 || height == 0)
	{
		return;
	}
	if (!m_swapChain || !m_deviceContext)
	{
		throw std::logic_error("Direct3D context must be initialized before resizing.");
	}

	m_deviceContext->OMSetRenderTargets(0, nullptr, nullptr);
	m_renderTargetView.Reset();
	CheckHR(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "IDXGISwapChain::ResizeBuffers");

	m_width = width;
	m_height = height;
	CreateRenderTarget();
}

void DX11Context::BeginFrame(float r, float g, float b, float a)
{
	if (!m_renderTargetView || !m_deviceContext)
	{
		throw std::logic_error("Direct3D context must be initialized before rendering.");
	}

	const float clearColor[]{ r, g, b, a };
	const D3D11_VIEWPORT viewport{
		0.0f,
		0.0f,
		static_cast<float>(m_width),
		static_cast<float>(m_height),
		0.0f,
		1.0f
	};

	m_deviceContext->RSSetViewports(1, &viewport);
	m_deviceContext->OMSetRenderTargets(1, m_renderTargetView.GetAddressOf(), nullptr);
	m_deviceContext->ClearRenderTargetView(m_renderTargetView.Get(), clearColor);
}

void DX11Context::EndFrame(bool vsync)
{
	if (!m_swapChain)
	{
		throw std::logic_error("Direct3D context must be initialized before presenting.");
	}

	CheckHR(m_swapChain->Present(vsync ? 1U : 0U, 0), "IDXGISwapChain::Present");
}

void DX11Context::CheckHR(HRESULT result, const char* operation)
{
	if (FAILED(result))
	{
		std::ostringstream message;
		message << operation << " failed with HRESULT 0x" << std::hex << std::uppercase
				<< static_cast<unsigned long>(result);
		throw std::runtime_error(message.str());
	}
}

void DX11Context::CreateRenderTarget()
{
	Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
	CheckHR(m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf())), "IDXGISwapChain::GetBuffer");
	CheckHR(m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_renderTargetView.GetAddressOf()), "ID3D11Device::CreateRenderTargetView");
}
