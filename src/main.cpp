#include "core/GestureEngine.hpp"
#include "core/KarplusStrongSynth.hpp"
#include "core/MusicTheory.hpp"
#include "core/SongGuide.hpp"
#include "core/StringPhysics.hpp"
#include "core/Types.hpp"
#include "data/HandTracker.hpp"
#include "persistence/LandmarkCsv.hpp"
#include "persistence/PresetStore.hpp"
#include "ui/Renderer.hpp"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

void spawnDemoHarp(airharp::core::StringPhysics& physics,
                   airharp::core::ScaleType scale,
                   int screenW, int screenH) {
    physics.clearAll();
    const int count = 5;
    for (int i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(count - 1);
        float y = screenH * (0.24f + 0.52f * t);
        float halfLen = screenW * (0.14f + 0.18f * t);
        float cx = screenW * 0.5f;
        physics.addString({cx - halfLen, y}, {cx + halfLen, y}, scale);
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string cameraSource;
    std::string replayCsvPath;
    std::string modelsDir = "models";
    std::string presetPath = "preset.harp";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "--camera" || arg == "-c") && i + 1 < argc) {
            cameraSource = argv[++i];
        } else if ((arg == "--replay" || arg == "-r") && i + 1 < argc) {
            replayCsvPath = argv[++i];
        } else if ((arg == "--models" || arg == "-m") && i + 1 < argc) {
            modelsDir = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: air_harp [--camera /dev/video10|0|http://...] [--replay file.csv] [--models path/to/models]\n";
            return 0;
        }
    }

    if (!std::filesystem::exists(modelsDir + "/palm_detection_mediapipe_2023feb.onnx")) {
        auto exeDir = std::filesystem::path(argv[0]).parent_path();
        if (std::filesystem::exists(exeDir / "../models/palm_detection_mediapipe_2023feb.onnx")) {
            modelsDir = (exeDir / "../models").string();
        }
    }

    const std::string palmModel = modelsDir + "/palm_detection_mediapipe_2023feb.onnx";
    const std::string handModel = modelsDir + "/handpose_estimation_mediapipe_2023feb.onnx";
    const std::string segModel  = modelsDir + "/human_segmentation_pphumanseg_2023mar.onnx";

    airharp::core::KarplusStrongSynth synth;
    if (!synth.init(48000)) {
        std::cerr << "[Main] Warning: continuing without audio output.\n";
    }

    airharp::core::StringPhysics physics;
    airharp::core::GestureEngine gestures;
    airharp::core::SongGuide songGuide;
    airharp::core::Telemetry telemetry;

    physics.setPluckCallback([&](const airharp::core::VirtualString& s, float vel, float brightness) {
        synth.pluck(s.frequency, vel, brightness);
        telemetry.lastNote = s.noteName;
        songGuide.onNotePlucked(s.midiNote, physics);
    });
    physics.setOrbCallback([&](const airharp::core::EnergySphere& sp, float intensity) {
        synth.triggerOrbPulse(sp.frequency, intensity);
        telemetry.lastNote = sp.noteName;
    });
    physics.setCrushCallback([&](float freq, const std::string& label) {
        synth.triggerCrush(freq);
        telemetry.lastEvent = label;
    });

    std::vector<airharp::persistence::RecordedFrame> replayFrames;
    size_t replayIdx = 0;
    float replayClock = 0.0f;
    bool replayMode = false;
    if (!replayCsvPath.empty()) {
        if (airharp::persistence::LandmarkCsvReplayer::loadFrames(replayCsvPath, replayFrames)) {
            replayMode = true;
            std::cout << "[Replay] Loaded " << replayFrames.size() << " frames from " << replayCsvPath << "\n";
        } else {
            std::cerr << "[Replay] Failed to load CSV: " << replayCsvPath << "\n";
        }
    }

    airharp::persistence::LandmarkCsvRecorder csvRecorder;
    float recStartTime = 0.0f;

    airharp::data::HandTracker tracker;
    if (!replayMode) {
        tracker.start(palmModel, handModel, segModel, cameraSource);
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Air Harp C++ // Energy & Geometry Synth");
    SetTargetFPS(120);

    airharp::ui::Renderer renderer;
    airharp::data::TrackerSnapshot snap;
    uint64_t lastFrameSeq = 0;
    float timeSinceVisionFrame = 0.0f;

    bool forceMouseSim = false;
    bool mouseDragging = false;
    airharp::core::Vec2 mouseDragStart{};
    airharp::core::Vec2 prevMousePos{static_cast<float>(GetMouseX()), static_cast<float>(GetMouseY())};
    airharp::core::PreviewShape mousePreview{};

    while (!WindowShouldClose()) {
        const float dt = std::min(GetFrameTime(), 0.05f);
        const int screenW = GetScreenWidth();
        const int screenH = GetScreenHeight();

        // Shape mode selection: [1]..[5] or [0] All Seals
        if (IsKeyPressed(KEY_ONE))   { gestures.setShapeKind(airharp::core::ShapeKind::String);       telemetry.lastEvent = "mode -> [1] String (seals OFF)"; }
        if (IsKeyPressed(KEY_TWO))   { gestures.setShapeKind(airharp::core::ShapeKind::EnergySphere); telemetry.lastEvent = "mode -> [2] Energy Sphere (Rasengan)"; }
        if (IsKeyPressed(KEY_THREE)) { gestures.setShapeKind(airharp::core::ShapeKind::Triangle);     telemetry.lastEvent = "mode -> [3] Triangle"; }
        if (IsKeyPressed(KEY_FOUR))  { gestures.setShapeKind(airharp::core::ShapeKind::Square);       telemetry.lastEvent = "mode -> [4] Square"; }
        if (IsKeyPressed(KEY_FIVE))  { gestures.setShapeKind(airharp::core::ShapeKind::Hexagon);      telemetry.lastEvent = "mode -> [5] Hexagon"; }
        if (IsKeyPressed(KEY_ZERO))  { gestures.setAllSealsMode(true);                                telemetry.lastEvent = "mode -> [0] All Anime Seals"; }
        if (IsKeyPressed(KEY_G))     { gestures.cycleShapeKind(); telemetry.lastEvent = std::string("mode -> ") + airharp::core::shapeKindName(gestures.shapeKind()); }

        if (IsKeyPressed(KEY_K)) {
            if (csvRecorder.isRecording()) {
                std::string saved = csvRecorder.filePath();
                csvRecorder.stop();
                telemetry.lastEvent = "saved " + saved;
            } else {
                recStartTime = static_cast<float>(GetTime());
                std::string path = "recordings/gestures_" + std::to_string(static_cast<long>(recStartTime * 1000)) + ".csv";
                if (csvRecorder.start(path)) {
                    telemetry.lastEvent = "REC CSV -> " + path;
                }
            }
        }
        if (IsKeyPressed(KEY_B)) {
            tracker.cycleBgMode();
            telemetry.lastEvent = std::string("bg -> ") + airharp::data::bgModeName(tracker.bgMode());
        }
        if (IsKeyPressed(KEY_P)) {
            songGuide.cycleSong(physics, screenW, screenH);
            telemetry.lastEvent = songGuide.isActive() ? "Song Practice Mode ON" : "Song Mode OFF";
        }
        if (IsKeyPressed(KEY_N)) {
            songGuide.restartSong(physics, screenW, screenH);
            telemetry.lastEvent = "restarted song";
        }
        if (IsKeyPressed(KEY_R)) {
            tracker.cycleRotation();
            telemetry.lastEvent = "rotate -> " + std::to_string(tracker.rotationDegrees()) + " deg";
        }
        if (IsKeyPressed(KEY_T)) {
            gestures.cycleScale();
            telemetry.lastEvent = "scale -> " + airharp::core::MusicTheory::scaleName(gestures.scale());
        }
        if (IsKeyPressed(KEY_Z)) {
            physics.removeLastCreated();
            telemetry.lastEvent = "undo last shape";
        }
        if (IsKeyPressed(KEY_C)) {
            songGuide.stop();
            physics.clearAll();
            telemetry.lastEvent = "cleared all shapes";
        }
        if (IsKeyPressed(KEY_D)) {
            spawnDemoHarp(physics, gestures.scale(), screenW, screenH);
            telemetry.lastEvent = "spawned demo harp";
        }
        if (IsKeyPressed(KEY_M)) {
            forceMouseSim = !forceMouseSim;
            telemetry.lastEvent = forceMouseSim ? "mouse sim ON" : "mouse sim AUTO";
        }
        if (IsKeyPressed(KEY_S)) {
            airharp::persistence::HarpPreset preset{gestures.scale(), physics.strings()};
            bool ok = airharp::persistence::PresetStore::save(presetPath, preset);
            telemetry.lastEvent = ok ? "saved preset.harp" : "save failed";
        }
        if (IsKeyPressed(KEY_L)) {
            airharp::persistence::HarpPreset preset;
            if (airharp::persistence::PresetStore::load(presetPath, preset)) {
                gestures.setScale(preset.scale);
                physics.loadStrings(std::move(preset.strings));
                telemetry.lastEvent = "loaded preset.harp";
            } else {
                telemetry.lastEvent = "no preset.harp found";
            }
        }

        bool newVisionFrame = false;
        float visionDt = dt;
        timeSinceVisionFrame += dt;

        if (replayMode && !replayFrames.empty()) {
            replayClock += dt;
            if (replayClock > replayFrames.back().timestampSec + 0.5f) {
                replayClock = 0.0f;
                replayIdx = 0;
            }
            size_t prevIdx = replayIdx;
            while (replayIdx + 1 < replayFrames.size() && replayFrames[replayIdx + 1].timestampSec <= replayClock) {
                ++replayIdx;
            }
            if (replayIdx != prevIdx) {
                newVisionFrame = true;
                visionDt = timeSinceVisionFrame;
                timeSinceVisionFrame = 0.0f;
            }
            snap.hands = replayFrames[replayIdx].hands;
            snap.cameraOnline = false;
            snap.trackerFps = 60.0f;
        } else {
            tracker.getSnapshot(snap, true, lastFrameSeq);
            if (snap.cameraOnline && snap.frameSeq != lastFrameSeq && !snap.rgbFrame.empty()) {
                renderer.updateCameraTexture(snap.rgbFrame, snap.frameWidth, snap.frameHeight);
                lastFrameSeq = snap.frameSeq;
                newVisionFrame = true;
                visionDt = timeSinceVisionFrame;
                timeSinceVisionFrame = 0.0f;
            }
        }

        if (csvRecorder.isRecording()) {
            csvRecorder.writeFrame(static_cast<float>(GetTime()) - recStartTime, snap.hands);
        }

        telemetry.cameraOnline = snap.cameraOnline;
        telemetry.trackerFps = snap.trackerFps;
        telemetry.renderFps = static_cast<float>(GetFPS());
        telemetry.activeVoices = synth.activeVoiceCount();
        telemetry.mouseSimMode = !replayMode && (forceMouseSim || !snap.cameraOnline);

        airharp::core::PreviewShape activePreview{};

        if (!telemetry.mouseSimMode) {
            gestures.update(snap.hands, screenW, screenH, dt, physics, synth, telemetry, songGuide.isActive(), newVisionFrame, visionDt);
            activePreview = gestures.preview();
        } else {
            telemetry.activeScaleName = airharp::core::MusicTheory::scaleName(gestures.scale());
            telemetry.activeShapeName = airharp::core::shapeKindName(gestures.shapeKind());
            telemetry.handCount = 0;
            telemetry.pointCount = 0;

            airharp::core::Vec2 mousePos{static_cast<float>(GetMouseX()), static_cast<float>(GetMouseY())};
            float speed = std::hypot(mousePos.x - prevMousePos.x, mousePos.y - prevMousePos.y) / std::max(dt, 0.001f);
            telemetry.maxFlickSpeedPxPerSec = speed;

            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                mouseDragging = true;
                mouseDragStart = mousePos;
            }
            if (mouseDragging) {
                mousePreview.active = true;
                mousePreview.charging = false;
                mousePreview.kind = gestures.shapeKind();
                mousePreview.a = mouseDragStart;
                mousePreview.b = mousePos;
                mousePreview.center = (mouseDragStart + mousePos) * 0.5f;
                float len = std::hypot(mousePos.x - mouseDragStart.x, mousePos.y - mouseDragStart.y);
                mousePreview.radius = std::max(30.0f, len * 0.5f);
                mousePreview.rotationRad = std::atan2(mousePos.y - mouseDragStart.y, mousePos.x - mouseDragStart.x);
                auto info = airharp::core::MusicTheory::lengthToNote(len, gestures.scale());
                mousePreview.frequency = (mousePreview.kind == airharp::core::ShapeKind::EnergySphere) ? (info.frequency * 0.5f) : info.frequency;
                mousePreview.noteName = info.name;
                mousePreview.midiNote = info.midi;
                activePreview = mousePreview;

                if (mousePreview.kind == airharp::core::ShapeKind::EnergySphere) {
                    synth.setLiveDrone(true, mousePreview.frequency, std::clamp(mousePreview.radius / 220.0f, 0.25f, 1.0f));
                }

                if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT)) {
                    mouseDragging = false;
                    mousePreview.active = false;
                    synth.setLiveDrone(false, 180.0f, 0.0f);
                    if (mousePreview.kind == airharp::core::ShapeKind::String) {
                        physics.addString(mouseDragStart, mousePos, gestures.scale());
                    } else if (mousePreview.kind == airharp::core::ShapeKind::EnergySphere) {
                        physics.addEnergySphere(mousePreview.center, mousePreview.radius, gestures.scale());
                    } else {
                        physics.addGeometricFigure(mousePreview.kind, mousePreview.center, mousePreview.radius, mousePreview.rotationRad, gestures.scale());
                    }
                    telemetry.lastEvent = std::string("created ") + airharp::core::shapeKindName(mousePreview.kind);
                }
            } else {
                synth.setLiveDrone(false, 180.0f, 0.0f);
                physics.checkFlickCrossing(prevMousePos, mousePos, speed, 120.0f);
                physics.checkSphereInteraction(mousePos, speed);
            }
            prevMousePos = mousePos;
            telemetry.stringCount = physics.strings().size();
            telemetry.sphereCount = physics.spheres().size();
            telemetry.figureCount = physics.figures().size();
        }

        physics.update(dt);
        songGuide.fillTelemetry(telemetry);

        BeginDrawing();
        renderer.drawFrame(screenW, screenH,
                           snap.hands,
                           physics.strings(),
                           physics.spheres(),
                           physics.figures(),
                           activePreview,
                           physics.particles(),
                           physics.shockwaves(),
                           telemetry,
                           gestures.shapeKind());
        EndDrawing();
    }

    csvRecorder.stop();
    tracker.stop();
    synth.shutdown();
    CloseWindow();
    return 0;
}
