#include "PhysicsWorld.h"

#include "../Assets/ModelLoader.h"
#include "../Scene/Entity.h"

#include <Jolt/Jolt.h>
JPH_SUPPRESS_WARNINGS

#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/ContactListener.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
namespace Layers
{
static constexpr JPH::ObjectLayer NonMoving = 0;
static constexpr JPH::ObjectLayer Moving = 1;
static constexpr JPH::ObjectLayer NumLayers = 2;
}

namespace BroadPhaseLayers
{
static constexpr JPH::BroadPhaseLayer NonMoving(0);
static constexpr JPH::BroadPhaseLayer Moving(1);
static constexpr JPH::uint NumLayers = 2;
}

class ObjectLayerPairFilter final : public JPH::ObjectLayerPairFilter
{
public:
	bool ShouldCollide(JPH::ObjectLayer layerA, JPH::ObjectLayer layerB) const override
	{
		if (layerA == Layers::NonMoving)
		{
			return layerB == Layers::Moving;
		}
		if (layerB == Layers::NonMoving)
		{
			return layerA == Layers::Moving;
		}
		return layerA == Layers::Moving && layerB == Layers::Moving;
	}
};

class BroadPhaseLayerInterface final : public JPH::BroadPhaseLayerInterface
{
public:
	BroadPhaseLayerInterface()
	{
		m_objectToBroadPhase[Layers::NonMoving] = BroadPhaseLayers::NonMoving;
		m_objectToBroadPhase[Layers::Moving] = BroadPhaseLayers::Moving;
	}

	JPH::uint GetNumBroadPhaseLayers() const override
	{
		return BroadPhaseLayers::NumLayers;
	}

	JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override
	{
		return m_objectToBroadPhase[layer];
	}

private:
	JPH::BroadPhaseLayer m_objectToBroadPhase[Layers::NumLayers]{};
};

class ObjectVsBroadPhaseLayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter
{
public:
	bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broadPhaseLayer) const override
	{
		if (layer == Layers::NonMoving)
		{
			return broadPhaseLayer == BroadPhaseLayers::Moving;
		}
		return broadPhaseLayer == BroadPhaseLayers::Moving || broadPhaseLayer == BroadPhaseLayers::NonMoving;
	}
};

void TraceImpl(const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	char buffer[1024]{};
	vsnprintf(buffer, sizeof(buffer), format, arguments);
	va_end(arguments);
}

#ifdef JPH_ENABLE_ASSERTS
bool AssertFailedImpl(const char* expression, const char* message, const char* file, JPH::uint line)
{
	(void)expression;
	(void)message;
	(void)file;
	(void)line;
	return true;
}
#endif
}

namespace
{
constexpr std::uint64_t PlayerPhysicsBodyTag = 0x4C494645504C4159ULL;

class TriggerContactListener final : public JPH::ContactListener
{
public:
	void OnContactAdded(const JPH::Body& body1, const JPH::Body& body2,
		const JPH::ContactManifold&, JPH::ContactSettings&) override
	{
		if (body1.IsSensor() && body2.GetUserData() == PlayerPhysicsBodyTag)
		{
			Queue(body1.GetUserData());
		}
		else if (body2.IsSensor() && body1.GetUserData() == PlayerPhysicsBodyTag)
		{
			Queue(body2.GetUserData());
		}
	}

	void Queue(std::uint64_t token)
	{
		std::lock_guard lock(m_mutex);
		m_pendingTokens.push_back(token);
	}

	std::vector<std::uint64_t> Drain()
	{
		std::lock_guard lock(m_mutex);
		std::vector<std::uint64_t> pending;
		pending.swap(m_pendingTokens);
		return pending;
	}

private:
	std::mutex m_mutex;
	std::vector<std::uint64_t> m_pendingTokens;
};
}

