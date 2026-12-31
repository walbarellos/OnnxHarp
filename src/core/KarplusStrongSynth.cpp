#include "core/KarplusStrongSynth.hpp"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace airharp::core {

namespace {
constexpr float kTwoPi = 6.28318530718f;
}

struct KarplusStrongSynth::Impl {
    ma_device device{};
    bool deviceInitialized = false;
};

static void audioCallback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount) {
    auto* synth = static_cast<KarplusStrongSynth*>(pDevice->pUserData);
    if (!synth) return;
    synth->processAudio(static_cast<float*>(pOutput), static_cast<uint32_t>(frameCount));
}

KarplusStrongSynth::KarplusStrongSynth() : impl_(std::make_unique<Impl>()) {}

KarplusStrongSynth::~KarplusStrongSynth() {
    shutdown();
}

bool KarplusStrongSynth::init(uint32_t sampleRate) {
    sampleRate_ = sampleRate;

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = sampleRate_;
    config.periodSizeInFrames = 256;
    config.dataCallback = audioCallback;
    config.pUserData = this;

    if (ma_device_init(nullptr, &config, &impl_->device) != MA_SUCCESS) {
        std::cerr << "[Audio] Failed to initialize miniaudio playback device.\n";
        return false;
    }
    impl_->deviceInitialized = true;

    if (ma_device_start(&impl_->device) != MA_SUCCESS) {
        std::cerr << "[Audio] Failed to start miniaudio playback device.\n";
        ma_device_uninit(&impl_->device);
        impl_->deviceInitialized = false;
        return false;
    }

    running_ = true;
    return true;
}

void KarplusStrongSynth::shutdown() {
    if (impl_ && impl_->deviceInitialized) {
        ma_device_uninit(&impl_->device);
        impl_->deviceInitialized = false;
    }
    running_ = false;
}

void KarplusStrongSynth::pushCommand(const SynthCommand& cmd) {
    if (!running_) return;
    size_t w = writeIdx_.load(std::memory_order_relaxed);
    size_t nextW = (w + 1) % kQueueCapacity;
    if (nextW == readIdx_.load(std::memory_order_acquire)) {
        return;
    }
    queue_[w] = cmd;
    writeIdx_.store(nextW, std::memory_order_release);
}

void KarplusStrongSynth::pluck(float frequency, float velocity, float brightness) {
    SynthCommand cmd;
    cmd.type = SynthCmdType::PluckString;
    cmd.frequency = std::clamp(frequency, 55.0f, 2400.0f);
    cmd.velocity = std::clamp(velocity, 0.12f, 1.0f);
    cmd.brightness = std::clamp(brightness, 0.15f, 0.95f);
    float pitchNorm = std::clamp((cmd.frequency - 80.0f) / 1200.0f, 0.0f, 1.0f);
    cmd.decay = 0.9978f - pitchNorm * 0.0045f;
    pushCommand(cmd);
}

void KarplusStrongSynth::triggerOrbPulse(float frequency, float intensity) {
    SynthCommand cmd;
    cmd.type = SynthCmdType::TriggerOrbPulse;
    cmd.frequency = std::clamp(frequency, 65.0f, 1200.0f);
    cmd.velocity = std::clamp(intensity, 0.2f, 1.0f);
    pushCommand(cmd);
}

void KarplusStrongSynth::triggerCrush(float frequency) {
    SynthCommand cmd;
    cmd.type = SynthCmdType::TriggerCrush;
    cmd.frequency = std::clamp(frequency, 90.0f, 600.0f);
    cmd.velocity = 1.0f;
    pushCommand(cmd);
}

void KarplusStrongSynth::setLiveDrone(bool active, float frequency, float energyNorm) {
    droneActive_.store(active, std::memory_order_relaxed);
    droneTargetFreq_.store(std::clamp(frequency, 65.0f, 880.0f), std::memory_order_relaxed);
    droneTargetEnergy_.store(std::clamp(energyNorm, 0.0f, 1.0f), std::memory_order_relaxed);
}

float KarplusStrongSynth::nextNoise() {
    uint32_t x = rngState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return (static_cast<float>(x & 0xFFFFu) / 32767.5f) - 1.0f;
}

