#pragma once

#include "../Renderer/Mesh.h"

#include <filesystem>
#include <vector>

struct Model final
{
	std::vector<Mesh> meshes;
	DirectX::XMFLOAT3 boundsMin{};
	DirectX::XMFLOAT3 boundsMax{};
};

Model LoadModel(const std::filesystem::path& path, ID3D11Device* device);
