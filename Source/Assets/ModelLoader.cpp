#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#pragma warning(push)
#pragma warning(disable: 4996)
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#pragma warning(pop)

#include "ModelLoader.h"

#include "TextureLoader.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
	std::vector<std::uint32_t> BuildTriangleIndices(const cgltf_primitive& primitive, std::size_t vertexCount)
	{
		std::vector<std::uint32_t> sourceIndices;
		const cgltf_size sourceIndexCount = primitive.indices != nullptr ? primitive.indices->count : vertexCount;
		sourceIndices.reserve(sourceIndexCount);

		for (cgltf_size index = 0; index < sourceIndexCount; ++index)
		{
			const cgltf_size value = primitive.indices != nullptr
				? cgltf_accessor_read_index(primitive.indices, index)
				: index;
			if (value >= vertexCount || value > std::numeric_limits<std::uint32_t>::max())
			{
				throw std::runtime_error("glTF primitive contains an out-of-range index.");
			}
			sourceIndices.push_back(static_cast<std::uint32_t>(value));
		}

		std::vector<std::uint32_t> triangles;
		switch (primitive.type)
		{
		case cgltf_primitive_type_triangles:
			if (sourceIndices.size() % 3 != 0)
			{
				throw std::runtime_error("glTF triangle primitive has an invalid index count.");
			}
			triangles = std::move(sourceIndices);
			break;
		case cgltf_primitive_type_triangle_strip:
			if (sourceIndices.size() >= 3)
			{
				triangles.reserve((sourceIndices.size() - 2) * 3);
				for (std::size_t index = 2; index < sourceIndices.size(); ++index)
				{
					if ((index & 1U) == 0)
					{
						triangles.insert(triangles.end(), { sourceIndices[index - 2], sourceIndices[index - 1], sourceIndices[index] });
					}
					else
					{
						triangles.insert(triangles.end(), { sourceIndices[index - 1], sourceIndices[index - 2], sourceIndices[index] });
					}
				}
			}
			break;
		case cgltf_primitive_type_triangle_fan:
			if (sourceIndices.size() >= 3)
			{
				triangles.reserve((sourceIndices.size() - 2) * 3);
				for (std::size_t index = 2; index < sourceIndices.size(); ++index)
				{
					triangles.insert(triangles.end(), { sourceIndices[0], sourceIndices[index - 1], sourceIndices[index] });
				}
			}
			break;
		default:
			throw std::runtime_error("glTF primitive is not a triangle mesh.");
		}

		for (std::size_t index = 0; index < triangles.size(); index += 3)
		{
			std::swap(triangles[index + 1], triangles[index + 2]);
		}
		return triangles;
	}

	std::vector<Vertex> ReadVertices(const cgltf_primitive& primitive)
	{
		const cgltf_accessor* positions = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
		if (positions == nullptr || positions->count == 0 || positions->count > std::numeric_limits<std::uint32_t>::max())
		{
			throw std::runtime_error("glTF primitive is missing a valid POSITION attribute.");
		}

		const cgltf_accessor* normals = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
		const cgltf_accessor* texcoords = cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, 0);
		const cgltf_accessor* colors = cgltf_find_accessor(&primitive, cgltf_attribute_type_color, 0);
		const cgltf_accessor* tangents = cgltf_find_accessor(&primitive, cgltf_attribute_type_tangent, 0);
		if ((normals != nullptr && normals->count != positions->count)
			|| (texcoords != nullptr && texcoords->count != positions->count)
			|| (colors != nullptr && colors->count != positions->count)
			|| (tangents != nullptr && tangents->count != positions->count))
		{
			throw std::runtime_error("glTF vertex attributes have inconsistent element counts.");
		}

		const cgltf_size colorComponentCount = colors != nullptr ? cgltf_num_components(colors->type) : 0;
		if (colors != nullptr && colorComponentCount != 3 && colorComponentCount != 4)
		{
			throw std::runtime_error("glTF COLOR_0 must contain three or four components.");
		}
		if (tangents != nullptr && cgltf_num_components(tangents->type) != 4)
		{
			throw std::runtime_error("glTF TANGENT must contain four components.");
		}

		std::vector<Vertex> vertices;
		vertices.reserve(positions->count);
		for (cgltf_size index = 0; index < positions->count; ++index)
		{
			std::array<float, 4> position{};
			if (!cgltf_accessor_read_float(positions, index, position.data(), 3))
			{
				throw std::runtime_error("Failed to read glTF POSITION data.");
			}

			std::array<float, 4> normal{ 0.0f, 1.0f, 0.0f, 0.0f };
			if (normals != nullptr && !cgltf_accessor_read_float(normals, index, normal.data(), 3))
			{
				throw std::runtime_error("Failed to read glTF NORMAL data.");
			}

			std::array<float, 4> uv{};
			if (texcoords != nullptr && !cgltf_accessor_read_float(texcoords, index, uv.data(), 2))
			{
				throw std::runtime_error("Failed to read glTF TEXCOORD_0 data.");
			}

			std::array<float, 4> color{ 1.0f, 1.0f, 1.0f, 1.0f };
			if (colors != nullptr && !cgltf_accessor_read_float(colors, index, color.data(), colorComponentCount))
			{
				throw std::runtime_error("Failed to read glTF COLOR_0 data.");
			}

			std::array<float, 4> tangent{ 1.0f, 0.0f, 0.0f, 1.0f };
			if (tangents != nullptr && !cgltf_accessor_read_float(tangents, index, tangent.data(), 4))
			{
				throw std::runtime_error("Failed to read glTF TANGENT data.");
			}

			vertices.push_back({
				{ position[0], position[1], -position[2] },
				{ normal[0], normal[1], -normal[2] },
				{ uv[0], uv[1] },
				{ color[0], color[1], color[2], color[3] },
				{ tangent[0], tangent[1], -tangent[2], -tangent[3] }
			});
		}
		return vertices;
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> LoadEmbeddedTexture(
		ID3D11Device* device,
		const cgltf_texture* texture,
		TextureLoader::ColorSpace colorSpace,
		const char* textureRole)
	{
		if (texture == nullptr || texture->image == nullptr || texture->image->buffer_view == nullptr)
		{
			throw std::runtime_error(std::string("glTF ") + textureRole + " texture is not embedded in a buffer view.");
		}

		const cgltf_buffer_view& bufferView = *texture->image->buffer_view;
		if (bufferView.buffer == nullptr
			|| bufferView.buffer->data == nullptr
			|| bufferView.offset > bufferView.buffer->size
			|| bufferView.size > bufferView.buffer->size - bufferView.offset)
		{
			throw std::runtime_error(std::string("glTF ") + textureRole + " image buffer view is invalid.");
		}

		const auto* imageBytes = static_cast<const unsigned char*>(bufferView.buffer->data) + bufferView.offset;
		return TextureLoader::CreateFromMemory(device, imageBytes, bufferView.size, colorSpace);
	}
}