void KarplusStrongSynth::triggerStringVoice(const SynthCommand& cmd) {
    size_t chosen = nextStringHint_;
    float minEnergy = 1e9f;
    bool foundFree = false;

    for (size_t i = 0; i < kMaxStringVoices; ++i) {
        size_t idx = (nextStringHint_ + i) % kMaxStringVoices;
        if (!stringVoices_[idx].active) {
            chosen = idx;
            foundFree = true;
            break;
        }
        if (stringVoices_[idx].energy < minEnergy) {
            minEnergy = stringVoices_[idx].energy;
            chosen = idx;
        }
    }
    if (!foundFree) nextStringHint_ = (chosen + 1) % kMaxStringVoices;

    StringVoice& v = stringVoices_[chosen];
    size_t delayLen = static_cast<size_t>(std::round(static_cast<float>(sampleRate_) / cmd.frequency));
    v.length = std::clamp(delayLen, size_t{16}, kMaxDelaySamples - 1);
    v.index = 0;
    v.decay = cmd.decay;
    v.brightness = cmd.brightness;
    v.prevSample = 0.0f;

    float pan = std::clamp((std::log2(cmd.frequency / 110.0f) / 4.0f) - 0.5f, -0.45f, 0.45f);
    float angle = (pan + 0.5f) * 1.5707963f;
    v.panL = std::cos(angle);
    v.panR = std::sin(angle);

    float lp = 0.0f;
    float lpAlpha = 0.25f + 0.65f * cmd.brightness;
    float mean = 0.0f;
    for (size_t i = 0; i < v.length; ++i) {
        float n = nextNoise();
        lp = lp + lpAlpha * (n - lp);
        v.buffer[i] = lp * cmd.velocity * 0.42f;
        mean += v.buffer[i];
    }
    mean /= static_cast<float>(v.length);
    for (size_t i = 0; i < v.length; ++i) {
        v.buffer[i] -= mean;
    }

    v.energy = cmd.velocity;
    v.active = true;
}

void KarplusStrongSynth::triggerOrbVoice(const SynthCommand& cmd) {
    size_t chosen = nextOrbHint_;
    for (size_t i = 0; i < kMaxOrbVoices; ++i) {
        size_t idx = (nextOrbHint_ + i) % kMaxOrbVoices;
        if (!orbVoices_[idx].active) {
            chosen = idx;
            break;
        }
    }
    nextOrbHint_ = (chosen + 1) % kMaxOrbVoices;

    OrbVoice& o = orbVoices_[chosen];
    o.freq = cmd.frequency;
    o.phase1 = 0.0f;
    o.phase2 = 0.0f;
    o.phaseSub = 0.0f;
    o.phaseMod = 0.0f;
    o.env = 1.0f;
    o.amp = cmd.velocity * 0.34f;
    o.panL = 0.707f;
    o.panR = 0.707f;
    o.active = true;
}

void KarplusStrongSynth::triggerCrushVoice(const SynthCommand& cmd) {
    CrushVoice& c = crushVoices_[nextCrushHint_];
    nextCrushHint_ = (nextCrushHint_ + 1) % crushVoices_.size();
    c.phase = 0.0f;
    c.freq = cmd.frequency;
    c.env = 1.0f;
    c.noiseEnv = 1.0f;
    c.lp = 0.0f;
    c.active = true;
}

