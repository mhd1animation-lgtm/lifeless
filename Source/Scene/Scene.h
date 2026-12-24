#pragma once

#include "Entity.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct ID3D11Device;
struct Model;

class Scene final
{
public:
	explicit Scene(ID3D11Device* device);

	std::shared_ptr<Model> LoadModel(const std::filesystem::path& path);
	Entity& AddEntity(Entity entity);
	Entity& AddEntity(std::string name, std::shared_ptr<Model> model, const Transform& transform = {});
	void ClearEntities() noexcept;
	void Clear() noexcept;

	std::vector<Entity>& GetEntities() noexcept;
	const std::vector<Entity>& GetEntities() const noexcept;

private:
	ID3D11Device* m_device = nullptr;
	std::vector<Entity> m_entities;
	std::unordered_map<std::string, std::shared_ptr<Model>> m_models;
};
