#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <DirectXMath.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct Entity;
struct Model;

namespace JPH
{
	class PhysicsSystem;
	class TempAllocator;
}

struct TriggerEvent final
{
	std::string action;
	std::string entityName;
};

struct RaycastHit final
{
	bool hit = false;
	JPH::BodyID bodyId;
	DirectX::XMFLOAT3 hitPoint{};
	DirectX::XMFLOAT3 hitNormal{};
	float distance = 0.0f;
};

class PhysicsWorld final
{
public:
	PhysicsWorld();
	~PhysicsWorld() noexcept;

	PhysicsWorld(const PhysicsWorld&) = delete;
	PhysicsWorld& operator=(const PhysicsWorld&) = delete;

	void Step(float deltaTime);
	void Shutdown() noexcept;
	RaycastHit Raycast(const DirectX::XMFLOAT3& origin, const DirectX::XMFLOAT3& direction, float maxDistance) const;
	JPH::PhysicsSystem* GetPhysicsSystem() noexcept;
	JPH::TempAllocator* GetTempAllocator() noexcept;

	uint32_t CreateStaticBox(
		DirectX::XMFLOAT3 position,
		DirectX::XMFLOAT3 halfExtents,
		DirectX::XMFLOAT3 rotationDegrees = {});
	uint32_t CreateTriggerBox(
		DirectX::XMFLOAT3 position,
		DirectX::XMFLOAT3 size,
		DirectX::XMFLOAT3 rotationDegrees,
		std::string entityName,
		std::string action);
	void QueueTriggerContact(std::uint64_t triggerToken);
	std::vector<TriggerEvent> DrainTriggerEvents();
	uint32_t CreateDynamicBox(
		DirectX::XMFLOAT3 position,
		DirectX::XMFLOAT3 halfExtents,
		float mass = 1.0f,
		DirectX::XMFLOAT3 rotationDegrees = {},
		bool lockRotation = false);
	bool CreateCharacter(DirectX::XMFLOAT3 startPos, float height = 1.8f, float radius = 0.35f);
	void UpdateCharacter(float deltaTime, DirectX::XMFLOAT3 moveInput, bool jumpRequested);
	DirectX::XMFLOAT3 GetCharacterPosition() const;
	bool IsCharacterGrounded() const;
	void SetCharacterJumpVelocity(float jumpVelocity) noexcept;

	bool GetBodyTransform(uint32_t bodyId, DirectX::XMFLOAT3& outPosition, DirectX::XMFLOAT3& outRotationDegrees) const;
	bool SetBodyTransform(uint32_t bodyId, const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& rotationDegrees);
	bool SetBodyHorizontalVelocity(uint32_t bodyId, float velocityX, float velocityZ);
	bool AddImpulse(uint32_t bodyId, const DirectX::XMFLOAT3& impulse);
	bool RemoveBody(uint32_t bodyId);
	bool RebuildEntityBody(Entity& entity, const Model* model = nullptr);

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
	float m_accumulator = 0.0f;
	bool m_initialized = false;
};
