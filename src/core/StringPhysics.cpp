#include "core/StringPhysics.hpp"

#include <algorithm>
#include <cmath>

namespace airharp::core {

namespace {
constexpr float kTwoPi = 6.28318530718f;
}

float StringPhysics::rand01() {
    uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_ = x;
    return static_cast<float>(x & 0xFFFFu) / 65535.0f;
}

ColorRGBA StringPhysics::colorForMidi(int midi) {
    float t = std::clamp(static_cast<float>(midi - 48) / 36.0f, 0.0f, 1.0f);
    uint8_t r = static_cast<uint8_t>(std::clamp(70.0f + 185.0f * t, 0.0f, 255.0f));
    uint8_t g = static_cast<uint8_t>(std::clamp(245.0f - 120.0f * std::fabs(t - 0.35f) * 2.0f, 90.0f, 255.0f));
    uint8_t b = static_cast<uint8_t>(std::clamp(255.0f - 140.0f * std::max(0.0f, t - 0.55f) * 2.2f, 100.0f, 255.0f));
    return ColorRGBA{r, g, b, 255};
}

uint32_t StringPhysics::addString(Vec2 a, Vec2 b, ScaleType scale) {
    Vec2 d = b - a;
    float len = std::hypot(d.x, d.y);
    if (len < 35.0f) return 0;

    NoteInfo info = MusicTheory::lengthToNote(len, scale);

    VirtualString s;
    s.id = nextId_++;
    s.a = a;
    s.b = b;
    s.frequency = info.frequency;
    s.noteName = info.name;
    s.midiNote = info.midi;
    s.vibrationAmp = 14.0f;
    s.vibrationPhase = 0.0f;
    s.vibrationFreq = 26.0f + (info.frequency / 40.0f);
    s.glowIntensity = 1.0f;
    s.cooldownSec = 0.14f;
    s.color = colorForMidi(info.midi);

    strings_.push_back(s);
    undoStack_.push_back(CreatedType::String);

    Vec2 mid = (a + b) * 0.5f;
    spawnPluckParticles(mid, d / len, s.color, 0.7f);

    if (onPluck_) onPluck_(s, 0.65f, 0.7f);
    return s.id;
}

uint32_t StringPhysics::addExactMidiString(Vec2 a, Vec2 b, int midiNote) {
    VirtualString s;
    s.id = nextId_++;
    s.a = a;
    s.b = b;
    s.midiNote = midiNote;
    s.frequency = MusicTheory::midiToFreq(midiNote);
    s.noteName = MusicTheory::midiToName(midiNote);
    s.vibrationAmp = 6.0f;
    s.vibrationPhase = 0.0f;
    s.vibrationFreq = 26.0f + (s.frequency / 40.0f);
    s.glowIntensity = 0.5f;
    s.cooldownSec = 0.14f;
    s.color = colorForMidi(midiNote);

    strings_.push_back(s);
    undoStack_.push_back(CreatedType::String);
    return s.id;
}

void StringPhysics::setSongTargetMidi(int midiNote) {
    for (auto& s : strings_) {
        s.isSongTarget = (s.midiNote == midiNote);
    }
}

void StringPhysics::clearSongHighlights() {
    for (auto& s : strings_) {
        s.isSongTarget = false;
    }
}

uint32_t StringPhysics::addEnergySphere(Vec2 center, float radius, ScaleType scale) {
    radius = std::clamp(radius, 35.0f, 280.0f);
    // Larger sphere = deeper cosmic resonance
    NoteInfo info = MusicTheory::lengthToNote(radius * 2.4f, scale);

    EnergySphere sp;
    sp.id = nextId_++;
    sp.center = center;
    sp.radius = radius;
    sp.frequency = info.frequency * 0.5f; // Rich lower octave for plasma orb
    sp.noteName = MusicTheory::midiToName(info.midi - 12);
    sp.midiNote = info.midi - 12;
    sp.energyGlow = 1.0f;
    sp.shockwaveRadius = radius;
    sp.shockwaveAlpha = 1.0f;
    sp.cooldownSec = 0.25f;
    sp.color = ColorRGBA{75, 215, 255, 255};

    spheres_.push_back(sp);
    undoStack_.push_back(CreatedType::Sphere);

    spawnRadialParticles(center, radius, sp.color, 1.0f);
    if (onOrb_) onOrb_(sp, 0.9f);
    return sp.id;
}

void StringPhysics::rebuildFigureEdges(GeometricFigure& fig) {
    int sides = static_cast<int>(fig.edges.size());
    for (int i = 0; i < sides; ++i) {
        float a0 = fig.rotationRad + kTwoPi * (static_cast<float>(i) / static_cast<float>(sides));
        float a1 = fig.rotationRad + kTwoPi * (static_cast<float>(i + 1) / static_cast<float>(sides));
        fig.edges[i].a = {fig.center.x + std::cos(a0) * fig.radius, fig.center.y + std::sin(a0) * fig.radius};
        fig.edges[i].b = {fig.center.x + std::cos(a1) * fig.radius, fig.center.y + std::sin(a1) * fig.radius};
    }
}

uint32_t StringPhysics::addGeometricFigure(ShapeKind kind, Vec2 center, float radius, float rotationRad, ScaleType scale) {
    int sides = 3;
    std::vector<int> chordIntervals;
    ColorRGBA figColor{180, 120, 255, 255};

    if (kind == ShapeKind::Triangle) {
        sides = 3;
        chordIntervals = {0, 4, 7}; // Major triad
        figColor = ColorRGBA{255, 130, 215, 255};
    } else if (kind == ShapeKind::Square) {
        sides = 4;
        chordIntervals = {0, 3, 7, 10}; // Minor 7th
        figColor = ColorRGBA{120, 185, 255, 255};
    } else {
        sides = 6;
        chordIntervals = {0, 3, 5, 7, 10, 12}; // Pentatonic hex cluster
        figColor = ColorRGBA{110, 255, 195, 255};
    }

    radius = std::clamp(radius, 42.0f, 300.0f);
    NoteInfo root = MusicTheory::lengthToNote(radius * 2.2f, scale);

    GeometricFigure fig;
    fig.id = nextId_++;
    fig.kind = kind;
    fig.center = center;
    fig.radius = radius;
    fig.rotationRad = rotationRad;
    fig.spinSpeed = (sides == 6) ? 0.25f : 0.18f;
    fig.baseFrequency = root.frequency;
    fig.noteName = root.name;
    fig.baseMidi = root.midi;
    fig.glowIntensity = 1.0f;
    fig.color = figColor;

    fig.edges.resize(static_cast<size_t>(sides));
    for (int i = 0; i < sides; ++i) {
        int midi = root.midi + chordIntervals[static_cast<size_t>(i) % chordIntervals.size()];
        VirtualString& e = fig.edges[static_cast<size_t>(i)];
        e.id = nextId_++;
        e.midiNote = midi;
        e.frequency = MusicTheory::midiToFreq(midi);
        e.noteName = MusicTheory::midiToName(midi);
        e.vibrationAmp = 10.0f;
        e.vibrationFreq = 26.0f + (e.frequency / 42.0f);
        e.glowIntensity = 0.9f;
        e.cooldownSec = 0.15f;
        e.color = figColor;
    }
    rebuildFigureEdges(fig);

    figures_.push_back(fig);
    undoStack_.push_back(CreatedType::Figure);

    spawnRadialParticles(center, radius, figColor, 0.85f);
    // Strumming initial chord notes
    if (onPluck_ && !fig.edges.empty()) {
        onPluck_(fig.edges[0], 0.65f, 0.72f);
        if (fig.edges.size() >= 3) onPluck_(fig.edges[2], 0.55f, 0.68f);
    }
    return fig.id;
}

void StringPhysics::clearAll() {
    strings_.clear();
    spheres_.clear();
    figures_.clear();
    undoStack_.clear();
}

void StringPhysics::removeLastCreated() {
    if (undoStack_.empty()) return;
    CreatedType last = undoStack_.back();
    undoStack_.pop_back();
    if (last == CreatedType::String && !strings_.empty()) strings_.pop_back();
    else if (last == CreatedType::Sphere && !spheres_.empty()) spheres_.pop_back();
    else if (last == CreatedType::Figure && !figures_.empty()) figures_.pop_back();
}

void StringPhysics::loadStrings(std::vector<VirtualString> strings) {
    strings_ = std::move(strings);
    uint32_t maxId = 0;
    for (auto& s : strings_) {
        s.color = colorForMidi(s.midiNote);
        maxId = std::max(maxId, s.id);
    }
    nextId_ = std::max(nextId_, maxId + 1);
}

bool StringPhysics::segmentsIntersect(Vec2 p1, Vec2 p2, Vec2 q1, Vec2 q2, Vec2& outPoint, float& outT) {
    auto lado = [](Vec2 a, Vec2 b, Vec2 p) {
        return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    };
    if (lado(q1, q2, p1) * lado(q1, q2, p2) >= 0.0f) return false;
    if (lado(p1, p2, q1) * lado(p1, p2, q2) >= 0.0f) return false;

    Vec2 r = p2 - p1;
    Vec2 s = q2 - q1;
    float denom = r.x * s.y - r.y * s.x;
    if (std::fabs(denom) < 1e-5f) return false;

    Vec2 qp = q1 - p1;
    float t = std::clamp((qp.x * r.y - qp.y * r.x) / denom, 0.0f, 1.0f);
    outPoint = q1 + s * t;
    outT = t;
    return true;
}

int StringPhysics::checkFlickCrossing(Vec2 prevPos, Vec2 currPos, float speedPxPerSec, float /*minFlickSpeedPxPerSec*/) {
    // Only require non-zero movement; crossing geometry catches even 200px single-frame jumps!
    if (std::hypot(currPos.x - prevPos.x, currPos.y - prevPos.y) < 2.0f) return 0;

    int plucked = 0;
    auto testEdge = [&](VirtualString& s, float* parentGlow) {
        if (s.cooldownSec > 0.0f) return;
        Vec2 hit{};
        float t = 0.5f;
        if (segmentsIntersect(prevPos, currPos, s.a, s.b, hit, t)) {
            // Map crossing speed directly to audio volume [0.22, 1.0]
            float velNorm = std::clamp(speedPxPerSec / 1400.0f, 0.22f, 1.0f);
            float brightness = std::clamp(0.45f + std::fabs(t - 0.5f) * 0.95f, 0.45f, 0.95f);

            s.vibrationAmp = 10.0f + 22.0f * velNorm;
            s.vibrationPhase = 0.0f;
            s.pluckT = t;
            s.glowIntensity = 1.0f;
            s.cooldownSec = 0.12f; // 120 ms per-string debounce against tremor
            if (parentGlow) *parentGlow = 1.0f;

            Vec2 d = s.b - s.a;
            float len = std::max(1.0f, std::hypot(d.x, d.y));
            spawnPluckParticles(hit, d / len, s.color, velNorm);

            if (onPluck_) onPluck_(s, velNorm, brightness);
            ++plucked;
        }
    };

    for (auto& s : strings_) testEdge(s, nullptr);
    for (auto& fig : figures_) {
        for (auto& edge : fig.edges) {
            testEdge(edge, &fig.glowIntensity);
        }
    }
    return plucked;
}

int StringPhysics::checkSphereInteraction(Vec2 pos, float speedPxPerSec) {
    int triggered = 0;
    for (auto& sp : spheres_) {
        if (sp.cooldownSec > 0.0f) continue;
        float dist = std::hypot(pos.x - sp.center.x, pos.y - sp.center.y);
        if (dist <= sp.radius * 1.08f && speedPxPerSec > 110.0f) {
            float intensity = std::clamp(speedPxPerSec / 1200.0f, 0.35f, 1.0f);
            sp.energyGlow = 1.0f;
            sp.shockwaveRadius = sp.radius;
            sp.shockwaveAlpha = 1.0f;
            sp.cooldownSec = 0.28f;

            spawnRadialParticles(sp.center, sp.radius, sp.color, intensity);
            if (onOrb_) onOrb_(sp, intensity);
            ++triggered;
        }
    }
    return triggered;
}

float StringPhysics::pointToSegmentDist(Vec2 p, Vec2 a, Vec2 b) {
    Vec2 ab = b - a;
    float lenSq = ab.x * ab.x + ab.y * ab.y;
    if (lenSq < 1e-4f) return std::hypot(p.x - a.x, p.y - a.y);
    float t = std::clamp(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / lenSq, 0.0f, 1.0f);
    Vec2 proj = a + ab * t;
    return std::hypot(p.x - proj.x, p.y - proj.y);
}

void StringPhysics::spawnCrushExplosion(Vec2 center, float radius, ColorRGBA color) {
    // Dual expanding shockwaves (outer color + inner white-hot flash)
    Shockwave sw1;
    sw1.center = center;
    sw1.radius = std::max(15.0f, radius * 0.4f);
    sw1.expandSpeed = 480.0f;
    sw1.maxLife = 0.50f;
    sw1.life = sw1.maxLife;
    sw1.thickness = 6.0f;
    sw1.color = color;
    shockwaves_.push_back(sw1);

    Shockwave sw2 = sw1;
    sw2.radius = 10.0f;
    sw2.expandSpeed = 320.0f;
    sw2.maxLife = 0.35f;
    sw2.life = sw2.maxLife;
    sw2.thickness = 3.5f;
    sw2.color = ColorRGBA{255, 245, 220, 255};
    shockwaves_.push_back(sw2);

    // 65 dramatic shatter shards bursting outward
    for (int i = 0; i < 65; ++i) {
        if (particles_.size() > 900) break;
        float ang = rand01() * kTwoPi;
        float r0 = radius * (0.1f + 0.7f * rand01());
        float spd = 160.0f + 520.0f * rand01();

        Particle p;
        p.pos = {center.x + std::cos(ang) * r0, center.y + std::sin(ang) * r0};
        p.vel = {std::cos(ang) * spd, std::sin(ang) * spd};
        p.maxLife = 0.45f + 0.55f * rand01();
        p.life = p.maxLife;
        p.radius = 2.5f + 5.5f * rand01();
        p.color = (i % 4 == 0) ? ColorRGBA{255, 245, 210, 255} : color;
        particles_.push_back(p);
    }
}

bool StringPhysics::updateHoverContainers(const std::vector<std::pair<Vec2, float>>& probes) {
    bool anyHovered = false;

    for (auto& sp : spheres_) {
        sp.isHovered = false;
        if (sp.protectedSec > 0.0f) continue;
        for (const auto& [p, r] : probes) {
            if (std::hypot(p.x - sp.center.x, p.y - sp.center.y) <= sp.radius + r * 0.7f) {
                sp.isHovered = true;
                anyHovered = true;
                break;
            }
        }
    }

    for (auto& fig : figures_) {
        fig.isHovered = false;
        if (fig.protectedSec > 0.0f) continue;
        for (const auto& [p, r] : probes) {
            if (std::hypot(p.x - fig.center.x, p.y - fig.center.y) <= fig.radius + r * 0.7f) {
                fig.isHovered = true;
                anyHovered = true;
                break;
            }
        }
    }

    for (auto& s : strings_) {
        s.isHovered = false;
        if (s.protectedSec > 0.0f) continue;
        for (const auto& [p, r] : probes) {
            if (pointToSegmentDist(p, s.a, s.b) <= r * 1.25f) {
                s.isHovered = true;
                anyHovered = true;
                break;
            }
        }
    }

    return anyHovered;
}

int StringPhysics::crushAt(Vec2 pos, float grabRadiusPx) {
    int crushed = 0;

    // 1. Crush Energy Spheres (only if past birth protection grace period!)
    for (auto it = spheres_.begin(); it != spheres_.end(); ) {
        if (it->protectedSec > 0.0f) { ++it; continue; }
        float dist = std::hypot(pos.x - it->center.x, pos.y - it->center.y);
        if (dist <= it->radius + grabRadiusPx * 0.65f) {
            spawnCrushExplosion(it->center, it->radius, it->color);
            if (onCrush_) onCrush_(it->frequency, "CRUSHED Energy Sphere!");
            it = spheres_.erase(it);
            ++crushed;
        } else {
            ++it;
        }
    }

    // 2. Crush Geometric Figures
    for (auto it = figures_.begin(); it != figures_.end(); ) {
        if (it->protectedSec > 0.0f) { ++it; continue; }
        float dist = std::hypot(pos.x - it->center.x, pos.y - it->center.y);
        if (dist <= it->radius + grabRadiusPx * 0.65f) {
            spawnCrushExplosion(it->center, it->radius, it->color);
            if (onCrush_) onCrush_(it->baseFrequency, std::string("CRUSHED ") + shapeKindName(it->kind) + "!");
            it = figures_.erase(it);
            ++crushed;
        } else {
            ++it;
        }
    }

    // 3. Crush Strings (generous grab radius just like spheres!)
    for (auto it = strings_.begin(); it != strings_.end(); ) {
        if (it->protectedSec > 0.0f) { ++it; continue; }
        if (pointToSegmentDist(pos, it->a, it->b) <= grabRadiusPx * 1.30f) {
            Vec2 mid = (it->a + it->b) * 0.5f;
            spawnCrushExplosion(mid, 75.0f, it->color);
            spawnPluckParticles(mid, {1.0f, 0.0f}, it->color, 1.0f);
            if (onCrush_) onCrush_(it->frequency, "SHATTERED String " + it->noteName + "!");
            it = strings_.erase(it);
            ++crushed;
        } else {
            ++it;
        }
    }

    return crushed;
}

int StringPhysics::crushHovered() {
    int crushed = 0;

    for (auto it = spheres_.begin(); it != spheres_.end(); ) {
        if (it->isHovered && it->protectedSec <= 0.0f) {
            spawnCrushExplosion(it->center, it->radius, it->color);
            if (onCrush_) onCrush_(it->frequency, "CRUSHED Energy Sphere!");
            it = spheres_.erase(it);
            ++crushed;
        } else {
            ++it;
        }
    }

    for (auto it = figures_.begin(); it != figures_.end(); ) {
        if (it->isHovered && it->protectedSec <= 0.0f) {
            spawnCrushExplosion(it->center, it->radius, it->color);
            if (onCrush_) onCrush_(it->baseFrequency, std::string("CRUSHED ") + shapeKindName(it->kind) + "!");
            it = figures_.erase(it);
            ++crushed;
        } else {
            ++it;
        }
    }

    for (auto it = strings_.begin(); it != strings_.end(); ) {
        if (it->isHovered && it->protectedSec <= 0.0f) {
            Vec2 mid = (it->a + it->b) * 0.5f;
            spawnCrushExplosion(mid, 75.0f, it->color);
            spawnPluckParticles(mid, {1.0f, 0.0f}, it->color, 1.0f);
            if (onCrush_) onCrush_(it->frequency, "SHATTERED String " + it->noteName + "!");
            it = strings_.erase(it);
            ++crushed;
        } else {
            ++it;
        }
    }

    return crushed;
}

uint32_t StringPhysics::findGeometryTarget(Vec2 pos, float lineTolerancePx, Vec2& outObjCenter, uint32_t excludeId) const {
    uint32_t bestId = 0;
    float bestDist = 1e9f;
    Vec2 bestCenter{};

    // 1. Energy Sphere: strictly inside visible radius (no oversized circular container!)
    for (const auto& sp : spheres_) {
        if (sp.id == excludeId || sp.protectedSec > 0.0f) continue;
        float d = std::hypot(pos.x - sp.center.x, pos.y - sp.center.y);
        if (d < sp.radius && d < bestDist) {
            bestDist = d;
            bestId = sp.id;
            bestCenter = sp.center;
        }
    }

    // 2. Geometric Figure: exact distance to each drawn edge < lineTolerancePx
    for (const auto& fig : figures_) {
        if (fig.id == excludeId || fig.protectedSec > 0.0f) continue;
        float minEdgeDist = 1e9f;
        for (const auto& edge : fig.edges) {
            minEdgeDist = std::min(minEdgeDist, pointToSegmentDist(pos, edge.a, edge.b));
        }
        if (minEdgeDist < lineTolerancePx && minEdgeDist < bestDist) {
            bestDist = minEdgeDist;
            bestId = fig.id;
            bestCenter = fig.center;
        }
    }

    // 3. String: exact distance to drawn segment < lineTolerancePx (0.25 * palmSize for pinch)
    for (const auto& s : strings_) {
        if (s.id == excludeId || s.protectedSec > 0.0f) continue;
        float d = pointToSegmentDist(pos, s.a, s.b);
        if (d < lineTolerancePx && d < bestDist) {
            bestDist = d;
            bestId = s.id;
            bestCenter = (s.a + s.b) * 0.5f;
        }
    }

    if (bestId != 0) outObjCenter = bestCenter;
    return bestId;
}

void StringPhysics::setHighlightedTargets(uint32_t id0, uint32_t id1) {
    for (auto& sp : spheres_) sp.isHovered = (sp.id == id0 || sp.id == id1);
    for (auto& fig : figures_) fig.isHovered = (fig.id == id0 || fig.id == id1);
    for (auto& s : strings_) s.isHovered = (s.id == id0 || s.id == id1);
}

bool StringPhysics::moveObjectByDelta(uint32_t id, Vec2 delta) {
    for (auto& sp : spheres_) {
        if (sp.id == id) {
            sp.center = sp.center + delta;
            sp.energyGlow = std::max(sp.energyGlow, 0.8f);
            return true;
        }
    }
    for (auto& fig : figures_) {
        if (fig.id == id) {
            fig.center = fig.center + delta;
            fig.glowIntensity = std::max(fig.glowIntensity, 0.8f);
            rebuildFigureEdges(fig);
            return true;
        }
    }
    for (auto& s : strings_) {
        if (s.id == id) {
            s.a = s.a + delta;
            s.b = s.b + delta;
            s.glowIntensity = std::max(s.glowIntensity, 0.75f);
            return true;
        }
    }
    return false;
}

bool StringPhysics::moveObjectById(uint32_t id, Vec2 newCenter) {
    for (auto& sp : spheres_) {
        if (sp.id == id) {
            sp.center = newCenter;
            sp.energyGlow = std::max(sp.energyGlow, 0.8f);
            return true;
        }
    }
    for (auto& fig : figures_) {
        if (fig.id == id) {
            fig.center = newCenter;
            fig.glowIntensity = std::max(fig.glowIntensity, 0.8f);
            rebuildFigureEdges(fig);
            return true;
        }
    }
    for (auto& s : strings_) {
        if (s.id == id) {
            Vec2 oldCenter = (s.a + s.b) * 0.5f;
            Vec2 delta = newCenter - oldCenter;
            s.a = s.a + delta;
            s.b = s.b + delta;
            s.glowIntensity = std::max(s.glowIntensity, 0.75f);
            return true;
        }
    }
    return false;
}

bool StringPhysics::destroyObjectById(uint32_t id) {
    for (auto it = spheres_.begin(); it != spheres_.end(); ++it) {
        if (it->id == id) {
            spawnCrushExplosion(it->center, it->radius, it->color);
            if (onCrush_) onCrush_(it->frequency, "CRUSHED Energy Sphere!");
            spheres_.erase(it);
            return true;
        }
    }
    for (auto it = figures_.begin(); it != figures_.end(); ++it) {
        if (it->id == id) {
            spawnCrushExplosion(it->center, it->radius, it->color);
            if (onCrush_) onCrush_(it->baseFrequency, std::string("CRUSHED ") + shapeKindName(it->kind) + "!");
            figures_.erase(it);
            return true;
        }
    }
    for (auto it = strings_.begin(); it != strings_.end(); ++it) {
        if (it->id == id) {
            Vec2 mid = (it->a + it->b) * 0.5f;
            spawnCrushExplosion(mid, 75.0f, it->color);
            spawnPluckParticles(mid, {1.0f, 0.0f}, it->color, 1.0f);
            if (onCrush_) onCrush_(it->frequency, "SHATTERED String " + it->noteName + "!");
            strings_.erase(it);
            return true;
        }
    }
    return false;
}

void StringPhysics::spawnPluckParticles(Vec2 pos, Vec2 stringDir, ColorRGBA color, float intensity) {
    Vec2 normal{-stringDir.y, stringDir.x};
    int count = static_cast<int>(10 + 18 * intensity);

    for (int i = 0; i < count; ++i) {
        if (particles_.size() > 750) break;
        float spread = (rand01() - 0.5f) * 2.0f;
        float side = (rand01() > 0.5f) ? 1.0f : -1.0f;
        float speedN = (70.0f + 260.0f * rand01()) * (0.6f + 0.7f * intensity);
        float speedT = spread * 120.0f;

        Particle p;
        p.pos = pos;
        p.vel = normal * (side * speedN) + stringDir * speedT;
        p.maxLife = 0.35f + 0.45f * rand01();
        p.life = p.maxLife;
        p.radius = 2.0f + 3.5f * rand01();
        p.color = color;
        particles_.push_back(p);
    }
}

void StringPhysics::spawnRadialParticles(Vec2 center, float radius, ColorRGBA color, float intensity) {
    int count = static_cast<int>(16 + 24 * intensity);
    for (int i = 0; i < count; ++i) {
        if (particles_.size() > 750) break;
        float ang = rand01() * kTwoPi;
        float r0 = radius * (0.4f + 0.6f * rand01());
        float spd = (90.0f + 220.0f * rand01()) * (0.6f + 0.6f * intensity);

        Particle p;
        p.pos = {center.x + std::cos(ang) * r0, center.y + std::sin(ang) * r0};
        p.vel = {std::cos(ang) * spd, std::sin(ang) * spd};
        p.maxLife = 0.4f + 0.5f * rand01();
        p.life = p.maxLife;
        p.radius = 2.2f + 3.8f * rand01();
        p.color = color;
        particles_.push_back(p);
    }
}

void StringPhysics::update(float dt) {
    auto updateStr = [dt](VirtualString& s) {
        if (s.cooldownSec > 0.0f) s.cooldownSec = std::max(0.0f, s.cooldownSec - dt);
        if (s.protectedSec > 0.0f) s.protectedSec = std::max(0.0f, s.protectedSec - dt);
        if (s.vibrationAmp > 0.05f) {
            s.vibrationPhase += dt * s.vibrationFreq * kTwoPi;
            s.vibrationAmp *= std::exp(-3.4f * dt);
        } else {
            s.vibrationAmp = 0.0f;
        }
        s.glowIntensity = std::max(0.0f, s.glowIntensity - dt * 1.8f);
    };

    for (auto& s : strings_) updateStr(s);

    for (auto& fig : figures_) {
        if (fig.protectedSec > 0.0f) fig.protectedSec = std::max(0.0f, fig.protectedSec - dt);
        fig.rotationRad += fig.spinSpeed * dt;
        fig.glowIntensity = std::max(0.25f, fig.glowIntensity - dt * 1.4f);
        rebuildFigureEdges(fig);
        for (auto& e : fig.edges) updateStr(e);
    }

    for (auto& sp : spheres_) {
        if (sp.protectedSec > 0.0f) sp.protectedSec = std::max(0.0f, sp.protectedSec - dt);
        sp.pulsePhase += dt * 4.5f;
        if (sp.cooldownSec > 0.0f) sp.cooldownSec = std::max(0.0f, sp.cooldownSec - dt);
        sp.energyGlow = std::max(0.35f, sp.energyGlow - dt * 1.2f);
        if (sp.shockwaveAlpha > 0.0f) {
            sp.shockwaveRadius += dt * 260.0f;
            sp.shockwaveAlpha = std::max(0.0f, sp.shockwaveAlpha - dt * 1.6f);
        }
    }

    for (auto& p : particles_) {
        p.pos = p.pos + p.vel * dt;
        p.vel = p.vel * std::exp(-2.8f * dt);
        p.life -= dt;
    }

    particles_.erase(
        std::remove_if(particles_.begin(), particles_.end(),
                       [](const Particle& p) { return p.life <= 0.0f; }),
        particles_.end()
    );

    for (auto& sw : shockwaves_) {
        sw.radius += sw.expandSpeed * dt;
        sw.life -= dt;
    }
    shockwaves_.erase(
        std::remove_if(shockwaves_.begin(), shockwaves_.end(),
                       [](const Shockwave& sw) { return sw.life <= 0.0f; }),
        shockwaves_.end()
    );
}

} // namespace airharp::core
