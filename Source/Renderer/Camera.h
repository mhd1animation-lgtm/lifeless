#pragma once

#include <DirectXMath.h>

class Camera final
{
public:
	explicit Camera(float aspectRatio = 16.0f / 9.0f);

	DirectX::XMMATRIX GetViewMatrix() const noexcept;
	DirectX::XMMATRIX GetProjectionMatrix() const noexcept;
	DirectX::XMMATRIX GetViewProjectionMatrix() const noexcept;

	void SetPosition(const DirectX::XMFLOAT3& position) noexcept;
	void LookAt(const DirectX::XMFLOAT3& target);
	void SetAspectRatio(float aspect);

private:
	DirectX::XMFLOAT3 m_position{ 0.0f, 1.5f, -4.0f };
	float m_yaw = 0.0f;
	float m_pitch = 0.0f;
	float m_fieldOfView = DirectX::XM_PIDIV4;
	float m_aspectRatio = 16.0f / 9.0f;
	float m_nearZ = 0.1f;
	float m_farZ = 1000.0f;
};