struct PhysicsWorld::Impl
{
	JPH::PhysicsSystem physicsSystem;
	TriggerContactListener triggerContactListener;
	std::unordered_map<std::uint64_t, TriggerEvent> triggerEvents;
	std::unordered_map<std::uint32_t, std::uint64_t> triggerTokensByBody;
	std::uint64_t nextTriggerToken = 1;
	JPH::TempAllocatorImpl tempAllocator{10 * 1024 * 1024};
	JPH::JobSystemThreadPool jobSystem{2048, 8};
	BroadPhaseLayerInterface broadPhaseLayerInterface;
	ObjectVsBroadPhaseLayerFilter objectVsBroadPhaseLayerFilter;
	ObjectLayerPairFilter objectLayerPairFilter;
	std::vector<JPH::BodyID> bodies;
	JPH::BodyID characterBodyId;
	float characterHeight = 0.0f;
	float characterJumpVelocity = 6.0f;
};

namespace
{
uint32_t ToUint32(JPH::BodyID bodyId)
{
	return bodyId.GetIndexAndSequenceNumber();
}

JPH::BodyID FromUint32(uint32_t bodyId)
{
	return JPH::BodyID(bodyId);
}

DirectX::XMFLOAT3 ToFloat3(JPH::RVec3Arg position)
{
	return {static_cast<float>(position.GetX()), static_cast<float>(position.GetY()), static_cast<float>(position.GetZ())};
}
}

PhysicsWorld::PhysicsWorld()
	: m_impl([]
	{
		JPH::RegisterDefaultAllocator();
		return std::make_unique<Impl>();
	}())
{
	JPH::Trace = TraceImpl;
#ifdef JPH_ENABLE_ASSERTS
	JPH::AssertFailed = AssertFailedImpl;
#endif
	JPH::Factory::sInstance = new JPH::Factory();
	JPH::RegisterTypes();

	const JPH::uint maxBodies = 1024;
	const JPH::uint numBodyMutexes = 0;
	const JPH::uint maxBodyPairs = 65536;
	const JPH::uint maxContactConstraints = 10240;

	m_impl->physicsSystem.Init(
		maxBodies,
		numBodyMutexes,
		maxBodyPairs,
		maxContactConstraints,
		m_impl->broadPhaseLayerInterface,
		m_impl->objectVsBroadPhaseLayerFilter,
		m_impl->objectLayerPairFilter);
	m_impl->physicsSystem.SetContactListener(&m_impl->triggerContactListener);
	m_impl->physicsSystem.SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));
	m_initialized = true;
}

PhysicsWorld::~PhysicsWorld() noexcept
{
	Shutdown();
}

void PhysicsWorld::Shutdown() noexcept
{
	if (!m_initialized)
	{
		return;
	}

	if (m_impl)
	{
		m_impl->physicsSystem.SetContactListener(nullptr);
		JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
		for (JPH::BodyID bodyId : m_impl->bodies)
		{
			if (bodyId.IsInvalid() || !bodyInterface.IsAdded(bodyId))
			{
				continue;
			}
			bodyInterface.RemoveBody(bodyId);
			bodyInterface.DestroyBody(bodyId);
		}
		m_impl->bodies.clear();
	}
	m_initialized = false;
	m_accumulator = 0.0f;

	JPH::UnregisterTypes();
	delete JPH::Factory::sInstance;
	JPH::Factory::sInstance = nullptr;
}

JPH::PhysicsSystem* PhysicsWorld::GetPhysicsSystem() noexcept
{
	return m_initialized && m_impl ? &m_impl->physicsSystem : nullptr;
}

JPH::TempAllocator* PhysicsWorld::GetTempAllocator() noexcept
{
	return m_initialized && m_impl ? &m_impl->tempAllocator : nullptr;
}

void PhysicsWorld::Step(float deltaTime)
{
	if (!m_initialized || !std::isfinite(deltaTime) || deltaTime <= 0.0f)
	{
		return;
	}

	m_accumulator += std::clamp(deltaTime, 0.0f, 0.1f);
	constexpr float FixedTimeStep = 1.0f / 60.0f;
	while (m_accumulator >= FixedTimeStep)
	{
		m_impl->physicsSystem.Update(
			FixedTimeStep,
			1,
			&m_impl->tempAllocator,
			&m_impl->jobSystem);
		m_accumulator -= FixedTimeStep;
	}
}

