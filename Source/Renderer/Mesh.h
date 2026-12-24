#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <cstdint>
#include <vector>

struct Vertex final
{
	DirectX::XMFLOAT3 position{};
	DirectX::XMFLOAT3 normal{ 0.0f, 1.0f, 0.0f };
	DirectX::XMFLOAT2 uv{};
	DirectX::XMFLOAT4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
};

class Mesh final
{
public:
	void Init(ID3D11Device* device, const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices);
	void Draw(ID3D11DeviceContext* context) const;
	std::uint32_t GetIndexCount() const noexcept;

private:
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
	Microsoft::WRL::ComPtr<ID3D11Buffer> m_indexBuffer;
	std::uint32_t m_indexCount = 0;
};
