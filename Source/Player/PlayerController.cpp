#include "PlayerController.h"

#include "../Audio/AudioEngine.h"
#include "../Core/Logger.h"
#include "../Physics/PhysicsWorld.h"
#include "../Renderer/Camera.h"

#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

struct PlayerController::Impl final
{
	JPH::CharacterVirtual* character = nullptr;
	PhysicsWorld& physicsWorld;
	AudioEngine& audioEngine;
	std::mt19937 randomEngine{ std::random_device{}() };

	explicit Impl(PhysicsWorld& world, AudioEngine& audio) : physicsWorld(world), audioEngine(audio) { }

	~Impl()
	{
		delete character;
	}
};

PlayerController::PlayerController(PhysicsWorld& physicsWorld, AudioEngine& audioEngine)
	: m_impl(std::make_unique<Impl>(physicsWorld, audioEngine))
{
	if (m_settings.capsuleHeight <= 2.0f * m_settings.capsuleRadius)
	{
		throw std::invalid_argument("Player capsule height must exceed its diameter.");
	}

	JPH::CapsuleShapeSettings capsuleSettings(
		0.5f * m_settings.capsuleHeight - m_settings.capsuleRadius,
		m_settings.capsuleRadius);
	const JPH::ShapeSettings::ShapeResult capsuleResult = capsuleSettings.Create();
	if (capsuleResult.HasError())
	{
		LOG_ERROR("Failed to create player capsule: {}", capsuleResult.GetError().c_str());
		throw std::runtime_error("Failed to create the player capsule shape.");
	}

	JPH::CharacterVirtualSettings characterSettings;
	const JPH::ShapeSettings::ShapeResult standingShapeResult = JPH::RotatedTranslatedShapeSettings(
		JPH::Vec3(0.0f, 0.5f * m_settings.capsuleHeight, 0.0f),
		JPH::Quat::sIdentity(),
		capsuleResult.Get()).Create();
	if (standingShapeResult.HasError())
	{
		LOG_ERROR("Failed to create player standing shape: {}", standingShapeResult.GetError().c_str());
		throw std::runtime_error("Failed to create the player standing shape.");
	}
	characterSettings.mShape = standingShapeResult.Get();
	characterSettings.mMaxSlopeAngle = JPH::DegreesToRadians(m_settings.maxSlopeAngle);
	characterSettings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -m_settings.capsuleHeight);

	JPH::PhysicsSystem* system = physicsWorld.GetPhysicsSystem();
	if (system == nullptr)
	{
		LOG_ERROR("Failed to create player character: physics system is unavailable.");
		throw std::runtime_error("Cannot create the player character without a physics system.");
	}

	try
	{
		m_impl->character = new JPH::CharacterVirtual(
			&characterSettings,
			JPH::RVec3(0.0, 1.0, 5.0),
			JPH::Quat::sIdentity(),
			system);
	}
	catch (const std::exception& exception)
	{
		LOG_ERROR("Failed to create the player CharacterVirtual instance: {}", exception.what());
		throw;
	}
	if (m_impl->character == nullptr)
	{
		LOG_ERROR("Failed to create the player CharacterVirtual instance.");
		throw std::runtime_error("Failed to create the player CharacterVirtual instance.");
	}

	LOG_INFO("Player CharacterVirtual initialized (height: {:.2f} m, radius: {:.2f} m).",
		m_settings.capsuleHeight,
		m_settings.capsuleRadius);
}

PlayerController::~PlayerController() = default;