RaycastHit PhysicsWorld::Raycast(const DirectX::XMFLOAT3& origin, const DirectX::XMFLOAT3& direction, float maxDistance) const
{
	RaycastHit result;
	const float directionLengthSquared = direction.x * direction.x + direction.y * direction.y + direction.z * direction.z;
	if (!m_initialized || !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z)
		|| !std::isfinite(directionLengthSquared) || directionLengthSquared <= 1.0e-8f
		|| !std::isfinite(maxDistance) || maxDistance <= 0.0f)
	{
		return result;
	}

	const float inverseDirectionLength = 1.0f / std::sqrt(directionLengthSquared);
	const JPH::Vec3 normalizedDirection(
		direction.x * inverseDirectionLength,
		direction.y * inverseDirectionLength,
		direction.z * inverseDirectionLength);
	const JPH::RRayCast ray(
		JPH::RVec3(origin.x, origin.y, origin.z),
		normalizedDirection * maxDistance);
	JPH::RayCastResult castResult;
	JPH::IgnoreSingleBodyFilter ignoreCharacter(m_impl->characterBodyId);
	if (!m_impl->physicsSystem.GetNarrowPhaseQuery().CastRay(ray, castResult,
		JPH::BroadPhaseLayerFilter{}, JPH::ObjectLayerFilter{}, ignoreCharacter))
	{
		return result;
	}

	result.hit = true;
	result.bodyId = castResult.mBodyID;
	result.hitPoint = ToFloat3(ray.GetPointOnRay(castResult.mFraction));
	result.distance = castResult.mFraction * maxDistance;
	JPH::BodyLockRead bodyLock(m_impl->physicsSystem.GetBodyLockInterface(), castResult.mBodyID);
	if (bodyLock.Succeeded())
	{
		const JPH::Vec3 normal = bodyLock.GetBody().GetWorldSpaceSurfaceNormal(
			castResult.mSubShapeID2,
			ray.GetPointOnRay(castResult.mFraction));
		result.hitNormal = { normal.GetX(), normal.GetY(), normal.GetZ() };
	}
	return result;
}

uint32_t PhysicsWorld::CreateStaticBox(
	DirectX::XMFLOAT3 position,
	DirectX::XMFLOAT3 halfExtents,
	DirectX::XMFLOAT3 rotationDegrees)
{
	JPH::BoxShapeSettings shapeSettings(JPH::Vec3(halfExtents.x, halfExtents.y, halfExtents.z));
	JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
	if (shapeResult.HasError())
	{
		return 0xFFFFFFFFu;
	}

	const JPH::Quat rotation = JPH::Quat::sEulerAngles(JPH::Vec3(
		DirectX::XMConvertToRadians(rotationDegrees.x),
		DirectX::XMConvertToRadians(rotationDegrees.y),
		DirectX::XMConvertToRadians(rotationDegrees.z)));
	JPH::BodyCreationSettings settings(
		shapeResult.Get(),
		JPH::RVec3(position.x, position.y, position.z),
		rotation,
		JPH::EMotionType::Static,
		Layers::NonMoving);

	JPH::BodyID bodyId = m_impl->physicsSystem.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
	if (!bodyId.IsInvalid())
	{
		m_impl->bodies.push_back(bodyId);
	}
	return bodyId.IsInvalid() ? 0xFFFFFFFFu : ToUint32(bodyId);
}

