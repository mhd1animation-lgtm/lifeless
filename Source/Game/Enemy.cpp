#include "Enemy.h"

#include "../Physics/PhysicsWorld.h"
#include "../Scene/Entity.h"
#include "../Scene/Scene.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

Enemy::Enemy(Scene& scene, PhysicsWorld& physicsWorld, DirectX::XMFLOAT3 spawnPosition)
	: m_physicsWorld(physicsWorld), m_spawnPosition(spawnPosition)
{
	Entity entity;
	entity.name = "Enemy";
	SetEntityType(entity, EntityType::Enemy);
	entity.model = scene.LoadModel(entity.modelPath);
	entity.transform.position = spawnPosition;
	entity.transform.scale = { 1.0f, 2.0f, 1.0f };
	entity.colliderHalfExtents = { 0.5f, 1.0f, 0.5f };
	entity.colliderOffset = {};
	entity.hasPhysics = true;
	entity.physicsBodyId = m_physicsWorld.CreateDynamicBox(
		spawnPosition,
		entity.colliderHalfExtents,
		1.0f,
		{},
		true);
	if (entity.physicsBodyId == 0xFFFFFFFFu)
	{
		throw std::runtime_error("Failed to create the enemy physics body.");
	}

	m_physicsBodyId = entity.physicsBodyId;
	scene.AddEntity(std::move(entity));
}

void Enemy::Update(
	Scene& scene,
	float deltaTime,
	bool fpsMode,
	const DirectX::XMFLOAT3& playerPosition,
	Health& playerHealth)
{
	if (!std::isfinite(deltaTime) || deltaTime <= 0.0f
		|| !std::isfinite(playerPosition.x) || !std::isfinite(playerPosition.y) || !std::isfinite(playerPosition.z))
	{
		return;
	}

	if (m_health.IsDead())
	{
		m_respawnTimer -= deltaTime;
		if (m_respawnTimer <= 0.0f)
		{
			ResetToSpawn(scene);
		}
		else
		{
			SetVisible(scene, false);
		}
		return;
	}

	SetVisible(scene, true);
	if (!fpsMode)
	{
		m_physicsWorld.SetBodyHorizontalVelocity(m_physicsBodyId, 0.0f, 0.0f);
		return;
	}

	DirectX::XMFLOAT3 enemyPosition{};
	DirectX::XMFLOAT3 enemyRotation{};
	if (!m_physicsWorld.GetBodyTransform(m_physicsBodyId, enemyPosition, enemyRotation))
	{
		return;
	}

	const float deltaX = playerPosition.x - enemyPosition.x;
	const float deltaZ = playerPosition.z - enemyPosition.z;
	const float distance = std::sqrt(deltaX * deltaX + deltaZ * deltaZ);
	if (!std::isfinite(distance))
	{
		m_physicsWorld.SetBodyHorizontalVelocity(m_physicsBodyId, 0.0f, 0.0f);
		return;
	}
	if (distance > 1.5f)
	{
		m_physicsWorld.SetBodyHorizontalVelocity(
			m_physicsBodyId,
			deltaX / distance * 2.0f,
			deltaZ / distance * 2.0f);
		return;
	}

	m_physicsWorld.SetBodyHorizontalVelocity(m_physicsBodyId, 0.0f, 0.0f);
	m_attackCooldown -= deltaTime;
	if (m_attackCooldown <= 0.0f)
	{
		playerHealth.TakeDamage(10);
		m_attackCooldown = 1.0f;
	}
}

void Enemy::TakeDamage(Scene& scene, int amount)
{
	if (m_health.IsDead())
	{
		return;
	}

	m_health.TakeDamage(amount);
	if (m_health.IsDead())
	{
		m_respawnTimer = 3.0f;
		DirectX::XMFLOAT3 hiddenPosition = m_spawnPosition;
		hiddenPosition.y -= 100.0f;
		m_physicsWorld.SetBodyTransform(m_physicsBodyId, hiddenPosition, {});
		SetVisible(scene, false);
	}
}

std::uint32_t Enemy::GetPhysicsBodyId() const noexcept
{
	return m_physicsBodyId;
}

void Enemy::ResetToSpawn(Scene& scene)
{
	m_physicsWorld.SetBodyTransform(m_physicsBodyId, m_spawnPosition, {});
	m_health.Reset();
	m_attackCooldown = 0.0f;
	m_respawnTimer = 0.0f;
	SetVisible(scene, true);
}

void Enemy::SetVisible(Scene& scene, bool visible) const
{
	for (Entity& entity : scene.GetEntities())
	{
		if (entity.hasPhysics && entity.physicsBodyId == m_physicsBodyId)
		{
			entity.visible = visible;
			return;
		}
	}
}
