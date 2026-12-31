#pragma once

#include "core/MusicTheory.hpp"
#include "core/Types.hpp"

#include <string>
#include <vector>

namespace airharp::persistence {

struct HarpPreset {
    core::ScaleType scale = core::ScaleType::PentatonicMinor;
    std::vector<core::VirtualString> strings;
};

class PresetStore {
public:
    static bool save(const std::string& path, const HarpPreset& preset);
    static bool load(const std::string& path, HarpPreset& outPreset);
};

} // namespace airharp::persistence