uint32_t PhysicsWorld::CreateTriggerBox(
	DirectX::XMFLOAT3 position,
	DirectX::XMFLOAT3 size,
	DirectX::XMFLOAT3 rotationDegrees,
	std::string entityName,
	std::string action)
{
	if (!m_initialized || !std::isfinite(size.x) || !std::isfinite(size.y) || !std::isfinite(size.z)
		|| size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f)
	{
		return 0xFFFFFFFFu;
	}

	JPH::BoxShapeSettings shapeSettings(JPH::Vec3(size.x * 0.5f, size.y * 0.5f, size.z * 0.5f));
	JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
	if (shapeResult.HasError())
	{
		return 0xFFFFFFFFu;
	}

	const JPH::Quat rotation = JPH::Quat::sEulerAngles(JPH::Vec3(
		DirectX::XMConvertToRadians(rotationDegrees.x),
		DirectX::XMConvertToRadians(rotationDegrees.y),
		DirectX::XMConvertToRadians(rotationDegrees.z)));
	const std::uint64_t token = m_impl->nextTriggerToken++;
	JPH::BodyCreationSettings settings(
		shapeResult.Get(),
		JPH::RVec3(position.x, position.y, position.z),
		rotation,
		JPH::EMotionType::Static,
		Layers::NonMoving);
	settings.mIsSensor = true;
	settings.mUserData = token;

	JPH::BodyID bodyId = m_impl->physicsSystem.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
	if (bodyId.IsInvalid())
	{
		return 0xFFFFFFFFu;
	}
	m_impl->bodies.push_back(bodyId);
	m_impl->triggerEvents.emplace(token, TriggerEvent{ std::move(action), std::move(entityName) });
	m_impl->triggerTokensByBody.emplace(ToUint32(bodyId), token);
	return ToUint32(bodyId);
}

void PhysicsWorld::QueueTriggerContact(std::uint64_t triggerToken)
{
	if (m_initialized && m_impl && triggerToken != 0)
	{
		m_impl->triggerContactListener.Queue(triggerToken);
	}
}

std::vector<TriggerEvent> PhysicsWorld::DrainTriggerEvents()
{
	std::vector<TriggerEvent> events;
	if (!m_initialized || !m_impl)
	{
		return events;
	}

	for (const std::uint64_t token : m_impl->triggerContactListener.Drain())
	{
		const auto trigger = m_impl->triggerEvents.find(token);
		if (trigger != m_impl->triggerEvents.end())
		{
			events.push_back(trigger->second);
		}
	}
	return events;
}

uint32_t PhysicsWorld::CreateDynamicBox(
	DirectX::XMFLOAT3 position,
	DirectX::XMFLOAT3 halfExtents,
	float mass,
	DirectX::XMFLOAT3 rotationDegrees,
	bool lockRotation)
{
	JPH::BoxShapeSettings shapeSettings(JPH::Vec3(halfExtents.x, halfExtents.y, halfExtents.z));
	JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
	if (shapeResult.HasError())
	{
		return 0xFFFFFFFFu;
	}

	const JPH::Quat rotation = JPH::Quat::sEulerAngles(JPH::Vec3(
		DirectX::XMConvertToRadians(rotationDegrees.x),
		DirectX::XMConvertToRadians(rotationDegrees.y),
		DirectX::XMConvertToRadians(rotationDegrees.z)));
	JPH::BodyCreationSettings settings(
		shapeResult.Get(),
		JPH::RVec3(position.x, position.y, position.z),
		rotation,
		JPH::EMotionType::Dynamic,
		Layers::Moving);
	settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
	settings.mMassPropertiesOverride.mMass = mass > 0.0f ? mass : 1.0f;
	if (lockRotation)
	{
		settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX
			| JPH::EAllowedDOFs::TranslationY
			| JPH::EAllowedDOFs::TranslationZ;
	}

	JPH::BodyID bodyId = m_impl->physicsSystem.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
	if (!bodyId.IsInvalid())
	{
		m_impl->bodies.push_back(bodyId);
	}
	return bodyId.IsInvalid() ? 0xFFFFFFFFu : ToUint32(bodyId);
}

