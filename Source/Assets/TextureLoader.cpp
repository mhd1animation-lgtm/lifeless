#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "TextureLoader.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <array>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace
{
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateTextureFromRgba(
		ID3D11Device* device,
		const unsigned char* pixels,
		UINT width,
		UINT height,
		DXGI_FORMAT format)
	{
		if (width == 0 || height == 0 || width > std::numeric_limits<UINT>::max() / 4)
		{
			throw std::length_error("Texture dimensions exceed Direct3D limits.");
		}

		D3D11_TEXTURE2D_DESC textureDesc{};
		textureDesc.Width = width;
		textureDesc.Height = height;
		textureDesc.MipLevels = 1;
		textureDesc.ArraySize = 1;
		textureDesc.Format = format;
		textureDesc.SampleDesc.Count = 1;
		textureDesc.Usage = D3D11_USAGE_DEFAULT;
		textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

		D3D11_SUBRESOURCE_DATA textureData{};
		textureData.pSysMem = pixels;
		textureData.SysMemPitch = width * 4;

		Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
		if (FAILED(device->CreateTexture2D(&textureDesc, &textureData, texture.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create a Direct3D texture.");
		}

		D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
		viewDesc.Format = format;
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		viewDesc.Texture2D.MostDetailedMip = 0;
		viewDesc.Texture2D.MipLevels = 1;

		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaderResourceView;
		if (FAILED(device->CreateShaderResourceView(texture.Get(), &viewDesc, shaderResourceView.GetAddressOf())))
		{
			throw std::runtime_error("Failed to create a Direct3D texture shader resource view.");
		}
		return shaderResourceView;
	}

	struct FallbackTextures final
	{
		Microsoft::WRL::ComPtr<ID3D11Device> device;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> whiteSrgb;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> flatNormalLinear;
		Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> metallicRoughnessLinear;
	};

	struct FallbackTextureCache final
	{
		std::mutex mutex;
		std::unordered_map<ID3D11Device*, FallbackTextures> textures;
	};

	FallbackTextureCache& GetFallbackTextureCache()
	{
		static FallbackTextureCache cache;
		return cache;
	}

	enum class FallbackTextureKind
	{
		WhiteSrgb,
		FlatNormalLinear,
		MetallicRoughnessLinear
	};

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> GetFallbackTexture(
		ID3D11Device* device,
		FallbackTextureKind kind)
	{
		if (device == nullptr)
		{
			throw std::invalid_argument("Creating a fallback texture requires a Direct3D device.");
		}

		FallbackTextureCache& cache = GetFallbackTextureCache();
		std::lock_guard<std::mutex> lock(cache.mutex);
		auto existing = cache.textures.find(device);
		if (existing == cache.textures.end())
		{
			constexpr std::array<unsigned char, 4> whitePixel{ 255, 255, 255, 255 };
			constexpr std::array<unsigned char, 4> flatNormalPixel{ 128, 128, 255, 255 };
			FallbackTextures textures;
			textures.device = device;
			textures.whiteSrgb = CreateTextureFromRgba(device, whitePixel.data(), 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
			textures.flatNormalLinear = CreateTextureFromRgba(device, flatNormalPixel.data(), 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM);
			textures.metallicRoughnessLinear = CreateTextureFromRgba(device, whitePixel.data(), 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM);
			existing = cache.textures.emplace(device, std::move(textures)).first;
		}

		switch (kind)
		{
		case FallbackTextureKind::WhiteSrgb:
			return existing->second.whiteSrgb;
		case FallbackTextureKind::FlatNormalLinear:
			return existing->second.flatNormalLinear;
		case FallbackTextureKind::MetallicRoughnessLinear:
			return existing->second.metallicRoughnessLinear;
		default:
			throw std::logic_error("Unknown fallback texture kind.");
		}
	}
}

namespace TextureLoader
{
	void ClearFallbackTextureCache() noexcept
	{
		FallbackTextureCache& cache = GetFallbackTextureCache();
		std::lock_guard<std::mutex> lock(cache.mutex);
		cache.textures.clear();
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateFromMemory(
		ID3D11Device* device,
		const unsigned char* imageBytes,
		std::size_t imageByteCount,
		ColorSpace colorSpace)
	{
		if (device == nullptr || imageBytes == nullptr || imageByteCount == 0)
		{
			throw std::invalid_argument("Texture loading requires a device and non-empty image data.");
		}
		if (imageByteCount > static_cast<std::size_t>(std::numeric_limits<int>::max()))
		{
			throw std::length_error("Encoded image data exceeds stb_image limits.");
		}

		int width = 0;
		int height = 0;
		std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
			stbi_load_from_memory(
				imageBytes,
				static_cast<int>(imageByteCount),
				&width,
				&height,
				nullptr,
				4),
			&stbi_image_free);
		if (!pixels)
		{
			const char* failureReason = stbi_failure_reason();
			throw std::runtime_error(
				std::string("Failed to decode embedded image: ")
				+ (failureReason != nullptr ? failureReason : "unknown stb_image error")
				+ ".");
		}
		if (width <= 0 || height <= 0)
		{
			throw std::runtime_error("Decoded image has invalid dimensions.");
		}

		const DXGI_FORMAT format = colorSpace == ColorSpace::SRgb
			? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
			: DXGI_FORMAT_R8G8B8A8_UNORM;
		return CreateTextureFromRgba(device, pixels.get(), static_cast<UINT>(width), static_cast<UINT>(height), format);
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateWhiteFallback(ID3D11Device* device)
	{
		return GetFallbackTexture(device, FallbackTextureKind::WhiteSrgb);
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateFlatNormalFallback(ID3D11Device* device)
	{
		return GetFallbackTexture(device, FallbackTextureKind::FlatNormalLinear);
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateDefaultMetallicRoughnessFallback(ID3D11Device* device)
	{
		return GetFallbackTexture(device, FallbackTextureKind::MetallicRoughnessLinear);
	}
}
