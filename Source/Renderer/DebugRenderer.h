#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <wrl/client.h>

#include <DirectXMath.h>

#include <cstdint>
#include <vector>

class DebugRenderer final
{
public:
	void Initialize(ID3D11Device* device);
	void Clear() noexcept;
	std::size_t GetLineCount() const noexcept;
	void DrawLine(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& end, const DirectX::XMFLOAT4& color);
	void DrawWireBox(
		const DirectX::XMFLOAT3& center,
		const DirectX::XMFLOAT3& halfExtents,
		const DirectX::XMFLOAT3& rotationDegrees,
		const DirectX::XMFLOAT4& color);
	void Render(ID3D11DeviceContext* context, const DirectX::XMMATRIX& viewProjection, bool xRay = false);

private:
	struct Vertex final
	{
		DirectX::XMFLOAT3 position;
		DirectX::XMFLOAT4 color;
	};

	void EnsureVertexCapacity(ID3D11Device* device, std::size_t vertexCount);

	Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBuffer;
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizerState;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthTestState;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_xRayState;
	std::vector<Vertex> m_vertices;
	std::uint32_t m_vertexCapacity = 0;
};
