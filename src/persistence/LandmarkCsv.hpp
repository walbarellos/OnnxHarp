#pragma once

#include "core/Types.hpp"

#include <array>
#include <fstream>
#include <string>
#include <vector>

namespace airharp::persistence {

struct RecordedFrame {
    float timestampSec = 0.0f;
    std::array<core::HandData, 2> hands{};
};

class LandmarkCsvRecorder {
public:
    bool start(const std::string& path);
    void stop();
    bool isRecording() const { return active_; }
    const std::string& filePath() const { return path_; }

    void writeFrame(float timestampSec, const std::array<core::HandData, 2>& hands);

private:
    std::ofstream out_;
    std::string path_;
    bool active_ = false;
};

class LandmarkCsvReplayer {
public:
    static bool saveFrames(const std::string& path, const std::vector<RecordedFrame>& frames);
    static bool loadFrames(const std::string& path, std::vector<RecordedFrame>& outFrames);
};

} // namespace airharp::persistence