void KarplusStrongSynth::processAudio(float* outInterleavedStereo, uint32_t frameCount) {
    while (true) {
        size_t r = readIdx_.load(std::memory_order_relaxed);
        if (r == writeIdx_.load(std::memory_order_acquire)) break;
        SynthCommand cmd = queue_[r];
        readIdx_.store((r + 1) % kQueueCapacity, std::memory_order_release);
        if (cmd.type == SynthCmdType::PluckString) {
            triggerStringVoice(cmd);
        } else if (cmd.type == SynthCmdType::TriggerOrbPulse) {
            triggerOrbVoice(cmd);
        } else {
            triggerCrushVoice(cmd);
        }
    }

    const float invSr = 1.0f / static_cast<float>(sampleRate_);
    const bool droneOn = droneActive_.load(std::memory_order_relaxed);
    const float targetDroneFreq = droneTargetFreq_.load(std::memory_order_relaxed);
    const float targetDroneGain = droneOn ? (0.06f + 0.16f * droneTargetEnergy_.load(std::memory_order_relaxed)) : 0.0f;

    for (uint32_t f = 0; f < frameCount; ++f) {
        float mixL = 0.0f;
        float mixR = 0.0f;

        // 1. Karplus-Strong plucked strings
        for (auto& v : stringVoices_) {
            if (!v.active) continue;
            float current = v.buffer[v.index];
            size_t nextIdx = (v.index + 1 < v.length) ? (v.index + 1) : 0;
            float next = v.buffer[nextIdx];
            float avg = 0.5f * (current + next);
            float filtered = v.decay * (v.brightness * avg + (1.0f - v.brightness) * v.prevSample);
            v.prevSample = filtered;
            v.buffer[v.index] = filtered;
            v.index = nextIdx;

            mixL += current * v.panL;
            mixR += current * v.panR;

            v.energy = 0.9992f * v.energy + 0.0008f * std::fabs(current);
            if (v.energy < 0.00025f) v.active = false;
        }

        // 2. Energy Orb resonant FM/harmonic bursts
        for (auto& o : orbVoices_) {
            if (!o.active) continue;
            float mod = std::sin(o.phaseMod) * (1.6f * o.env);
            float s1 = std::sin(o.phase1 + mod);
            float s2 = std::sin(o.phase2) * 0.45f;     // Perfect 5th shimmer
            float sub = std::sin(o.phaseSub) * 0.55f;  // Sub-bass energy thump
            float sample = (s1 + s2 + sub) * o.env * o.amp;

            mixL += sample * o.panL;
            mixR += sample * o.panR;

            o.phase1 += kTwoPi * o.freq * invSr;
            o.phase2 += kTwoPi * (o.freq * 1.4983f) * invSr;
            o.phaseSub += kTwoPi * (o.freq * 0.5f) * invSr;
            o.phaseMod += kTwoPi * (o.freq * 2.0f) * invSr;
            if (o.phase1 > kTwoPi) o.phase1 -= kTwoPi;
            if (o.phase2 > kTwoPi) o.phase2 -= kTwoPi;
            if (o.phaseSub > kTwoPi) o.phaseSub -= kTwoPi;
            if (o.phaseMod > kTwoPi) o.phaseMod -= kTwoPi;

            o.env *= 0.999935f; // Lush ~1.5s cosmic decay
            if (o.env < 0.001f) o.active = false;
        }

        // 2B. Fist-Crush Implosion + Crystal Shatter burst
        for (auto& c : crushVoices_) {
            if (!c.active) continue;
            float sub = std::sin(c.phase) * c.env * 0.48f;
            float n = nextNoise();
            c.lp += 0.35f * (n - c.lp);
            float crack = (n - c.lp) * c.noiseEnv * 0.38f; // Crisp high-freq shatter
            float sample = sub + crack;
            mixL += sample;
            mixR += sample;

            c.phase += kTwoPi * c.freq * invSr;
            if (c.phase > kTwoPi) c.phase -= kTwoPi;
            c.freq = std::max(38.0f, c.freq * 0.99982f); // Punchy pitch drop!
            c.env *= 0.99980f;
            c.noiseEnv *= 0.99965f;
            if (c.env < 0.001f && c.noiseEnv < 0.001f) c.active = false;
        }

        // 3. Continuous plasma energy drone while charging/expanding between hands
        droneFreqSmooth_ += (targetDroneFreq - droneFreqSmooth_) * 0.0015f;
        droneGainSmooth_ += (targetDroneGain - droneGainSmooth_) * 0.0015f;
        if (droneGainSmooth_ > 0.0005f) {
            float lfo = 0.78f + 0.22f * std::sin(dronePhaseLfo_);
            float crackle = nextNoise() * 0.08f * droneGainSmooth_;
            float dL = (std::sin(dronePhase1_) * 0.6f + std::sin(dronePhaseSub_) * 0.55f + std::sin(dronePhase2_ * 1.004f) * 0.35f) * lfo * droneGainSmooth_ + crackle;
            float dR = (std::sin(dronePhase1_ + 0.4f) * 0.6f + std::sin(dronePhaseSub_) * 0.55f + std::sin(dronePhase2_ * 0.996f) * 0.35f) * lfo * droneGainSmooth_ - crackle;
            mixL += dL;
            mixR += dR;

            dronePhase1_ += kTwoPi * droneFreqSmooth_ * invSr;
            dronePhase2_ += kTwoPi * (droneFreqSmooth_ * 1.5f) * invSr;
            dronePhaseSub_ += kTwoPi * (droneFreqSmooth_ * 0.5f) * invSr;
            dronePhaseLfo_ += kTwoPi * 5.5f * invSr;
            if (dronePhase1_ > kTwoPi) dronePhase1_ -= kTwoPi;
            if (dronePhase2_ > kTwoPi) dronePhase2_ -= kTwoPi;
            if (dronePhaseSub_ > kTwoPi) dronePhaseSub_ -= kTwoPi;
            if (dronePhaseLfo_ > kTwoPi) dronePhaseLfo_ -= kTwoPi;
        }

        outInterleavedStereo[f * 2 + 0] = std::tanh(mixL);
        outInterleavedStereo[f * 2 + 1] = std::tanh(mixR);
    }

    int activeCount = (droneGainSmooth_ > 0.002f) ? 1 : 0;
    for (const auto& v : stringVoices_) if (v.active) ++activeCount;
    for (const auto& o : orbVoices_) if (o.active) ++activeCount;
    activeVoices_.store(activeCount, std::memory_order_relaxed);
}

} // namespace airharp::core
