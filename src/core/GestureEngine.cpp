#include "core/GestureEngine.hpp"

#include <algorithm>
#include <cmath>

namespace airharp::core {

void GestureEngine::cycleScale() {
    int next = (static_cast<int>(scale_) + 1) % static_cast<int>(ScaleType::Count);
    scale_ = static_cast<ScaleType>(next);
}

void GestureEngine::cycleShapeKind() {
    int next = (static_cast<int>(activeShape_) + 1) % static_cast<int>(ShapeKind::Count);
    activeShape_ = static_cast<ShapeKind>(next);
}

bool GestureEngine::isPalmFacingCamera(const HandData& h, int screenW, int screenH) {
    auto pt = [&](int idx) -> Vec2 {
        return {h.landmarks[idx].x * screenW, h.landmarks[idx].y * screenH};
    };
    Vec2 wrist = pt(0);
    Vec2 vIdx = pt(5) - wrist;
    Vec2 vPky = pt(17) - wrist;
    float palmCross = vIdx.x * vPky.y - vIdx.y * vPky.x;
    // In mirrored view:
    // - Left hand (handedness >= 0.5): palm facing camera => palmCross < 0
    // - Right hand (handedness < 0.5): palm facing camera => palmCross > 0
    return (palmCross < 0.0f) == (h.handedness >= 0.5f);
}

HandSeal GestureEngine::classifyHandSeal(const HandData& h, int screenW, int screenH, bool isPinching) {
    if (isPinching) return HandSeal::PinchString;

    auto pt = [&](int idx) -> Vec2 {
        return {h.landmarks[idx].x * screenW, h.landmarks[idx].y * screenH};
    };
    auto dist = [](Vec2 a, Vec2 b) {
        return std::hypot(a.x - b.x, a.y - b.y);
    };

    Vec2 wrist = pt(0);
    auto extended = [&](int mcp, int pip, int tip) {
        Vec2 v1 = pt(pip) - pt(mcp);
        Vec2 v2 = pt(tip) - pt(pip);
        float l1 = std::hypot(v1.x, v1.y);
        float l2 = std::hypot(v2.x, v2.y);
        if (l1 < 1e-3f || l2 < 1e-3f) return false;
        float cosAng = (v1.x * v2.x + v1.y * v2.y) / (l1 * l2);
        return (cosAng > 0.55f) && (dist(wrist, pt(tip)) > dist(wrist, pt(pip)) * 1.08f);
    };

    bool idx   = extended(5, 6, 8);
    bool mid   = extended(9, 10, 12);
    bool ring  = extended(13, 14, 16);
    bool pinky = extended(17, 18, 20);

    if (idx && !mid && !ring && !pinky) return HandSeal::PointPlay;
    if (!isPalmFacingCamera(h, screenW, screenH)) return HandSeal::None;

    if (idx && mid && !ring && !pinky)  return HandSeal::NarutoTwoFinger;
    if (idx && !mid && !ring && pinky)  return HandSeal::FoxHorns;
    if (idx && mid && ring && !pinky)   return HandSeal::ThreeBarrier;
    if (idx && mid && ring && pinky)    return HandSeal::RasenganPalm;

    return HandSeal::None;
}

void GestureEngine::anchorPreview(const PreviewShape& p, StringPhysics& physics, Telemetry& telemetry) {
    uint32_t id = 0;
    if (p.kind == ShapeKind::String) {
        id = physics.addString(p.a, p.b, scale_);
    } else if (p.kind == ShapeKind::EnergySphere) {
        id = physics.addEnergySphere(p.center, p.radius, scale_);
    } else {
        id = physics.addGeometricFigure(p.kind, p.center, p.radius, p.rotationRad, scale_);
    }

    if (id != 0) {
        telemetry.lastEvent = std::string("CREATED ") + shapeKindName(p.kind) + " (" + p.noteName + ")";
        telemetry.lastNote = p.noteName;
    }
}

void GestureEngine::populateStringPreview(Vec2 a, Vec2 b) {
    preview_.active = true;
    preview_.charging = false;
    preview_.kind = ShapeKind::String;
    preview_.a = a;
    preview_.b = b;
    preview_.center = (a + b) * 0.5f;
    float dist = std::hypot(b.x - a.x, b.y - a.y);
    preview_.radius = std::max(28.0f, dist * 0.5f);
    preview_.rotationRad = std::atan2(b.y - a.y, b.x - a.x);

    NoteInfo info = MusicTheory::lengthToNote(dist, scale_);
    preview_.frequency = info.frequency;
    preview_.noteName = info.name;
    preview_.midiNote = info.midi;
    preview_.lockProgress = 0.0f;
}

void GestureEngine::update(std::array<HandData, 2>& hands,
                           int screenW, int screenH,
                           float dt,
                           StringPhysics& physics,
                           KarplusStrongSynth& synth,
                           Telemetry& telemetry,
                           bool songModeActive,
                           bool newVisionFrame,
                           float visionDt) {
    const float safeDt = std::max(dt, 0.001f);
    const float safeVisionDt = std::max(visionDt > 0.0f ? visionDt : dt, 0.001f);
    if (conjureCooldownSec_ > 0.0f) conjureCooldownSec_ = std::max(0.0f, conjureCooldownSec_ - dt);

    telemetry.activeScaleName = MusicTheory::scaleName(scale_);
    telemetry.activeShapeName = allSealsMode_ ? "All Seals" : shapeKindName(activeShape_);
    telemetry.detectedSealName = "None";
    telemetry.maxFlickSpeedPxPerSec = 0.0f;
    telemetry.leftPinching = false;
    telemetry.rightPinching = false;
    telemetry.dualPinchActive = false;
    telemetry.palmsConjuring = false;

    std::array<float, 2> palmSizes{140.0f, 140.0f};
    std::array<float, 2> opennessArr{1.0f, 1.0f};
    std::array<bool, 2> isFistArr{false, false};
    std::array<HandSeal, 2> seals{HandSeal::None, HandSeal::None};

    int validHands = 0;
    std::vector<std::pair<Vec2, float>> hoverProbes;

    // 1. Feature extraction per hand (scale-invariant, Fist evaluated BEFORE Pinch!)
    for (int i = 0; i < 2; ++i) {
        HandData& h = hands[i];
        HandFsm& f = fsm_[i];

        if (!h.valid) {
            // If hand disappears while Drawing/Dragging -> cleanly return to Free
            if (f.state == HandFsmState::Drawing) {
                f.state = HandFsmState::Free;
                telemetry.lastEvent = "line cancelled (hand lost)";
            } else if (f.state == HandFsmState::Dragging || f.state == HandFsmState::Locked) {
                f.state = HandFsmState::Free;
            }
            f.draggedId = 0;
            f.fistTargetId = 0;
            f.fistStillSec = 0.0f;
            f.prevValid = false;
            f.prevPinch = false;
            f.pinchStableSec = 0.0f;
            f.pinchLostSec = 0.0f;
            f.activeSeal = HandSeal::None;
            f.latchedSeal = HandSeal::None;
            f.sealHoldSec = 0.0f;
            continue;
        }
        ++validHands;

        Vec2 wristPx{h.landmarks[0].x * screenW, h.landmarks[0].y * screenH};
        Vec2 idxMcpPx{h.landmarks[5].x * screenW, h.landmarks[5].y * screenH};
        Vec2 midMcpPx{h.landmarks[9].x * screenW, h.landmarks[9].y * screenH};
        Vec2 ringMcpPx{h.landmarks[13].x * screenW, h.landmarks[13].y * screenH};
        Vec2 pkyMcpPx{h.landmarks[17].x * screenW, h.landmarks[17].y * screenH};
        Vec2 thumbPx{h.landmarks[4].x * screenW, h.landmarks[4].y * screenH};
        Vec2 indexPx{h.landmarks[8].x * screenW, h.landmarks[8].y * screenH};

        float palmSize = std::max(55.0f, std::hypot(midMcpPx.x - wristPx.x, midMcpPx.y - wristPx.y));
        palmSizes[i] = palmSize;

        // True geometric center of the hollow of the palm
        h.palmCenterPx = (wristPx + idxMcpPx * 1.2f + midMcpPx * 1.4f + ringMcpPx * 1.2f + pkyMcpPx) / 5.8f;
        h.pinchMidpoint = (thumbPx + indexPx) * 0.5f;
        h.pinchDistancePx = std::hypot(thumbPx.x - indexPx.x, thumbPx.y - indexPx.y);

        // Openness = average distance of 4 fingertips to palm center / palmSize
        float tipSum = 0.0f;
        constexpr int kTips[4] = {8, 12, 16, 20};
        for (int tIdx : kTips) {
            Vec2 tip{h.landmarks[tIdx].x * screenW, h.landmarks[tIdx].y * screenH};
            tipSum += std::hypot(tip.x - h.palmCenterPx.x, tip.y - h.palmCenterPx.y);
        }
        float openness = (tipSum * 0.25f) / palmSize;
        opennessArr[i] = openness;

        // Check finger curl BEFORE pinch so a closed fist NEVER triggers pinch!
        HandSeal rawSeal = classifyHandSeal(h, screenW, screenH, false);
        float fistThresh = (f.fistStillSec > 0.05f) ? 0.92f : 0.82f;
        bool isFist = (rawSeal == HandSeal::None) && (openness < fistThresh);
        isFistArr[i] = isFist;

        float enterThresh = palmSize * 0.28f;
        float exitThresh  = (f.state == HandFsmState::Dragging) ? (palmSize * 0.44f) : (palmSize * 0.38f);
        if (isFist) {
            h.isPinching = false;
        } else {
            h.isPinching = f.prevPinch ? (h.pinchDistancePx < exitThresh) : (h.pinchDistancePx < enterThresh);
        }
        f.prevPinch = h.isPinching;

        h.indexTipPx = indexPx;
        if (newVisionFrame) {
            if (f.prevValid) {
                h.prevIndexTipPx = f.prevIndexPx;
                float dist = std::hypot(indexPx.x - f.prevIndexPx.x, indexPx.y - f.prevIndexPx.y);
                h.indexSpeedPxPerSec = dist / safeVisionDt;
            } else {
                h.prevIndexTipPx = indexPx;
                h.indexSpeedPxPerSec = 0.0f;
            }
            f.prevIndexPx = indexPx;
            f.prevValid = true;
        } else {
            // Keep previous camera-frame vector intact between vision updates
            h.prevIndexTipPx = f.prevValid ? f.prevIndexPx : indexPx;
        }

        seals[i] = classifyHandSeal(h, screenW, screenH, h.isPinching);

        if (i == 0) telemetry.leftPinching = h.isPinching;
        if (i == 1) telemetry.rightPinching = h.isPinching;
        telemetry.maxFlickSpeedPxPerSec = std::max(telemetry.maxFlickSpeedPxPerSec, h.indexSpeedPxPerSec);

        hoverProbes.emplace_back(h.palmCenterPx, palmSize * 0.75f);
        hoverProbes.emplace_back(h.pinchMidpoint, palmSize * 0.55f);
    }

    telemetry.handCount = validHands;
    telemetry.pointCount = validHands * 21;

    // Highlight ONLY the exact geometry target that would be grabbed at each hand's pinch point
    std::array<uint32_t, 2> pinchTargets{0, 0};
    if (!songModeActive) {
        for (int i = 0; i < 2; ++i) {
            if (!hands[i].valid || isFistArr[i]) continue;
            Vec2 dummy{};
            uint32_t otherDrag = fsm_[1 - i].draggedId;
            pinchTargets[i] = physics.findGeometryTarget(hands[i].pinchMidpoint, 0.25f * palmSizes[i], dummy, otherDrag);
        }
        physics.setHighlightedTargets(pinchTargets[0], pinchTargets[1]);
    } else {
        physics.setHighlightedTargets(0, 0);
    }

    // 2. Per-Hand Finite State Machine (Free / Drawing / Locked)
    preview_.active = false;
    bool droneActive = false;
    float droneFreq = 180.0f;
    float droneEnergy = 0.0f;

    for (int i = 0; i < 2; ++i) {
        const HandData& h = hands[i];
        if (!h.valid) continue;

        HandFsm& f = fsm_[i];
        const HandFsm& otherF = fsm_[1 - i];
        const float pSize = palmSizes[i];
        const float openness = opennessArr[i];
        const bool isFist = isFistArr[i];
        const HandSeal seal = seals[i];

        float palmSpeedPxPerSec = 0.0f;
        if (f.prevValid) {
            palmSpeedPxPerSec = std::hypot(h.palmCenterPx.x - f.prevPalmPx.x,
                                           h.palmCenterPx.y - f.prevPalmPx.y) / safeDt;
        }
        f.prevPalmPx = h.palmCenterPx;

        if (i == 0 || !hands[0].valid) {
            telemetry.detectedSealName = std::string(handSealName(seal)) + " [" + handFsmStateName(f.state) + "]";
        }

        switch (f.state) {
            // -----------------------------------------------------------------
            // STATE: LOCKED (Travado) -> wait until hand opens to return to Free
            // -----------------------------------------------------------------
            case HandFsmState::Locked: {
                f.pinchStableSec = 0.0f;
                f.fistStillSec = 0.0f;
                f.fistTargetId = 0;
                f.sealHoldSec = 0.0f;
                if (!isFist && openness > 0.90f) {
                    f.state = HandFsmState::Free;
                    f.latchedSeal = HandSeal::None;
                }
                break;
            }

            // -----------------------------------------------------------------
            // STATE: DRAWING (Desenhando) -> stretching line from Point A to B
            // -----------------------------------------------------------------
            case HandFsmState::Drawing: {
                f.fistStillSec = 0.0f;
                f.fistTargetId = 0;
                f.sealHoldSec = 0.0f;
                if (isFist) {
                    f.state = HandFsmState::Locked;
                    f.pinchStableSec = 0.0f;
                    f.pinchLostSec = 0.0f;
                    telemetry.lastEvent = "line cancelled (fist)";
                    break;
                }

                if (h.isPinching) {
                    f.pinchLostSec = 0.0f;
                    f.lastPinchPos = h.pinchMidpoint;
                    populateStringPreview(f.anchorA, f.lastPinchPos);
                    telemetry.lastEvent = "DRAWING (" + preview_.noteName + ") - open fingers to anchor B";
                } else {
                    f.pinchLostSec += dt;
                    if (f.pinchLostSec >= 0.08f) {
                        Vec2 ptA = f.anchorA;
                        Vec2 ptB = f.lastPinchPos;
                        float dragLen = std::hypot(ptB.x - ptA.x, ptB.y - ptA.y);

                        if (dragLen < 45.0f) {
                            Vec2 thumbPx{h.landmarks[4].x * screenW, h.landmarks[4].y * screenH};
                            Vec2 indexPx{h.landmarks[8].x * screenW, h.landmarks[8].y * screenH};
                            if (std::hypot(indexPx.x - thumbPx.x, indexPx.y - thumbPx.y) >= 50.0f) {
                                ptA = thumbPx;
                                ptB = indexPx;
                                dragLen = std::hypot(ptB.x - ptA.x, ptB.y - ptA.y);
                            }
                        }

                        if (dragLen >= 45.0f) {
                            populateStringPreview(ptA, ptB);
                            anchorPreview(preview_, physics, telemetry);
                            conjureCooldownSec_ = 0.25f;
                        }
                        preview_.active = false;
                        f.state = HandFsmState::Free;
                        f.pinchStableSec = 0.0f;
                        f.pinchLostSec = 0.0f;
                    } else {
                        populateStringPreview(f.anchorA, f.lastPinchPos);
                    }
                }
                break;
            }

            // -----------------------------------------------------------------
            // STATE: DRAGGING (Arrastando) -> move object by delta; erase is OFF!
            // -----------------------------------------------------------------
            case HandFsmState::Dragging: {
                f.fistStillSec = 0.0f;
                f.fistTargetId = 0;
                f.sealHoldSec = 0.0f;

                if (f.draggedId == 0) {
                    f.state = HandFsmState::Free;
                    break;
                }

                if (h.isPinching) {
                    f.pinchLostSec = 0.0f;
                    Vec2 delta = h.pinchMidpoint - f.lastDragPos;
                    if (!physics.moveObjectByDelta(f.draggedId, delta)) {
                        f.draggedId = 0;
                        f.state = HandFsmState::Free;
                        break;
                    }
                    f.lastDragPos = h.pinchMidpoint;
                    telemetry.lastEvent = "DRAGGING object (open fingers to drop)";
                } else {
                    f.pinchLostSec += dt;
                    if (f.pinchLostSec >= 0.08f) {
                        f.draggedId = 0;
                        f.pinchLostSec = 0.0f;
                        f.pinchStableSec = 0.0f;
                        f.state = HandFsmState::Free;
                        telemetry.lastEvent = "dropped object";
                    }
                }
                break;
            }

            // -----------------------------------------------------------------
            // STATE: FREE (Livre) -> 0.6s Still Fist Erase, Pinch Drag/Draw, Seals, Flick
            // -----------------------------------------------------------------
            case HandFsmState::Free: {
                // Priority 1: Closed fist held STILL over an object for 0.6s -> ERASE (no impulse crush!)
                if (isFist) {
                    f.pinchStableSec = 0.0f;
                    f.sealHoldSec = 0.0f;
                    if (!songModeActive && conjureCooldownSec_ <= 0.0f) {
                        Vec2 objCenter{};
                        // Fist erase uses exact geometry with 0.40 * palmSize tolerance around palm center
                        uint32_t targetId = physics.findGeometryTarget(h.palmCenterPx, 0.40f * pSize, objCenter, otherF.draggedId);
                        bool isStill = (palmSpeedPxPerSec < 380.0f);
                        if (targetId != 0 && isStill) {
                            if (f.fistTargetId != targetId) {
                                f.fistTargetId = targetId;
                                f.fistStillSec = 0.0f;
                            }
                            f.fistStillSec += dt;
                            constexpr float kEraseHoldSec = 0.60f;
                            float prog = std::clamp(f.fistStillSec / kEraseHoldSec, 0.0f, 1.0f);

                            preview_.active = true;
                            preview_.charging = false;
                            preview_.kind = ShapeKind::EnergySphere;
                            preview_.center = objCenter;
                            preview_.radius = 44.0f * (1.0f - 0.30f * prog);
                            preview_.lockProgress = prog;
                            preview_.noteName = "ERASING...";
                            telemetry.lastEvent = "HOLD FIST STILL (0.6s) to erase...";

                            if (f.fistStillSec >= kEraseHoldSec) {
                                physics.destroyObjectById(targetId);
                                f.fistTargetId = 0;
                                f.fistStillSec = 0.0f;
                                preview_.active = false;
                                preview_.lockProgress = 0.0f;
                                conjureCooldownSec_ = 0.35f;
                                f.state = HandFsmState::Locked;
                            }
                        } else {
                            // Smooth decay instead of hard reset so 1-frame camera jitter never wipes the ring!
                            f.fistStillSec = std::max(0.0f, f.fistStillSec - dt * 1.5f);
                            if (f.fistStillSec <= 0.001f) f.fistTargetId = 0;
                        }
                    } else {
                        f.fistTargetId = 0;
                        f.fistStillSec = 0.0f;
                    }
                    break;
                } else {
                    f.fistTargetId = 0;
                    f.fistStillSec = 0.0f;
                }

                // Priority 2: Stable pinch (>= 100ms, NOT fist):
                //   - Over an object (not dragged by other hand) => DRAGGING!
                //   - In empty space => DRAWING (new line)!
                if (h.isPinching && !songModeActive && conjureCooldownSec_ <= 0.0f) {
                    f.sealHoldSec = 0.0f;
                    f.pinchStableSec += dt;
                    if (f.pinchStableSec >= 0.10f) {
                        Vec2 objCenter{};
                        // Exact geometry hit-test at pinch point: < 0.25 * palmSize for lines/edges, < visible radius for spheres!
                        uint32_t hitId = physics.findGeometryTarget(h.pinchMidpoint, 0.25f * pSize, objCenter, otherF.draggedId);
                        if (hitId != 0) {
                            f.draggedId = hitId;
                            f.lastDragPos = h.pinchMidpoint;
                            f.pinchLostSec = 0.0f;
                            f.state = HandFsmState::Dragging;
                            telemetry.lastEvent = "GRABBED object -> move hand to drag";
                        } else {
                            f.state = HandFsmState::Drawing;
                            f.anchorA = h.pinchMidpoint;
                            f.lastPinchPos = h.pinchMidpoint;
                            f.pinchLostSec = 0.0f;
                            populateStringPreview(f.anchorA, f.lastPinchPos);
                            telemetry.lastEvent = "Point A locked -> drag & open fingers";
                        }
                    }
                    break;
                } else {
                    f.pinchStableSec = 0.0f;
                }

                // Event C: Anime Hand Seals (ONLY active in [2..5] or [0] All-Seals mode — NEVER interrupts [1] String mode!)
                bool sealAllowed = allSealsMode_ || (activeShape_ != ShapeKind::String);
                bool conjuringSeal = false;
                if (sealAllowed && !songModeActive && conjureCooldownSec_ <= 0.0f &&
                    (seal == HandSeal::RasenganPalm ||
                     seal == HandSeal::NarutoTwoFinger ||
                     seal == HandSeal::FoxHorns ||
                     seal == HandSeal::ThreeBarrier)) {
                    // In dedicated [2..5] mode, palm/seal spawns the selected shape; in [0] All-Seals mode, each seal picks its own!
                    ShapeKind sealShape = activeShape_;
                    if (allSealsMode_) {
                        sealShape = ShapeKind::EnergySphere;
                        if (seal == HandSeal::NarutoTwoFinger) sealShape = ShapeKind::Hexagon;
                        else if (seal == HandSeal::FoxHorns)   sealShape = ShapeKind::Triangle;
                        else if (seal == HandSeal::ThreeBarrier) sealShape = ShapeKind::Square;
                    } else if (activeShape_ == ShapeKind::EnergySphere && seal != HandSeal::RasenganPalm) {
                        sealShape = ShapeKind::Count; // Only open palm spawns Rasengan in [2] Sphere mode
                    } else if (activeShape_ != ShapeKind::EnergySphere && seal != HandSeal::RasenganPalm &&
                               seal != HandSeal::NarutoTwoFinger && seal != HandSeal::FoxHorns && seal != HandSeal::ThreeBarrier) {
                        sealShape = ShapeKind::Count;
                    }

                    if (sealShape == ShapeKind::Count) {
                        f.sealHoldSec = 0.0f;
                    } else if (f.latchedSeal == seal) {
                        f.sealHoldSec = 0.0f;
                    } else {
                        f.latchedSeal = HandSeal::None;
                        conjuringSeal = true;

                        if (seal != f.activeSeal) {
                            f.activeSeal = seal;
                            f.sealHoldSec = 0.0f;
                        } else if (h.indexSpeedPxPerSec < 500.0f) {
                            f.sealHoldSec += dt;
                        } else {
                            f.sealHoldSec = std::max(0.0f, f.sealHoldSec - dt * 2.0f);
                        }

                        float holdTarget = (seal == HandSeal::RasenganPalm) ? 1.35f : 1.15f;
                        float progress = std::clamp(f.sealHoldSec / holdTarget, 0.0f, 1.0f);

                        if (f.sealHoldSec > 0.20f) {
                            float baseR = std::clamp(pSize * 0.62f, 55.0f, 165.0f);
                            float curR = baseR * (0.18f + 0.82f * progress);

                            preview_.active = true;
                            preview_.charging = false;
                            preview_.kind = sealShape;
                            preview_.center = h.palmCenterPx;
                            preview_.radius = curR;
                            preview_.rotationRad = f.sealHoldSec * 2.4f;
                            preview_.lockProgress = progress;

                            NoteInfo info = MusicTheory::lengthToNote(baseR * 2.3f, scale_);
                            preview_.frequency = (sealShape == ShapeKind::EnergySphere) ? (info.frequency * 0.5f) : info.frequency;
                            preview_.noteName = (sealShape == ShapeKind::EnergySphere) ? MusicTheory::midiToName(info.midi - 12) : info.name;
                            preview_.midiNote = info.midi;

                            telemetry.palmsConjuring = true;
                            telemetry.lastEvent = std::string(handSealName(seal)) + " charging...";

                            droneActive = true;
                            droneFreq = preview_.frequency * (0.85f + 0.3f * progress);
                            droneEnergy = 0.25f + 0.65f * progress;

                            if (f.sealHoldSec >= holdTarget) {
                                anchorPreview(preview_, physics, telemetry);
                                f.latchedSeal = seal;
                                f.sealHoldSec = 0.0f;
                                f.activeSeal = HandSeal::None;
                                preview_.active = false;
                                preview_.lockProgress = 0.0f;
                                conjureCooldownSec_ = 0.35f;
                            }
                        }
                    }
                } else {
                    f.latchedSeal = HandSeal::None;
                    f.activeSeal = HandSeal::None;
                    f.sealHoldSec = 0.0f;
                }

                // Event D: Crossing-based flick (runs ONLY on new camera frames, never while Drawing/Dragging!)
                if (newVisionFrame && (!conjuringSeal || h.indexSpeedPxPerSec > 380.0f)) {
                    int count = physics.checkFlickCrossing(h.prevIndexTipPx, h.indexTipPx, h.indexSpeedPxPerSec);
                    if (count > 0) {
                        telemetry.lastEvent = "pluck " + std::to_string(static_cast<int>(h.indexSpeedPxPerSec)) + " px/s";
                    }
                    int orbs = physics.checkSphereInteraction(h.indexTipPx, h.indexSpeedPxPerSec);
                    if (orbs > 0) {
                        telemetry.lastEvent = "RASENGAN PULSE!";
                    }
                }
                break;
            }
        }
    }

    synth.setLiveDrone(droneActive, droneFreq, droneEnergy);
    telemetry.stringCount = physics.strings().size();
    telemetry.sphereCount = physics.spheres().size();
    telemetry.figureCount = physics.figures().size();
}

} // namespace airharp::core
