# Graph Report - air-harp-cpp  (2026-12-31)

## Corpus Check
- 22 files · ~20,780 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 10 file(s) not represented in the graph (top: .csv 8, (none) 2)

## Summary
- 584 nodes · 1151 edges · 27 communities (25 shown, 2 thin omitted)
- Extraction: 85% EXTRACTED · 15% INFERRED · 0% AMBIGUOUS · INFERRED: 170 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Community Hubs (Navigation)
- StringPhysics
- HandData
- GestureEngine
- Types.hpp
- .drawFrame
- HandTracker.cpp
- KarplusStrongSynth
- HandFsm
- Telemetry
- SongGuide
- HandTracker
- VirtualString
- EnergySphere
- GeometricFigure
- KarplusStrongSynth.cpp
- StringVoice
- SynthCommand
- OrbVoice
- LandmarkCsvRecorder
- TrackerSnapshot
- KarplusCV (Air Harp C++20)
- BgMode
- CrushVoice
- impl_
- ColorRGBA
- main
- run-infinix-cam.sh

## God Nodes (most connected - your core abstractions)
1. `StringPhysics` - 68 edges
2. `main()` - 58 edges
3. `KarplusStrongSynth` - 57 edges
4. `Telemetry` - 32 edges
5. `Vec2` - 30 edges
6. `GestureEngine` - 28 edges
7. `VirtualString` - 28 edges
8. `HandTracker` - 28 edges
9. `HandData` - 26 edges
10. `GeometricFigure` - 26 edges

## Surprising Connections (you probably didn't know these)
- `replayCsvThroughEngine()` --references--> `GestureEngine`  [EXTRACTED]
  tests/test_gestures.cpp → src/core/GestureEngine.hpp
- `replayCsvThroughEngine()` --references--> `KarplusStrongSynth`  [EXTRACTED]
  tests/test_gestures.cpp → src/core/KarplusStrongSynth.hpp
- `replayCsvThroughEngine()` --references--> `StringPhysics`  [EXTRACTED]
  tests/test_gestures.cpp → src/core/StringPhysics.hpp
- `makeHand()` --references--> `Vec2`  [EXTRACTED]
  tests/test_gestures.cpp → src/core/Types.hpp
- `replayCsvThroughEngine()` --references--> `Telemetry`  [EXTRACTED]
  tests/test_gestures.cpp → src/core/Types.hpp

## Import Cycles
- None detected.

## Communities (27 total, 2 thin omitted)

### Community 0 - "StringPhysics"
Cohesion: 0.06
Nodes (21): MusicTheory, StringPhysics::clearAll(), StringPhysics::clearSongHighlights(), StringPhysics::crushHovered(), StringPhysics::rand01(), StringPhysics::removeLastCreated(), StringPhysics, CreatedType (+13 more)

### Community 1 - "HandData"
Cohesion: 0.08
Nodes (36): HandData, confidence, depths, handedness, indexSpeedPxPerSec, indexTipPx, isPinching, landmarks (+28 more)

### Community 2 - "GestureEngine"
Cohesion: 0.05
Nodes (35): GestureEngine::cycleScale(), GestureEngine::cycleShapeKind(), GestureEngine, activeShape_, conjureCooldownSec_, fsm_, ScaleType, Chromatic (+27 more)

### Community 3 - "Types.hpp"
Cohesion: 0.10
Nodes (12): SynthCmdType, PluckString, TriggerCrush, TriggerOrbPulse, NoteInfo, frequency, midi, name (+4 more)

### Community 4 - ".drawFrame"
Cohesion: 0.10
Nodes (20): Particle, color, life, maxLife, pos, radius, vel, Shockwave (+12 more)

### Community 5 - "HandTracker.cpp"
Cohesion: 0.10
Nodes (18): buildPalmAnchors(), HandTracker::HandTracker(), HandTracker::stop(), cropAndPadFromPalm(), CropResult, bias, boxMax, boxMin (+10 more)

### Community 6 - "KarplusStrongSynth"
Cohesion: 0.06
Nodes (26): KarplusStrongSynth, activeVoices_, crushVoices_, droneActive_, droneFreqSmooth_, droneGainSmooth_, dronePhase1_, dronePhase2_ (+18 more)

### Community 7 - "HandFsm"
Cohesion: 0.06
Nodes (32): HandFsm, activeSeal, anchorA, draggedId, fistStillSec, fistTargetId, lastDragPos, lastPinchPos (+24 more)

### Community 8 - "Telemetry"
Cohesion: 0.08
Nodes (25): Telemetry, activeScaleName, activeShapeName, activeVoices, cameraOnline, detectedSealName, dualPinchActive, figureCount (+17 more)

