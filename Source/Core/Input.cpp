#include "Input.h"

#include <stdexcept>
#include <vector>

Input::~Input()
{
	if (m_hwnd != nullptr)
	{
		SetCursorLocked(false, m_hwnd);

		RAWINPUTDEVICE rawMouse{};
		rawMouse.usUsagePage = 0x01;
		rawMouse.usUsage = 0x02;
		rawMouse.dwFlags = RIDEV_REMOVE;
		rawMouse.hwndTarget = nullptr;
		RegisterRawInputDevices(&rawMouse, 1, sizeof(rawMouse));
	}
}

void Input::Initialize(HWND hwnd)
{
	m_hwnd = hwnd;

	RAWINPUTDEVICE rawMouse{};
	rawMouse.usUsagePage = 0x01;
	rawMouse.usUsage = 0x02;
	rawMouse.dwFlags = RIDEV_INPUTSINK;
	rawMouse.hwndTarget = hwnd;

	if (RegisterRawInputDevices(&rawMouse, 1, sizeof(rawMouse)) == FALSE)
	{
		throw std::runtime_error("Failed to register raw mouse input.");
	}
}

void Input::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_KEYDOWN:
	case WM_SYSKEYDOWN:
		if (wParam < m_currentKeys.size())
		{
			m_currentKeys[static_cast<std::size_t>(wParam)] = true;
		}
		break;
	case WM_KEYUP:
	case WM_SYSKEYUP:
		if (wParam < m_currentKeys.size())
		{
			m_currentKeys[static_cast<std::size_t>(wParam)] = false;
		}
		break;
	case WM_LBUTTONDOWN:
		m_currentKeys[VK_LBUTTON] = true;
		break;
	case WM_LBUTTONUP:
		m_currentKeys[VK_LBUTTON] = false;
		break;
	case WM_RBUTTONDOWN:
		m_currentKeys[VK_RBUTTON] = true;
		break;
	case WM_RBUTTONUP:
		m_currentKeys[VK_RBUTTON] = false;
		break;
	case WM_INPUT:
		HandleRawInput(lParam);
		break;
	default:
		break;
	}
}

bool Input::IsKeyDown(UINT virtualKey) const noexcept
{
	return virtualKey < m_currentKeys.size() && m_currentKeys[virtualKey];
}

bool Input::IsKeyPressed(UINT virtualKey) const noexcept
{
	return virtualKey < m_currentKeys.size()
		&& m_currentKeys[virtualKey]
		&& !m_previousKeys[virtualKey];
}

long Input::GetMouseDeltaX() const noexcept
{
	return m_mouseDeltaX;
}

long Input::GetMouseDeltaY() const noexcept
{
	return m_mouseDeltaY;
}

bool Input::IsCursorLocked() const noexcept
{
	return m_cursorLocked;
}

void Input::ResetFrameDeltas() noexcept
{
	m_mouseDeltaX = 0;
	m_mouseDeltaY = 0;
	m_previousKeys = m_currentKeys;
}

void Input::SetCursorLocked(bool locked, HWND hwnd)
{
	m_hwnd = hwnd;
	if (locked == m_cursorLocked)
	{
		if (locked)
		{
			RECT clientRect{};
			GetClientRect(hwnd, &clientRect);
			POINT center{ (clientRect.left + clientRect.right) / 2,
				(clientRect.top + clientRect.bottom) / 2 };
			ClientToScreen(hwnd, &center);
			SetCursorPos(center.x, center.y);
		}
		return;
	}

	m_cursorLocked = locked;
	if (locked)
	{
		RECT clientRect{};
		GetClientRect(hwnd, &clientRect);
		POINT topLeft{ clientRect.left, clientRect.top };
		POINT bottomRight{ clientRect.right, clientRect.bottom };
		ClientToScreen(hwnd, &topLeft);
		ClientToScreen(hwnd, &bottomRight);
		RECT clipRect{ topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
		ClipCursor(&clipRect);
		while (ShowCursor(FALSE) >= 0)
		{
		}
		POINT center{ (topLeft.x + bottomRight.x) / 2, (topLeft.y + bottomRight.y) / 2 };
		SetCursorPos(center.x, center.y);
	}
	else
	{
		ClipCursor(nullptr);
		while (ShowCursor(TRUE) < 0)
		{
		}
	}
}

void Input::HandleRawInput(LPARAM lParam)
{
	UINT size = 0;
	if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0)
	{
		return;
	}

	std::vector<BYTE> buffer(size);
	if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size)
	{
		return;
	}

	const RAWINPUT* raw = reinterpret_cast<const RAWINPUT*>(buffer.data());
	if (raw->header.dwType == RIM_TYPEMOUSE)
	{
		m_mouseDeltaX += raw->data.mouse.lLastX;
		m_mouseDeltaY += raw->data.mouse.lLastY;
	}
}
