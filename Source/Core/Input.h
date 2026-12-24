#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <array>

class Input final
{
public:
	~Input();

	void Initialize(HWND hwnd);
	void HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);

	bool IsKeyDown(UINT virtualKey) const noexcept;
	bool IsKeyPressed(UINT virtualKey) const noexcept;

	long GetMouseDeltaX() const noexcept;
	long GetMouseDeltaY() const noexcept;
	bool IsCursorLocked() const noexcept;
	void ResetFrameDeltas() noexcept;

	void SetCursorLocked(bool locked, HWND hwnd);

private:
	void HandleRawInput(LPARAM lParam);

	HWND m_hwnd = nullptr;
	std::array<bool, 256> m_previousKeys{};
	std::array<bool, 256> m_currentKeys{};
	long m_mouseDeltaX = 0;
	long m_mouseDeltaY = 0;
	bool m_cursorLocked = false;
};
