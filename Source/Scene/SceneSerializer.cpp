#include "SceneSerializer.h"

#include "../Core/Logger.h"
#include "../Physics/PhysicsWorld.h"
#include "../Player/PlayerController.h"
#include "Scene.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	using Json = nlohmann::json;

	Json ToJson(const DirectX::XMFLOAT3& value)
	{
		return Json::array({ value.x, value.y, value.z });
	}

	DirectX::XMFLOAT3 ReadFloat3(const Json& value, const char* fieldName)
	{
		if (!value.is_array() || value.size() != 3)
		{
			throw std::runtime_error(std::string("Expected a three-component array for '") + fieldName + "'.");
		}

		const DirectX::XMFLOAT3 result{
			value[0].get<float>(),
			value[1].get<float>(),
			value[2].get<float>()};
		if (!std::isfinite(result.x) || !std::isfinite(result.y) || !std::isfinite(result.z))
		{
			throw std::runtime_error(std::string("Non-finite value in '") + fieldName + "'.");
		}
		return result;
	}

	float ReadFiniteFloat(const Json& object, const char* key, float defaultValue)
	{
		const auto value = object.find(key);
		if (value == object.end())
		{
			return defaultValue;
		}

		const float result = value->get<float>();
		if (!std::isfinite(result))
		{
			throw std::runtime_error(std::string("Non-finite value for '") + key + "'.");
		}
		return result;
	}

	Json SerializeEntity(const Entity& entity)
	{
		return {
			{"name", entity.name},
			{"modelPath", entity.modelPath},
			{"transform", {
				{"position", ToJson(entity.transform.position)},
				{"rotation", ToJson(entity.transform.rotation)},
				{"scale", ToJson(entity.transform.scale)}}},
			{"visible", entity.visible},
			{"castShadows", entity.castShadows},
			{"physics", {
				{"hasPhysics", entity.hasPhysics},
				{"isStatic", entity.isStatic},
				{"colliderHalfExtents", ToJson(entity.colliderHalfExtents)},
				{"colliderOffset", ToJson(entity.colliderOffset)}}}};
	}

	Entity DeserializeEntity(const Json& value, Scene& scene)
	{
		Entity entity;
		entity.name = value.at("name").get<std::string>();
		entity.modelPath = value.at("modelPath").get<std::string>();
		const Json& transform = value.at("transform");
		entity.transform.position = ReadFloat3(transform.at("position"), "transform.position");
		entity.transform.rotation = ReadFloat3(transform.at("rotation"), "transform.rotation");
		entity.transform.scale = ReadFloat3(transform.at("scale"), "transform.scale");
		entity.visible = value.at("visible").get<bool>();
		entity.castShadows = value.at("castShadows").get<bool>();

		const Json& physics = value.at("physics");
		entity.hasPhysics = physics.at("hasPhysics").get<bool>();
		entity.isStatic = physics.at("isStatic").get<bool>();
		entity.colliderHalfExtents = ReadFloat3(physics.at("colliderHalfExtents"), "physics.colliderHalfExtents");
		entity.colliderOffset = ReadFloat3(physics.at("colliderOffset"), "physics.colliderOffset");
		if (entity.hasPhysics && (entity.colliderHalfExtents.x <= 0.0f
			|| entity.colliderHalfExtents.y <= 0.0f || entity.colliderHalfExtents.z <= 0.0f))
		{
			throw std::runtime_error("Physics collider half extents must be positive.");
		}

		if (!entity.modelPath.empty())
		{
			entity.model = scene.LoadModel(entity.modelPath);
		}
		return entity;
	}
}

namespace SceneSerializer
{
	bool Save(
		const Scene& scene,
		const DebugUI::SceneSettings& settings,
		const PlayerController& playerController,
		const std::filesystem::path& path)
	{
		try
		{
			Json document;
			document["version"] = 1;
			document["entities"] = Json::array();
			for (const Entity& entity : scene.GetEntities())
			{
				document["entities"].push_back(SerializeEntity(entity));
			}
			document["lighting"] = {
				{"lightDirection", { settings.lightDirection[0], settings.lightDirection[1], settings.lightDirection[2] }},
				{"lightColor", { settings.lightColor[0], settings.lightColor[1], settings.lightColor[2] }},
				{"lightIntensity", settings.lightIntensity},
				{"ambientIntensity", settings.ambientIntensity},
				{"iblIntensity", settings.iblIntensity},
				{"shadowBias", settings.shadowBias},
				{"shadowDistance", settings.shadowDistance},
				{"enableSkybox", settings.enableSkybox},
				{"enableShadows", settings.enableShadows}};
			document["player"] = { {"position", ToJson(playerController.GetPosition())} };

			if (!path.parent_path().empty())
			{
				std::filesystem::create_directories(path.parent_path());
			}
			std::ofstream file(path);
			if (!file)
			{
				LOG_ERROR("Failed to open scene file '{}' for writing.", path.string());
				return false;
			}
			file << document.dump(4) << '\n';
			if (!file)
			{
				LOG_ERROR("Failed to write scene file '{}'.", path.string());
				return false;
			}

			LOG_SUCCESS("Scene saved to {} ({} entities)", path.string(), scene.GetEntities().size());
			return true;
		}
		catch (const std::exception& exception)
		{
			LOG_ERROR("Failed to save scene to '{}': {}", path.string(), exception.what());
			return false;
		}
	}

