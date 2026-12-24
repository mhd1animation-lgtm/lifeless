#include "PlayerController.h"

#include "../Core/Input.h"
#include "../Physics/PhysicsWorld.h"
#include "../Renderer/Camera.h"

#include <algorithm>
#include <cmath>

namespace
{
bool IsShiftDown(const Input& input) noexcept
{
	return input.IsKeyDown(VK_SHIFT)
		|| input.IsKeyDown(VK_LSHIFT)
		|| input.IsKeyDown(VK_RSHIFT);
}
}

void PlayerController::Update(
	float deltaTime,
	const Input& input,
	const Camera& camera,
	PhysicsWorld& physicsWorld,
	float walkSpeed,
	float jumpVelocity) const
{
	const float yaw = camera.GetYawRadians();
	const DirectX::XMFLOAT3 forward{ std::sin(yaw), 0.0f, std::cos(yaw) };
	const DirectX::XMFLOAT3 right{ std::cos(yaw), 0.0f, -std::sin(yaw) };
	DirectX::XMFLOAT3 moveInput{};

	if (input.IsKeyDown('W'))
	{
		moveInput.x += forward.x;
		moveInput.z += forward.z;
	}
	if (input.IsKeyDown('S'))
	{
		moveInput.x -= forward.x;
		moveInput.z -= forward.z;
	}
	if (input.IsKeyDown('D'))
	{
		moveInput.x += right.x;
		moveInput.z += right.z;
	}
	if (input.IsKeyDown('A'))
	{
		moveInput.x -= right.x;
		moveInput.z -= right.z;
	}

	const float moveLength = std::sqrt(moveInput.x * moveInput.x + moveInput.z * moveInput.z);
	if (moveLength > 0.0f)
	{
		const float speed = std::max(walkSpeed, 0.0f) * (IsShiftDown(input) ? 2.0f : 1.0f);
		const float moveScale = speed / moveLength;
		moveInput.x *= moveScale;
		moveInput.z *= moveScale;
	}

	physicsWorld.SetCharacterJumpVelocity(jumpVelocity);
	physicsWorld.UpdateCharacter(deltaTime, moveInput, input.IsKeyPressed(VK_SPACE));
}

void PlayerController::SyncCamera(const PhysicsWorld& physicsWorld, Camera& camera) const
{
	DirectX::XMFLOAT3 eyePosition = physicsWorld.GetCharacterPosition();
	eyePosition.y += EyeHeight;
	camera.SetPosition(eyePosition);
}
