#include "ui/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace airharp::ui {

namespace {

constexpr float kTwoPi = 6.28318530718f;

constexpr int kHandConnections[][2] = {
    {0,1}, {1,2}, {2,3}, {3,4},
    {0,5}, {5,6}, {6,7}, {7,8},
    {5,9}, {9,10}, {10,11}, {11,12},
    {9,13}, {13,14}, {14,15}, {15,16},
    {13,17}, {17,18}, {18,19}, {19,20},
    {0,17}
};

Color toRayColor(const core::ColorRGBA& c, float alphaScale = 1.0f) {
    return Color{
        c.r, c.g, c.b,
        static_cast<unsigned char>(std::clamp(c.a * alphaScale, 0.0f, 255.0f))
    };
}

void drawEnergyOrbVisual(Vector2 center, float radius, float glow, float timeSec, Color baseCol) {
    // Layered radial plasma glow
    for (int i = 5; i >= 1; --i) {
        float frac = static_cast<float>(i) / 5.0f;
        float r = radius * (0.35f + 0.92f * frac) * (1.0f + 0.04f * std::sin(timeSec * 6.0f + i));
        unsigned char a = static_cast<unsigned char>(std::clamp((1.0f - frac * 0.72f) * (75.0f + 95.0f * glow), 12.0f, 210.0f));
        DrawCircleV(center, r, Color{baseCol.r, baseCol.g, baseCol.b, a});
    }

    // White-hot plasma core
    float coreR = radius * (0.28f + 0.08f * glow);
    DrawCircleV(center, coreR, Color{235, 250, 255, static_cast<unsigned char>(190 + 65 * glow)});

    // Orbiting gyroscopic energy rings (2 ellipses tilted at different angles)
    constexpr int kRingPts = 36;
    for (int ring = 0; ring < 2; ++ring) {
        float tilt = (ring == 0 ? 0.45f : -0.65f) + timeSec * (ring == 0 ? 0.9f : -1.15f);
        float cosT = std::cos(tilt);
        float sinT = std::sin(tilt);
        float rx = radius * 1.05f;
        float ry = radius * (0.34f + 0.08f * std::sin(timeSec * 3.0f + ring));
        Color ringCol = (ring == 0)
            ? Color{150, 245, 255, static_cast<unsigned char>(140 + 90 * glow)}
            : Color{210, 160, 255, static_cast<unsigned char>(120 + 90 * glow)};

        Vector2 prev{};
        for (int i = 0; i <= kRingPts; ++i) {
            float a = kTwoPi * (static_cast<float>(i) / static_cast<float>(kRingPts));
            float ex = std::cos(a) * rx;
            float ey = std::sin(a) * ry;
            Vector2 p{center.x + ex * cosT - ey * sinT, center.y + ex * sinT + ey * cosT};
            if (i > 0) DrawLineEx(prev, p, 2.0f + glow, ringCol);
            prev = p;
        }
    }

    // Crackling electric lightning arcs around the sphere rim
    int arcCount = 4 + static_cast<int>(glow * 4);
    for (int a = 0; a < arcCount; ++a) {
        float baseAng = timeSec * (2.8f + a * 0.7f) + a * 1.57f;
        Vector2 p0{center.x + std::cos(baseAng) * radius * 0.35f,
                   center.y + std::sin(baseAng) * radius * 0.35f};
        for (int seg = 1; seg <= 4; ++seg) {
            float frac = static_cast<float>(seg) / 4.0f;
            float jitter = std::sin(timeSec * 38.0f + a * 11.0f + seg * 5.0f) * (radius * 0.14f);
            float ang = baseAng + jitter / std::max(20.0f, radius);
            float rr = radius * (0.35f + 0.68f * frac);
            Vector2 p1{center.x + std::cos(ang) * rr, center.y + std::sin(ang) * rr};
            DrawLineEx(p0, p1, 1.8f, Color{220, 250, 255, static_cast<unsigned char>(150 + 90 * glow)});
            p0 = p1;
        }
    }

    // Crisp neon outer boundary
    DrawCircleLinesV(center, radius, Color{160, 245, 255, static_cast<unsigned char>(160 + 80 * glow)});
}

} // namespace

