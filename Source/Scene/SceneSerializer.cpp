#include "SceneSerializer.h"

#include "../Core/Logger.h"
#include "../Physics/PhysicsWorld.h"
#include "Entity.h"
#include "Scene.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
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

Json ToJson(const DirectX::XMFLOAT4& value)
{
	return Json::array({ value.x, value.y, value.z, value.w });
}

DirectX::XMFLOAT3 ReadFloat3(const Json& value, const char* fieldName)
{
	if (!value.is_array() || value.size() != 3)
	{
		throw std::runtime_error(std::string("Expected a three-component array for '") + fieldName + "'.");
	}

	DirectX::XMFLOAT3 result{
		value.at(0).get<float>(),
		value.at(1).get<float>(),
		value.at(2).get<float>()};
	if (!std::isfinite(result.x) || !std::isfinite(result.y) || !std::isfinite(result.z))
	{
		throw std::runtime_error(std::string("Non-finite value in '") + fieldName + "'.");
	}
	return result;
}

DirectX::XMFLOAT4 ReadFloat4(const Json& value, const char* fieldName)
{
	if (!value.is_array() || value.size() != 4)
	{
		throw std::runtime_error(std::string("Expected a four-component array for '") + fieldName + "'.");
	}

	DirectX::XMFLOAT4 result{
		value.at(0).get<float>(),
		value.at(1).get<float>(),
		value.at(2).get<float>(),
		value.at(3).get<float>()};
	if (!std::isfinite(result.x) || !std::isfinite(result.y)
		|| !std::isfinite(result.z) || !std::isfinite(result.w))
	{
		throw std::runtime_error(std::string("Non-finite value in '") + fieldName + "'.");
	}
	return result;
}

DirectX::XMFLOAT3 ReadOptionalFloat3(const Json& object, const char* key, DirectX::XMFLOAT3 fallback)
{
	const auto value = object.find(key);
	return value == object.end() ? fallback : ReadFloat3(*value, key);
}

DirectX::XMFLOAT4 ReadOptionalFloat4(const Json& object, const char* key, DirectX::XMFLOAT4 fallback)
{
	const auto value = object.find(key);
	return value == object.end() ? fallback : ReadFloat4(*value, key);
}

float ReadOptionalFloat(const Json& object, const char* key, float fallback)
{
	const auto value = object.find(key);
	if (value == object.end())
	{
		return fallback;
	}
	if (!value->is_number())
	{
		throw std::runtime_error(std::string("Invalid numeric field '") + key + "'.");
	}
	const float result = value->get<float>();
	if (!std::isfinite(result))
	{
		throw std::runtime_error(std::string("Non-finite value for '") + key + "'.");
	}
	return result;
}

bool ReadOptionalBool(const Json& object, const char* key, bool fallback)
{
	const auto value = object.find(key);
	if (value == object.end())
	{
		return fallback;
	}
	if (!value->is_boolean())
	{
		throw std::runtime_error(std::string("Invalid boolean field '") + key + "'.");
	}
	return value->get<bool>();
}

std::string ReadRequiredString(const Json& object, const char* key)
{
	const auto value = object.find(key);
	if (value == object.end() || !value->is_string())
	{
		throw std::runtime_error(std::string("Missing or invalid string field '") + key + "'.");
	}
	return value->get<std::string>();
}

Json SerializeEntity(const Entity& entity)
{
	return {
		{"name", entity.name},
		{"modelPath", entity.modelPath},
		{"type", std::string(EntityTypeToString(entity.type))},
		{"hasVisual", entity.hasVisual},
		{"triggerAction", entity.triggerAction},
		{"triggerSize", ToJson(entity.triggerSize)},
		{"health", entity.health},
		{"damage", entity.damage},
		{"moveSpeed", entity.moveSpeed},
		{"visible", entity.visible},
		{"castShadows", entity.castShadows},
		{"position", ToJson(entity.transform.position)},
		{"rotation", ToJson(entity.transform.rotation)},
		{"scale", ToJson(entity.transform.scale)},
		{"hasPhysics", entity.hasPhysics},
		{"isStatic", entity.isStatic},
		{"colliderHalfExtents", ToJson(entity.colliderHalfExtents)},
		{"colliderOffset", ToJson(entity.colliderOffset)}};
}

