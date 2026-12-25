#pragma once

#include <DirectXMath.h>

#include <string>

class PhysicsWorld;
class Scene;

namespace SceneSerializer
{
	struct SceneSettings final
	{
		DirectX::XMFLOAT3 lightDirection{ -0.4f, 0.8f, -0.5f };
		DirectX::XMFLOAT3 lightColor{ 1.0f, 0.96f, 0.90f };
		float lightIntensity = 4.0f;
		float ambientIntensity = 0.15f;
		float iblIntensity = 0.7f;
		bool enableShadows = true;
		float shadowBias = 0.002f;
		float shadowDistance = 30.0f;
		bool enableSkybox = true;
		bool useNormalMap = true;

		DirectX::XMFLOAT3 playerSpawn{ 0.0f, 1.0f, 5.0f };
		float gravity = -18.0f;
		float eyeHeight = 1.65f;
		float interactDistance = 15.0f;
		float impulseStrength = 10.0f;

		float masterVolume = 1.0f;
		bool mute = false;

		bool simulatePhysics = true;
		DirectX::XMFLOAT4 clearColor{ 0.06f, 0.12f, 0.18f, 1.0f };
	};

	bool SaveScene(
		const Scene& scene,
		const std::string& filePath,
		const SceneSettings& settings);

	bool LoadScene(
		Scene& scene,
		PhysicsWorld& physicsWorld,
		const std::string& filePath,
		SceneSettings& settings);
}
