#pragma once

#include "Transform.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

struct Model;

struct Entity;

enum class EntityType
{
	StaticProp,
	DynamicProp,
	Enemy,
	TriggerBox
};

inline std::string_view EntityTypeToString(EntityType type) noexcept
{
	switch (type)
	{
	case EntityType::StaticProp: return "StaticProp";
	case EntityType::DynamicProp: return "DynamicProp";
	case EntityType::Enemy: return "Enemy";
	case EntityType::TriggerBox: return "TriggerBox";
	default: return "StaticProp";
	}
}

inline bool TryEntityTypeFromString(std::string_view value, EntityType& outType) noexcept
{
	if (value == "StaticProp") outType = EntityType::StaticProp;
	else if (value == "DynamicProp") outType = EntityType::DynamicProp;
	else if (value == "Enemy") outType = EntityType::Enemy;
	else if (value == "TriggerBox") outType = EntityType::TriggerBox;
	else return false;
	return true;
}

struct Entity final
{
	std::string name;
	std::string modelPath = "primitive:cube";
	Transform transform;
	std::shared_ptr<Model> model;
	EntityType type = EntityType::StaticProp;
	bool hasVisual = true;
	std::string triggerAction = "None";
	DirectX::XMFLOAT3 triggerSize{ 2.0f, 2.0f, 2.0f };
	float health = 100.0f;
	float damage = 10.0f;
	float moveSpeed = 2.0f;
	bool visible = true;
	bool castShadows = true;
	bool hasPhysics = false;
	bool isStatic = false;
	uint32_t physicsBodyId = 0xFFFFFFFFu;
	DirectX::XMFLOAT3 colliderHalfExtents{ 0.5f, 1.0f, 0.5f };
	DirectX::XMFLOAT3 colliderOffset{ 0.0f, 1.0f, 0.0f };

	DirectX::XMFLOAT3 GetPhysicsBodyPosition() const
	{
		const DirectX::XMVECTOR rotation = DirectX::XMQuaternionRotationRollPitchYaw(
			DirectX::XMConvertToRadians(transform.rotation.x),
			DirectX::XMConvertToRadians(transform.rotation.y),
			DirectX::XMConvertToRadians(transform.rotation.z));
		DirectX::XMFLOAT3 worldOffset{};
		DirectX::XMStoreFloat3(
			&worldOffset,
			DirectX::XMVector3Rotate(DirectX::XMLoadFloat3(&colliderOffset), rotation));
		return {
			transform.position.x + worldOffset.x,
			transform.position.y + worldOffset.y,
			transform.position.z + worldOffset.z};
	}

	void SetTransformFromPhysicsBody(
		const DirectX::XMFLOAT3& bodyPosition,
		const DirectX::XMFLOAT3& bodyRotation)
	{
		transform.rotation = bodyRotation;
		const DirectX::XMVECTOR rotation = DirectX::XMQuaternionRotationRollPitchYaw(
			DirectX::XMConvertToRadians(transform.rotation.x),
			DirectX::XMConvertToRadians(transform.rotation.y),
			DirectX::XMConvertToRadians(transform.rotation.z));
		DirectX::XMFLOAT3 worldOffset{};
		DirectX::XMStoreFloat3(
			&worldOffset,
			DirectX::XMVector3Rotate(DirectX::XMLoadFloat3(&colliderOffset), rotation));
		transform.position = {
			bodyPosition.x - worldOffset.x,
			bodyPosition.y - worldOffset.y,
			bodyPosition.z - worldOffset.z};
	}
};

inline void SetEntityType(Entity& entity, EntityType type)
{
	entity.type = type;
	entity.hasVisual = type != EntityType::TriggerBox;
	entity.hasPhysics = true;
	entity.isStatic = type == EntityType::StaticProp || type == EntityType::TriggerBox;
	if (type == EntityType::StaticProp || type == EntityType::TriggerBox)
	{
		entity.colliderOffset = {};
	}
}
