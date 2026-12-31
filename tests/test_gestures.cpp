#include "core/GestureEngine.hpp"
#include "core/KarplusStrongSynth.hpp"
#include "core/StringPhysics.hpp"
#include "core/Types.hpp"
#include "persistence/LandmarkCsv.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace airharp::core;
using namespace airharp::persistence;

constexpr int kW = 1280;
constexpr int kH = 720;

enum class PoseType {
    OpenPalm,
    Pinch,
    CrabClaw,
    ClosedFist
};

// Synthesizes anatomically consistent 21 MediaPipe landmarks for Left or Right hand,
// palm facing camera or back of hand facing camera.
HandData makeHand(PoseType pose, Vec2 wristNorm, bool isLeftMirrored, bool palmFacing, float scale = 0.22f) {
    HandData h{};
    h.valid = true;
    h.confidence = 0.96f;
    // In mirrored view: Left hand => handedness 0.9, Right hand => handedness 0.1
    h.handedness = isLeftMirrored ? 0.90f : 0.10f;

    // Direction from pinky to index along +X or -X:
    // Left hand palm facing camera: index is to the RIGHT (+X), pinky to the LEFT (-X) -> dir = +1
    // Right hand palm facing camera: index is to the LEFT (-X), pinky to the RIGHT (+X) -> dir = -1
    // Back of hand flips dir!
    float dir = isLeftMirrored ? 1.0f : -1.0f;
    if (!palmFacing) dir = -dir;

    auto setLm = [&](int idx, float dx, float dy) {
        h.landmarks[idx] = {wristNorm.x + dx * scale, wristNorm.y + dy * scale};
        h.depths[idx] = 0.0f;
    };

    // Wrist
    setLm(0, 0.0f, 0.0f);

    // Knuckles (MCP): Index(5), Middle(9), Ring(13), Pinky(17)
    setLm(5,  dir * 0.30f, -0.78f);
    setLm(9,  dir * 0.08f, -0.84f);
    setLm(13, dir * -0.14f, -0.80f);
    setLm(17, dir * -0.34f, -0.70f);

    // Thumb base
    setLm(1, dir * 0.26f, -0.22f);
    setLm(2, dir * 0.44f, -0.45f);

    auto setFingerStraight = [&](int mcp, int pip, int dip, int tip, float bx, float by) {
        setLm(pip, bx, by - 0.34f);
        setLm(dip, bx, by - 0.62f);
        setLm(tip, bx, by - 0.88f);
    };
    auto setFingerCurled = [&](int /*mcp*/, int pip, int dip, int tip, float bx, float by) {
        // Curled back into palm center (angle sharply bent at PIP)
        setLm(pip, bx, by - 0.16f);
        setLm(dip, bx * 0.6f, by + 0.12f);
        setLm(tip, bx * 0.4f, by + 0.26f);
    };

    if (pose == PoseType::OpenPalm) {
        setLm(3, dir * 0.62f, -0.66f);
        setLm(4, dir * 0.78f, -0.82f);
        setFingerStraight(5,  6,  7,  8,  dir * 0.30f, -0.78f);
        setFingerStraight(9,  10, 11, 12, dir * 0.08f, -0.84f);
        setFingerStraight(13, 14, 15, 16, dir * -0.14f, -0.80f);
        setFingerStraight(17, 18, 19, 20, dir * -0.34f, -0.70f);
    } else if (pose == PoseType::Pinch) {
        // Thumb tip (4) & Index tip (8) touching cleanly; other fingers relaxed/open so NOT a fist!
        setLm(3, dir * 0.42f, -0.82f);
        setLm(4, dir * 0.36f, -1.06f);
        setLm(6, dir * 0.34f, -1.00f);
        setLm(7, dir * 0.36f, -1.08f);
        setLm(8, dir * 0.37f, -1.08f); // Distance to thumb tip ~ 0.02 * scale (tight pinch)
        setFingerStraight(9,  10, 11, 12, dir * 0.08f, -0.84f);
        setFingerStraight(13, 14, 15, 16, dir * -0.14f, -0.80f);
        setFingerStraight(17, 18, 19, 20, dir * -0.34f, -0.70f);
    } else if (pose == PoseType::CrabClaw) {
        // Thumb & Index open like a crab claw; middle/ring/pinky curled
        setLm(3, dir * 0.58f, -0.68f);
        setLm(4, dir * 0.74f, -0.88f);
        setFingerStraight(5, 6, 7, 8, dir * 0.30f, -0.78f);
        setFingerCurled(9,  10, 11, 12, dir * 0.08f, -0.84f);
        setFingerCurled(13, 14, 15, 16, dir * -0.14f, -0.80f);
        setFingerCurled(17, 18, 19, 20, dir * -0.34f, -0.70f);
    } else { // ClosedFist
        // All 4 fingers tightly curled; thumb rests right next to curled index!
        setFingerCurled(5,  6,  7,  8,  dir * 0.30f, -0.78f);
        setFingerCurled(9,  10, 11, 12, dir * 0.08f, -0.84f);
        setFingerCurled(13, 14, 15, 16, dir * -0.14f, -0.80f);
        setFingerCurled(17, 18, 19, 20, dir * -0.34f, -0.70f);
        setLm(3, dir * 0.24f, -0.58f);
        setLm(4, dir * 0.14f, -0.54f); // Right next to curled index tip!
    }

    return h;
}

