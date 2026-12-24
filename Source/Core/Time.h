#pragma once

#include <chrono>
#include <cstdint>

class Time final
{
public:
	Time();

	void Update();
	float GetDeltaTime() const noexcept;
	float GetFPS() const noexcept;

private:
	using Clock = std::chrono::steady_clock;

	Clock::time_point m_lastFrameTime{};
	float m_deltaTime = 0.0f;
	float m_elapsedTime = 0.0f;
	float m_fpsAccumulator = 0.0f;
	float m_fps = 0.0f;
	std::uint32_t m_frameCount = 0;
};