namespace
{
Model CreatePrimitiveModel(const std::string& primitivePath, ID3D11Device* device)
{
	Model model;
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	const auto appendFace = [&](const std::array<DirectX::XMFLOAT3, 4>& positions, const DirectX::XMFLOAT3& normal)
	{
		const std::uint32_t firstVertex = static_cast<std::uint32_t>(vertices.size());
		const std::array<DirectX::XMFLOAT2, 4> uvs{{ { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f } }};
		for (std::size_t index = 0; index < positions.size(); ++index)
		{
			vertices.push_back({ positions[index], normal, uvs[index] });
		}
		indices.insert(indices.end(), { firstVertex, firstVertex + 1, firstVertex + 2, firstVertex, firstVertex + 2, firstVertex + 3 });
	};

	if (primitivePath == "primitive:cube")
	{
		constexpr float h = 0.5f;
		appendFace({ DirectX::XMFLOAT3{ -h, -h, h }, { h, -h, h }, { h, h, h }, { -h, h, h } }, { 0.0f, 0.0f, 1.0f });
		appendFace({ DirectX::XMFLOAT3{ h, -h, -h }, { -h, -h, -h }, { -h, h, -h }, { h, h, -h } }, { 0.0f, 0.0f, -1.0f });
		appendFace({ DirectX::XMFLOAT3{ h, -h, h }, { h, -h, -h }, { h, h, -h }, { h, h, h } }, { 1.0f, 0.0f, 0.0f });
		appendFace({ DirectX::XMFLOAT3{ -h, -h, -h }, { -h, -h, h }, { -h, h, h }, { -h, h, -h } }, { -1.0f, 0.0f, 0.0f });
		appendFace({ DirectX::XMFLOAT3{ -h, h, -h }, { -h, h, h }, { h, h, h }, { h, h, -h } }, { 0.0f, 1.0f, 0.0f });
		appendFace({ DirectX::XMFLOAT3{ -h, -h, h }, { -h, -h, -h }, { h, -h, -h }, { h, -h, h } }, { 0.0f, -1.0f, 0.0f });
		model.boundsMin = { -h, -h, -h };
		model.boundsMax = { h, h, h };
	}
	else if (primitivePath == "primitive:plane")
	{
		appendFace({ DirectX::XMFLOAT3{ -1.0f, 0.0f, -1.0f }, { -1.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, -1.0f } }, { 0.0f, 1.0f, 0.0f });
		model.boundsMin = { -1.0f, 0.0f, -1.0f };
		model.boundsMax = { 1.0f, 0.0f, 1.0f };
	}
	else
	{
		throw std::invalid_argument("Unknown built-in primitive model path: " + primitivePath);
	}

	Mesh mesh;
	mesh.Init(device, vertices, indices);
	mesh.SetMaterialFactors({ 0.72f, 0.74f, 0.76f, 1.0f }, 0.0f, 0.85f);
	model.meshes.push_back(std::move(mesh));
	return model;
}
}

