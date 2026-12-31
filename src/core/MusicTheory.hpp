#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace airharp::core {

enum class ScaleType : int {
    PentatonicMinor = 0,
    PentatonicMajor = 1,
    NaturalMinor = 2,
    Major = 3,
    Chromatic = 4,
    Count = 5
};

struct NoteInfo {
    int midi = 69;
    float frequency = 440.0f;
    std::string name = "A4";
};

class MusicTheory {
public:
    static std::string scaleName(ScaleType scale) {
        switch (scale) {
            case ScaleType::PentatonicMinor: return "Pentatonic Minor (C)";
            case ScaleType::PentatonicMajor: return "Pentatonic Major (C)";
            case ScaleType::NaturalMinor:    return "Natural Minor (Ab)";
            case ScaleType::Major:           return "Major (C)";
            case ScaleType::Chromatic:       return "Chromatic";
            default:                         return "Pentatonic Minor";
        }
    }

    static std::string midiToName(int midi) {
        static constexpr std::array<const char*, 12> kNames = {
            "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"
        };
        int note = ((midi % 12) + 12) % 12;
        int octave = (midi / 12) - 1;
        return std::string(kNames[static_cast<size_t>(note)]) + std::to_string(octave);
    }

    static float midiToFreq(int midi) {
        return 440.0f * std::pow(2.0f, static_cast<float>(midi - 69) / 12.0f);
    }

    // Longer string -> lower pitch (just like a real harp/guitar!)
    // lengthPx typically in [80, 900] -> maps across 2.5 octaves (MIDI 48..79)
    static NoteInfo lengthToNote(float lengthPx, ScaleType scale) {
        constexpr float kMinLen = 90.0f;
        constexpr float kMaxLen = 780.0f;
        float norm = std::clamp((lengthPx - kMinLen) / (kMaxLen - kMinLen), 0.0f, 1.0f);
        // Invert so short string = high pitch, long string = low pitch
        float pitchT = 1.0f - norm;

        const std::vector<int>& notes = scaleMidiNotes(scale);
        size_t idx = static_cast<size_t>(
            std::round(pitchT * static_cast<float>(notes.size() - 1))
        );
        idx = std::min(idx, notes.size() - 1);

        int midi = notes[idx];
        return NoteInfo{midi, midiToFreq(midi), midiToName(midi)};
    }

private:
    static const std::vector<int>& scaleMidiNotes(ScaleType scale) {
        static const std::vector<int> kPentMinor = buildScale(48, {0, 3, 5, 7, 10}, 3);
        static const std::vector<int> kPentMajor = buildScale(48, {0, 2, 4, 7, 9}, 3);
        static const std::vector<int> kNatMinor  = buildScale(44, {0, 2, 3, 5, 7, 8, 10}, 3); // Ab2..Ab5
        static const std::vector<int> kMajor     = buildScale(48, {0, 2, 4, 5, 7, 9, 11}, 3);
        static const std::vector<int> kChromatic = buildScale(48, {0,1,2,3,4,5,6,7,8,9,10,11}, 3);

        switch (scale) {
            case ScaleType::PentatonicMinor: return kPentMinor;
            case ScaleType::PentatonicMajor: return kPentMajor;
            case ScaleType::NaturalMinor:    return kNatMinor;
            case ScaleType::Major:           return kMajor;
            case ScaleType::Chromatic:       return kChromatic;
            default:                         return kPentMinor;
        }
    }

    static std::vector<int> buildScale(int rootMidi, const std::vector<int>& intervals, int octaves) {
        std::vector<int> out;
        for (int oct = 0; oct < octaves; ++oct) {
            for (int iv : intervals) {
                out.push_back(rootMidi + oct * 12 + iv);
            }
        }
        out.push_back(rootMidi + octaves * 12);
        return out;
    }
};

} // namespace airharp::core
