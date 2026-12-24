#pragma once

#include <DirectXMath.h>

class Camera;
class Input;
class PhysicsWorld;

class PlayerController final
{
public:
	static constexpr float EyeHeight = 1.65f;

	void Update(
		float deltaTime,
		const Input& input,
		const Camera& camera,
		PhysicsWorld& physicsWorld,
		float walkSpeed,
		float jumpVelocity) const;
	void SyncCamera(const PhysicsWorld& physicsWorld, Camera& camera) const;
};
