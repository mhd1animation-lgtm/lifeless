#pragma once

#include "Transform.h"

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
};