void replayCsvThroughEngine(const std::string& csvPath,
                            GestureEngine& engine,
                            StringPhysics& physics,
                            KarplusStrongSynth& synth,
                            Telemetry& telemetry) {
    std::vector<RecordedFrame> loaded;
    bool ok = LandmarkCsvReplayer::loadFrames(csvPath, loaded);
    assert(ok && !loaded.empty());

    float prevTs = loaded.front().timestampSec;
    for (size_t i = 0; i < loaded.size(); ++i) {
        float dt = (i == 0) ? (1.0f / 60.0f) : std::max(0.001f, loaded[i].timestampSec - prevTs);
        prevTs = loaded[i].timestampSec;
        auto hands = loaded[i].hands;
        engine.update(hands, kW, kH, dt, physics, synth, telemetry, false);
        physics.update(dt);
    }
}

void testPinchDrawAndRelease(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const std::string csvPath = "tests/fixtures/pinch_draw_" + tag + ".csv";

    std::vector<RecordedFrame> frames;
    float t = 0.0f;
    const float dt = 1.0f / 60.0f;

    // 1. Pinch stable for 0.18s (> 100ms) at x=0.35
    for (int i = 0; i < 12; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::Pinch, {0.35f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }
    // 2. Drag right while pinching to x=0.65 over 0.25s
    for (int i = 0; i < 15; ++i, t += dt) {
        float frac = static_cast<float>(i) / 14.0f;
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::Pinch, {0.35f + 0.30f * frac, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }
    // 3. Open fingers to anchor Point B (0.15s)
    for (int i = 0; i < 10; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::OpenPalm, {0.65f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }

    assert(LandmarkCsvReplayer::saveFrames(csvPath, frames));

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;
    replayCsvThroughEngine(csvPath, engine, physics, synth, tel);

    assert(physics.strings().size() == 1);
    assert(engine.handState(0) == HandFsmState::Free);
    std::cout << "[PASS] testPinchDrawAndRelease (" << tag << ")\n";
}

void testBriefPinchIntoFistNoPhantomString(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const std::string csvPath = "tests/fixtures/brief_pinch_to_fist_" + tag + ".csv";

    std::vector<RecordedFrame> frames;
    float t = 0.0f;
    const float dt = 1.0f / 60.0f;

    // 1. Open palm (0.15s)
    for (int i = 0; i < 9; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::OpenPalm, {0.50f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }
    // 2. Brief accidental pinch for 50ms (< 100ms threshold!) while closing fingers
    for (int i = 0; i < 3; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::Pinch, {0.50f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }
    // 3. Brief closed fist (0.20s) -> enters Grabbing (does NOT accidentally destroy!), ZERO phantom strings!
    for (int i = 0; i < 12; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::ClosedFist, {0.50f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }

    assert(LandmarkCsvReplayer::saveFrames(csvPath, frames));

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;

    // Seed 1 string right under the palm and advance past 1.2s birth protection
    physics.addString({480.0f, 360.0f}, {800.0f, 360.0f}, ScaleType::PentatonicMinor);
    physics.update(1.5f);
    assert(physics.strings().size() == 1);

    replayCsvThroughEngine(csvPath, engine, physics, synth, tel);

    // Still 1 string (no phantom string AND 0.2s fist does NOT erase — needs 0.6s still!)
    assert(physics.strings().size() == 1);
    assert(engine.handState(0) == HandFsmState::Free);
    std::cout << "[PASS] testBriefPinchIntoFistNoPhantomString (" << tag << ")\n";
}

void testPinchDragAndStillFistErase(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const float dt = 1.0f / 60.0f;

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;

    // Seed a string right where pinch lands and advance past 1.2s birth protection
    physics.addString({520.0f, 300.0f}, {760.0f, 300.0f}, ScaleType::PentatonicMinor);
    physics.update(1.5f);
    float startMidX = (physics.strings()[0].a.x + physics.strings()[0].b.x) * 0.5f;

    // 1. Pinch over string (>= 100ms) -> enters Dragging, moves right -> BOTH endpoints shift!
    for (int i = 0; i < 24; ++i) {
        float frac = (i < 8) ? 0.0f : static_cast<float>(i - 8) / 15.0f;
        std::array<HandData, 2> hands{};
        hands[0] = makeHand(PoseType::Pinch, {0.50f + 0.16f * frac, 0.65f}, isLeft, true);
        engine.update(hands, kW, kH, dt, physics, synth, tel, false);
        physics.update(dt);
    }
    assert(engine.handState(0) == HandFsmState::Dragging);
    assert(physics.strings().size() == 1);
    float movedMidX = (physics.strings()[0].a.x + physics.strings()[0].b.x) * 0.5f;
    assert(movedMidX > startMidX + 100.0f);

    // 2. Open fingers -> drops string in new position, returns to Free
    for (int i = 0; i < 8; ++i) {
        std::array<HandData, 2> hands{};
        hands[0] = makeHand(PoseType::OpenPalm, {0.66f, 0.65f}, isLeft, true);
        engine.update(hands, kW, kH, dt, physics, synth, tel, false);
        physics.update(dt);
    }
    assert(physics.strings().size() == 1);
    assert(engine.handState(0) == HandFsmState::Free);

    // 3. Hold closed fist STILL directly over moved string for 0.65s -> erases string and enters Locked!
    // (In our synthetic hand, palm center is ~0.42*scale*kH above wrist, so wrist y=0.52 puts palm at y~306 right on string y=300!)
    for (int i = 0; i < 42; ++i) {
        std::array<HandData, 2> hands{};
        hands[0] = makeHand(PoseType::ClosedFist, {0.66f, 0.52f}, isLeft, true);
        engine.update(hands, kW, kH, dt, physics, synth, tel, false);
        physics.update(dt);
    }
    assert(physics.strings().empty());
    assert(engine.handState(0) == HandFsmState::Locked);
    std::cout << "[PASS] testPinchDragAndStillFistErase (" << tag << ")\n";
}

void testPinchHalfPalmAwayFromLongStringCreatesNewLine(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const float dt = 1.0f / 60.0f;

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;

    // Long horizontal string at y = 260 spanning most of the screen
    physics.addString({180.0f, 260.0f}, {1100.0f, 260.0f}, ScaleType::PentatonicMinor);
    physics.update(1.5f);
    Vec2 origA = physics.strings()[0].a;
    Vec2 origB = physics.strings()[0].b;

    // Hand with scale=0.22 -> palmSize ≈ 0.84 * 0.22 * 720 ≈ 133px; half palm ≈ 67px
    // Pinch tip is at wrist.y - 1.07*0.22*720 ≈ wrist.y - 170px.
    // Put pinch at y ≈ 330 (70px = ~0.52 * palmSize below the long string at y=260!)
    const float wristY = (330.0f + 170.0f) / static_cast<float>(kH);

    // 1. Pinch stable (> 100ms) and drag right -> MUST enter Drawing (NOT Dragging!)
    for (int i = 0; i < 24; ++i) {
        float frac = (i < 10) ? 0.0f : static_cast<float>(i - 10) / 13.0f;
        std::array<HandData, 2> hands{};
        hands[0] = makeHand(PoseType::Pinch, {0.35f + 0.25f * frac, wristY}, isLeft, true);
        engine.update(hands, kW, kH, dt, physics, synth, tel, false);
        physics.update(dt);
    }
    assert(engine.handState(0) == HandFsmState::Drawing);

    // 2. Open fingers -> creates a 2nd string, and original long string did NOT move!
    for (int i = 0; i < 8; ++i) {
        std::array<HandData, 2> hands{};
        hands[0] = makeHand(PoseType::OpenPalm, {0.60f, wristY}, isLeft, true);
        engine.update(hands, kW, kH, dt, physics, synth, tel, false);
        physics.update(dt);
    }
    assert(physics.strings().size() == 2);
    assert(std::fabs(physics.strings()[0].a.x - origA.x) < 1e-3f);
    assert(std::fabs(physics.strings()[0].a.y - origA.y) < 1e-3f);
    assert(std::fabs(physics.strings()[0].b.x - origB.x) < 1e-3f);
    assert(std::fabs(physics.strings()[0].b.y - origB.y) < 1e-3f);
    std::cout << "[PASS] testPinchHalfPalmAwayFromLongStringCreatesNewLine (" << tag << ")\n";
}

void testCrabClawDoesNotCrushOrSpawn(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const std::string csvPath = "tests/fixtures/crab_claw_" + tag + ".csv";

    std::vector<RecordedFrame> frames;
    float t = 0.0f;
    const float dt = 1.0f / 60.0f;

    for (int i = 0; i < 10; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::OpenPalm, {0.50f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }
    for (int i = 0; i < 20; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::CrabClaw, {0.50f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }

    assert(LandmarkCsvReplayer::saveFrames(csvPath, frames));

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;

    physics.addString({480.0f, 360.0f}, {800.0f, 360.0f}, ScaleType::PentatonicMinor);
    physics.addEnergySphere({640.0f, 360.0f}, 80.0f, ScaleType::PentatonicMinor);
    physics.update(1.5f);

    replayCsvThroughEngine(csvPath, engine, physics, synth, tel);

    assert(physics.strings().size() == 1);
    assert(physics.spheres().size() == 1);
    assert(engine.handState(0) == HandFsmState::Free);
    std::cout << "[PASS] testCrabClawDoesNotCrushOrSpawn (" << tag << ")\n";
}

void testDrawingCancelledByFist(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const std::string csvPath = "tests/fixtures/draw_cancel_fist_" + tag + ".csv";

    std::vector<RecordedFrame> frames;
    float t = 0.0f;
    const float dt = 1.0f / 60.0f;

    // Enter Drawing (pinch 0.15s)
    for (int i = 0; i < 10; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::Pinch, {0.40f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }
    // Close into fist -> must cancel drawing and transition to Locked
    for (int i = 0; i < 8; ++i, t += dt) {
        RecordedFrame rf{t, {}};
        rf.hands[0] = makeHand(PoseType::ClosedFist, {0.55f, 0.65f}, isLeft, true);
        frames.push_back(rf);
    }

    assert(LandmarkCsvReplayer::saveFrames(csvPath, frames));

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;
    replayCsvThroughEngine(csvPath, engine, physics, synth, tel);

    assert(physics.strings().empty());
    assert(engine.handState(0) == HandFsmState::Locked);
    std::cout << "[PASS] testDrawingCancelledByFist (" << tag << ")\n";
}

void testPalmVsBackEnergySphereBothHands(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const float dt = 1.0f / 60.0f;

    // A. Back of hand facing camera -> MUST NOT spawn Energy Sphere
    {
        GestureEngine engine;
        engine.setShapeKind(ShapeKind::EnergySphere);
        StringPhysics physics;
        KarplusStrongSynth synth;
        Telemetry tel;
        for (int i = 0; i < 100; ++i) {
            std::array<HandData, 2> hands{};
            hands[0] = makeHand(PoseType::OpenPalm, {0.50f, 0.65f}, isLeft, false);
            engine.update(hands, kW, kH, dt, physics, synth, tel, false);
            physics.update(dt);
        }
        assert(physics.spheres().empty());
    }

    // B. Palm facing camera in [2] EnergySphere mode -> MUST spawn exactly 1 Energy Sphere and latch (no spam!)
    {
        GestureEngine engine;
        engine.setShapeKind(ShapeKind::EnergySphere);
        StringPhysics physics;
        KarplusStrongSynth synth;
        Telemetry tel;
        for (int i = 0; i < 180; ++i) { // 3 full seconds open palm
            std::array<HandData, 2> hands{};
            hands[0] = makeHand(PoseType::OpenPalm, {0.50f, 0.65f}, isLeft, true);
            engine.update(hands, kW, kH, dt, physics, synth, tel, false);
            physics.update(dt);
        }
        assert(physics.spheres().size() == 1);
    }

    // C. Palm facing camera in default [1] String mode -> MUST NOT spawn accidental Energy Sphere!
    {
        GestureEngine engine;
        StringPhysics physics;
        KarplusStrongSynth synth;
        Telemetry tel;
        for (int i = 0; i < 180; ++i) {
            std::array<HandData, 2> hands{};
            hands[0] = makeHand(PoseType::OpenPalm, {0.50f, 0.65f}, isLeft, true);
            engine.update(hands, kW, kH, dt, physics, synth, tel, false);
            physics.update(dt);
        }
        assert(physics.spheres().empty());
    }

    std::cout << "[PASS] testPalmVsBackEnergySphereBothHands (" << tag << ")\n";
}

void testFastFlick200pxJumpInOneFrame(bool isLeft) {
    const std::string tag = isLeft ? "left" : "right";
    const float visionDt = 1.0f / 30.0f; // 30 FPS camera frame

    GestureEngine engine;
    StringPhysics physics;
    KarplusStrongSynth synth;
    Telemetry tel;

    int pluckCount = 0;
    float lastVelocity = 0.0f;
    physics.setPluckCallback([&](const VirtualString&, float vel, float) {
        ++pluckCount;
        lastVelocity = vel;
    });

    // Horizontal string at y = 300
    physics.addString({300.0f, 300.0f}, {980.0f, 300.0f}, ScaleType::PentatonicMinor);
    physics.update(1.5f);
    pluckCount = 0; // reset after creation pluck

    // In makeHand(CrabClaw, scale=0.22), natural index tip is at wristY - (0.78+0.88)*0.22*720 ≈ wristY - 263px
    constexpr float kIndexOffsetPx = (0.78f + 0.88f) * 0.22f * static_cast<float>(kH);

    // Frame 1 (new camera frame): index tip at y = 200 (100px above string at y=300)
    std::array<HandData, 2> h1{};
    h1[0] = makeHand(PoseType::CrabClaw, {0.50f, (200.0f + kIndexOffsetPx) / static_cast<float>(kH)}, isLeft, true);
    engine.update(h1, kW, kH, 1.0f / 60.0f, physics, synth, tel, false, true, visionDt);
    physics.update(1.0f / 60.0f);

    // Intermediate render frame with NO new camera frame -> must NOT erase prevIndexTipPx!
    engine.update(h1, kW, kH, 1.0f / 60.0f, physics, synth, tel, false, false, 0.0f);
    physics.update(1.0f / 60.0f);
    assert(pluckCount == 0);

    // Frame 2 (new camera frame): whole hand sweeps down 200 px in 1 frame so index tip jumps from y=200 to y=400!
    std::array<HandData, 2> h2{};
    h2[0] = makeHand(PoseType::CrabClaw, {0.50f, (400.0f + kIndexOffsetPx) / static_cast<float>(kH)}, isLeft, true);
    engine.update(h2, kW, kH, 1.0f / 60.0f, physics, synth, tel, false, true, visionDt);
    physics.update(1.0f / 60.0f);

    assert(pluckCount == 1);
    assert(lastVelocity > 0.7f); // 200px / 0.033s = 6000 px/s -> max volume!

    // Immediate jump back within 33ms (< 120ms debounce) -> MUST NOT double-trigger!
    engine.update(h1, kW, kH, 1.0f / 60.0f, physics, synth, tel, false, true, visionDt);
    physics.update(1.0f / 60.0f);
    assert(pluckCount == 1);

    std::cout << "[PASS] testFastFlick200pxJumpInOneFrame (" << tag << ")\n";
}

} // namespace

int main() {
    for (bool isLeft : {true, false}) {
        testPinchDrawAndRelease(isLeft);
        testBriefPinchIntoFistNoPhantomString(isLeft);
        testPinchDragAndStillFistErase(isLeft);
        testPinchHalfPalmAwayFromLongStringCreatesNewLine(isLeft);
        testCrabClawDoesNotCrushOrSpawn(isLeft);
        testDrawingCancelledByFist(isLeft);
        testPalmVsBackEnergySphereBothHands(isLeft);
        testFastFlick200pxJumpInOneFrame(isLeft);
    }
    std::cout << "\nALL 16 GESTURE FSM + CSV REPLAY TESTS PASSED!\n";
    return 0;
}
