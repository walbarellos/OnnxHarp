#pragma once

#include "core/Types.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace airharp::data {

struct TrackerSnapshot {
    std::array<core::HandData, 2> hands{};
    std::vector<uint8_t> rgbFrame; // Tightly packed RGB24 for Raylib Texture2D
    int frameWidth = 0;
    int frameHeight = 0;
    uint64_t frameSeq = 0;
    float trackerFps = 0.0f;
    bool cameraOnline = false;
};

enum class BgMode : int {
    CyberGrid = 0,
    DarkStudio = 1,
    BokehBlur = 2,
    Original = 3,
    Count = 4
};

inline const char* bgModeName(BgMode m) {
    switch (m) {
        case BgMode::CyberGrid:  return "Cyber Grid";
        case BgMode::DarkStudio: return "Dark Studio";
        case BgMode::BokehBlur:  return "Bokeh Blur";
        case BgMode::Original:   return "Original";
        default:                 return "Cyber Grid";
    }
}

class HandTracker {
public:
    HandTracker();
    ~HandTracker();

    HandTracker(const HandTracker&) = delete;
    HandTracker& operator=(const HandTracker&) = delete;

    // cameraSource: "" (auto-probe /dev/video10 then 0..2), "/dev/video10", "0", or "http://..."
    bool start(const std::string& palmModelPath,
               const std::string& handModelPath,
               const std::string& segModelPath = "",
               const std::string& cameraSource = "");
    void stop();

    // Non-blocking snapshot copy for the Raylib render thread
    void getSnapshot(TrackerSnapshot& outSnapshot, bool copyFrameIfNew, uint64_t lastSeq);

    void cycleRotation() { rotationSteps_.store((rotationSteps_.load(std::memory_order_relaxed) + 1) % 4, std::memory_order_relaxed); }
    int rotationDegrees() const { return rotationSteps_.load(std::memory_order_relaxed) * 90; }
    void setRotationSteps(int steps) { rotationSteps_.store(((steps % 4) + 4) % 4, std::memory_order_relaxed); }

    void cycleBgMode() { bgMode_.store((bgMode_.load(std::memory_order_relaxed) + 1) % static_cast<int>(BgMode::Count), std::memory_order_relaxed); }
    BgMode bgMode() const { return static_cast<BgMode>(bgMode_.load(std::memory_order_relaxed)); }

    bool isCameraOnline() const { return cameraOnline_.load(std::memory_order_relaxed); }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

    void workerLoop(std::string palmModelPath, std::string handModelPath, std::string segModelPath, std::string cameraSource);

    std::thread worker_;
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> cameraOnline_{false};
    std::atomic<int> rotationSteps_{1}; // Default 90 deg CW for upright phone rear camera
    std::atomic<int> bgMode_{static_cast<int>(BgMode::CyberGrid)}; // Default virtual studio bg!

    std::mutex mutex_;
    TrackerSnapshot latest_{};
};

} // namespace airharp::data
