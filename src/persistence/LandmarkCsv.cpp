#include "persistence/LandmarkCsv.hpp"

#include <filesystem>
#include <iomanip>
#include <sstream>

namespace airharp::persistence {

namespace {

void writeHeader(std::ostream& out) {
    out << "timestamp_sec,hand_idx,valid,handedness,confidence";
    for (int i = 0; i < 21; ++i) {
        out << ",x" << i << ",y" << i << ",z" << i;
    }
    out << "\n";
}

void writeHandRow(std::ostream& out, float ts, int handIdx, const core::HandData& h) {
    out << std::fixed << std::setprecision(5)
        << ts << "," << handIdx << "," << (h.valid ? 1 : 0) << ","
        << h.handedness << "," << h.confidence;
    for (int i = 0; i < 21; ++i) {
        out << "," << h.landmarks[i].x << "," << h.landmarks[i].y << "," << h.depths[i];
    }
    out << "\n";
}

} // namespace

bool LandmarkCsvRecorder::start(const std::string& path) {
    stop();
    auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
    out_.open(path);
    if (!out_.is_open()) return false;
    path_ = path;
    active_ = true;
    writeHeader(out_);
    return true;
}

void LandmarkCsvRecorder::stop() {
    if (out_.is_open()) {
        out_.flush();
        out_.close();
    }
    active_ = false;
}

void LandmarkCsvRecorder::writeFrame(float timestampSec, const std::array<core::HandData, 2>& hands) {
    if (!active_ || !out_.is_open()) return;
    for (int i = 0; i < 2; ++i) {
        writeHandRow(out_, timestampSec, i, hands[i]);
    }
}

bool LandmarkCsvReplayer::saveFrames(const std::string& path, const std::vector<RecordedFrame>& frames) {
    auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
    std::ofstream out(path);
    if (!out.is_open()) return false;
    writeHeader(out);
    for (const auto& f : frames) {
        for (int i = 0; i < 2; ++i) {
            writeHandRow(out, f.timestampSec, i, f.hands[i]);
        }
    }
    return true;
}

bool LandmarkCsvReplayer::loadFrames(const std::string& path, std::vector<RecordedFrame>& outFrames) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    outFrames.clear();
    std::string line;
    if (!std::getline(in, line)) return false; // skip header

    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string tok;

        auto nextFloat = [&](float& dst) -> bool {
            if (!std::getline(iss, tok, ',')) return false;
            dst = std::stof(tok);
            return true;
        };
        auto nextInt = [&](int& dst) -> bool {
            if (!std::getline(iss, tok, ',')) return false;
            dst = std::stoi(tok);
            return true;
        };

        float ts = 0.0f;
        int handIdx = 0;
        int validInt = 0;
        float handedness = 0.0f;
        float conf = 0.0f;
        if (!nextFloat(ts) || !nextInt(handIdx) || !nextInt(validInt) || !nextFloat(handedness) || !nextFloat(conf)) {
            continue;
        }
        if (handIdx < 0 || handIdx > 1) continue;

        core::HandData h{};
        h.valid = (validInt != 0);
        h.handedness = handedness;
        h.confidence = conf;
        bool ok = true;
        for (int i = 0; i < 21; ++i) {
            if (!nextFloat(h.landmarks[i].x) || !nextFloat(h.landmarks[i].y) || !nextFloat(h.depths[i])) {
                ok = false;
                break;
            }
        }
        if (!ok) continue;

        if (outFrames.empty() || std::abs(outFrames.back().timestampSec - ts) > 1e-4f) {
            RecordedFrame rf{};
            rf.timestampSec = ts;
            rf.hands[handIdx] = h;
            outFrames.push_back(rf);
        } else {
            outFrames.back().hands[handIdx] = h;
        }
    }
    return !outFrames.empty();
}

} // namespace airharp::persistence
