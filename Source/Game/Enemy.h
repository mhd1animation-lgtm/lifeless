#pragma once

#include "Health.h"

#include <DirectXMath.h>

#include <cstdint>

class PhysicsWorld;
class Scene;

class Enemy final
{
public:
	Enemy(Scene& scene, PhysicsWorld& physicsWorld, DirectX::XMFLOAT3 spawnPosition);

	void Update(
		Scene& scene,
		float deltaTime,
		bool fpsMode,
		const DirectX::XMFLOAT3& playerPosition,
		Health& playerHealth);
	void TakeDamage(Scene& scene, int amount);
	std::uint32_t GetPhysicsBodyId() const noexcept;

private:
	void ResetToSpawn(Scene& scene);
	void SetVisible(Scene& scene, bool visible) const;

	PhysicsWorld& m_physicsWorld;
	Health m_health{ 100 };
	DirectX::XMFLOAT3 m_spawnPosition;
	std::uint32_t m_physicsBodyId = 0xFFFFFFFFu;
	float m_attackCooldown = 0.0f;
	float m_respawnTimer = 0.0f;
};
