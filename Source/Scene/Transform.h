#pragma once

#include <DirectXMath.h>

struct Transform final
{
	DirectX::XMFLOAT3 position{ 0.0f, 0.0f, 0.0f };
	DirectX::XMFLOAT3 rotation{ 0.0f, 0.0f, 0.0f };
	DirectX::XMFLOAT3 scale{ 1.0f, 1.0f, 1.0f };

	DirectX::XMMATRIX GetWorldMatrix() const
	{
		return DirectX::XMMatrixScaling(scale.x, scale.y, scale.z)
			* DirectX::XMMatrixRotationRollPitchYaw(
				DirectX::XMConvertToRadians(rotation.x),
				DirectX::XMConvertToRadians(rotation.y),
				DirectX::XMConvertToRadians(rotation.z))
			* DirectX::XMMatrixTranslation(position.x, position.y, position.z);
	}
};