Renderer::~Renderer() {
    if (hasTexture_) {
        UnloadTexture(camTexture_);
        hasTexture_ = false;
    }
}

void Renderer::updateCameraTexture(const std::vector<uint8_t>& rgbData, int width, int height) {
    if (rgbData.empty() || width <= 0 || height <= 0) return;

    if (!hasTexture_ || camTexture_.width != width || camTexture_.height != height) {
        if (hasTexture_) UnloadTexture(camTexture_);
        Image img{};
        img.data = const_cast<uint8_t*>(rgbData.data());
        img.width = width;
        img.height = height;
        img.mipmaps = 1;
        img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8;
        camTexture_ = LoadTextureFromImage(img);
        SetTextureFilter(camTexture_, TEXTURE_FILTER_BILINEAR);
        hasTexture_ = true;
    } else {
        UpdateTexture(camTexture_, rgbData.data());
    }
}

void Renderer::drawFrame(int screenW, int screenH,
                         const std::array<core::HandData, 2>& hands,
                         const std::vector<core::VirtualString>& strings,
                         const std::vector<core::EnergySphere>& spheres,
                         const std::vector<core::GeometricFigure>& figures,
                         const core::PreviewShape& preview,
                         const std::vector<core::Particle>& particles,
                         const std::vector<core::Shockwave>& shockwaves,
                         const core::Telemetry& telemetry,
                         core::ShapeKind activeShape) {
    float timeSec = static_cast<float>(GetTime());

    drawBackground(screenW, screenH, telemetry.cameraOnline);
    drawEnergySpheres(spheres, timeSec);
    drawGeometricFigures(figures);
    drawStrings(strings);
    drawPreviewShape(preview, timeSec);
    drawShockwaves(shockwaves);
    drawParticles(particles);

    for (int i = 0; i < 2; ++i) {
        if (hands[i].valid) {
            drawHandSkeleton(hands[i], screenW, screenH, i == 1);
        }
    }

    drawHud(screenW, screenH, telemetry, activeShape);
}

void Renderer::drawBackground(int screenW, int screenH, bool cameraOnline) {
    ClearBackground(Color{10, 12, 18, 255});

    if (cameraOnline && hasTexture_) {
        Rectangle src{0.0f, 0.0f, static_cast<float>(camTexture_.width), static_cast<float>(camTexture_.height)};
        Rectangle dst{0.0f, 0.0f, static_cast<float>(screenW), static_cast<float>(screenH)};
        DrawTexturePro(camTexture_, src, dst, Vector2{0, 0}, 0.0f, Color{240, 242, 248, 255});
        DrawRectangle(0, 0, screenW, screenH, Color{8, 12, 20, 28});
    } else {
        for (int x = 0; x < screenW; x += 64) {
            DrawLine(x, 0, x, screenH, Color{25, 34, 48, 110});
        }
        for (int y = 0; y < screenH; y += 64) {
            DrawLine(0, y, screenW, y, Color{25, 34, 48, 110});
        }
    }
}