void PlayerController::Update(
	float deltaTime,
	Camera& camera,
	bool forward,
	bool backward,
	bool left,
	bool right,
	bool sprint,
	bool jump)
{
	if (m_impl == nullptr || m_impl->character == nullptr || !std::isfinite(deltaTime) || deltaTime <= 0.0f)
	{
		return;
	}

	JPH::PhysicsSystem* system = m_impl->physicsWorld.GetPhysicsSystem();
	JPH::TempAllocator* allocator = m_impl->physicsWorld.GetTempAllocator();
	if (system == nullptr || allocator == nullptr)
	{
		LOG_ERROR("Player update skipped because the physics system or allocator is unavailable.");
		return;
	}

	const DirectX::XMVECTOR cameraForward = camera.GetForwardVector();
	const DirectX::XMVECTOR cameraRight = camera.GetRightVector();
	DirectX::XMFLOAT3 forwardVector{};
	DirectX::XMFLOAT3 rightVector{};
	DirectX::XMStoreFloat3(&forwardVector, cameraForward);
	DirectX::XMStoreFloat3(&rightVector, cameraRight);
	DirectX::XMFLOAT3 movement{};
	if (forward) { movement.x += forwardVector.x; movement.z += forwardVector.z; }
	if (backward) { movement.x -= forwardVector.x; movement.z -= forwardVector.z; }
	if (right) { movement.x += rightVector.x; movement.z += rightVector.z; }
	if (left) { movement.x -= rightVector.x; movement.z -= rightVector.z; }

	const float movementLength = std::sqrt(movement.x * movement.x + movement.z * movement.z);
	const float speed = std::max(sprint ? m_settings.sprintSpeed : m_settings.walkSpeed, 0.0f);
	if (movementLength > 0.0f)
	{
		movement.x *= speed / movementLength;
		movement.z *= speed / movementLength;
	}

	JPH::CharacterVirtual& character = *m_impl->character;
	const bool grounded = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
	if (grounded && m_verticalVelocity <= 0.0f)
	{
		m_verticalVelocity = 0.0f;
		if (jump)
		{
			m_verticalVelocity = std::max(m_settings.jumpVelocity, 0.0f);
			m_impl->audioEngine.PlayOneShot("Assets/Audio/jump.wav");
			LOG_INFO("Player jumped.");
		}
	}
	else
	{
		m_verticalVelocity += m_settings.gravity * deltaTime;
	}

	character.SetMaxSlopeAngle(JPH::DegreesToRadians(std::clamp(m_settings.maxSlopeAngle, 0.0f, 89.0f)));
	character.SetLinearVelocity(JPH::Vec3(movement.x, m_verticalVelocity, movement.z));
	JPH::CharacterVirtual::ExtendedUpdateSettings updateSettings;
	updateSettings.mWalkStairsStepUp = JPH::Vec3(0.0f, std::max(m_settings.stepUpHeight, 0.0f), 0.0f);

	character.ExtendedUpdate(
		deltaTime,
		JPH::Vec3(0.0f, m_settings.gravity, 0.0f),
		updateSettings,
		system->GetDefaultBroadPhaseLayerFilter(JPH::ObjectLayer(1)),
		system->GetDefaultLayerFilter(JPH::ObjectLayer(1)),
		JPH::BodyFilter{},
		JPH::ShapeFilter{},
		*allocator);

	const bool nowGrounded = character.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
	if (!m_groundStateInitialized || nowGrounded != m_previousGrounded)
	{
		LOG_INFO("Player grounded state: {}.", nowGrounded ? "Grounded" : "Airborne");
		if (m_groundStateInitialized && nowGrounded && !m_previousGrounded)
		{
			m_impl->audioEngine.PlayOneShot("Assets/Audio/land.wav", 0.8f);
		}
		m_previousGrounded = nowGrounded;
		m_groundStateInitialized = true;
	}

	if (nowGrounded && movementLength > 0.0f)
	{
		const float footstepInterval = sprint ? 0.34f : 0.52f;
		m_footstepTimer -= deltaTime;
		if (m_footstepTimer <= 0.0f)
		{
			std::uniform_real_distribution<float> pitchDistribution(0.92f, 1.08f);
			m_impl->audioEngine.PlayOneShot("Assets/Audio/footstep.wav", 0.65f, pitchDistribution(m_impl->randomEngine));
			m_footstepTimer += footstepInterval;
		}
	}
	else
	{
		m_footstepTimer = 0.0f;
	}
	SyncCamera(camera);
}

void PlayerController::SyncCamera(Camera& camera) const
{
	DirectX::XMFLOAT3 eyePosition = GetPosition();
	eyePosition.y += m_settings.eyeHeight;
	camera.SetPosition(eyePosition);
}

bool PlayerController::SetPosition(const DirectX::XMFLOAT3& position)
{
	if (m_impl == nullptr || m_impl->character == nullptr)
	{
		LOG_ERROR("Player position was not set because the character is unavailable.");
		return false;
	}
	if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
	{
		LOG_ERROR("Player position was not set because it contains a non-finite value.");
		return false;
	}

	JPH::PhysicsSystem* system = m_impl->physicsWorld.GetPhysicsSystem();
	JPH::TempAllocator* allocator = m_impl->physicsWorld.GetTempAllocator();
	if (system == nullptr || allocator == nullptr)
	{
		LOG_ERROR("Player position was not set because the physics system or allocator is unavailable.");
		return false;
	}

	m_impl->character->SetPosition(JPH::RVec3(position.x, position.y, position.z));
	m_impl->character->SetLinearVelocity(JPH::Vec3::sZero());
	m_verticalVelocity = 0.0f;
	m_impl->character->RefreshContacts(
		system->GetDefaultBroadPhaseLayerFilter(JPH::ObjectLayer(1)),
		system->GetDefaultLayerFilter(JPH::ObjectLayer(1)),
		JPH::BodyFilter{},
		JPH::ShapeFilter{},
		*allocator);
	return true;
}

DirectX::XMFLOAT3 PlayerController::GetPosition() const
{
	const JPH::RVec3 position = m_impl->character->GetPosition();
	return { static_cast<float>(position.GetX()), static_cast<float>(position.GetY()), static_cast<float>(position.GetZ()) };
}

bool PlayerController::IsGrounded() const noexcept
{
	return GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

JPH::CharacterBase::EGroundState PlayerController::GetGroundState() const noexcept
{
	return m_impl->character->GetGroundState();
}

PlayerController::Settings& PlayerController::GetSettings() noexcept
{
	return m_settings;
}

const PlayerController::Settings& PlayerController::GetSettings() const noexcept
{
	return m_settings;
}
