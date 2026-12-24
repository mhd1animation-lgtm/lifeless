#include "Core/Input.h"
#include "Core/Time.h"
#include "Core/Window.h"
#include "Renderer/DX11Context.h"

#include <cstdio>

#include <exception>
#include <iostream>

int main()
{
	try
	{
		Window window(1280, 720, L"lifeless");
		DX11Context graphics;
		graphics.Initialize(window.GetHWND(), window.GetWidth(), window.GetHeight());

		std::uint32_t renderWidth = window.GetWidth();
		std::uint32_t renderHeight = window.GetHeight();
		Time time;
		Input& input = window.GetInput();
		input.SetCursorLocked(true, window.GetHWND());

		while (window.ProcessMessages())
		{
			time.Update();

			const std::uint32_t width = window.GetWidth();
			const std::uint32_t height = window.GetHeight();
			wchar_t title[64]{};
			swprintf(title, 64, L"lifeless | FPS: %.0f", time.GetFPS());
			SetWindowTextW(window.GetHWND(), title);

			if (width == 0 || height == 0)
			{
				input.ResetFrameDeltas();
				Sleep(10);
				continue;
			}

			if (width != renderWidth || height != renderHeight)
			{
				graphics.Resize(width, height);
				renderWidth = width;
				renderHeight = height;
			}

			graphics.BeginFrame(0.06f, 0.12f, 0.18f, 1.0f);
			graphics.EndFrame();
			input.ResetFrameDeltas();
		}
	}
	catch (const std::exception& exception)
	{
		std::cerr << "lifeless failed: " << exception.what() << '\n';
		return 1;
	}

	return 0;
}
