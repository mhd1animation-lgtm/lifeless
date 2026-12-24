#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/CharacterBase.h>

#include <DirectXMath.h>

#include <memory>

class AudioEngine;
class Camera;
class PhysicsWorld;

enum class ControlMode
{
	FreeFly,
	FPS
};

class PlayerController final
{
public:
	struct Settings final
	{
		float capsuleHeight = 1.8f;
		float capsuleRadius = 0.35f;
		float eyeHeight = 1.65f;
		float walkSpeed = 5.0f;
		float sprintSpeed = 9.0f;
		float jumpVelocity = 5.5f;
		float gravity = -18.0f;
		float maxSlopeAngle = 45.0f;
		float stepUpHeight = 0.4f;
	};

	explicit PlayerController(PhysicsWorld& physicsWorld, AudioEngine& audioEngine);
	~PlayerController();

	PlayerController(const PlayerController&) = delete;
	PlayerController& operator=(const PlayerController&) = delete;

	void Update(float deltaTime, Camera& camera, bool forward, bool backward, bool left, bool right, bool sprint, bool jump);
	void SyncCamera(Camera& camera) const;
	bool SetPosition(const DirectX::XMFLOAT3& position);
	DirectX::XMFLOAT3 GetPosition() const;
	bool IsGrounded() const noexcept;
	JPH::CharacterBase::EGroundState GetGroundState() const noexcept;
	Settings& GetSettings() noexcept;
	const Settings& GetSettings() const noexcept;

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
	Settings m_settings;
	float m_verticalVelocity = 0.0f;
	float m_footstepTimer = 0.0f;
	bool m_previousGrounded = false;
	bool m_groundStateInitialized = false;
};
