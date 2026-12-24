#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <cstddef>

class Camera;
class DX11Context;
class Window;

namespace DebugUI
{
	struct SceneSettings final
	{
		float cubeRotationSpeed = 1.0f;
		float clearColor[4]{ 0.06f, 0.12f, 0.18f, 1.0f };
	};

	void Init(const Window& window, const DX11Context& graphics);
	void Shutdown() noexcept;
	void BeginFrame(
		Camera& camera,
		float fps,
		float frameTimeMilliseconds,
		SceneSettings& sceneSettings,
		bool cursorLocked,
		const char* modelStatus,
		std::size_t meshCount,
		std::size_t triangleCount,
		std::size_t texturedMeshCount);
	void Render();
	bool ProcessWin32Message(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
}
