#include "Window.h"

#include "../UI/DebugUI.h"

#include <stdexcept>

namespace
{
	constexpr wchar_t WINDOW_CLASS_NAME[] = L"LifelessWindowClass";
}

Window::Window(std::uint32_t width, std::uint32_t height, const wchar_t* title)
	: m_instance(GetModuleHandleW(nullptr)), m_width(width), m_height(height)
{
	if (width == 0 || height == 0 || title == nullptr)
	{
		throw std::invalid_argument("Window requires a non-zero size and a title.");
	}

	WNDCLASSEXW windowClass{};
	windowClass.cbSize = sizeof(windowClass);
	windowClass.style = CS_HREDRAW | CS_VREDRAW;
	windowClass.lpfnWndProc = WindowProc;
	windowClass.hInstance = m_instance;
	windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	windowClass.lpszClassName = WINDOW_CLASS_NAME;

	if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
	{
		throw std::runtime_error("Failed to register the window class.");
	}

	RECT windowRect{ 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
	if (!AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE))
	{
		UnregisterClassW(WINDOW_CLASS_NAME, m_instance);
		throw std::runtime_error("Failed to calculate the window size.");
	}

	m_hwnd = CreateWindowExW(
		0,
		WINDOW_CLASS_NAME,
		title,
		WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		windowRect.right - windowRect.left,
		windowRect.bottom - windowRect.top,
		nullptr,
		nullptr,
		m_instance,
		this);

	if (m_hwnd == nullptr)
	{
		UnregisterClassW(WINDOW_CLASS_NAME, m_instance);
		throw std::runtime_error("Failed to create the window.");
	}

	m_input.Initialize(m_hwnd);
	ShowWindow(m_hwnd, SW_SHOW);
	UpdateWindow(m_hwnd);
}

Window::~Window()
{
	if (m_hwnd != nullptr)
	{
		m_input.SetCursorLocked(false, m_hwnd);
		DestroyWindow(m_hwnd);
		UnregisterClassW(WINDOW_CLASS_NAME, m_instance);
	}
}

bool Window::ProcessMessages()
{
	MSG message{};
	while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
	{
		if (message.message == WM_QUIT)
		{
			return false;
		}

		TranslateMessage(&message);
		DispatchMessageW(&message);
	}

	return true;
}

HWND Window::GetHWND() const noexcept
{
	return m_hwnd;
}

Input& Window::GetInput() noexcept
{
	return m_input;
}

const Input& Window::GetInput() const noexcept
{
	return m_input;
}

std::uint32_t Window::GetWidth() const noexcept
{
	return m_width;
}

std::uint32_t Window::GetHeight() const noexcept
{
	return m_height;
}

LRESULT CALLBACK Window::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	Window* window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	if (window != nullptr)
	{
		if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP
			|| message == WM_INPUT || message == WM_LBUTTONDOWN || message == WM_LBUTTONUP
			|| message == WM_RBUTTONDOWN || message == WM_RBUTTONUP)
		{
			window->m_input.HandleMessage(message, wParam, lParam);
		}
		if (message == WM_KEYDOWN && wParam == VK_ESCAPE
			&& (lParam & (1LL << 30)) == 0 && !window->m_input.IsCursorLocked() && !DebugUI::IsConsoleOpen())
		{
			PostMessageW(hwnd, WM_CLOSE, 0, 0);
		}
	}

	if (DebugUI::ProcessWin32Message(hwnd, message, wParam, lParam))
	{
		return TRUE;
	}

	if (message == WM_NCCREATE)
	{
		const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
		window = static_cast<Window*>(createStruct->lpCreateParams);
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
	}

	if (window != nullptr)
	{
		switch (message)
		{
		case WM_SIZE:
			window->m_width = static_cast<std::uint32_t>(LOWORD(lParam));
			window->m_height = static_cast<std::uint32_t>(HIWORD(lParam));
			return 0;
		case WM_DESTROY:
			PostQuitMessage(0);
			return 0;
		default:
			break;
		}
	}

	return DefWindowProcW(hwnd, message, wParam, lParam);
}
