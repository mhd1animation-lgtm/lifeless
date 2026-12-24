#pragma once

#include <memory>
#include <string>

class AudioEngine final
{
public:
	AudioEngine();
	~AudioEngine();

	AudioEngine(const AudioEngine&) = delete;
	AudioEngine& operator=(const AudioEngine&) = delete;

	bool Initialize();
	void Shutdown() noexcept;
	bool IsInitialized() const noexcept;

	void SetMasterVolume(float volume);
	float GetMasterVolume() const noexcept;
	void SetMuted(bool muted);
	bool IsMuted() const noexcept;
	void PlayOneShot(const std::string& path, float volume = 1.0f, float pitch = 1.0f);

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
};