void Renderer::drawSingleString(const core::VirtualString& s, bool drawNoteBadge) {
    constexpr int kSegments = 24;
    core::Vec2 d = s.b - s.a;
    float len = std::max(1.0f, std::hypot(d.x, d.y));
    core::Vec2 normal{-d.y / len, d.x / len};

    Vector2 pts[kSegments + 1];
    for (int i = 0; i <= kSegments; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSegments);
        float wave = std::sin(t * 3.14159265f) * std::sin(s.vibrationPhase)
                   + 0.25f * std::sin(t * 6.2831853f) * std::sin(s.vibrationPhase * 2.0f);
        float disp = wave * s.vibrationAmp;
        pts[i] = Vector2{
            s.a.x + d.x * t + normal.x * disp,
            s.a.y + d.y * t + normal.y * disp
        };
    }

    core::ColorRGBA renderColor = s.isSongTarget ? core::ColorRGBA{255, 225, 70, 255}
                                : s.isHovered    ? core::ColorRGBA{255, 250, 210, 255}
                                                 : s.color;
    float pulseBoost = s.isSongTarget ? (0.55f + 0.35f * std::sin(static_cast<float>(GetTime()) * 8.0f))
                     : s.isHovered    ? 0.65f
                                      : 0.0f;
    float glow = std::min(1.0f, s.glowIntensity + pulseBoost);

    Color glowCol = toRayColor(renderColor, 0.22f + 0.55f * glow);
    float glowThick = 7.0f + 11.0f * glow;
    for (int i = 0; i < kSegments; ++i) {
        DrawLineEx(pts[i], pts[i + 1], glowThick, glowCol);
    }

    Color coreCol = toRayColor(renderColor, 0.98f);
    for (int i = 0; i < kSegments; ++i) {
        DrawLineEx(pts[i], pts[i + 1], (s.isSongTarget ? 4.2f : 2.5f) + 1.8f * glow, coreCol);
    }

    if (glow > 0.15f) {
        Color whiteCol{255, 255, 255, static_cast<unsigned char>(220 * glow)};
        for (int i = 0; i < kSegments; ++i) {
            DrawLineEx(pts[i], pts[i + 1], 1.5f, whiteCol);
        }
    }

    DrawCircleV(Vector2{s.a.x, s.a.y}, 5.5f, glowCol);
    DrawCircleV(Vector2{s.a.x, s.a.y}, 3.0f, WHITE);
    DrawCircleV(Vector2{s.b.x, s.b.y}, 5.5f, glowCol);
    DrawCircleV(Vector2{s.b.x, s.b.y}, 3.0f, WHITE);

    if (drawNoteBadge) {
        Vector2 mid{(s.a.x + s.b.x) * 0.5f, (s.a.y + s.b.y) * 0.5f};
        std::string badge = s.isSongTarget ? (">> " + s.noteName + " <<") : s.noteName;
        int txtW = MeasureText(badge.c_str(), s.isSongTarget ? 18 : 16);
        DrawRectangleRounded(
            Rectangle{mid.x - txtW * 0.5f - 10.0f, mid.y - 28.0f, static_cast<float>(txtW) + 20.0f, 24.0f},
            0.4f, 6, s.isSongTarget ? Color{45, 34, 6, 235} : Color{10, 14, 22, 195}
        );
        DrawText(badge.c_str(), static_cast<int>(mid.x - txtW * 0.5f), static_cast<int>(mid.y - 25.0f), s.isSongTarget ? 18 : 16, coreCol);
    }
}

void Renderer::drawStrings(const std::vector<core::VirtualString>& strings) {
    for (const auto& s : strings) {
        drawSingleString(s, true);
    }
}

void Renderer::drawEnergySpheres(const std::vector<core::EnergySphere>& spheres, float timeSec) {
    for (const auto& sp : spheres) {
        Vector2 c{sp.center.x, sp.center.y};
        Color baseCol = sp.isHovered ? Color{220, 250, 255, 255} : toRayColor(sp.color, 1.0f);
        float glow = sp.isHovered ? 1.0f : sp.energyGlow;
        drawEnergyOrbVisual(c, sp.radius, glow, timeSec + sp.id * 1.3f, baseCol);

        // Shockwave ring on touch/pulse
        if (sp.shockwaveAlpha > 0.01f) {
            DrawCircleLinesV(c, sp.shockwaveRadius,
                             Color{180, 250, 255, static_cast<unsigned char>(220 * sp.shockwaveAlpha)});
        }

        // Note badge
        int txtW = MeasureText(sp.noteName.c_str(), 16);
        DrawRectangleRounded(
            Rectangle{c.x - txtW * 0.5f - 8.0f, c.y + sp.radius + 8.0f, static_cast<float>(txtW) + 16.0f, 22.0f},
            0.4f, 6, Color{10, 16, 26, 200}
        );
        DrawText(sp.noteName.c_str(), static_cast<int>(c.x - txtW * 0.5f), static_cast<int>(c.y + sp.radius + 11.0f), 16, baseCol);
    }
}