### Community 9 - "SongGuide"
Cohesion: 0.14
Nodes (9): SongGuide::stop(), SongDef, melodyMidi, title, uniqueStringsMidi, SongGuide, activeSongIdx_, currentStep_ (+1 more)

### Community 10 - "HandTracker"
Cohesion: 0.12
Nodes (7): HandTracker, cameraOnline_, latest_, mutex_, rotationSteps_, stopRequested_, worker_

### Community 11 - "VirtualString"
Cohesion: 0.12
Nodes (17): VirtualString, a, b, color, cooldownSec, frequency, glowIntensity, id (+9 more)

### Community 12 - "EnergySphere"
Cohesion: 0.12
Nodes (15): EnergySphere, center, color, cooldownSec, energyGlow, frequency, id, isHovered (+7 more)

### Community 13 - "GeometricFigure"
Cohesion: 0.12
Nodes (15): GeometricFigure, baseFrequency, baseMidi, center, color, edges, glowIntensity, id (+7 more)

### Community 14 - "KarplusStrongSynth.cpp"
Cohesion: 0.19
Nodes (3): KarplusStrongSynth::KarplusStrongSynth(), KarplusStrongSynth::nextNoise(), KarplusStrongSynth::shutdown()

### Community 15 - "StringVoice"
Cohesion: 0.15
Nodes (12): kMaxDelaySamples, StringVoice, active, brightness, buffer, decay, energy, index (+4 more)

### Community 16 - "SynthCommand"
Cohesion: 0.24
Nodes (6): SynthCommand, brightness, decay, frequency, type, velocity

### Community 17 - "OrbVoice"
Cohesion: 0.18
Nodes (11): OrbVoice, active, amp, env, freq, panL, panR, phase1 (+3 more)

### Community 18 - "LandmarkCsvRecorder"
Cohesion: 0.22
Nodes (4): LandmarkCsvRecorder, active_, out_, path_

### Community 19 - "TrackerSnapshot"
Cohesion: 0.20
Nodes (8): TrackerSnapshot, cameraOnline, frameHeight, frameSeq, frameWidth, hands, rgbFrame, trackerFps

### Community 20 - "KarplusCV (Air Harp C++20)"
Cohesion: 0.22
Nodes (8): 1. Dependencies, 2. Compile & Run Automated Tests, 3. Run, Architecture, Build & Run (Arch Linux / Omarchy), Controls, KarplusCV (Air Harp C++20), Key Features

### Community 21 - "BgMode"
Cohesion: 0.25
Nodes (7): BgMode, BokehBlur, Count, CyberGrid, DarkStudio, Original, bgModeName()

### Community 22 - "CrushVoice"
Cohesion: 0.29
Nodes (7): CrushVoice, active, env, freq, lp, noiseEnv, phase

### Community 23 - "impl_"
Cohesion: 0.33
Nodes (4): audioCallback(), impl_, device, deviceInitialized

### Community 24 - "ColorRGBA"
Cohesion: 0.40
Nodes (5): ColorRGBA, a, b, g, r

## Knowledge Gaps
- **268 isolated node(s):** `Free`, `Drawing`, `Dragging`, `Locked`, `None` (+263 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 338 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **2 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `main()` connect `main` to `StringPhysics`, `HandData`, `GestureEngine`, `Types.hpp`, `.drawFrame`, `KarplusStrongSynth`, `SongGuide`, `HandTracker`, `KarplusStrongSynth.cpp`, `LandmarkCsvRecorder`, `BgMode`?**
  _High betweenness centrality (0.288) - this node is a cross-community bridge._
- **Are the 51 inferred relationships involving `main()` (e.g. with `GestureEngine` and `.preview()`) actually correct?**
  _`main()` has 51 INFERRED edges - model-reasoned connections that need verification._
- **What connects `Free`, `Drawing`, `Dragging` to the rest of the system?**
  _268 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `StringPhysics` be split into smaller, more focused modules?**
  _Cohesion score 0.06425153793574846 - nodes in this community are weakly interconnected._
- **Why does `KarplusStrongSynth` connect `KarplusStrongSynth` to `StringPhysics`, `HandData`, `Types.hpp`, `KarplusStrongSynth.cpp`, `StringVoice`, `SynthCommand`, `OrbVoice`, `CrushVoice`, `impl_`, `main`?**
  _High betweenness centrality (0.242) - this node is a cross-community bridge._
- **Should `HandData` be split into smaller, more focused modules?**
  _Cohesion score 0.07617051013277429 - nodes in this community are weakly interconnected._
- **Why does `StringPhysics` connect `StringPhysics` to `HandData`, `GestureEngine`, `Types.hpp`, `.drawFrame`, `SongGuide`, `VirtualString`, `GeometricFigure`, `main`?**
  _High betweenness centrality (0.127) - this node is a cross-community bridge._