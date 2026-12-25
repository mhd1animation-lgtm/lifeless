#include "Scene.h"

#include "../Assets/ModelLoader.h"

#include <stdexcept>
#include <utility>

Scene::Scene(ID3D11Device* device)
	: m_device(device)
{
	if (m_device == nullptr)
	{
		throw std::invalid_argument("Scene initialization requires a Direct3D device.");
	}
}

std::shared_ptr<Model> Scene::LoadModel(const std::filesystem::path& path)
{
	if (path.empty())
	{
		throw std::invalid_argument("Model loading requires a file path.");
	}

	const std::string key = path.lexically_normal().string();
	const auto loadedModel = m_models.find(key);
	if (loadedModel != m_models.end())
	{
		return loadedModel->second;
	}

	std::shared_ptr<Model> model = std::make_shared<Model>(::LoadModel(path, m_device));
	m_models.emplace(key, model);
	return model;
}

Entity& Scene::AddEntity(Entity entity)
{
	if (entity.model && entity.modelPath.empty())
	{
		for (const auto& [path, model] : m_models)
		{
			if (model == entity.model)
			{
				entity.modelPath = path;
				break;
			}
		}
	}
	m_entities.push_back(std::move(entity));
	return m_entities.back();
}

Entity& Scene::AddEntity(std::string name, std::shared_ptr<Model> model, const Transform& transform)
{
	Entity entity;
	entity.name = std::move(name);
	entity.modelPath.clear();
	entity.model = std::move(model);
	entity.transform = transform;
	return AddEntity(std::move(entity));
}

void Scene::ClearEntities() noexcept
{
	m_entities.clear();
}

void Scene::Clear() noexcept
{
	ClearEntities();
}

std::vector<Entity>& Scene::GetEntities() noexcept
{
	return m_entities;
}

const std::vector<Entity>& Scene::GetEntities() const noexcept
{
	return m_entities;
}