void Renderer::drawGeometricFigures(const std::vector<core::GeometricFigure>& figures) {
    for (const auto& fig : figures) {
        Vector2 c{fig.center.x, fig.center.y};
        int sides = static_cast<int>(fig.edges.size());
        Color fillCol = toRayColor(fig.color, 0.08f + 0.14f * fig.glowIntensity);
        Color ringCol = toRayColor(fig.color, 0.35f + 0.45f * fig.glowIntensity);

        // Translucent sacred-geometry fill + inner harmonic circle
        DrawPoly(c, sides, fig.radius, fig.rotationRad * (180.0f / 3.14159265f), fillCol);
        DrawCircleLinesV(c, fig.radius * 0.55f, ringCol);

        // Each edge is a real vibrating neon string (brightens cleanly when targeted before grab!)
        for (const auto& edge : fig.edges) {
            if (fig.isHovered) {
                core::VirtualString lit = edge;
                lit.isHovered = true;
                drawSingleString(lit, false);
            } else {
                drawSingleString(edge, false);
            }
        }

        // Center chord badge
        std::string label = fig.noteName + " " + core::shapeKindName(fig.kind);
        int txtW = MeasureText(label.c_str(), 14);
        DrawRectangleRounded(
            Rectangle{c.x - txtW * 0.5f - 8.0f, c.y - 11.0f, static_cast<float>(txtW) + 16.0f, 22.0f},
            0.4f, 6, Color{10, 14, 22, 195}
        );
        DrawText(label.c_str(), static_cast<int>(c.x - txtW * 0.5f), static_cast<int>(c.y - 8.0f), 14, toRayColor(fig.color, 1.0f));
    }
}

void Renderer::drawPreviewShape(const core::PreviewShape& preview, float timeSec) {
    if (!preview.active) return;

    Vector2 c{preview.center.x, preview.center.y};

    if (preview.charging) {
        // Glowing plasma spark between joined palms!
        drawEnergyOrbVisual(c, preview.radius, 0.85f, timeSec * 1.8f, Color{255, 215, 90, 255});
        const char* msg = "PULL HANDS APART";
        int tw = MeasureText(msg, 16);
        DrawText(msg, static_cast<int>(c.x - tw * 0.5f), static_cast<int>(c.y - preview.radius - 26.0f), 16, Color{255, 235, 140, 255});
        return;
    }

    if (preview.kind == core::ShapeKind::String) {
        Vector2 a{preview.a.x, preview.a.y};
        Vector2 b{preview.b.x, preview.b.y};
        DrawLineEx(a, b, 6.0f, Color{255, 220, 110, 80});
        DrawLineEx(a, b, 2.4f, Color{255, 240, 160, 235});
        DrawCircleLinesV(a, 12.0f, Color{255, 230, 130, 220});
        DrawCircleLinesV(b, 12.0f, Color{255, 230, 130, 220});
    } else if (preview.kind == core::ShapeKind::EnergySphere) {
        drawEnergyOrbVisual(c, preview.radius, 0.9f, timeSec * 1.5f, Color{90, 225, 255, 255});
    } else {
        int sides = (preview.kind == core::ShapeKind::Triangle) ? 3
                  : (preview.kind == core::ShapeKind::Square) ? 4 : 6;
        float deg = preview.rotationRad * (180.0f / 3.14159265f);
        DrawPoly(c, sides, preview.radius, deg, Color{255, 220, 120, 35});
        DrawPolyLinesEx(c, sides, preview.radius, deg, 3.0f, Color{255, 235, 150, 230});
    }

    // Hold-steady lock progress arc (when conjuring via hands-together -> pull-apart)
    if (preview.lockProgress > 0.01f) {
        float ringR = (preview.kind == core::ShapeKind::String) ? 28.0f : (preview.radius + 14.0f);
        DrawRing(c, ringR, ringR + 4.5f, -90.0f, -90.0f + 360.0f * preview.lockProgress, 36, Color{90, 255, 175, 235});
    }

    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s: %s (%.0f Hz)", core::shapeKindName(preview.kind), preview.noteName.c_str(), preview.frequency);
    int txtW = MeasureText(buf, 17);
    float labelY = (preview.kind == core::ShapeKind::String) ? (c.y - 36.0f) : (c.y - preview.radius - 36.0f);
    DrawRectangleRounded(
        Rectangle{c.x - txtW * 0.5f - 10.0f, labelY - 4.0f, static_cast<float>(txtW) + 20.0f, 26.0f},
        0.35f, 6, Color{20, 18, 12, 220}
    );
    DrawText(buf, static_cast<int>(c.x - txtW * 0.5f), static_cast<int>(labelY), 17, Color{255, 235, 130, 255});
}

