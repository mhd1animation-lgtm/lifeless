#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "AudioEngine.h"

#include "../Core/Logger.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

struct AudioEngine::Impl final
{
	ma_engine engine{};
	bool initialized = false;
	float masterVolume = 1.0f;
	bool muted = false;
	std::unordered_set<std::string> warnedPaths;
	std::vector<std::unique_ptr<ma_sound>> activeSounds;
};

AudioEngine::AudioEngine()
	: m_impl(std::make_unique<Impl>())
{
}

AudioEngine::~AudioEngine()
{
	Shutdown();
}

bool AudioEngine::Initialize()
{
	if (m_impl->initialized)
	{
		return true;
	}

	const ma_result result = ma_engine_init(nullptr, &m_impl->engine);
	if (result != MA_SUCCESS)
	{
		LOG_ERROR("Audio engine initialization failed: {}.", ma_result_description(result));
		return false;
	}

	m_impl->initialized = true;
	ma_engine_set_volume(&m_impl->engine, m_impl->muted ? 0.0f : m_impl->masterVolume);
	LOG_SUCCESS("Audio engine initialized.");
	return true;
}

void AudioEngine::Shutdown() noexcept
{
	if (m_impl == nullptr || !m_impl->initialized)
	{
		return;
	}

	for (const std::unique_ptr<ma_sound>& sound : m_impl->activeSounds)
	{
		if (sound != nullptr)
		{
			ma_sound_uninit(sound.get());
		}
	}
	m_impl->activeSounds.clear();
	ma_engine_uninit(&m_impl->engine);
	m_impl->initialized = false;
}

bool AudioEngine::IsInitialized() const noexcept
{
	return m_impl != nullptr && m_impl->initialized;
}

void AudioEngine::SetMasterVolume(float volume)
{
	if (m_impl == nullptr)
	{
		return;
	}

	m_impl->masterVolume = std::clamp(std::isfinite(volume) ? volume : 0.0f, 0.0f, 1.0f);
	if (m_impl->initialized)
	{
		ma_engine_set_volume(&m_impl->engine, m_impl->muted ? 0.0f : m_impl->masterVolume);
	}
}

float AudioEngine::GetMasterVolume() const noexcept
{
	return m_impl != nullptr ? m_impl->masterVolume : 0.0f;
}

void AudioEngine::SetMuted(bool muted)
{
	if (m_impl == nullptr)
	{
		return;
	}

	m_impl->muted = muted;
	if (m_impl->initialized)
	{
		ma_engine_set_volume(&m_impl->engine, m_impl->muted ? 0.0f : m_impl->masterVolume);
	}
}

bool AudioEngine::IsMuted() const noexcept
{
	return m_impl != nullptr && m_impl->muted;
}

void AudioEngine::PlayOneShot(const std::string& path, float volume, float pitch)
{
	if (m_impl == nullptr || path.empty())
	{
		return;
	}

	if (!m_impl->initialized)
	{
		if (m_impl->warnedPaths.insert(path).second)
		{
			LOG_WARN("Audio request ignored because the audio engine is not initialized: {}.", path);
		}
		return;
	}

	if (!std::filesystem::is_regular_file(std::filesystem::path(path)))
	{
		if (m_impl->warnedPaths.insert(path).second)
		{
			LOG_WARN("Audio file is not available yet: {}.", path);
		}
		return;
	}

	m_impl->activeSounds.erase(
		std::remove_if(m_impl->activeSounds.begin(), m_impl->activeSounds.end(), [](const std::unique_ptr<ma_sound>& sound)
		{
			if (sound == nullptr)
			{
				return true;
			}
			if (ma_sound_is_playing(sound.get()))
			{
				return false;
			}
			ma_sound_uninit(sound.get());
			return true;
		}),
		m_impl->activeSounds.end());

	std::unique_ptr<ma_sound> sound = std::make_unique<ma_sound>();
	const ma_result result = ma_sound_init_from_file(
		&m_impl->engine,
		path.c_str(),
		MA_SOUND_FLAG_DECODE,
		nullptr,
		nullptr,
		sound.get());
	if (result != MA_SUCCESS)
	{
		if (m_impl->warnedPaths.insert(path).second)
		{
			LOG_WARN("Failed to load audio file '{}': {}.", path, ma_result_description(result));
		}
		return;
	}

	ma_sound_set_volume(sound.get(), std::clamp(std::isfinite(volume) ? volume : 1.0f, 0.0f, 1.0f));
	ma_sound_set_pitch(sound.get(), std::clamp(std::isfinite(pitch) ? pitch : 1.0f, 0.25f, 4.0f));
	if (ma_sound_start(sound.get()) != MA_SUCCESS)
	{
		ma_sound_uninit(sound.get());
		LOG_WARN("Failed to start audio file '{}'.", path);
		return;
	}
	m_impl->activeSounds.push_back(std::move(sound));
}
