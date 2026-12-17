#pragma once
#include "gmc/audio/AudioMixer.hpp"
#include <memory>
#include <mutex>

namespace gmc::audio {

// Platform output device: OpenSL ES on Android and waveOut on Windows.
// AudioMixer remains the deterministic software mixing layer.
class AudioDevice final {
public:
    AudioDevice();
    ~AudioDevice();
    AudioDevice(const AudioDevice&)=delete;
    AudioDevice& operator=(const AudioDevice&)=delete;

    [[nodiscard]] bool Start();
    void Stop() noexcept;
    [[nodiscard]] bool IsRunning() const noexcept;

    [[nodiscard]] VoiceHandle Play(std::shared_ptr<const AudioClip> clip,
                                   float volume=1.0f,float pan=0.0f,bool loop=false);
    bool StopVoice(VoiceHandle voice) noexcept;
    bool SetVolume(VoiceHandle voice,float volume) noexcept;
    bool SetPan(VoiceHandle voice,float pan) noexcept;
    bool SetPitch(VoiceHandle voice,float pitch) noexcept;
    bool SetLooping(VoiceHandle voice,bool loop) noexcept;
    bool Pause(VoiceHandle voice) noexcept;
    bool Resume(VoiceHandle voice) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    mutable std::mutex mutex_;
    AudioMixer mixer_;
};

} // namespace gmc::audio