	bool Load(
		Scene& scene,
		PhysicsWorld& physicsWorld,
		DebugUI::SceneSettings& settings,
		PlayerController& playerController,
		const std::filesystem::path& path)
	{
		try
		{
			std::ifstream file(path);
			if (!file)
			{
				LOG_ERROR("Failed to open scene file '{}' for reading.", path.string());
				return false;
			}

			const Json document = Json::parse(file);
			if (!document.is_object() || !document.at("entities").is_array())
			{
				throw std::runtime_error("Scene JSON must contain an entities array.");
			}

			std::vector<Entity> loadedEntities;
			loadedEntities.reserve(document.at("entities").size());
			for (const Json& entityData : document.at("entities"))
			{
				loadedEntities.push_back(DeserializeEntity(entityData, scene));
			}

			DebugUI::SceneSettings loadedSettings = settings;
			if (document.contains("lighting"))
			{
				const Json& lighting = document.at("lighting");
				const DirectX::XMFLOAT3 lightDirection = ReadFloat3(lighting.at("lightDirection"), "lighting.lightDirection");
				const DirectX::XMFLOAT3 lightColor = ReadFloat3(lighting.at("lightColor"), "lighting.lightColor");
				loadedSettings.lightDirection[0] = lightDirection.x;
				loadedSettings.lightDirection[1] = lightDirection.y;
				loadedSettings.lightDirection[2] = lightDirection.z;
				loadedSettings.lightColor[0] = lightColor.x;
				loadedSettings.lightColor[1] = lightColor.y;
				loadedSettings.lightColor[2] = lightColor.z;
				loadedSettings.lightIntensity = ReadFiniteFloat(lighting, "lightIntensity", loadedSettings.lightIntensity);
				loadedSettings.ambientIntensity = ReadFiniteFloat(lighting, "ambientIntensity", loadedSettings.ambientIntensity);
				loadedSettings.iblIntensity = ReadFiniteFloat(lighting, "iblIntensity", loadedSettings.iblIntensity);
				loadedSettings.shadowBias = ReadFiniteFloat(lighting, "shadowBias", loadedSettings.shadowBias);
				loadedSettings.shadowDistance = std::clamp(
					ReadFiniteFloat(lighting, "shadowDistance", loadedSettings.shadowDistance),
					15.0f,
					50.0f);
				loadedSettings.enableSkybox = lighting.value("enableSkybox", loadedSettings.enableSkybox);
				loadedSettings.enableShadows = lighting.value("enableShadows", loadedSettings.enableShadows);
			}

			bool hasPlayerPosition = false;
			DirectX::XMFLOAT3 playerPosition{};
			if (document.contains("player") && document.at("player").contains("position"))
			{
				playerPosition = ReadFloat3(document.at("player").at("position"), "player.position");
				hasPlayerPosition = true;
			}

			std::vector<uint32_t> createdBodyIds;
			for (Entity& entity : loadedEntities)
			{
				if (!entity.hasPhysics)
				{
					continue;
				}
				entity.physicsBodyId = entity.isStatic
					? physicsWorld.CreateStaticBox(
						entity.GetPhysicsBodyPosition(), entity.colliderHalfExtents, entity.transform.rotation)
					: physicsWorld.CreateDynamicBox(
						entity.GetPhysicsBodyPosition(), entity.colliderHalfExtents, 1.0f, entity.transform.rotation);
				if (entity.physicsBodyId == 0xFFFFFFFFu)
				{
					for (const uint32_t bodyId : createdBodyIds)
					{
						physicsWorld.RemoveBody(bodyId);
					}
					LOG_ERROR("Failed to create a physics body for entity '{}' while loading scene from '{}'.", entity.name, path.string());
					return false;
				}
				createdBodyIds.push_back(entity.physicsBodyId);
			}

			for (const Entity& entity : scene.GetEntities())
			{
				if (entity.hasPhysics)
				{
					physicsWorld.RemoveBody(entity.physicsBodyId);
				}
			}
			scene.ClearEntities();
			for (Entity& entity : loadedEntities)
			{
				scene.AddEntity(std::move(entity));
			}
			settings = loadedSettings;
			if (hasPlayerPosition && !playerController.SetPosition(playerPosition))
			{
				LOG_ERROR("Scene loaded, but the saved player position could not be restored.");
				return false;
			}

			LOG_SUCCESS("Scene loaded from {} ({} entities)", path.string(), scene.GetEntities().size());
			return true;
		}
		catch (const std::exception& exception)
		{
			LOG_ERROR("Failed to load scene from '{}': {}", path.string(), exception.what());
			return false;
		}
	}
}