bool PhysicsWorld::RebuildEntityBody(Entity& entity, const Model* model)
{
	if (!m_initialized || !m_impl)
	{
		return false;
	}

	if (model != nullptr && entity.type != EntityType::TriggerBox)
	{
		const DirectX::XMFLOAT3& boundsMin = model->boundsMin;
		const DirectX::XMFLOAT3& boundsMax = model->boundsMax;
		const DirectX::XMFLOAT3& scale = entity.transform.scale;
		if (!std::isfinite(boundsMin.x) || !std::isfinite(boundsMin.y) || !std::isfinite(boundsMin.z)
			|| !std::isfinite(boundsMax.x) || !std::isfinite(boundsMax.y) || !std::isfinite(boundsMax.z)
			|| !std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z)
			|| boundsMax.x < boundsMin.x || boundsMax.y < boundsMin.y || boundsMax.z < boundsMin.z)
		{
			return false;
		}

		constexpr float MinimumHalfExtent = 0.05f;
		entity.colliderHalfExtents = {
			std::max((boundsMax.x - boundsMin.x) * std::abs(scale.x) * 0.5f, MinimumHalfExtent),
			std::max((boundsMax.y - boundsMin.y) * std::abs(scale.y) * 0.5f, MinimumHalfExtent),
			std::max((boundsMax.z - boundsMin.z) * std::abs(scale.z) * 0.5f, MinimumHalfExtent)};
		entity.colliderOffset = {
			(boundsMin.x + boundsMax.x) * scale.x * 0.5f,
			(boundsMin.y + boundsMax.y) * scale.y * 0.5f,
			(boundsMin.z + boundsMax.z) * scale.z * 0.5f};
	}

	if (entity.physicsBodyId != 0xFFFFFFFFu)
	{
		RemoveBody(entity.physicsBodyId);
		entity.physicsBodyId = 0xFFFFFFFFu;
	}
	if (entity.type == EntityType::TriggerBox)
	{
		entity.hasPhysics = true;
	}
	else if (!entity.hasPhysics)
	{
		return true;
	}

	switch (entity.type)
	{
	case EntityType::StaticProp:
		entity.physicsBodyId = CreateStaticBox(
			entity.GetPhysicsBodyPosition(), entity.colliderHalfExtents, entity.transform.rotation);
			break;
	case EntityType::DynamicProp:
	case EntityType::Enemy:
		entity.physicsBodyId = CreateDynamicBox(
			entity.GetPhysicsBodyPosition(), entity.colliderHalfExtents, 1.0f, entity.transform.rotation);
		break;
	case EntityType::TriggerBox:
		const DirectX::XMFLOAT3 triggerSize{
			entity.triggerSize.x * std::abs(entity.transform.scale.x),
			entity.triggerSize.y * std::abs(entity.transform.scale.y),
			entity.triggerSize.z * std::abs(entity.transform.scale.z)};
		entity.physicsBodyId = CreateTriggerBox(
			entity.transform.position, triggerSize, entity.transform.rotation,
			entity.name, entity.triggerAction);
		break;
	default:
		return false;
	}
	return entity.physicsBodyId != 0xFFFFFFFFu;
}

bool PhysicsWorld::CreateCharacter(DirectX::XMFLOAT3 startPos, float height, float radius)
{
	if (!m_initialized || height <= 0.0f || radius <= 0.0f || height < radius * 2.0f)
	{
		return false;
	}

	if (!m_impl->characterBodyId.IsInvalid())
	{
		RemoveBody(ToUint32(m_impl->characterBodyId));
	}

	JPH::CapsuleShapeSettings shapeSettings((height - radius * 2.0f) * 0.5f, radius);
	JPH::ShapeSettings::ShapeResult shapeResult = shapeSettings.Create();
	if (shapeResult.HasError())
	{
		return false;
	}

	JPH::BodyCreationSettings settings(
		shapeResult.Get(),
		JPH::RVec3(startPos.x, startPos.y + height * 0.5f, startPos.z),
		JPH::Quat::sIdentity(),
		JPH::EMotionType::Dynamic,
		Layers::Moving);
	settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX
		| JPH::EAllowedDOFs::TranslationY
		| JPH::EAllowedDOFs::TranslationZ;
	settings.mLinearDamping = 0.0f;
	settings.mAllowSleeping = false;

	JPH::BodyID bodyId = m_impl->physicsSystem.GetBodyInterface().CreateAndAddBody(settings, JPH::EActivation::Activate);
	if (bodyId.IsInvalid())
	{
		return false;
	}

	m_impl->characterBodyId = bodyId;
	m_impl->characterHeight = height;
	m_impl->bodies.push_back(bodyId);
	return true;
}

