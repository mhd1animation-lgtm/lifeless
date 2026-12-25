#include "Camera.h"

#include "../Core/Input.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
	constexpr float PitchLimit = DirectX::XMConvertToRadians(89.0f);

	bool IsKeyDown(const Input& input, UINT virtualKey) noexcept
	{
		return input.IsKeyDown(virtualKey);
	}

	bool IsControlDown(const Input& input) noexcept
	{
		return IsKeyDown(input, VK_CONTROL)
			|| IsKeyDown(input, VK_LCONTROL)
			|| IsKeyDown(input, VK_RCONTROL);
	}

	bool IsShiftDown(const Input& input) noexcept
	{
		return IsKeyDown(input, VK_SHIFT)
			|| IsKeyDown(input, VK_LSHIFT)
			|| IsKeyDown(input, VK_RSHIFT);
	}
}

Camera::Camera(float aspectRatio)
{
	SetAspectRatio(aspectRatio);
	LookAt(DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f });
}

void Camera::Update(float deltaTime, const Input& input, bool allowMouseLook, bool allowMovement) noexcept
{
	if (!std::isfinite(deltaTime) || !std::isfinite(m_yaw) || !std::isfinite(m_pitch)
		|| !std::isfinite(m_position.x) || !std::isfinite(m_position.y) || !std::isfinite(m_position.z))
	{
		return;
	}
	const float safeDeltaTime = std::clamp(deltaTime, 0.0f, 0.1f);

	if (allowMouseLook && input.IsCursorLocked())
	{
		const float smoothing = 1.0f - std::exp(-12.0f * safeDeltaTime);
		m_smoothedMouseDeltaX += (static_cast<float>(input.GetMouseDeltaX()) - m_smoothedMouseDeltaX) * smoothing;
		m_smoothedMouseDeltaY += (static_cast<float>(input.GetMouseDeltaY()) - m_smoothedMouseDeltaY) * smoothing;

		m_yaw += m_smoothedMouseDeltaX * m_mouseSensitivity;
		m_pitch -= m_smoothedMouseDeltaY * m_mouseSensitivity;
		m_pitch = std::clamp(m_pitch, -PitchLimit, PitchLimit);
	}
	else
	{
		m_smoothedMouseDeltaX = 0.0f;
		m_smoothedMouseDeltaY = 0.0f;
	}

	const float cosYaw = std::cos(m_yaw);
	const float sinYaw = std::sin(m_yaw);
	const DirectX::XMVECTOR forward = DirectX::XMVectorSet(sinYaw, 0.0f, cosYaw, 0.0f);
	const DirectX::XMVECTOR right = DirectX::XMVectorSet(cosYaw, 0.0f, -sinYaw, 0.0f);
	const DirectX::XMVECTOR up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

	DirectX::XMVECTOR movement = DirectX::XMVectorZero();
	if (allowMouseLook && allowMovement)
	{
		if (IsKeyDown(input, 'W')) movement = DirectX::XMVectorAdd(movement, forward);
		if (IsKeyDown(input, 'S')) movement = DirectX::XMVectorSubtract(movement, forward);
		if (IsKeyDown(input, 'D')) movement = DirectX::XMVectorAdd(movement, right);
		if (IsKeyDown(input, 'A')) movement = DirectX::XMVectorSubtract(movement, right);
		if (IsKeyDown(input, VK_SPACE) || IsKeyDown(input, 'E')) movement = DirectX::XMVectorAdd(movement, up);
		if (IsControlDown(input) || IsKeyDown(input, 'Q')) movement = DirectX::XMVectorSubtract(movement, up);
	}

	const float movementLength = DirectX::XMVectorGetX(DirectX::XMVector3Length(movement));
	if (movementLength > 0.0f)
	{
		movement = DirectX::XMVectorScale(movement, 1.0f / movementLength);
		float speed = m_moveSpeed;
		if (IsShiftDown(input)) speed *= 2.0f;

		movement = DirectX::XMVectorScale(movement, speed * safeDeltaTime);
		const DirectX::XMVECTOR position = DirectX::XMLoadFloat3(&m_position);
		DirectX::XMFLOAT3 nextPosition{};
		DirectX::XMStoreFloat3(&nextPosition, DirectX::XMVectorAdd(position, movement));
		if (std::isfinite(nextPosition.x) && std::isfinite(nextPosition.y) && std::isfinite(nextPosition.z))
		{
			m_position = nextPosition;
		}
	}
}

DirectX::XMMATRIX Camera::GetViewMatrix() const noexcept
{
	const float pitch = std::clamp(m_pitch, -PitchLimit, PitchLimit);
	const float cosPitch = std::cos(pitch);
	const DirectX::XMVECTOR direction = DirectX::XMVectorSet(
		cosPitch * std::sin(m_yaw),
		std::sin(pitch),
		cosPitch * std::cos(m_yaw),
		0.0f);
	const DirectX::XMVECTOR position = DirectX::XMLoadFloat3(&m_position);
	return DirectX::XMMatrixLookToLH(position, direction, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
}

DirectX::XMMATRIX Camera::GetProjectionMatrix() const noexcept
{
	return DirectX::XMMatrixPerspectiveFovLH(m_fieldOfView, m_aspectRatio, m_nearZ, m_farZ);
}

DirectX::XMMATRIX Camera::GetViewProjectionMatrix() const noexcept
{
	return GetViewMatrix() * GetProjectionMatrix();
}

DirectX::XMVECTOR Camera::GetForwardVector() const noexcept
{
	const float pitch = std::clamp(m_pitch, -PitchLimit, PitchLimit);
	const float cosPitch = std::cos(pitch);
	return DirectX::XMVectorSet(
		cosPitch * std::sin(m_yaw),
		std::sin(pitch),
		cosPitch * std::cos(m_yaw),
		0.0f);
}

DirectX::XMVECTOR Camera::GetRightVector() const noexcept
{
	return DirectX::XMVectorSet(std::cos(m_yaw), 0.0f, -std::sin(m_yaw), 0.0f);
}

float Camera::GetYawRadians() const noexcept
{
	return m_yaw;
}

const DirectX::XMFLOAT3& Camera::GetPosition() const noexcept
{
	return m_position;
}

void Camera::SetPosition(const DirectX::XMFLOAT3& position) noexcept
{
	if (std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z))
	{
		m_position = position;
	}
}

void Camera::LookAt(const DirectX::XMFLOAT3& target)
{
	const float directionX = target.x - m_position.x;
	const float directionY = target.y - m_position.y;
	const float directionZ = target.z - m_position.z;
	const float horizontalLength = std::sqrt(directionX * directionX + directionZ * directionZ);
	if (horizontalLength == 0.0f && directionY == 0.0f)
	{
		throw std::invalid_argument("Camera cannot look at its own position.");
	}

	m_yaw = std::atan2(directionX, directionZ);
	m_pitch = std::clamp(std::atan2(directionY, horizontalLength), -PitchLimit, PitchLimit);
}

void Camera::SetAspectRatio(float aspect)
{
	if (aspect <= 0.0f)
	{
		throw std::invalid_argument("Camera aspect ratio must be positive.");
	}
	m_aspectRatio = aspect;
}

float Camera::GetMoveSpeed() const noexcept
{
	return m_moveSpeed;
}

void Camera::SetMoveSpeed(float moveSpeed) noexcept
{
	m_moveSpeed = std::max(moveSpeed, 0.0f);
}

void Camera::SetMouseSensitivity(float mouseSensitivity) noexcept
{
	m_mouseSensitivity = std::max(mouseSensitivity, 0.0f);
}
