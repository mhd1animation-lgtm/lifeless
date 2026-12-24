#pragma once

#include "Transform.h"

#include <cstdint>
#include <memory>
#include <string>

struct Model;

struct Entity final
{
	std::string name;
	Transform transform;
	std::shared_ptr<Model> model;
	bool visible = true;
	bool castShadows = true;
	bool hasPhysics = false;
	bool isStatic = false;
	uint32_t physicsBodyId = 0xFFFFFFFFu;
	DirectX::XMFLOAT3 colliderHalfExtents{ 0.5f, 1.0f, 0.5f };
};