void PhysicsWorld::UpdateCharacter(float deltaTime, DirectX::XMFLOAT3 moveInput, bool jumpRequested)
{
	if (!m_initialized || m_impl->characterBodyId.IsInvalid() || deltaTime <= 0.0f)
	{
		return;
	}

	JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
	JPH::Vec3 velocity = bodyInterface.GetLinearVelocity(m_impl->characterBodyId);
	velocity.SetX(moveInput.x);
	velocity.SetZ(moveInput.z);
	if (jumpRequested && IsCharacterGrounded())
	{
		velocity.SetY(m_impl->characterJumpVelocity);
	}
	bodyInterface.SetLinearVelocity(m_impl->characterBodyId, velocity);
}

DirectX::XMFLOAT3 PhysicsWorld::GetCharacterPosition() const
{
	if (!m_initialized || m_impl->characterBodyId.IsInvalid())
	{
		return {};
	}

	DirectX::XMFLOAT3 position = ToFloat3(
		m_impl->physicsSystem.GetBodyInterface().GetPosition(m_impl->characterBodyId));
	position.y -= m_impl->characterHeight * 0.5f;
	return position;
}

bool PhysicsWorld::IsCharacterGrounded() const
{
	if (!m_initialized || m_impl->characterBodyId.IsInvalid())
	{
		return false;
	}

	const DirectX::XMFLOAT3 feetPosition = GetCharacterPosition();
	const JPH::RRayCast ray(
		JPH::RVec3(feetPosition.x, feetPosition.y + 0.05f, feetPosition.z),
		JPH::Vec3(0.0f, -0.15f, 0.0f));
	JPH::RayCastResult hit;
	JPH::IgnoreSingleBodyFilter ignoreCharacter(m_impl->characterBodyId);
	return m_impl->physicsSystem.GetNarrowPhaseQuery().CastRay(
		ray,
		hit,
		JPH::BroadPhaseLayerFilter{},
		JPH::ObjectLayerFilter{},
		ignoreCharacter);
}

void PhysicsWorld::SetCharacterJumpVelocity(float jumpVelocity) noexcept
{
	if (m_impl)
	{
		m_impl->characterJumpVelocity = std::max(jumpVelocity, 0.0f);
	}
}

bool PhysicsWorld::GetBodyTransform(uint32_t bodyId, DirectX::XMFLOAT3& outPosition, DirectX::XMFLOAT3& outRotationDegrees) const
{
	if (!m_initialized || bodyId == 0xFFFFFFFFu)
	{
		return false;
	}

	const JPH::BodyID id = FromUint32(bodyId);
	const JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
	if (!bodyInterface.IsAdded(id))
	{
		return false;
	}

	JPH::RVec3 position;
	JPH::Quat rotation;
	bodyInterface.GetPositionAndRotation(id, position, rotation);
	const JPH::Vec3 eulerRadians = rotation.GetEulerAngles();
	const DirectX::XMFLOAT3 bodyPosition = ToFloat3(position);
	const DirectX::XMFLOAT3 bodyRotation{
		DirectX::XMConvertToDegrees(eulerRadians.GetX()),
		DirectX::XMConvertToDegrees(eulerRadians.GetY()),
		DirectX::XMConvertToDegrees(eulerRadians.GetZ())};
	if (!std::isfinite(bodyPosition.x) || !std::isfinite(bodyPosition.y) || !std::isfinite(bodyPosition.z)
		|| !std::isfinite(bodyRotation.x) || !std::isfinite(bodyRotation.y) || !std::isfinite(bodyRotation.z))
	{
		return false;
	}
	outPosition = bodyPosition;
	outRotationDegrees = bodyRotation;
	return true;
}

