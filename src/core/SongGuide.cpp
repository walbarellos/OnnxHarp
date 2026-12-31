#include "core/SongGuide.hpp"

#include <algorithm>

namespace airharp::core {

SongGuide::SongGuide() {
    // 1. Ode to Joy (Beethoven) - C4 D4 E4 F4 G4
    songs_.push_back({
        "Ode to Joy (Piano)",
        {60, 62, 64, 65, 67},
        {64, 64, 65, 67, 67, 65, 64, 62, 60, 60, 62, 64, 64, 62, 62}
    });

    // 2. Brilha Brilha Estrelinha (Twinkle Twinkle) - C4 D4 E4 F4 G4 A4
    songs_.push_back({
        "Brilha Estrelinha",
        {60, 62, 64, 65, 67, 69},
        {60, 60, 67, 67, 69, 69, 67, 65, 65, 64, 64, 62, 62, 60}
    });

    // 3. Smoke on the Water (Riff Violao/Guitarra) - G3 Bb3 C4 Db4
    songs_.push_back({
        "Smoke on the Water",
        {55, 58, 60, 61},
        {55, 58, 60, 55, 58, 61, 60, 55, 58, 60, 58, 55}
    });

    // 4. Seven Nation Army (Riff Facil) - B2 C3 D3 E3 G3
    songs_.push_back({
        "Seven Nation Army",
        {47, 48, 50, 52, 55},
        {52, 52, 55, 52, 50, 48, 47, 52, 52, 55, 52, 50, 48, 50, 48, 47}
    });
}

void SongGuide::cycleSong(StringPhysics& physics, int screenW, int screenH) {
    ++activeSongIdx_;
    if (activeSongIdx_ >= static_cast<int>(songs_.size())) {
        activeSongIdx_ = -1;
        currentStep_ = 0;
        physics.clearSongHighlights();
        return;
    }
    currentStep_ = 0;
    setupSongStrings(physics, screenW, screenH);
}

void SongGuide::restartSong(StringPhysics& physics, int screenW, int screenH) {
    if (activeSongIdx_ < 0) return;
    currentStep_ = 0;
    setupSongStrings(physics, screenW, screenH);
}

void SongGuide::stop() {
    activeSongIdx_ = -1;
    currentStep_ = 0;
}

void SongGuide::setupSongStrings(StringPhysics& physics, int screenW, int screenH) {
    if (activeSongIdx_ < 0) return;
    const auto& song = songs_[static_cast<size_t>(activeSongIdx_)];
    physics.clearAll();

    // Place well-spaced horizontal strings across the middle of the screen
    size_t n = song.uniqueStringsMidi.size();
    float topY = screenH * 0.22f;
    float botY = screenH * 0.76f;
    float xLeft = screenW * 0.16f;
    float xRight = screenW * 0.84f;

    for (size_t i = 0; i < n; ++i) {
        // Put highest note at top, lowest at bottom (intuitive like piano/harp)
        float t = (n > 1) ? (1.0f - static_cast<float>(i) / static_cast<float>(n - 1)) : 0.5f;
        float y = topY + (botY - topY) * t;
        int midi = song.uniqueStringsMidi[i];
        physics.addExactMidiString({xLeft, y}, {xRight, y}, midi);
    }

    updateTargetHighlight(physics);
}

void SongGuide::updateTargetHighlight(StringPhysics& physics) {
    if (activeSongIdx_ < 0) {
        physics.clearSongHighlights();
        return;
    }
    const auto& song = songs_[static_cast<size_t>(activeSongIdx_)];
    int targetMidi = song.melodyMidi[currentStep_ % song.melodyMidi.size()];
    physics.setSongTargetMidi(targetMidi);
}

bool SongGuide::onNotePlucked(int midiNote, StringPhysics& physics) {
    if (activeSongIdx_ < 0) return false;
    const auto& song = songs_[static_cast<size_t>(activeSongIdx_)];
    int expected = song.melodyMidi[currentStep_ % song.melodyMidi.size()];
    if (midiNote == expected) {
        currentStep_ = (currentStep_ + 1) % song.melodyMidi.size();
        updateTargetHighlight(physics);
        return true;
    }
    return false;
}

void SongGuide::fillTelemetry(Telemetry& telemetry) const {
    if (activeSongIdx_ < 0) {
        telemetry.songName = "Off";
        telemetry.songNextNote = "";
        telemetry.songStep = 0;
        telemetry.songTotalSteps = 0;
        return;
    }
    const auto& song = songs_[static_cast<size_t>(activeSongIdx_)];
    int targetMidi = song.melodyMidi[currentStep_ % song.melodyMidi.size()];
    telemetry.songName = song.title;
    telemetry.songNextNote = MusicTheory::midiToName(targetMidi);
    telemetry.songStep = static_cast<int>(currentStep_) + 1;
    telemetry.songTotalSteps = static_cast<int>(song.melodyMidi.size());
}

} // namespace airharp::core