Model LoadModel(const std::filesystem::path& path, ID3D11Device* device)
{
	if (device != nullptr && (path == "primitive:cube" || path == "primitive:plane"))
	{
		return CreatePrimitiveModel(path.string(), device);
	}
	if (device == nullptr || path.empty())
	{
		throw std::invalid_argument("Model loading requires a device and a file path.");
	}

	cgltf_options options{};
	cgltf_data* rawData = nullptr;
	const std::string filePath = path.string();
	const cgltf_result parseResult = cgltf_parse_file(&options, filePath.c_str(), &rawData);
	std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(rawData, &cgltf_free);
	if (parseResult != cgltf_result_success)
	{
		throw std::runtime_error("Failed to parse glTF file: " + filePath + " (cgltf result " + std::to_string(parseResult) + ").");
	}

	const cgltf_result bufferResult = cgltf_load_buffers(&options, data.get(), filePath.c_str());
	if (bufferResult != cgltf_result_success)
	{
		throw std::runtime_error("Failed to load glTF buffers: " + filePath + " (cgltf result " + std::to_string(bufferResult) + ").");
	}

	Model model;
	bool hasBounds = false;
	for (cgltf_size meshIndex = 0; meshIndex < data->meshes_count; ++meshIndex)
	{
		const cgltf_mesh& sourceMesh = data->meshes[meshIndex];
		for (cgltf_size primitiveIndex = 0; primitiveIndex < sourceMesh.primitives_count; ++primitiveIndex)
		{
			const cgltf_primitive& primitive = sourceMesh.primitives[primitiveIndex];
			std::vector<Vertex> vertices = ReadVertices(primitive);
			std::vector<std::uint32_t> indices = BuildTriangleIndices(primitive, vertices.size());
			if (indices.empty())
			{
				continue;
			}

			for (const Vertex& vertex : vertices)
			{
				if (!hasBounds)
				{
					model.boundsMin = vertex.position;
					model.boundsMax = vertex.position;
					hasBounds = true;
					continue;
				}

				model.boundsMin.x = std::min(model.boundsMin.x, vertex.position.x);
				model.boundsMin.y = std::min(model.boundsMin.y, vertex.position.y);
				model.boundsMin.z = std::min(model.boundsMin.z, vertex.position.z);
				model.boundsMax.x = std::max(model.boundsMax.x, vertex.position.x);
				model.boundsMax.y = std::max(model.boundsMax.y, vertex.position.y);
				model.boundsMax.z = std::max(model.boundsMax.z, vertex.position.z);
			}

			Mesh mesh;
			mesh.Init(device, vertices, indices);
			const cgltf_material* material = primitive.material;
			if (material != nullptr)
			{
				if (material->has_pbr_metallic_roughness)
				{
					const cgltf_pbr_metallic_roughness& pbr = material->pbr_metallic_roughness;
					mesh.SetMaterialFactors(
						{ pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2], pbr.base_color_factor[3] },
						pbr.metallic_factor,
						pbr.roughness_factor);
					if (pbr.base_color_texture.texture != nullptr)
					{
						mesh.SetBaseColorTexture(LoadEmbeddedTexture(
							device,
							pbr.base_color_texture.texture,
							TextureLoader::ColorSpace::SRgb,
							"base color"));
					}
					if (pbr.metallic_roughness_texture.texture != nullptr)
					{
						mesh.SetMetallicRoughnessTexture(LoadEmbeddedTexture(
							device,
							pbr.metallic_roughness_texture.texture,
							TextureLoader::ColorSpace::Linear,
							"metallic-roughness"));
					}
				}
				if (material->normal_texture.texture != nullptr)
				{
					mesh.SetNormalTexture(LoadEmbeddedTexture(
						device,
						material->normal_texture.texture,
						TextureLoader::ColorSpace::Linear,
						"normal"));
				}
			}
			model.meshes.push_back(std::move(mesh));
		}
	}

	if (model.meshes.empty())
	{
		throw std::runtime_error("glTF file contains no triangle meshes: " + filePath);
	}
	return model;
}
