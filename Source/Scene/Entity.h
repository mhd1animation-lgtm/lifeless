#pragma once

#include "Transform.h"

#include <cstdint>
#include <memory>
#include <string>

struct Model;

struct Entity final
{
	std::string name;
	std::string modelPath;
	Transform transform;
	std::shared_ptr<Model> model;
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
