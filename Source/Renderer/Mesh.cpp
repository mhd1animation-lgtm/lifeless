#include "Mesh.h"

#include <limits>
#include <stdexcept>
#include <utility>

void Mesh::Init(ID3D11Device* device, const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices)
{
	if (device == nullptr || vertices.empty() || indices.empty())
	{
		throw std::invalid_argument("Mesh initialization requires a device and non-empty vertex and index data.");
	}
	if (indices.size() > std::numeric_limits<std::uint32_t>::max()
		|| vertices.size() > std::numeric_limits<UINT>::max() / sizeof(Vertex)
		|| indices.size() > std::numeric_limits<UINT>::max() / sizeof(std::uint32_t))
	{
		throw std::length_error("Mesh data exceeds Direct3D buffer limits.");
	}

	D3D11_BUFFER_DESC vertexBufferDesc{};
	vertexBufferDesc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(Vertex));
	vertexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
	vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	D3D11_SUBRESOURCE_DATA vertexData{};
	vertexData.pSysMem = vertices.data();
	Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
	if (FAILED(device->CreateBuffer(&vertexBufferDesc, &vertexData, vertexBuffer.GetAddressOf())))
	{
		throw std::runtime_error("Failed to create the mesh vertex buffer.");
	}

	D3D11_BUFFER_DESC indexBufferDesc{};
	indexBufferDesc.ByteWidth = static_cast<UINT>(indices.size() * sizeof(std::uint32_t));
	indexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
	indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
	D3D11_SUBRESOURCE_DATA indexData{};
	indexData.pSysMem = indices.data();
	Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
	if (FAILED(device->CreateBuffer(&indexBufferDesc, &indexData, indexBuffer.GetAddressOf())))
	{
		throw std::runtime_error("Failed to create the mesh index buffer.");
	}

	m_vertexBuffer = std::move(vertexBuffer);
	m_indexBuffer = std::move(indexBuffer);
	m_indexCount = static_cast<std::uint32_t>(indices.size());
}

void Mesh::Draw(ID3D11DeviceContext* context) const
{
	if (context == nullptr || !m_vertexBuffer || !m_indexBuffer || m_indexCount == 0)
	{
		throw std::logic_error("Mesh must be initialized before drawing.");
	}

	constexpr UINT vertexStride = static_cast<UINT>(sizeof(Vertex));
	constexpr UINT vertexOffset = 0;
	context->IASetVertexBuffers(0, 1, m_vertexBuffer.GetAddressOf(), &vertexStride, &vertexOffset);
	context->IASetIndexBuffer(m_indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->DrawIndexed(m_indexCount, 0, 0);
}

std::uint32_t Mesh::GetIndexCount() const noexcept
{
	return m_indexCount;
}
