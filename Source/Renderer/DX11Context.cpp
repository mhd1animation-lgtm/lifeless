#include "DX11Context.h"

#include <array>
#include <iomanip>
#include <sstream>
#include <stdexcept>

DX11Context::~DX11Context() noexcept
{
	Shutdown();
}

void DX11Context::Shutdown() noexcept
{
	m_renderTargetView.Reset();
	m_depthStencilView.Reset();
	m_depthStencilBuffer.Reset();
	m_rasterizerState.Reset();
	m_depthStencilState.Reset();
	m_deviceContext.Reset();
	m_swapChain.Reset();
	m_device.Reset();
	m_width = 0;
	m_height = 0;
}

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
	CreateDepthStencil();

	D3D11_RASTERIZER_DESC rasterizerDesc{};
	rasterizerDesc.FillMode = D3D11_FILL_SOLID;
	rasterizerDesc.CullMode = D3D11_CULL_NONE;
	rasterizerDesc.FrontCounterClockwise = FALSE;
	rasterizerDesc.DepthClipEnable = TRUE;
	CheckHR(
		m_device->CreateRasterizerState(&rasterizerDesc, m_rasterizerState.GetAddressOf()),
		"ID3D11Device::CreateRasterizerState");

	D3D11_DEPTH_STENCIL_DESC depthStencilDesc{};
	depthStencilDesc.DepthEnable = TRUE;
	depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
	depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	CheckHR(
		m_device->CreateDepthStencilState(&depthStencilDesc, m_depthStencilState.GetAddressOf()),
		"ID3D11Device::CreateDepthStencilState");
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
	m_depthStencilView.Reset();
	m_depthStencilBuffer.Reset();
	CheckHR(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "IDXGISwapChain::ResizeBuffers");

	m_width = width;
	m_height = height;
	CreateRenderTarget();
	CreateDepthStencil();
}

void DX11Context::BindMainRenderTargets()
{
	if (!m_renderTargetView || !m_depthStencilView || !m_deviceContext)
	{
		throw std::logic_error("Direct3D context must be initialized before rendering.");
	}

	const D3D11_VIEWPORT viewport{
		0.0f,
		0.0f,
		static_cast<float>(m_width),
		static_cast<float>(m_height),
		0.0f,
		1.0f
	};
	m_deviceContext->RSSetViewports(1, &viewport);
	m_deviceContext->RSSetState(m_rasterizerState.Get());
	m_deviceContext->OMSetDepthStencilState(m_depthStencilState.Get(), 0);
	m_deviceContext->OMSetRenderTargets(1, m_renderTargetView.GetAddressOf(), m_depthStencilView.Get());
}

void DX11Context::BeginFrame(float r, float g, float b, float a)
{
	BindMainRenderTargets();
	const float clearColor[]{ r, g, b, a };
	m_deviceContext->ClearRenderTargetView(m_renderTargetView.Get(), clearColor);
	m_deviceContext->ClearDepthStencilView(
		m_depthStencilView.Get(),
		D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL,
		1.0f,
		0);
}

void DX11Context::EndFrame(bool vsync)
{
	if (!m_swapChain)
	{
		throw std::logic_error("Direct3D context must be initialized before presenting.");
	}

	CheckHR(m_swapChain->Present(vsync ? 1U : 0U, 0), "IDXGISwapChain::Present");
}

ID3D11Device* DX11Context::GetDevice() const noexcept
{
	return m_device.Get();
}

ID3D11DeviceContext* DX11Context::GetDeviceContext() const noexcept
{
	return m_deviceContext.Get();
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

void DX11Context::CreateDepthStencil()
{
	D3D11_TEXTURE2D_DESC depthBufferDesc{};
	depthBufferDesc.Width = m_width;
	depthBufferDesc.Height = m_height;
	depthBufferDesc.MipLevels = 1;
	depthBufferDesc.ArraySize = 1;
	depthBufferDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depthBufferDesc.SampleDesc.Count = 1;
	depthBufferDesc.Usage = D3D11_USAGE_DEFAULT;
	depthBufferDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	CheckHR(
		m_device->CreateTexture2D(&depthBufferDesc, nullptr, m_depthStencilBuffer.GetAddressOf()),
		"ID3D11Device::CreateTexture2D for depth-stencil buffer");
	CheckHR(
		m_device->CreateDepthStencilView(m_depthStencilBuffer.Get(), nullptr, m_depthStencilView.GetAddressOf()),
		"ID3D11Device::CreateDepthStencilView");
}
