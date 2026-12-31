#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace airharp::core {

enum class SynthCmdType : uint8_t {
    PluckString = 0,
    TriggerOrbPulse = 1,
    TriggerCrush = 2
};

struct SynthCommand {
    SynthCmdType type = SynthCmdType::PluckString;
    float frequency = 440.0f;
    float velocity = 0.8f;   // [0.1, 1.0]
    float brightness = 0.7f; // [0.1, 1.0]
    float decay = 0.996f;    // [0.985, 0.9985]
};

class KarplusStrongSynth {
public:
    KarplusStrongSynth();
    ~KarplusStrongSynth();

    KarplusStrongSynth(const KarplusStrongSynth&) = delete;
    KarplusStrongSynth& operator=(const KarplusStrongSynth&) = delete;

    bool init(uint32_t sampleRate = 48000);
    void shutdown();

    // Thread-safe, lock-free triggers from UI/physics thread
    void pluck(float frequency, float velocity = 0.85f, float brightness = 0.75f);
    void triggerOrbPulse(float frequency, float intensity = 0.85f);
    void triggerCrush(float frequency = 180.0f);

    // Continuous live energy drone while charging/expanding an Energy Sphere between hands
    void setLiveDrone(bool active, float frequency, float energyNorm);

    int activeVoiceCount() const { return activeVoices_.load(std::memory_order_relaxed); }
    bool isRunning() const { return running_; }

    // Called from miniaudio real-time callback
    void processAudio(float* outInterleavedStereo, uint32_t frameCount);

private:
    static constexpr size_t kMaxStringVoices = 24;
    static constexpr size_t kMaxOrbVoices = 8;
    static constexpr size_t kQueueCapacity = 64;
    static constexpr size_t kMaxDelaySamples = 2048;

    struct StringVoice {
        std::array<float, kMaxDelaySamples> buffer{};
        size_t length = 128;
        size_t index = 0;
        float decay = 0.996f;
        float brightness = 0.75f;
        float prevSample = 0.0f;
        float panL = 0.707f;
        float panR = 0.707f;
        float energy = 0.0f;
        bool active = false;
    };

    struct OrbVoice {
        float phase1 = 0.0f;
        float phase2 = 0.0f;
        float phaseSub = 0.0f;
        float phaseMod = 0.0f;
        float freq = 220.0f;
        float env = 0.0f;
        float amp = 0.0f;
        float panL = 0.707f;
        float panR = 0.707f;
        bool active = false;
    };

    struct CrushVoice {
        float phase = 0.0f;
        float freq = 180.0f;
        float env = 0.0f;
        float noiseEnv = 0.0f;
        float lp = 0.0f;
        bool active = false;
    };

    void pushCommand(const SynthCommand& cmd);
    void triggerStringVoice(const SynthCommand& cmd);
    void triggerOrbVoice(const SynthCommand& cmd);
    void triggerCrushVoice(const SynthCommand& cmd);
    float nextNoise();

    struct Impl;
    std::unique_ptr<Impl> impl_;

    uint32_t sampleRate_ = 48000;
    bool running_ = false;
    uint32_t rngState_ = 0x13579BDFu;
    size_t nextStringHint_ = 0;
    size_t nextOrbHint_ = 0;

    std::array<StringVoice, kMaxStringVoices> stringVoices_{};
    std::array<OrbVoice, kMaxOrbVoices> orbVoices_{};
    std::array<CrushVoice, 4> crushVoices_{};
    size_t nextCrushHint_ = 0;
    std::atomic<int> activeVoices_{0};

    // Live energy sphere charging drone state (atomic control params)
    std::atomic<bool> droneActive_{false};
    std::atomic<float> droneTargetFreq_{180.0f};
    std::atomic<float> droneTargetEnergy_{0.0f};
    float droneFreqSmooth_ = 180.0f;
    float droneGainSmooth_ = 0.0f;
    float dronePhase1_ = 0.0f;
    float dronePhase2_ = 0.0f;
    float dronePhaseSub_ = 0.0f;
    float dronePhaseLfo_ = 0.0f;

    // Single-producer single-consumer lock-free ring buffer
    std::array<SynthCommand, kQueueCapacity> queue_{};
    std::atomic<size_t> writeIdx_{0};
    std::atomic<size_t> readIdx_{0};
};

} // namespace airharp::core