void Renderer::drawParticles(const std::vector<core::Particle>& particles) {
    for (const auto& p : particles) {
        float t = std::clamp(p.life / p.maxLife, 0.0f, 1.0f);
        Color col = toRayColor(p.color, t);
        DrawCircleV(Vector2{p.pos.x, p.pos.y}, p.radius * (0.4f + 0.6f * t), col);
    }
}

void Renderer::drawShockwaves(const std::vector<core::Shockwave>& shockwaves) {
    for (const auto& sw : shockwaves) {
        float t = std::clamp(sw.life / sw.maxLife, 0.0f, 1.0f);
        Color col = toRayColor(sw.color, t * 0.9f);
        DrawRing(Vector2{sw.center.x, sw.center.y},
                 std::max(0.0f, sw.radius - sw.thickness * t),
                 sw.radius, 0.0f, 360.0f, 48, col);
    }
}

void Renderer::drawHandSkeleton(const core::HandData& hand, int screenW, int screenH, bool isRight) {
    Color boneCol = isRight ? Color{120, 230, 255, 200} : Color{180, 140, 255, 200};
    Color jointCol = Color{240, 250, 255, 235};

    for (const auto& conn : kHandConnections) {
        const auto& p0 = hand.landmarks[conn[0]];
        const auto& p1 = hand.landmarks[conn[1]];
        DrawLineEx(
            Vector2{p0.x * screenW, p0.y * screenH},
            Vector2{p1.x * screenW, p1.y * screenH},
            2.0f, boneCol
        );
    }

    for (int i = 0; i < 21; ++i) {
        float x = hand.landmarks[i].x * screenW;
        float y = hand.landmarks[i].y * screenH;
        bool isThumb = (i == 4);
        bool isIndex = (i == 8);
        if (isIndex) {
            // Bright aiming cursor on index fingertip so you always see exact pluck point!
            DrawCircleV(Vector2{x, y}, 13.0f, Color{90, 240, 255, 70});
            DrawCircleLinesV(Vector2{x, y}, 11.0f, Color{160, 250, 255, 220});
            DrawCircleV(Vector2{x, y}, 5.5f, Color{255, 255, 255, 255});
        } else {
            DrawCircleV(Vector2{x, y}, isThumb ? 5.0f : 3.0f, isThumb ? Color{255, 240, 130, 255} : jointCol);
        }
    }

    if (hand.isPinching) {
        DrawCircleLinesV(Vector2{hand.pinchMidpoint.x, hand.pinchMidpoint.y}, 16.0f, Color{255, 220, 90, 255});
        DrawCircleV(Vector2{hand.pinchMidpoint.x, hand.pinchMidpoint.y}, 5.0f, Color{255, 240, 160, 255});
    }
}

