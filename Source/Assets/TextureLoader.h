#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <wrl/client.h>

#include <cstddef>

namespace TextureLoader
{
	enum class ColorSpace
	{
		SRgb,
		Linear
	};

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateFromMemory(
		ID3D11Device* device,
		const unsigned char* imageBytes,
		std::size_t imageByteCount,
		ColorSpace colorSpace = ColorSpace::SRgb);
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateWhiteFallback(ID3D11Device* device);
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateFlatNormalFallback(ID3D11Device* device);
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateDefaultMetallicRoughnessFallback(ID3D11Device* device);
	void ClearFallbackTextureCache() noexcept;
}
