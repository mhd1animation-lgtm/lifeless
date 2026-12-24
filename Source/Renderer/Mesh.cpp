#include "Mesh.h"

#include "../Assets/TextureLoader.h"

#include <iterator>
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

	D3D11_SAMPLER_DESC samplerDesc{};
	samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
	samplerDesc.MinLOD = 0.0f;
	samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
	Microsoft::WRL::ComPtr<ID3D11SamplerState> samplerState;
	if (FAILED(device->CreateSamplerState(&samplerDesc, samplerState.GetAddressOf())))
	{
		throw std::runtime_error("Failed to create the mesh texture sampler.");
	}
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> baseColorSRV = TextureLoader::CreateWhiteFallback(device);
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> normalSRV = TextureLoader::CreateFlatNormalFallback(device);
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> metallicRoughnessSRV = TextureLoader::CreateDefaultMetallicRoughnessFallback(device);

	m_vertexBuffer = std::move(vertexBuffer);
	m_indexBuffer = std::move(indexBuffer);
	m_baseColorSRV = std::move(baseColorSRV);
	m_normalSRV = std::move(normalSRV);
	m_metallicRoughnessSRV = std::move(metallicRoughnessSRV);
	m_samplerState = std::move(samplerState);
	m_indexCount = static_cast<std::uint32_t>(indices.size());
	m_hasBaseColorTexture = false;
	m_hasNormalTexture = false;
	m_hasMetallicRoughnessTexture = false;
	m_baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
	m_metallicFactor = 1.0f;
	m_roughnessFactor = 1.0f;
}

void Mesh::SetBaseColorTexture(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture)
{
	if (!m_vertexBuffer || !texture)
	{
		throw std::invalid_argument("Setting a mesh base color texture requires an initialized mesh and a valid texture.");
	}
	m_baseColorSRV = std::move(texture);
	m_hasBaseColorTexture = true;
}

void Mesh::SetNormalTexture(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture)
{
	if (!m_vertexBuffer || !texture)
	{
		throw std::invalid_argument("Setting a mesh normal texture requires an initialized mesh and a valid texture.");
	}
	m_normalSRV = std::move(texture);
	m_hasNormalTexture = true;
}

void Mesh::SetMetallicRoughnessTexture(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture)
{
	if (!m_vertexBuffer || !texture)
	{
		throw std::invalid_argument("Setting a mesh metallic-roughness texture requires an initialized mesh and a valid texture.");
	}
	m_metallicRoughnessSRV = std::move(texture);
	m_hasMetallicRoughnessTexture = true;
}

void Mesh::SetMaterialFactors(const DirectX::XMFLOAT4& baseColorFactor, float metallicFactor, float roughnessFactor) noexcept
{
	m_baseColorFactor = baseColorFactor;
	m_metallicFactor = metallicFactor;
	m_roughnessFactor = roughnessFactor;
}

void Mesh::Draw(ID3D11DeviceContext* context) const
{
	if (context == nullptr || !m_vertexBuffer || !m_indexBuffer || !m_baseColorSRV || !m_normalSRV
		|| !m_metallicRoughnessSRV || !m_samplerState || m_indexCount == 0)
	{
		throw std::logic_error("Mesh must be initialized before drawing.");
	}

	constexpr UINT vertexStride = static_cast<UINT>(sizeof(Vertex));
	constexpr UINT vertexOffset = 0;
	context->IASetVertexBuffers(0, 1, m_vertexBuffer.GetAddressOf(), &vertexStride, &vertexOffset);
	context->IASetIndexBuffer(m_indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ID3D11ShaderResourceView* materialSRVs[]{ m_baseColorSRV.Get(), m_normalSRV.Get(), m_metallicRoughnessSRV.Get() };
	context->PSSetShaderResources(0, static_cast<UINT>(std::size(materialSRVs)), materialSRVs);
	ID3D11SamplerState* samplerState = m_samplerState.Get();
	context->PSSetSamplers(0, 1, &samplerState);
	context->DrawIndexed(m_indexCount, 0, 0);
}

std::uint32_t Mesh::GetIndexCount() const noexcept
{
	return m_indexCount;
}

bool Mesh::HasBaseColorTexture() const noexcept
{
	return m_hasBaseColorTexture;
}

bool Mesh::HasNormalTexture() const noexcept
{
	return m_hasNormalTexture;
}

bool Mesh::HasMetallicRoughnessTexture() const noexcept
{
	return m_hasMetallicRoughnessTexture;
}

const DirectX::XMFLOAT4& Mesh::GetBaseColorFactor() const noexcept
{
	return m_baseColorFactor;
}

float Mesh::GetMetallicFactor() const noexcept
{
	return m_metallicFactor;
}

float Mesh::GetRoughnessFactor() const noexcept
{
	return m_roughnessFactor;
}
