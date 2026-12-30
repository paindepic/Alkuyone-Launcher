#include "sound.hpp"

#include "logger.hpp"

#include <aurore.hpp>

#include <switch.h>
#include <switch/audio/audio.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

namespace alkuone::sound {
namespace {

namespace a = aurore;

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
constexpr int kMaxFrames = 3840;        // 80 ms max per tone
constexpr size_t kBufferBytes = 0x4000; // 16 KB per buffer, aligned to 0x1000
constexpr int kBufferCount = 4;         // ring of buffers handed to audout

struct Tone {
    float freqStart;
    float freqEnd;
    int ms;
    float volume; // 0..1 (kept low: sounds stay discreet)
};

Tone toneFor(a::Sound sound) {
    switch (sound) {
        case a::SOUND_FOCUS_CHANGE:
        case a::SOUND_FOCUS_SIDEBAR:
        case a::SOUND_TOUCH:
        case a::SOUND_SLIDER_TICK:
            return { 1180.0f, 1320.0f, 16, 0.055f };
        case a::SOUND_CLICK:
        case a::SOUND_CLICK_SIDEBAR:
        case a::SOUND_SLIDER_RELEASE:
        case a::SOUND_TOUCH_UNFOCUS:
            return { 1560.0f, 1980.0f, 28, 0.075f };
        case a::SOUND_BACK:
            return { 980.0f, 760.0f, 30, 0.070f };
        case a::SOUND_FOCUS_ERROR:
        case a::SOUND_CLICK_ERROR:
            return { 420.0f, 330.0f, 55, 0.085f };
        case a::SOUND_HONK:
            return { 520.0f, 440.0f, 70, 0.080f };
        default:
            return { 0.0f, 0.0f, 0, 0.0f };
    }
}

// Navigation sounds are generated tones (no audio files) handed to the Switch
// audio output on the calling thread: no worker thread, no mutex, no waiting.
// Each tone is rendered into the next free buffer of a small ring and
// appended to audout, which plays the queued tones in order in the
// background. When the ring is busy the tone is dropped, so the interface
// never slows down or fails because of sound.
class NavAudioPlayer : public aurore::AudioPlayer {
  public:
    bool load(a::Sound) override { return true; }

    bool play(a::Sound sound, float pitch) override {
        if (!enabled_.load(std::memory_order_relaxed) || !outputReady_) {
            return false;
        }
        const Tone tone = toneFor(sound);
        if (tone.ms <= 0) {
            return false;
        }
        const int slot = nextSlot_;
        AudioOutBuffer& buffer = buffers_[slot];
        bool busy = false;
        if (R_FAILED(audoutContainsAudioOutBuffer(&buffer, &busy)) || busy) {
            return false;
        }
        render(samples_[slot], tone, pitch);
        buffer.next = nullptr;
        buffer.buffer = samples_[slot];
        buffer.buffer_size = kBufferBytes;
        // audout wants the sample count aligned to 16 bytes: pad with silence.
        const u64 rawBytes = static_cast<u64>(frames_) * kChannels * sizeof(s16);
        buffer.data_size = (rawBytes + 15ULL) & ~15ULL;
        buffer.data_offset = 0;
        if (R_FAILED(audoutAppendAudioOutBuffer(&buffer))) {
            return false;
        }
        nextSlot_ = (slot + 1) % kBufferCount;
        return true;
    }

    void setEnabled(bool on) {
        enabled_.store(on, std::memory_order_relaxed);
        if (on && !outputReady_) {
            openOutput();
        }
    }
    bool enabled() const { return enabled_.load(std::memory_order_relaxed); }
    bool outputReady() const { return static_cast<bool>(outputReady_); }