bool PhysicsWorld::SetBodyTransform(uint32_t bodyId, const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& rotationDegrees)
{
	if (!m_initialized || bodyId == 0xFFFFFFFFu
		|| !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)
		|| !std::isfinite(rotationDegrees.x) || !std::isfinite(rotationDegrees.y) || !std::isfinite(rotationDegrees.z))
	{
		return false;
	}

	JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
	const JPH::BodyID id = FromUint32(bodyId);
	if (!bodyInterface.IsAdded(id))
	{
		return false;
	}
	const JPH::Quat rotation = JPH::Quat::sEulerAngles(JPH::Vec3(
		DirectX::XMConvertToRadians(rotationDegrees.x),
		DirectX::XMConvertToRadians(rotationDegrees.y),
		DirectX::XMConvertToRadians(rotationDegrees.z)));
	bodyInterface.SetPositionAndRotation(id, JPH::RVec3(position.x, position.y, position.z), rotation, JPH::EActivation::Activate);
	bodyInterface.SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
	return true;
}

bool PhysicsWorld::SetBodyHorizontalVelocity(uint32_t bodyId, float velocityX, float velocityZ)
{
	if (!m_initialized || bodyId == 0xFFFFFFFFu
		|| !std::isfinite(velocityX) || !std::isfinite(velocityZ))
	{
		return false;
	}

	JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
	const JPH::BodyID id = FromUint32(bodyId);
	if (!bodyInterface.IsAdded(id))
	{
		return false;
	}

	JPH::Vec3 velocity = bodyInterface.GetLinearVelocity(id);
	velocity.SetX(velocityX);
	velocity.SetZ(velocityZ);
	bodyInterface.SetLinearVelocity(id, velocity);
	bodyInterface.ActivateBody(id);
	return true;
}

bool PhysicsWorld::AddImpulse(uint32_t bodyId, const DirectX::XMFLOAT3& impulse)
{
	if (!m_initialized || bodyId == 0xFFFFFFFFu
		|| !std::isfinite(impulse.x) || !std::isfinite(impulse.y) || !std::isfinite(impulse.z))
	{
		return false;
	}

	JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
	const JPH::BodyID id = FromUint32(bodyId);
	if (!bodyInterface.IsAdded(id))
	{
		return false;
	}
	bodyInterface.AddImpulse(id, JPH::Vec3(impulse.x, impulse.y, impulse.z));
	bodyInterface.ActivateBody(id);
	return true;
}

bool PhysicsWorld::RemoveBody(uint32_t bodyId)
{
	if (!m_initialized || bodyId == 0xFFFFFFFFu)
	{
		return false;
	}

	JPH::BodyID id = FromUint32(bodyId);
	const auto triggerToken = m_impl->triggerTokensByBody.find(bodyId);
	if (triggerToken != m_impl->triggerTokensByBody.end())
	{
		m_impl->triggerEvents.erase(triggerToken->second);
		m_impl->triggerTokensByBody.erase(triggerToken);
	}
	JPH::BodyInterface& bodyInterface = m_impl->physicsSystem.GetBodyInterface();
	if (!bodyInterface.IsAdded(id))
	{
		m_impl->bodies.erase(
			std::remove(m_impl->bodies.begin(), m_impl->bodies.end(), id),
			m_impl->bodies.end());
		if (id == m_impl->characterBodyId)
		{
			m_impl->characterBodyId = JPH::BodyID();
			m_impl->characterHeight = 0.0f;
		}
		return false;
	}

	bodyInterface.RemoveBody(id);
	bodyInterface.DestroyBody(id);
	if (id == m_impl->characterBodyId)
	{
		m_impl->characterBodyId = JPH::BodyID();
		m_impl->characterHeight = 0.0f;
	}
	m_impl->bodies.erase(
		std::remove_if(m_impl->bodies.begin(), m_impl->bodies.end(), [id](JPH::BodyID trackedId) { return trackedId == id; }),
		m_impl->bodies.end());
	return true;
}