void Renderer::drawHud(int screenW, int screenH, const core::Telemetry& telemetry, core::ShapeKind activeShape) {
    // Top-left bar with Anime Hand Seals guide
    DrawRectangleRounded(Rectangle{16, 16, 700, 86}, 0.16f, 8, Color{10, 14, 22, 195});
    char titleBuf[128];
    std::snprintf(titleBuf, sizeof(titleBuf), "AIR HARP C++  //  MODE: %s", telemetry.activeShapeName.c_str());
    DrawText(titleBuf, 28, 22, 16, Color{110, 235, 255, 255});
    DrawText("[1] String  [2] Rasengan  [3] Tri  [4] Sq  [5] Hex  [0] All Seals  |  Fist 0.6s = Erase", 28, 44, 13, Color{255, 225, 130, 240});
    DrawText("[B] Bg  [K] Rec CSV  [P] Songs  [R] Rotate  [T] Scale  [Z] Undo  [C] Clear", 28, 66, 13, Color{165, 185, 210, 220});

    // Active Song Practice Banner (top-right)
    if (telemetry.songTotalSteps > 0) {
        char songBuf[128];
        std::snprintf(songBuf, sizeof(songBuf), "SONG: %s  |  NEXT: %s  (%d/%d)",
                      telemetry.songName.c_str(), telemetry.songNextNote.c_str(),
                      telemetry.songStep, telemetry.songTotalSteps);
        int sw = MeasureText(songBuf, 18) + 28;
        float sx = static_cast<float>(screenW) - static_cast<float>(sw) - 18.0f;
        DrawRectangleRounded(Rectangle{sx, 16.0f, static_cast<float>(sw), 40.0f}, 0.25f, 8, Color{35, 26, 6, 230});
        DrawRectangleRoundedLinesEx(Rectangle{sx, 16.0f, static_cast<float>(sw), 40.0f}, 0.25f, 8, 1.5f, Color{255, 220, 75, 220});
        DrawText(songBuf, static_cast<int>(sx + 14.0f), 27, 18, Color{255, 230, 95, 255});
    }

    // Bottom-right Live Tracking telemetry panel
    const float panelW = 345.0f;
    const float panelH = 228.0f;
    const float bx = static_cast<float>(screenW) - panelW - 18.0f;
    const float by = static_cast<float>(screenH) - panelH - 18.0f;

    DrawRectangleRounded(Rectangle{bx, by, panelW, panelH}, 0.12f, 8, Color{8, 12, 20, 215});
    DrawRectangleRoundedLinesEx(Rectangle{bx, by, panelW, panelH}, 0.12f, 8, 1.5f, Color{70, 210, 245, 140});

    Color dotCol = telemetry.cameraOnline ? Color{70, 245, 150, 255} : Color{255, 190, 70, 255};
    DrawCircle(static_cast<int>(bx + 18), static_cast<int>(by + 20), 5.0f, dotCol);
    DrawText(telemetry.mouseSimMode ? "Live tracking (MOUSE SIM)" : "Live tracking",
             static_cast<int>(bx + 30), static_cast<int>(by + 12), 16, WHITE);

    char line[128];
    int y = static_cast<int>(by + 38);
    const int lh = 20;

    std::snprintf(line, sizeof(line), "hands %d   points %d", telemetry.handCount, telemetry.pointCount);
    DrawText(line, static_cast<int>(bx + 16), y, 14, Color{120, 240, 255, 255}); y += lh;

    std::snprintf(line, sizeof(line), "seal: %s", telemetry.detectedSealName.c_str());
    DrawText(line, static_cast<int>(bx + 16), y, 14, Color{255, 220, 110, 255}); y += lh;

    std::snprintf(line, sizeof(line), "render %.0f fps   vision %.0f fps", telemetry.renderFps, telemetry.trackerFps);
    DrawText(line, static_cast<int>(bx + 16), y, 14, Color{190, 205, 225, 230}); y += lh;

    std::snprintf(line, sizeof(line), "pinch L:%s R:%s  conjure:%s",
                  telemetry.leftPinching ? "ON" : "--",
                  telemetry.rightPinching ? "ON" : "--",
                  telemetry.palmsConjuring ? "ACTIVE" : "idle");
    DrawText(line, static_cast<int>(bx + 16), y, 14, Color{255, 230, 140, 240}); y += lh;

    std::snprintf(line, sizeof(line), "flick %.0f px/s   voices %d",
                  telemetry.maxFlickSpeedPxPerSec, telemetry.activeVoices);
    DrawText(line, static_cast<int>(bx + 16), y, 14, Color{180, 230, 200, 240}); y += lh;

    std::snprintf(line, sizeof(line), "str:%zu  orb:%zu  geo:%zu",
                  telemetry.stringCount, telemetry.sphereCount, telemetry.figureCount);
    DrawText(line, static_cast<int>(bx + 16), y, 14, Color{195, 175, 255, 235}); y += lh;

    std::snprintf(line, sizeof(line), "scale: %s", telemetry.activeScaleName.c_str());
    DrawText(line, static_cast<int>(bx + 16), y, 13, Color{170, 185, 210, 230}); y += lh;

    std::snprintf(line, sizeof(line), "event: %s", telemetry.lastEvent.c_str());
    DrawText(line, static_cast<int>(bx + 16), y, 13, Color{140, 225, 255, 235});
    (void)activeShape;

    if (telemetry.mouseSimMode) {
        DrawText("MOUSE SIM: Right-drag to create active shape | Move mouse across shapes to play",
                 18, screenH - 30, 15, Color{255, 225, 120, 230});
    }
}

} // namespace airharp::ui
