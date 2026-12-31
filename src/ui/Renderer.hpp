#pragma once

#include "core/Types.hpp"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <vector>

namespace airharp::ui {

class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    void updateCameraTexture(const std::vector<uint8_t>& rgbData, int width, int height);

    void drawFrame(int screenW, int screenH,
                   const std::array<core::HandData, 2>& hands,
                   const std::vector<core::VirtualString>& strings,
                   const std::vector<core::EnergySphere>& spheres,
                   const std::vector<core::GeometricFigure>& figures,
                   const core::PreviewShape& preview,
                   const std::vector<core::Particle>& particles,
                   const std::vector<core::Shockwave>& shockwaves,
                   const core::Telemetry& telemetry,
                   core::ShapeKind activeShape);

private:
    void drawBackground(int screenW, int screenH, bool cameraOnline);
    void drawSingleString(const core::VirtualString& s, bool drawNoteBadge);
    void drawStrings(const std::vector<core::VirtualString>& strings);
    void drawEnergySpheres(const std::vector<core::EnergySphere>& spheres, float timeSec);
    void drawGeometricFigures(const std::vector<core::GeometricFigure>& figures);
    void drawPreviewShape(const core::PreviewShape& preview, float timeSec);
    void drawParticles(const std::vector<core::Particle>& particles);
    void drawShockwaves(const std::vector<core::Shockwave>& shockwaves);
    void drawHandSkeleton(const core::HandData& hand, int screenW, int screenH, bool isRight);
    void drawHud(int screenW, int screenH, const core::Telemetry& telemetry, core::ShapeKind activeShape);

    Texture2D camTexture_{};
    bool hasTexture_ = false;
};

} // namespace airharp::ui
