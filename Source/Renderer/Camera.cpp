#include "Camera.h"

#include <cmath>
#include <stdexcept>

Camera::Camera(float aspectRatio)
{
	SetAspectRatio(aspectRatio);
	LookAt(DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f });
}

DirectX::XMMATRIX Camera::GetViewMatrix() const noexcept
{
	const float cosPitch = std::cos(m_pitch);
	const DirectX::XMVECTOR direction = DirectX::XMVectorSet(
		std::sin(m_yaw) * cosPitch,
		std::sin(m_pitch),
		std::cos(m_yaw) * cosPitch,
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

void Camera::SetPosition(const DirectX::XMFLOAT3& position) noexcept
{
	m_position = position;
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
	m_pitch = std::atan2(directionY, horizontalLength);
}

void Camera::SetAspectRatio(float aspect)
{
	if (aspect <= 0.0f)
	{
		throw std::invalid_argument("Camera aspect ratio must be positive.");
	}
	m_aspectRatio = aspect;
}
