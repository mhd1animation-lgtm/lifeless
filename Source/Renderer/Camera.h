#pragma once

#include <DirectXMath.h>

class Input;

class Camera final
{
public:
	explicit Camera(float aspectRatio = 16.0f / 9.0f);

	void Update(float deltaTime, const Input& input, bool allowMouseLook = true, bool allowMovement = true) noexcept;

	DirectX::XMMATRIX GetViewMatrix() const noexcept;
	DirectX::XMMATRIX GetProjectionMatrix() const noexcept;
	DirectX::XMMATRIX GetViewProjectionMatrix() const noexcept;
	DirectX::XMVECTOR GetForwardVector() const noexcept;
	DirectX::XMVECTOR GetRightVector() const noexcept;
	float GetYawRadians() const noexcept;
	const DirectX::XMFLOAT3& GetPosition() const noexcept;

	void SetPosition(const DirectX::XMFLOAT3& position) noexcept;
	void LookAt(const DirectX::XMFLOAT3& target);
	void SetAspectRatio(float aspect);
	float GetMoveSpeed() const noexcept;
	void SetMoveSpeed(float moveSpeed) noexcept;
	void SetMouseSensitivity(float mouseSensitivity) noexcept;

private:
	DirectX::XMFLOAT3 m_position{ 0.0f, 1.5f, -4.0f };
	float m_yaw = 0.0f;
	float m_pitch = 0.0f;
	float m_fieldOfView = DirectX::XM_PIDIV4;
	float m_aspectRatio = 16.0f / 9.0f;
	float m_nearZ = 0.1f;
	float m_farZ = 1000.0f;
	float m_moveSpeed = 5.0f;
	float m_mouseSensitivity = 0.002f;
	float m_smoothedMouseDeltaX = 0.0f;
	float m_smoothedMouseDeltaY = 0.0f;
};
