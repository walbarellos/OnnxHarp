#pragma once

#include "core/MusicTheory.hpp"
#include "core/StringPhysics.hpp"
#include "core/Types.hpp"

#include <string>
#include <vector>

namespace airharp::core {

struct SongDef {
    std::string title;
    std::vector<int> uniqueStringsMidi; // Ordered bottom-to-top or top-to-bottom strings to spawn
    std::vector<int> melodyMidi;        // Sequence of MIDI notes to play
};

class SongGuide {
public:
    SongGuide();

    // Cycles: Off -> Ode to Joy -> Brilha Estrelinha -> Smoke on the Water -> Seven Nation Army -> Off
    void cycleSong(StringPhysics& physics, int screenW, int screenH);
    void restartSong(StringPhysics& physics, int screenW, int screenH);
    void stop();

    // Called whenever a string is plucked; advances melody if it matches the target note!
    bool onNotePlucked(int midiNote, StringPhysics& physics);

    bool isActive() const { return activeSongIdx_ >= 0; }
    void fillTelemetry(Telemetry& telemetry) const;

private:
    void setupSongStrings(StringPhysics& physics, int screenW, int screenH);
    void updateTargetHighlight(StringPhysics& physics);

    std::vector<SongDef> songs_;
    int activeSongIdx_ = -1; // -1 = Off
    size_t currentStep_ = 0;
};

} // namespace airharp::core
