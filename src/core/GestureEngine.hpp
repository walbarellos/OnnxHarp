#pragma once

#include "core/KarplusStrongSynth.hpp"
#include "core/MusicTheory.hpp"
#include "core/StringPhysics.hpp"
#include "core/Types.hpp"

#include <array>
#include <string>

namespace airharp::core {

enum class HandFsmState : int {
    Free = 0,     // Livre: ready for pinch (drag or draw), 0.6s still fist erase, seals, or flick
    Drawing = 1,  // Desenhando: Point A anchored in empty space, stretching to Point B
    Dragging = 2, // Arrastando: pinching & moving an existing object by ID (erase disabled!)
    Locked = 3    // Travado: post-erase or post-cancel latch until hand opens
};

inline const char* handFsmStateName(HandFsmState st) {
    switch (st) {
        case HandFsmState::Free:     return "Free";
        case HandFsmState::Drawing:  return "Drawing";
        case HandFsmState::Dragging: return "Dragging";
        case HandFsmState::Locked:   return "Locked";
        default:                     return "Free";
    }
}

enum class HandSeal : int {
    None = 0,
    PointPlay,      // 1 finger (Index): pure flick/play mode
    PinchString,    // Thumb + Index pinch
    NarutoTwoFinger,// Index + Middle up (✌️): Hexagon Jutsu Mandala
    FoxHorns,       // Index + Pinky up (🤘): Triangle Prism Seal
    ThreeBarrier,   // Index + Middle + Ring up: Square Barrier
    RasenganPalm    // All fingers open (🖐️): Rasengan Energy Sphere
};

inline const char* handSealName(HandSeal seal) {
    switch (seal) {
        case HandSeal::PointPlay:       return "Point (Play/Flick)";
        case HandSeal::PinchString:     return "Pinch (Chakra String)";
        case HandSeal::NarutoTwoFinger: return "Jutsu 2-Finger (Hexagon)";
        case HandSeal::FoxHorns:        return "Kon Seal (Triangle)";
        case HandSeal::ThreeBarrier:    return "3-Finger (Square)";
        case HandSeal::RasenganPalm:    return "Rasengan (Energy Sphere)";
        default:                        return "None";
    }
}

class GestureEngine {
public:
    void setScale(ScaleType scale) { scale_ = scale; }
    ScaleType scale() const { return scale_; }
    void cycleScale();

    void setShapeKind(ShapeKind kind) { activeShape_ = kind; allSealsMode_ = false; }
    ShapeKind shapeKind() const { return activeShape_; }
    void cycleShapeKind();

    void setAllSealsMode(bool enabled) { allSealsMode_ = enabled; }
    bool allSealsMode() const { return allSealsMode_; }

    // Inspect per-hand FSM state (useful for HUD & automated tests)
    HandFsmState handState(int handIdx) const {
        return (handIdx >= 0 && handIdx < 2) ? fsm_[handIdx].state : HandFsmState::Free;
    }

    // Explicit palm-facing check (handles both Left & Right hands in mirrored view)
    static bool isPalmFacingCamera(const HandData& h, int screenW, int screenH);
    static HandSeal classifyHandSeal(const HandData& h, int screenW, int screenH, bool isPinching);

    void update(std::array<HandData, 2>& hands,
                int screenW, int screenH,
                float dt,
                StringPhysics& physics,
                KarplusStrongSynth& synth,
                Telemetry& telemetry,
                bool songModeActive = false,
                bool newVisionFrame = true,
                float visionDt = 0.0f);

    const PreviewShape& preview() const { return preview_; }

private:
    struct HandFsm {
        HandFsmState state = HandFsmState::Free;

        // Pinch stability timer (100ms required to enter Drawing -> prevents fist-close phantom lines)
        float pinchStableSec = 0.0f;
        float pinchLostSec = 0.0f;
        Vec2 anchorA{};
        Vec2 lastPinchPos{};

        // Pinch-drag state (Dragging)
        uint32_t draggedId = 0;
        Vec2 lastDragPos{};

        // Closed-fist hold-still erase timer (0.6s -> erase & go to Locked)
        uint32_t fistTargetId = 0;
        float fistStillSec = 0.0f;
        Vec2 prevPalmPx{};

        // Anime / Rasengan seal conjuring (one-shot latch per hand)
        HandSeal activeSeal = HandSeal::None;
        HandSeal latchedSeal = HandSeal::None;
        float sealHoldSec = 0.0f;

        // Per-frame previous state
        bool prevValid = false;
        bool prevPinch = false;
        Vec2 prevIndexPx{};
    };

    void anchorPreview(const PreviewShape& p, StringPhysics& physics, Telemetry& telemetry);
    void populateStringPreview(Vec2 a, Vec2 b);

    ScaleType scale_ = ScaleType::PentatonicMinor;
    ShapeKind activeShape_ = ShapeKind::String;
    bool allSealsMode_ = false; // Off by default: [1] String mode never spawns accidental Rasengans!
    PreviewShape preview_{};

    std::array<HandFsm, 2> fsm_{};
    float conjureCooldownSec_ = 0.0f;
};

} // namespace airharp::core
