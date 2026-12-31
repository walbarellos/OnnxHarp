#pragma once

#include "core/MusicTheory.hpp"
#include "core/Types.hpp"

#include <functional>
#include <vector>

namespace airharp::core {

class StringPhysics {
public:
    using PluckCallback = std::function<void(const VirtualString&, float velocity, float brightness)>;
    using OrbCallback   = std::function<void(const EnergySphere&, float intensity)>;
    using CrushCallback = std::function<void(float frequency, const std::string& label)>;

    void setPluckCallback(PluckCallback cb) { onPluck_ = std::move(cb); }
    void setOrbCallback(OrbCallback cb)     { onOrb_ = std::move(cb); }
    void setCrushCallback(CrushCallback cb) { onCrush_ = std::move(cb); }

    uint32_t addString(Vec2 a, Vec2 b, ScaleType scale);
    uint32_t addExactMidiString(Vec2 a, Vec2 b, int midiNote);
    uint32_t addEnergySphere(Vec2 center, float radius, ScaleType scale);
    uint32_t addGeometricFigure(ShapeKind kind, Vec2 center, float radius, float rotationRad, ScaleType scale);

    void setSongTargetMidi(int midiNote);
    void clearSongHighlights();

    void clearAll();
    void removeLastCreated();
    void loadStrings(std::vector<VirtualString> strings);

    // Checks if a moving finger segment crosses any standalone string OR any geometric figure edge
    int checkFlickCrossing(Vec2 prevPos, Vec2 currPos, float speedPxPerSec, float minFlickSpeedPxPerSec = 170.0f);

    // Checks if a hand/finger touches or passes through any Energy Sphere
    int checkSphereInteraction(Vec2 pos, float speedPxPerSec);

    // Spatial Interaction Container: highlights objects whose command zone is touched by hand/fingers
    bool updateHoverContainers(const std::vector<std::pair<Vec2, float>>& probes);

    // Crushes & shatters any sphere, geometric figure, or string caught inside a grab/fist!
    int crushAt(Vec2 pos, float grabRadiusPx);
    int crushHovered();

    // Exact geometry selection at pinch point:
    //   - String: point-to-segment < 0.25 * palmSize
    //   - Figure: min point-to-edge < 0.25 * palmSize
    //   - Sphere: dist to center < visible radius
    uint32_t findGeometryTarget(Vec2 pos, float lineTolerancePx, Vec2& outObjCenter, uint32_t excludeId = 0) const;
    void setHighlightedTargets(uint32_t id0, uint32_t id1);

    // Move & destroy by object ID
    bool moveObjectById(uint32_t id, Vec2 newCenter);
    bool moveObjectByDelta(uint32_t id, Vec2 delta);
    bool destroyObjectById(uint32_t id);

    void update(float dt);

    const std::vector<VirtualString>& strings() const { return strings_; }
    const std::vector<EnergySphere>& spheres() const { return spheres_; }
    const std::vector<GeometricFigure>& figures() const { return figures_; }
    const std::vector<Particle>& particles() const { return particles_; }
    const std::vector<Shockwave>& shockwaves() const { return shockwaves_; }

    static ColorRGBA colorForMidi(int midi);

private:
    enum class CreatedType : uint8_t { String, Sphere, Figure };

    static bool segmentsIntersect(Vec2 p1, Vec2 p2, Vec2 q1, Vec2 q2, Vec2& outPoint, float& outT);
    void spawnPluckParticles(Vec2 pos, Vec2 stringDir, ColorRGBA color, float intensity);
    void spawnRadialParticles(Vec2 center, float radius, ColorRGBA color, float intensity);
    void spawnCrushExplosion(Vec2 center, float radius, ColorRGBA color);
    static float pointToSegmentDist(Vec2 p, Vec2 a, Vec2 b);
    void rebuildFigureEdges(GeometricFigure& fig);

    std::vector<VirtualString> strings_;
    std::vector<EnergySphere> spheres_;
    std::vector<GeometricFigure> figures_;
    std::vector<CreatedType> undoStack_;
    std::vector<Particle> particles_;
    std::vector<Shockwave> shockwaves_;

    PluckCallback onPluck_;
    OrbCallback onOrb_;
    CrushCallback onCrush_;
    uint32_t nextId_ = 1;
    uint32_t rng_ = 0xCAFEBABEu;

    float rand01();
};

} // namespace airharp::core
