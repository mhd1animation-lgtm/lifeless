#pragma once

#include <DirectXMath.h>

#include <cstdint>
#include <memory>

namespace JPH
{
	class PhysicsSystem;
	class TempAllocator;
}

class PhysicsWorld final
{
public:
	PhysicsWorld();
	~PhysicsWorld() noexcept;

	PhysicsWorld(const PhysicsWorld&) = delete;
	PhysicsWorld& operator=(const PhysicsWorld&) = delete;

	void Step(float deltaTime);
	void Shutdown() noexcept;
	JPH::PhysicsSystem* GetPhysicsSystem() noexcept;
	JPH::TempAllocator* GetTempAllocator() noexcept;

	uint32_t CreateStaticBox(
		DirectX::XMFLOAT3 position,
		DirectX::XMFLOAT3 halfExtents);
	uint32_t CreateDynamicBox(
		DirectX::XMFLOAT3 position,
		DirectX::XMFLOAT3 halfExtents,
		float mass = 1.0f);
	bool CreateCharacter(DirectX::XMFLOAT3 startPos, float height = 1.8f, float radius = 0.35f);
	void UpdateCharacter(float deltaTime, DirectX::XMFLOAT3 moveInput, bool jumpRequested);
	DirectX::XMFLOAT3 GetCharacterPosition() const;
	bool IsCharacterGrounded() const;
	void SetCharacterJumpVelocity(float jumpVelocity) noexcept;

	bool GetBodyTransform(uint32_t bodyId, DirectX::XMFLOAT3& outPosition, DirectX::XMFLOAT3& outRotationDegrees) const;
	bool SetBodyTransform(uint32_t bodyId, const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& rotationDegrees);
	bool AddImpulse(uint32_t bodyId, const DirectX::XMFLOAT3& impulse);
	bool RemoveBody(uint32_t bodyId);

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
	float m_accumulator = 0.0f;
	bool m_initialized = false;
};