Entity DeserializeEntity(const Json& data, Scene& scene)
{
	Entity entity;
	entity.name = ReadRequiredString(data, "name");
	entity.modelPath = data.value("modelPath", std::string{});

	const Json emptyObject = Json::object();
	const auto legacyPhysics = data.find("physics");
	const Json& physicsData = legacyPhysics != data.end() && legacyPhysics->is_object()
		? *legacyPhysics : emptyObject;
	const auto legacyTransform = data.find("transform");
	const Json& transformData = legacyTransform != data.end() && legacyTransform->is_object()
		? *legacyTransform : data;
	const bool savedHasPhysics = ReadOptionalBool(
		data, "hasPhysics", ReadOptionalBool(physicsData, "hasPhysics", false));
	const bool savedIsStatic = ReadOptionalBool(
		data, "isStatic", ReadOptionalBool(physicsData, "isStatic", false));
	if (data.contains("type") && data["type"].is_string())
	{
		const std::string typeName = data["type"].get<std::string>();
		if (!TryEntityTypeFromString(typeName, entity.type))
		{
			entity.type = savedHasPhysics
				? (savedIsStatic ? EntityType::StaticProp : EntityType::DynamicProp)
				: EntityType::StaticProp;
			LOG_WARN("Entity '{}' has an unknown type '{}'; inferred a compatible type.", entity.name, typeName);
		}
	}
	else
	{
		entity.type = savedHasPhysics
			? (savedIsStatic ? EntityType::StaticProp : EntityType::DynamicProp)
			: EntityType::StaticProp;
		if (!data.contains("type"))
		{
			LOG_WARN("Entity '{}' is missing type; inferred '{}'.", entity.name, EntityTypeToString(entity.type));
		}
	}
	entity.hasVisual = data.value("hasVisual", entity.type != EntityType::TriggerBox);
	entity.triggerAction = data.value("triggerAction", std::string("None"));
	entity.triggerSize = ReadOptionalFloat3(data, "triggerSize", entity.triggerSize);
	entity.health = ReadOptionalFloat(data, "health", entity.health);
	entity.damage = ReadOptionalFloat(data, "damage", entity.damage);
	entity.moveSpeed = ReadOptionalFloat(data, "moveSpeed", entity.moveSpeed);

	const auto position = transformData.find("position");
	const auto rotation = transformData.find("rotation");
	const auto scale = transformData.find("scale");
	if (position != transformData.end())
	{
		entity.transform.position = ReadFloat3(*position, "position");
	}
	else
	{
		entity.transform.position = { 0.0f, 0.0f, 0.0f };
		LOG_WARN("Entity '{}' is missing position; using (0, 0, 0).", entity.name);
	}
	if (rotation != transformData.end())
	{
		entity.transform.rotation = ReadFloat3(*rotation, "rotation");
	}
	else
	{
		entity.transform.rotation = { 0.0f, 0.0f, 0.0f };
		LOG_WARN("Entity '{}' is missing rotation; using (0, 0, 0).", entity.name);
	}
	if (scale != transformData.end())
	{
		entity.transform.scale = ReadFloat3(*scale, "scale");
	}
	else
	{
		entity.transform.scale = { 1.0f, 1.0f, 1.0f };
		LOG_WARN("Entity '{}' is missing scale; using (1, 1, 1).", entity.name);
	}
	entity.visible = data.value("visible", true);
	if (!data.contains("visible"))
	{
		LOG_WARN("Entity '{}' is missing visible; using true.", entity.name);
	}
	entity.castShadows = data.value("castShadows", true);
	if (!data.contains("castShadows"))
	{
		LOG_WARN("Entity '{}' is missing castShadows; using true.", entity.name);
	}
	entity.hasPhysics = ReadOptionalBool(data, "hasPhysics", savedHasPhysics);
	if (!data.contains("hasPhysics") && !physicsData.contains("hasPhysics"))
	{
		entity.hasPhysics = entity.type == EntityType::TriggerBox;
		LOG_WARN("Entity '{}' is missing hasPhysics; using {}.", entity.name, entity.hasPhysics);
	}
	entity.isStatic = ReadOptionalBool(
		data, "isStatic", ReadOptionalBool(physicsData, "isStatic", entity.type == EntityType::StaticProp || entity.type == EntityType::TriggerBox));
	if (!data.contains("isStatic") && !physicsData.contains("isStatic"))
	{
		LOG_WARN("Entity '{}' is missing isStatic; using {}.", entity.name, entity.isStatic);
	}

	entity.colliderHalfExtents = ReadOptionalFloat3(
		data, "colliderHalfExtents", ReadOptionalFloat3(physicsData, "colliderHalfExtents", entity.colliderHalfExtents));
	if (!data.contains("colliderHalfExtents") && !physicsData.contains("colliderHalfExtents"))
	{
		LOG_WARN("Entity '{}' is missing colliderHalfExtents; using (0.5, 1, 0.5).", entity.name);
	}
	entity.colliderOffset = ReadOptionalFloat3(
		data, "colliderOffset", ReadOptionalFloat3(physicsData, "colliderOffset", entity.colliderOffset));
	if (!data.contains("colliderOffset") && !physicsData.contains("colliderOffset"))
	{
		LOG_WARN("Entity '{}' is missing colliderOffset; using (0, 1, 0).", entity.name);
	}
	if (entity.hasPhysics && (entity.colliderHalfExtents.x <= 0.0f
		|| entity.colliderHalfExtents.y <= 0.0f
		|| entity.colliderHalfExtents.z <= 0.0f))
	{
		throw std::runtime_error("Physics collider half extents must be positive.");
	}

	if (entity.type == EntityType::TriggerBox)
	{
		entity.hasPhysics = true;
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
bool SaveScene(const Scene& scene, const std::string& filePath, const SceneSettings& settings)
{
	try
	{
		Json document;
		document["version"] = 3;
		document["lighting"] = {
			{"lightDirection", ToJson(settings.lightDirection)},
			{"lightColor", ToJson(settings.lightColor)},
			{"lightIntensity", settings.lightIntensity},
			{"ambientIntensity", settings.ambientIntensity},
			{"iblIntensity", settings.iblIntensity},
			{"enableShadows", settings.enableShadows},
			{"shadowBias", settings.shadowBias},
			{"shadowDistance", settings.shadowDistance},
			{"enableSkybox", settings.enableSkybox},
			{"useNormalMap", settings.useNormalMap}};
		document["player"] = {
			{"playerSpawn", ToJson(settings.playerSpawn)},
			{"gravity", settings.gravity},
			{"eyeHeight", settings.eyeHeight},
			{"interactDistance", settings.interactDistance},
			{"impulseStrength", settings.impulseStrength}};
		document["audio"] = {
			{"masterVolume", settings.masterVolume},
			{"mute", settings.mute}};
		document["simulation"] = {
			{"simulatePhysics", settings.simulatePhysics},
			{"clearColor", ToJson(settings.clearColor)}};

		// Keep these top-level fields for compatibility with the first serializer format.
		document["playerSpawn"] = ToJson(settings.playerSpawn);
		document["lightDirection"] = ToJson(settings.lightDirection);

		document["entities"] = Json::array();
		for (const Entity& entity : scene.GetEntities())
		{
			document["entities"].push_back(SerializeEntity(entity));
		}

		const std::filesystem::path path(filePath);
		if (!path.parent_path().empty())
		{
			std::error_code directoryError;
			std::filesystem::create_directories(path.parent_path(), directoryError);
			if (directoryError)
			{
				LOG_ERROR("Failed to create scene directory '{}': {}", path.parent_path().string(), directoryError.message());
				return false;
			}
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
		LOG_ERROR("Failed to save scene to '{}': {}", filePath, exception.what());
		return false;
	}
}

bool LoadScene(Scene& scene, PhysicsWorld& physicsWorld, const std::string& filePath, SceneSettings& settings)
{
	try
	{
		const std::filesystem::path path(filePath);
		std::ifstream file(path);
		if (!file)
		{
			LOG_ERROR("Failed to open scene file '{}' for reading.", path.string());
			return false;
		}

		Json document;
		try
		{
			file >> document;
		}
		catch (const Json::parse_error& exception)
		{
			LOG_ERROR("Failed to parse scene file '{}': {}", path.string(), exception.what());
			return false;
		}
		if (!document.is_object())
		{
			throw std::runtime_error("Scene JSON root must be an object.");
		}

		const auto entitiesData = document.find("entities");
		if (entitiesData == document.end() || !entitiesData->is_array())
		{
			throw std::runtime_error("Scene JSON must contain an entities array.");
		}

		const Json emptyObject = Json::object();
		const Json& lighting = document.contains("lighting") && document["lighting"].is_object()
			? document["lighting"] : emptyObject;
		const Json& player = document.contains("player") && document["player"].is_object()
			? document["player"] : emptyObject;
		const Json& audio = document.contains("audio") && document["audio"].is_object()
			? document["audio"] : emptyObject;
		const Json& simulation = document.contains("simulation") && document["simulation"].is_object()
			? document["simulation"] : emptyObject;

		settings.lightDirection = ReadOptionalFloat3(lighting, "lightDirection", settings.lightDirection);
		settings.lightColor = ReadOptionalFloat3(lighting, "lightColor", settings.lightColor);
		settings.lightIntensity = ReadOptionalFloat(lighting, "lightIntensity", settings.lightIntensity);
		settings.ambientIntensity = ReadOptionalFloat(lighting, "ambientIntensity", settings.ambientIntensity);
		settings.iblIntensity = ReadOptionalFloat(lighting, "iblIntensity", settings.iblIntensity);
		settings.enableShadows = ReadOptionalBool(lighting, "enableShadows", settings.enableShadows);
		settings.shadowBias = ReadOptionalFloat(lighting, "shadowBias", settings.shadowBias);
		settings.shadowDistance = ReadOptionalFloat(lighting, "shadowDistance", settings.shadowDistance);
		settings.enableSkybox = ReadOptionalBool(lighting, "enableSkybox", settings.enableSkybox);
		settings.useNormalMap = ReadOptionalBool(lighting, "useNormalMap", settings.useNormalMap);

		settings.playerSpawn = ReadOptionalFloat3(player, "playerSpawn", settings.playerSpawn);
		settings.gravity = ReadOptionalFloat(player, "gravity", settings.gravity);
		settings.eyeHeight = ReadOptionalFloat(player, "eyeHeight", settings.eyeHeight);
		settings.interactDistance = ReadOptionalFloat(player, "interactDistance", settings.interactDistance);
		settings.impulseStrength = ReadOptionalFloat(player, "impulseStrength", settings.impulseStrength);
		settings.masterVolume = ReadOptionalFloat(audio, "masterVolume", settings.masterVolume);
		settings.mute = ReadOptionalBool(audio, "mute", settings.mute);
		settings.simulatePhysics = ReadOptionalBool(simulation, "simulatePhysics", settings.simulatePhysics);
		settings.clearColor = ReadOptionalFloat4(simulation, "clearColor", settings.clearColor);

		// Backward compatibility for the original top-level/lighting/player format.
		if (document.contains("lightDirection"))
		{
			settings.lightDirection = ReadFloat3(document["lightDirection"], "lightDirection");
		}
		if (document.contains("lighting") && document["lighting"].is_object())
		{
			const Json& legacyLighting = document["lighting"];
			if (legacyLighting.contains("lightDirection"))
			{
				settings.lightDirection = ReadOptionalFloat3(legacyLighting, "lightDirection", settings.lightDirection);
			}
		}
		if (document.contains("playerSpawn"))
		{
			settings.playerSpawn = ReadFloat3(document["playerSpawn"], "playerSpawn");
		}
		if (player.contains("position"))
		{
			settings.playerSpawn = ReadOptionalFloat3(player, "position", settings.playerSpawn);
		}

		std::vector<Entity> loadedEntities;
		loadedEntities.reserve(entitiesData->size());
		for (const Json& entityData : *entitiesData)
		{
			if (!entityData.is_object())
			{
				throw std::runtime_error("Each entity entry must be a JSON object.");
			}
			loadedEntities.push_back(DeserializeEntity(entityData, scene));
		}

		for (Entity& entity : scene.GetEntities())
		{
			if (entity.hasPhysics && entity.physicsBodyId != 0xFFFFFFFFu)
			{
				physicsWorld.RemoveBody(entity.physicsBodyId);
			}
		}

		scene.Clear();
		for (Entity& entity : loadedEntities)
		{
			if (entity.hasPhysics)
			{
				switch (entity.type)
				{
				case EntityType::StaticProp:
					entity.physicsBodyId = physicsWorld.CreateStaticBox(
						entity.GetPhysicsBodyPosition(), entity.colliderHalfExtents, entity.transform.rotation);
					break;
				case EntityType::DynamicProp:
				case EntityType::Enemy:
					entity.physicsBodyId = physicsWorld.CreateDynamicBox(
						entity.GetPhysicsBodyPosition(), entity.colliderHalfExtents, 1.0f, entity.transform.rotation);
					break;
				case EntityType::TriggerBox:
					entity.physicsBodyId = physicsWorld.CreateTriggerBox(
						entity.transform.position, entity.triggerSize, entity.transform.rotation,
						entity.name, entity.triggerAction);
					break;
				}
				if (entity.physicsBodyId == 0xFFFFFFFFu)
				{
					throw std::runtime_error("Failed to create a physics body for entity '" + entity.name + "'.");
				}
			}
			scene.AddEntity(std::move(entity));
		}

		LOG_SUCCESS("Scene loaded from {} ({} entities)", path.string(), scene.GetEntities().size());
		return true;
	}
	catch (const std::exception& exception)
	{
		LOG_ERROR("Failed to load scene from '{}': {}", filePath, exception.what());
		return false;
	}
}
}