    bool openOutput() {
        if (outputReady_) {
            return true;
        }
        Result rc = audoutInitialize();
        if (R_FAILED(rc)) {
            if (!reportedFailure_) {
                reportedFailure_ = true;
                addLog(LogSource::LAUNCHER, "Sound: audio service unavailable, navigation sounds off");
            }
            return false;
        }
        static const char* kNames[] = { "switch", "default", "" };
        bool opened = false;
        for (const char* name : kNames) {
            char outName[0x80] = {};
            u32 rate = 0;
            u32 channels = 0;
            PcmFormat format = PcmFormat_Int16;
            AudioOutState state = AudioOutState_Stopped;
            rc = audoutOpenAudioOut(name, outName, kSampleRate, kChannels, &rate, &channels, &format, &state);
            if (R_SUCCEEDED(rc)) {
                opened = true;
                sampleRate_ = rate > 0 ? static_cast<int>(rate) : kSampleRate;
                break;
            }
        }
        if (!opened) {
            audoutExit();
            if (!reportedFailure_) {
                reportedFailure_ = true;
                addLog(LogSource::LAUNCHER, "Sound: no audio output, navigation sounds off");
            }
            return false;
        }
        rc = audoutStartAudioOut();
        if (R_FAILED(rc)) {
            audoutExit();
            if (!reportedFailure_) {
                reportedFailure_ = true;
                addLog(LogSource::LAUNCHER, "Sound: audio output did not start, navigation sounds off");
            }
            return false;
        }
        outputReady_ = true;
        return true;
    }

  private:
    void render(s16* out, const Tone& tone, float pitch) {
        const int rate = sampleRate_ > 0 ? sampleRate_ : kSampleRate;
        frames_ = (rate * tone.ms) / 1000;
        if (frames_ > kMaxFrames) {
            frames_ = kMaxFrames;
        }
        const int fade = rate / 250; // 4 ms fade in / out
        if (fade * 2 >= frames_) {
            frames_ = fade * 2 + 2;
        }
        const float pi2 = 6.28318530718f;
        const float p = pitch > 0.1f ? pitch : 1.0f;
        double phase = 0.0;
        for (int i = 0; i < frames_; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(frames_ - 1);
            const float freq = (tone.freqStart + (tone.freqEnd - tone.freqStart) * t) * p;
            phase += pi2 * freq / static_cast<float>(rate);
            float env = 1.0f;
            if (i < fade) {
                env = static_cast<float>(i) / static_cast<float>(fade);
            } else if (i > frames_ - fade) {
                env = static_cast<float>(frames_ - 1 - i) / static_cast<float>(fade);
            }
            const float sample = std::sin(static_cast<float>(phase)) * env * tone.volume;
            const s16 pcm = static_cast<s16>(sample * 32767.0f);
            out[i * 2] = pcm;
            out[i * 2 + 1] = pcm;
        }
        // Zero the tail so the next, shorter tone never reuses old samples.
        for (int i = frames_ * kChannels; i < (frames_ + 8) * kChannels && i < kMaxFrames * kChannels; ++i) {
            out[i] = 0;
        }
    }

    std::atomic<bool> enabled_{ true };
    bool reportedFailure_ = false;
    bool outputReady_ = false;
    int sampleRate_ = kSampleRate;
    int frames_ = 0;
    int nextSlot_ = 0;
    alignas(0x1000) s16 samples_[kBufferCount][kBufferBytes / sizeof(s16)] = {};
    AudioOutBuffer buffers_[kBufferCount] = {};
};

NavAudioPlayer g_player;

} // namespace

void init(bool enabled) {
    traceStartup("sound.enter");
    g_player.setEnabled(enabled);
    traceStartup("sound.enabled");
    a::Application::setAudioPlayer(&g_player);
    traceStartup("sound.player");
    addLog(LogSource::LAUNCHER, std::string("Sound: output ") + (g_player.outputReady() ? "ready" : "off"));
    traceStartup("sound.logged");
}

void setEnabled(bool enabled) {
    g_player.setEnabled(enabled);
}

bool enabled() {
    return g_player.enabled();
}

} // namespace alkuone::sound
