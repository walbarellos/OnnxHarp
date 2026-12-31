# OnnxHarp

Real-time spatial musical instrument and audiovisual synthesizer written in **C++20**. Tracks 21-point hand landmarks via **OpenCV DNN (ONNX)**, synthesizes polyphonic plucked strings and energy orbs via lock-free **Karplus-Strong DSP (`miniaudio`)**, removes the background in real time via **PP-HumanSeg**, and renders at 60–120 FPS with **Raylib**.

---

## Key Features

- **Real-Time Hand Tracking (Zero Python / Zero Bazel):** Native C++20 inference of MediaPipe Hands ONNX models (`palm_detection` + `handpose_estimation`) with temporal landmark-to-landmark tracking on a dedicated background thread.
- **Lock-Free Polyphonic Audio Synthesis:** 24-voice **Karplus-Strong** plucked string engine + 8-voice FM/sub-bass **Energy Orb** synthesizer + live charging drone running inside `miniaudio`'s real-time audio callback with an SPSC lock-free command queue (~5 ms latency).
- **Per-Hand Finite State Machine (`Free`, `Drawing`, `Dragging`, `Locked`):**
  - **Pinch (`👌`) in empty space** (100 ms stability) → anchors Point A, stretches live preview, opens fingers to anchor Point B.
  - **Pinch (`👌`) on existing geometry** (`< 0.25 × palmSize` for segments/edges, `< visible radius` for spheres) → highlights target and drags smoothly by ID without colliding with the other hand.
  - **Closed Fist (`✊`) held still for `0.6 s`** → fills progress ring and shatters the object with particles, shockwaves, and implosion audio.
  - **Index Fingertip Crossing (`lado`/`cruzou`)** → catches fast 200+ px single-frame flicks, maps crossing velocity to volume, with 120 ms per-string debounce and camera-frame gating.
- **Anime Hand Seals & Modes (`[1]`–`[5]`, `[0]`):** Dedicated `[1] String` mode (conflict-free), `[2] Energy Sphere (Rasengan)`, `[3] Triangle`, `[4] Square`, `[5] Hexagon`, and `[0] All Seals`.
- **Guided Song Practice Mode (`[P]`):** 4 built-in beginner melodies (*Ode to Joy*, *Brilha Estrelinha*, *Smoke on the Water*, *Seven Nation Army*) with pulsing golden next-note indicators.
- **Real-Time AI Background Removal (`[B]`):** Runs `PP-HumanSeg` ONNX with temporal mask smoothing (*Cyber Grid*, *Dark Studio*, *Bokeh Blur*, *Original*).
- **CSV Landmark Recording, Replay & Automated CTest Suite:** Record real hand sessions (`[K]`), replay them (`--replay file.csv`), and run 16 headless FSM + CSV regression tests (`ctest`).

---

## Architecture

```
src/
├── core/
│   ├── Types.hpp               # Domain structs (HandData, VirtualString, EnergySphere, GeometricFigure)
│   ├── MusicTheory.hpp         # Quantized scales & string length <-> frequency mapping
│   ├── KarplusStrongSynth.*    # Lock-free real-time miniaudio DSP engine (strings + orbs + crush)
│   ├── StringPhysics.*         # Segment crossing, exact geometry hit-tests, waves, particles, shockwaves
│   ├── GestureEngine.*         # Per-hand FSM (Free/Drawing/Dragging/Locked) & palm-facing seals
│   └── SongGuide.*             # Guided beginner song melodies & target highlighting
├── data/
│   └── HandTracker.*           # Threaded OpenCV capture + MediaPipe Hands & PP-HumanSeg ONNX DNN
├── ui/
│   └── Renderer.*              # Raylib OpenGL renderer, index cursor, glowing strings, Live Tracking HUD
├── persistence/
│   ├── PresetStore.*           # Save/load string layouts & scales (.harp)
│   └── LandmarkCsv.*           # Timestamped 21-landmark CSV recorder & replayer
└── main.cpp                    # Main loop, camera-frame gating, shortcuts & mouse simulation fallback

tests/
└── test_gestures.cpp           # 16 automated headless FSM + CSV replay tests (left & right hands)
```

---

## Build & Run (Arch Linux / Omarchy)

### 1. Dependencies

```bash
sudo pacman -S --needed cmake ninja gcc raylib opencv
# Optional: virtual webcam from an Android phone via scrcpy
sudo pacman -S --needed scrcpy linux-omarchy-v4l2loopback
```

### 2. Compile & Run Automated Tests

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

### 3. Run

```bash
# Auto-probes /dev/video10, then /dev/video0..2 (falls back to Mouse Simulation Mode)
./build/air_harp

# Explicit camera or CSV replay
./build/air_harp --camera /dev/video10
./build/air_harp --replay tests/fixtures/pinch_draw_left.csv
```

To use an Android phone as a 1080p webcam with torch over ADB (`scrcpy` + `v4l2loopback`):

```bash
./run-infinix-cam.sh
```

---

## Controls

| Key | Action |
|---|---|
| `1` | String Mode (default — lines only, no accidental seals) |
| `2`–`5` | Energy Sphere (Rasengan), Triangle, Square, Hexagon |
| `0` | All Anime Seals active simultaneously |
| `B` | Cycle virtual background (*Cyber Grid / Dark Studio / Bokeh Blur / Original*) |
| `P` / `N` | Cycle guided beginner songs / Restart current song |
| `T` | Cycle musical scale |
| `K` | Start / Stop recording 21 hand landmarks to CSV (`recordings/`) |
| `R` | Rotate camera live (`0° / 90° / 180° / 270°`) |
| `Z` / `C` | Undo last object / Clear all |
| `S` / `L` | Save / Load `preset.harp` |
| `M` | Toggle Mouse Simulation Mode |
