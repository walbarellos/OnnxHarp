#include "persistence/PresetStore.hpp"

#include <fstream>
#include <sstream>

namespace airharp::persistence {

bool PresetStore::save(const std::string& path, const HarpPreset& preset) {
    std::ofstream out(path);
    if (!out.is_open()) return false;

    out << "# Air Harp C++ Preset\n";
    out << "SCALE " << static_cast<int>(preset.scale) << "\n";
    for (const auto& s : preset.strings) {
        out << "STRING " << s.id << " "
            << s.a.x << " " << s.a.y << " "
            << s.b.x << " " << s.b.y << " "
            << s.midiNote << " " << s.frequency << " " << s.noteName << "\n";
    }
    return true;
}

bool PresetStore::load(const std::string& path, HarpPreset& outPreset) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    outPreset = HarpPreset{};
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string tag;
        iss >> tag;
        if (tag == "SCALE") {
            int s = 0;
            if (iss >> s) {
                if (s >= 0 && s < static_cast<int>(core::ScaleType::Count)) {
                    outPreset.scale = static_cast<core::ScaleType>(s);
                }
            }
        } else if (tag == "STRING") {
            core::VirtualString vs;
            if (iss >> vs.id >> vs.a.x >> vs.a.y >> vs.b.x >> vs.b.y >> vs.midiNote >> vs.frequency >> vs.noteName) {
                vs.vibrationFreq = 26.0f + (vs.frequency / 40.0f);
                outPreset.strings.push_back(std::move(vs));
            }
        }
    }
    return true;
}

} // namespace airharp::persistence
