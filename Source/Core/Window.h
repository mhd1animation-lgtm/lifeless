#pragma once

#include "Input.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <cstdint>

class Window final
{
public:
	Window(std::uint32_t width, std::uint32_t height, const wchar_t* title);
	~Window();

	Window(const Window&) = delete;
	Window& operator=(const Window&) = delete;

	bool ProcessMessages();
	HWND GetHWND() const noexcept;
	Input& GetInput() noexcept;
	const Input& GetInput() const noexcept;
	std::uint32_t GetWidth() const noexcept;
	std::uint32_t GetHeight() const noexcept;

private:
	static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

	HINSTANCE m_instance = nullptr;
	HWND m_hwnd = nullptr;
	std::uint32_t m_width = 0;
	std::uint32_t m_height = 0;
	Input m_input;
};
