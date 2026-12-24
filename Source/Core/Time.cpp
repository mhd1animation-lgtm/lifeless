#include "Time.h"

#include <algorithm>

Time::Time()
	: m_lastFrameTime(Clock::now())
{
}

void Time::Update()
{
	const Clock::time_point now = Clock::now();
	const float deltaSeconds = std::chrono::duration<float>(now - m_lastFrameTime).count();
	m_lastFrameTime = now;

	m_deltaTime = std::clamp(deltaSeconds, 0.0f, 0.1f);
	m_elapsedTime += m_deltaTime;

	m_fpsAccumulator += m_deltaTime;
	++m_frameCount;
	if (m_fpsAccumulator >= 0.5f)
	{
		m_fps = static_cast<float>(m_frameCount) / m_fpsAccumulator;
		m_fpsAccumulator = 0.0f;
		m_frameCount = 0;
	}
}

float Time::GetDeltaTime() const noexcept
{
	return m_deltaTime;
}

float Time::GetFPS() const noexcept
{
	return m_fps;
}
