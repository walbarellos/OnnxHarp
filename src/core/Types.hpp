#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace airharp::core {

enum class ShapeKind : int {
    String = 0,
    EnergySphere = 1,
    Triangle = 2,
    Square = 3,
    Hexagon = 4,
    Count = 5
};

inline const char* shapeKindName(ShapeKind kind) {
    switch (kind) {
        case ShapeKind::String:       return "String";
        case ShapeKind::EnergySphere: return "Energy Sphere";
        case ShapeKind::Triangle:     return "Triangle";
        case ShapeKind::Square:       return "Square";
        case ShapeKind::Hexagon:      return "Hexagon";
        default:                      return "String";
    }
}

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
};

struct ColorRGBA {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    uint8_t a = 255;
};

struct HandData {
    // 21 MediaPipe landmarks normalized to [0, 1] in screen space (already mirrored)
    std::array<Vec2, 21> landmarks{};
    std::array<float, 21> depths{};
    float handedness = 0.0f; // < 0.5 Left, >= 0.5 Right
    float confidence = 0.0f;
    bool valid = false;

    // Derived gesture fields (computed in screen pixels)
    Vec2 palmCenterPx{};
    Vec2 pinchMidpoint{};
    float pinchDistancePx = 999.0f;
    bool isPinching = false;

    Vec2 indexTipPx{};
    Vec2 prevIndexTipPx{};
    float indexSpeedPxPerSec = 0.0f;
};

struct VirtualString {
    uint32_t id = 0;
    Vec2 a{};            // Endpoint A in pixels
    Vec2 b{};            // Endpoint B in pixels
    float frequency = 440.0f;
    std::string noteName = "A4";
    int midiNote = 69;

    // Visual & physical vibration state
    float vibrationAmp = 0.0f;      // Current displacement amplitude (px)
    float vibrationPhase = 0.0f;    // Oscillation phase (rad)
    float vibrationFreq = 32.0f;    // Visual oscillation Hz
    float pluckT = 0.5f;            // Normalized position along string where it was plucked [0,1]
    float glowIntensity = 0.0f;     // [0, 1]
    float cooldownSec = 0.0f;       // Re-trigger debounce
    float protectedSec = 1.2f;      // Grace period after creation so pulling hand away never crushes it
    bool isSongTarget = false;      // Highlighted as the next note to pluck in Song Mode
    bool isHovered = false;         // Hand/fingers inside Spatial Interaction Container
    ColorRGBA color{90, 235, 255, 255};
};

struct EnergySphere {
    uint32_t id = 0;
    Vec2 center{};
    float radius = 70.0f;
    float frequency = 220.0f;
    std::string noteName = "A3";
    int midiNote = 57;

    float pulsePhase = 0.0f;
    float energyGlow = 0.6f;     // [0, 1] spikes when touched/excited
    float shockwaveRadius = 0.0f;
    float shockwaveAlpha = 0.0f;
    float cooldownSec = 0.0f;
    float protectedSec = 1.2f;
    bool isHovered = false;
    ColorRGBA color{80, 210, 255, 255};
};

struct GeometricFigure {
    uint32_t id = 0;
    ShapeKind kind = ShapeKind::Triangle; // Triangle, Square, Hexagon
    Vec2 center{};
    float radius = 90.0f;
    float rotationRad = 0.0f;
    float spinSpeed = 0.35f;
    float baseFrequency = 261.63f;
    std::string noteName = "C4";
    int baseMidi = 60;

    std::vector<VirtualString> edges; // Each edge is an individually pluckable chord tone
    float glowIntensity = 0.5f;
    float protectedSec = 1.2f;
    bool isHovered = false;
    ColorRGBA color{190, 120, 255, 255};
};

struct PreviewShape {
    bool active = false;
    bool charging = false; // Hands are close together charging up
    ShapeKind kind = ShapeKind::String;
    Vec2 a{};              // Hand 0 point
    Vec2 b{};              // Hand 1 point
    Vec2 center{};
    float radius = 0.0f;
    float rotationRad = 0.0f;
    float frequency = 440.0f;
    std::string noteName = "A4";
    int midiNote = 69;
    float chargeProgress = 0.0f; // [0, 1]
    float lockProgress = 0.0f;   // [0, 1] hold-steady lock indicator
};

struct Particle {
    Vec2 pos{};
    Vec2 vel{};
    float life = 0.0f;
    float maxLife = 0.6f;
    float radius = 3.0f;
    ColorRGBA color{120, 240, 255, 255};
};

struct Shockwave {
    Vec2 center{};
    float radius = 10.0f;
    float expandSpeed = 420.0f;
    float life = 0.45f;
    float maxLife = 0.45f;
    float thickness = 4.0f;
    ColorRGBA color{255, 160, 90, 255};
};

struct Telemetry {
    int handCount = 0;
    int pointCount = 0;
    float trackerFps = 0.0f;
    float renderFps = 0.0f;
    float maxFlickSpeedPxPerSec = 0.0f;
    bool leftPinching = false;
    bool rightPinching = false;
    bool dualPinchActive = false;
    bool palmsConjuring = false;
    bool cameraOnline = false;
    bool mouseSimMode = false;
    std::string lastEvent = "Ready";
    std::string lastNote = "--";
    std::string activeScaleName = "Pentatonic Minor";
    std::string activeShapeName = "Auto (Seals)";
    std::string detectedSealName = "None";
    std::string songName = "Off";
    std::string songNextNote = "";
    int songStep = 0;
    int songTotalSteps = 0;
    int activeVoices = 0;
    size_t stringCount = 0;
    size_t sphereCount = 0;
    size_t figureCount = 0;
};

} // namespace airharp::core
