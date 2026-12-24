// Native C++ Customization Studio Renderer:
// - 12 original 60fps procedural Direct2D animated Avatar Decorations (+ optional Local PNG overlay)
// - 8 original 60fps animated Profile Card Effects
// - Hover-to-play grid animations + Live Profile Card & Chat Message Preview pane
// - Interactive Create Custom Studio right inside the Customization tab
#include "ui_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace discord {

namespace {

constexpr float kPi = 3.14159265358979323846f;

static bool PtInRectF(D2D1_RECT_F r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

static std::string InitialsOf(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::toupper(c)));
            if (out.size() == 2) break;
        }
    }
    return out.empty() ? "?" : out;
}

static D2D1_COLOR_F MixHex(uint32_t c1, uint32_t c2, float f, float alpha = 1.0f) {
    f = std::clamp(f, 0.0f, 1.0f);
    float r1 = ((c1 >> 16) & 0xFF) / 255.0f, g1 = ((c1 >> 8) & 0xFF) / 255.0f, b1 = (c1 & 0xFF) / 255.0f;
    float r2 = ((c2 >> 16) & 0xFF) / 255.0f, g2 = ((c2 >> 8) & 0xFF) / 255.0f, b2 = (c2 & 0xFF) / 255.0f;
    return D2D1::ColorF(r1 + (r2 - r1) * f, g1 + (g2 - g1) * f, b1 + (b2 - b1) * f, alpha);
}

static void DrawFilledTriangle(ID2D1Factory* factory, ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush,
                               D2D1_POINT_2F p0, D2D1_POINT_2F p1, D2D1_POINT_2F p2,
                               D2D1_COLOR_F fill, D2D1_COLOR_F* outline = nullptr, float outline_w = 1.2f) {
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(factory->CreatePathGeometry(geo.GetAddressOf())) || !geo) return;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.GetAddressOf())) || !sink) return;
    sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(p1);
    sink->AddLine(p2);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    brush->SetColor(fill);
    rt->FillGeometry(geo.Get(), brush);
    if (outline) {
        brush->SetColor(*outline);
        rt->DrawGeometry(geo.Get(), brush, outline_w);
    }
}

static void DrawFourPointStar(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* brush,
                              float cx, float cy, float r, D2D1_COLOR_F col, float stroke = 1.3f) {
    brush->SetColor(col);
    rt->DrawLine(D2D1::Point2F(cx - r, cy), D2D1::Point2F(cx + r, cy), brush, stroke);
    rt->DrawLine(D2D1::Point2F(cx, cy - r), D2D1::Point2F(cx, cy + r), brush, stroke);
    float d = r * 0.45f;
    rt->DrawLine(D2D1::Point2F(cx - d, cy - d), D2D1::Point2F(cx + d, cy + d), brush, stroke * 0.7f);
    rt->DrawLine(D2D1::Point2F(cx + d, cy - d), D2D1::Point2F(cx - d, cy + d), brush, stroke * 0.7f);
}

} // namespace

// =========================================================================
// 1. REAL DISCORD CDN AVATAR DECORATION OVERLAY (for live users who own one)
// =========================================================================
void DiscordUiRenderer::DrawCdnAvatarDecoration(float cx, float cy, float radius, const std::string& cdn_path) {
    if (!images_ || cdn_path.empty()) return;
    ID2D1Bitmap* bmp = images_->GetCdnImage(rt_, cdn_path);
    if (!bmp) return;
    float r = radius * 1.22f;
    rt_->DrawBitmap(bmp, D2D1::RectF(cx - r, cy - r, cx + r, cy + r));
}

// =========================================================================
// 2. PROCEDURAL 60FPS ANIMATED AVATAR DECORATIONS (12 styles + Local PNG)
// =========================================================================
void DiscordUiRenderer::DrawAvatarDecoration(float cx, float cy, float radius, const AvatarDecorationItem& item,
                                             float anim_time, bool animate) {
    float t = animate ? (anim_time * std::clamp(item.speed, 0.3f, 3.0f)) : 0.0f;
    float sc = radius / 20.0f; // Normalized to 20px base radius
    float pulse = animate ? (0.5f + 0.5f * std::sin(t * 3.8f)) : 0.5f;
    float spin = animate ? (t * 1.8f) : 0.0f;
    float wobble = animate ? std::sin(t * 5.2f) : 0.0f;
    D2D1_COLOR_F c1 = ColorFromHex(item.color1);
    D2D1_COLOR_F c2 = ColorFromHex(item.color2);

    if (item.style == DecorationStyle::CustomPng) {
        if (images_ && !item.png_path.empty()) {
            if (ID2D1Bitmap* bmp = images_->GetFileImage(rt_, item.png_path)) {
                float r = radius * (1.24f + (animate && item.anim == DecorationAnim::Pulse ? 0.05f * std::sin(t * 4.5f) : 0.0f));
                D2D1_MATRIX_3X2_F old_xform;
                rt_->GetTransform(&old_xform);
                if (animate && item.anim == DecorationAnim::Spin) {
                    rt_->SetTransform(D2D1::Matrix3x2F::Rotation(t * 55.0f, D2D1::Point2F(cx, cy)) * old_xform);
                }
                rt_->DrawBitmap(bmp, D2D1::RectF(cx - r, cy - r, cx + r, cy + r));
                rt_->SetTransform(old_xform);
                return;
            }
        }
        // Fallback crisp glowing ring if PNG path is empty/not found yet
        brush_->SetColor(ColorFromHex(item.color1, 0.85f));
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius + 2.5f * sc, radius + 2.5f * sc), brush_.Get(), (std::max)(1.6f, 2.2f * sc));
        return;
    }

    // Subtle secondary animation modifier shared across styles
    if (animate && item.anim == DecorationAnim::Glitch && std::sin(t * 17.0f) > 0.72f) {
        cx += 1.4f * sc * std::sin(t * 41.0f);
    }

    switch (item.style) {
        case DecorationStyle::GlowRing: {
            float rr = radius + (1.8f + 0.8f * pulse) * sc;
            // Soft outer halo
            brush_->SetColor(ColorFromHex(item.color1, 0.22f + 0.14f * pulse));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr + 2.6f * sc, rr + 2.6f * sc), brush_.Get(), (std::max)(2.5f, 4.2f * sc));
            // Primary ring
            brush_->SetColor(MixHex(item.color1, item.color2, pulse));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(1.8f, 2.4f * sc));
            // Orbiting energy highlight beads
            for (int i = 0; i < 3; ++i) {
                float a = spin * 1.4f + i * (2.0f * kPi / 3.0f);
                float bx = cx + std::cos(a) * rr;
                float by = cy + std::sin(a) * rr;
                brush_->SetColor(ColorFromHex(item.color2, 0.95f));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(bx, by), (std::max)(1.6f, 2.3f * sc), (std::max)(1.6f, 2.3f * sc)), brush_.Get());
            }
            break;
        }

        case DecorationStyle::RaccoonEars: {
            // Fluffy dark-outlined fur collar ring + two pierced ears + cute striped tail curl!
            D2D1_COLOR_F fur_dark = ColorFromHex(0x18191D);
            D2D1_COLOR_F fur_mid = ColorFromHex(item.color1);
            D2D1_COLOR_F fur_light = ColorFromHex(item.color2);
            float rr = radius + 2.2f * sc;

            // Thick fluffy rim
            brush_->SetColor(fur_dark);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(3.2f, 5.2f * sc));
            brush_->SetColor(fur_mid);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(2.0f, 3.4f * sc));

            // Left & right furry ears (wiggle gently on hover/animate!)
            float ear_w = 0.08f * wobble;
            // Left ear
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx - rr * 0.86f, cy - rr * 0.28f),
                               D2D1::Point2F(cx - rr * (0.82f + ear_w), cy - rr * (1.18f - ear_w)),
                               D2D1::Point2F(cx - rr * 0.24f, cy - rr * 0.88f),
                               fur_mid, &fur_dark, (std::max)(1.2f, 1.8f * sc));
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx - rr * 0.72f, cy - rr * 0.45f),
                               D2D1::Point2F(cx - rr * (0.72f + ear_w * 0.8f), cy - rr * (0.98f - ear_w * 0.8f)),
                               D2D1::Point2F(cx - rr * 0.36f, cy - rr * 0.79f),
                               fur_light);
            // Right ear
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx + rr * 0.86f, cy - rr * 0.28f),
                               D2D1::Point2F(cx + rr * (0.82f - ear_w), cy - rr * (1.18f + ear_w)),
                               D2D1::Point2F(cx + rr * 0.24f, cy - rr * 0.88f),
                               fur_mid, &fur_dark, (std::max)(1.2f, 1.8f * sc));
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx + rr * 0.72f, cy - rr * 0.45f),
                               D2D1::Point2F(cx + rr * (0.72f - ear_w * 0.8f), cy - rr * (0.98f + ear_w * 0.8f)),
                               D2D1::Point2F(cx + rr * 0.36f, cy - rr * 0.79f),
                               fur_light);

            // Silver ear hoop piercings on left & right outer ear edges
            brush_->SetColor(ColorFromHex(0xE2E8F0));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx - rr * 0.90f, cy - rr * 0.62f), (std::max)(1.6f, 2.3f * sc), (std::max)(1.6f, 2.3f * sc)), brush_.Get(), (std::max)(1.0f, 1.3f * sc));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + rr * 0.89f, cy - rr * 0.66f), (std::max)(1.5f, 2.0f * sc), (std::max)(1.5f, 2.0f * sc)), brush_.Get(), (std::max)(1.0f, 1.2f * sc));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + rr * 0.94f, cy - rr * 0.50f), (std::max)(1.5f, 2.0f * sc), (std::max)(1.5f, 2.0f * sc)), brush_.Get(), (std::max)(1.0f, 1.2f * sc));

            // Cute bushy striped raccoon tail curling across bottom-left (wags when animated!)
            float wag = animate ? std::sin(t * 6.0f) * 2.4f * sc : 0.0f;
            float tx = cx - rr * 0.34f + wag * 0.4f;
            float ty = cy + rr * 0.82f + wag * 0.25f;
            brush_->SetColor(fur_dark);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tx, ty), 8.2f * sc, 4.4f * sc), brush_.Get());
            brush_->SetColor(fur_mid);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tx, ty), 6.8f * sc, 3.2f * sc), brush_.Get());
            // Tail stripes
            brush_->SetColor(fur_dark);
            rt_->DrawLine(D2D1::Point2F(tx - 2.6f * sc, ty - 2.8f * sc), D2D1::Point2F(tx - 1.4f * sc, ty + 2.8f * sc), brush_.Get(), (std::max)(1.4f, 2.1f * sc));
            rt_->DrawLine(D2D1::Point2F(tx + 1.8f * sc, ty - 2.6f * sc), D2D1::Point2F(tx + 2.8f * sc, ty + 2.6f * sc), brush_.Get(), (std::max)(1.4f, 2.1f * sc));
            // Fluffy tip tuft
            brush_->SetColor(fur_light);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tx + 5.6f * sc, ty - 1.2f * sc + wag * 0.3f), 2.5f * sc, 2.0f * sc), brush_.Get());
            break;
        }

        case DecorationStyle::CatEars: {
            float rr = radius + 2.0f * sc;
            float bounce = animate ? std::sin(t * 6.0f) * 1.4f * sc : 0.0f;
            D2D1_COLOR_F dark_out = ColorFromHex(0x1E1024);
            brush_->SetColor(ColorFromHex(item.color1, 0.30f + 0.15f * pulse));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr + 1.5f * sc, rr + 1.5f * sc), brush_.Get(), (std::max)(2.4f, 3.8f * sc));
            brush_->SetColor(c1);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(1.8f, 2.4f * sc));

            // Pointed neon cat ears
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx - rr * 0.85f, cy - rr * 0.35f),
                               D2D1::Point2F(cx - rr * 0.78f, cy - rr * 1.24f - bounce),
                               D2D1::Point2F(cx - rr * 0.20f, cy - rr * 0.90f),
                               c1, &dark_out, (std::max)(1.0f, 1.5f * sc));
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx - rr * 0.72f, cy - rr * 0.48f),
                               D2D1::Point2F(cx - rr * 0.70f, cy - rr * 1.00f - bounce),
                               D2D1::Point2F(cx - rr * 0.34f, cy - rr * 0.80f),
                               c2);
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx + rr * 0.85f, cy - rr * 0.35f),
                               D2D1::Point2F(cx + rr * 0.78f, cy - rr * 1.24f + bounce * 0.6f),
                               D2D1::Point2F(cx + rr * 0.20f, cy - rr * 0.90f),
                               c1, &dark_out, (std::max)(1.0f, 1.5f * sc));
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx + rr * 0.72f, cy - rr * 0.48f),
                               D2D1::Point2F(cx + rr * 0.70f, cy - rr * 1.00f + bounce * 0.6f),
                               D2D1::Point2F(cx + rr * 0.34f, cy - rr * 0.80f),
                               c2);
            // Sparkle near right ear
            DrawFourPointStar(rt_, brush_.Get(), cx + rr * 1.05f, cy - rr * 0.92f, (2.6f + 1.2f * pulse) * sc, c2, (std::max)(1.0f, 1.2f * sc));
            break;
        }

        case DecorationStyle::OrbitalHalo: {
            float rr = radius + 2.2f * sc;
            D2D1_MATRIX_3X2_F old_xform;
            rt_->GetTransform(&old_xform);
            // Tilted orbital ellipse 1
            rt_->SetTransform(D2D1::Matrix3x2F::Rotation(-24.0f + (animate ? std::sin(t * 2.0f) * 8.0f : 0.0f), D2D1::Point2F(cx, cy)) * old_xform);
            brush_->SetColor(ColorFromHex(item.color1, 0.85f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr * 1.24f, rr * 0.46f), brush_.Get(), (std::max)(1.4f, 2.0f * sc));
            // Tilted orbital ellipse 2
            rt_->SetTransform(D2D1::Matrix3x2F::Rotation(28.0f - (animate ? std::sin(t * 2.0f) * 8.0f : 0.0f), D2D1::Point2F(cx, cy)) * old_xform);
            brush_->SetColor(ColorFromHex(item.color2, 0.80f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr * 1.22f, rr * 0.44f), brush_.Get(), (std::max)(1.3f, 1.8f * sc));
            rt_->SetTransform(old_xform);
            // Orbiting satellite dots
            for (int i = 0; i < 4; ++i) {
                float a = spin * 1.6f + i * (kPi * 0.5f);
                float sx = cx + std::cos(a) * rr * 1.15f;
                float sy = cy + std::sin(a) * rr * 0.85f;
                brush_->SetColor((i % 2 == 0) ? c1 : c2);
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), (std::max)(1.6f, 2.2f * sc), (std::max)(1.6f, 2.2f * sc)), brush_.Get());
            }
            break;
        }

        case DecorationStyle::SakuraPetals: {
            float rr = radius + 2.5f * sc;
            brush_->SetColor(ColorFromHex(item.color1, 0.65f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(1.4f, 1.8f * sc));
            for (int i = 0; i < 6; ++i) {
                float a = spin * 0.9f + i * (kPi / 3.0f);
                float px = cx + std::cos(a) * (rr + 1.0f * sc);
                float py = cy + std::sin(a) * (rr + 1.0f * sc);
                D2D1_MATRIX_3X2_F old_xform;
                rt_->GetTransform(&old_xform);
                rt_->SetTransform(D2D1::Matrix3x2F::Rotation(a * 57.3f + 45.0f, D2D1::Point2F(px, py)) * old_xform);
                brush_->SetColor((i % 2 == 0) ? c1 : c2);
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(px, py), (std::max)(2.2f, 3.6f * sc), (std::max)(1.3f, 2.0f * sc)), brush_.Get());
                rt_->SetTransform(old_xform);
            }
            break;
        }

        case DecorationStyle::CyberBracket: {
            float r = radius + 3.2f * sc;
            float corner = 7.5f * sc;
            float stroke = (std::max)(1.6f, 2.2f * sc);
            float gl = (animate && std::sin(t * 14.0f) > 0.65f) ? (1.8f * sc) : 0.0f;
            auto drawCorners = [&](float dx, float dy, D2D1_COLOR_F col) {
                brush_->SetColor(col);
                // Top-left
                rt_->DrawLine(D2D1::Point2F(cx - r + dx, cy - r + dy), D2D1::Point2F(cx - r + corner + dx, cy - r + dy), brush_.Get(), stroke);
                rt_->DrawLine(D2D1::Point2F(cx - r + dx, cy - r + dy), D2D1::Point2F(cx - r + dx, cy - r + corner + dy), brush_.Get(), stroke);
                // Top-right
                rt_->DrawLine(D2D1::Point2F(cx + r + dx, cy - r + dy), D2D1::Point2F(cx + r - corner + dx, cy - r + dy), brush_.Get(), stroke);
                rt_->DrawLine(D2D1::Point2F(cx + r + dx, cy - r + dy), D2D1::Point2F(cx + r + dx, cy - r + corner + dy), brush_.Get(), stroke);
                // Bottom-left
                rt_->DrawLine(D2D1::Point2F(cx - r + dx, cy + r + dy), D2D1::Point2F(cx - r + corner + dx, cy + r + dy), brush_.Get(), stroke);
                rt_->DrawLine(D2D1::Point2F(cx - r + dx, cy + r + dy), D2D1::Point2F(cx - r + dx, cy + r - corner + dy), brush_.Get(), stroke);
                // Bottom-right
                rt_->DrawLine(D2D1::Point2F(cx + r + dx, cy + r + dy), D2D1::Point2F(cx + r - corner + dx, cy + r + dy), brush_.Get(), stroke);
                rt_->DrawLine(D2D1::Point2F(cx + r + dx, cy + r + dy), D2D1::Point2F(cx + r + dx, cy + r - corner + dy), brush_.Get(), stroke);
            };
            if (gl > 0.0f) {
                drawCorners(gl, -0.5f * sc, ColorFromHex(item.color2, 0.85f));
                drawCorners(-gl, 0.5f * sc, ColorFromHex(item.color1, 0.85f));
            }
            drawCorners(0.0f, 0.0f, MixHex(item.color1, item.color2, pulse * 0.4f));
            break;
        }

        case DecorationStyle::FlameWreath: {
            float rr = radius + 2.0f * sc;
            brush_->SetColor(ColorFromHex(item.color1, 0.45f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr + 1.2f * sc, rr + 1.2f * sc), brush_.Get(), (std::max)(2.4f, 3.8f * sc));
            for (int i = 0; i < 10; ++i) {
                float a = i * (2.0f * kPi / 10.0f) + (animate ? std::sin(t * 5.0f + i) * 0.14f : 0.0f);
                float fl = (animate ? (0.75f + 0.55f * std::sin(t * 9.0f + i * 1.7f)) : 1.0f);
                float bx = cx + std::cos(a) * rr;
                float by = cy + std::sin(a) * rr;
                float tip_x = cx + std::cos(a) * (rr + 4.8f * sc * fl);
                float tip_y = cy + std::sin(a) * (rr + 4.8f * sc * fl) - (animate ? 1.5f * sc * fl : 0.0f);
                float perp_x = -std::sin(a) * 2.5f * sc;
                float perp_y = std::cos(a) * 2.5f * sc;
                DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                                   D2D1::Point2F(bx - perp_x, by - perp_y),
                                   D2D1::Point2F(tip_x, tip_y),
                                   D2D1::Point2F(bx + perp_x, by + perp_y),
                                   (i % 2 == 0) ? ColorFromHex(item.color1, 0.90f) : ColorFromHex(item.color2, 0.90f));
            }
            break;
        }

        case DecorationStyle::FrostCrystals: {
            float rr = radius + 2.4f * sc;
            brush_->SetColor(ColorFromHex(item.color1, 0.80f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(1.5f, 2.0f * sc));
            for (int i = 0; i < 6; ++i) {
                float a = spin * 0.7f + i * (kPi / 3.0f);
                float sx = cx + std::cos(a) * (rr + 1.2f * sc);
                float sy = cy + std::sin(a) * (rr + 1.2f * sc);
                DrawFourPointStar(rt_, brush_.Get(), sx, sy, (2.6f + 0.8f * pulse) * sc, (i % 2 == 0) ? c2 : c1, (std::max)(1.0f, 1.3f * sc));
            }
            break;
        }

        case DecorationStyle::RoyalCrown: {
            float rr = radius + 1.8f * sc;
            brush_->SetColor(ColorFromHex(item.color1, 0.85f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(1.5f, 2.0f * sc));
            float bob = animate ? std::sin(t * 4.5f) * 1.4f * sc : 0.0f;
            float base_y = cy - rr - 0.5f * sc - bob;
            float cw = 11.0f * sc;
            float ch = 8.0f * sc;
            D2D1_COLOR_F dark = ColorFromHex(0x5A3E0A);
            // 3 crown peaks
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx - cw * 0.9f, base_y),
                               D2D1::Point2F(cx - cw * 1.0f, base_y - ch * 0.85f),
                               D2D1::Point2F(cx - cw * 0.25f, base_y), c1, &dark, (std::max)(0.9f, 1.2f * sc));
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx + cw * 0.9f, base_y),
                               D2D1::Point2F(cx + cw * 1.0f, base_y - ch * 0.85f),
                               D2D1::Point2F(cx + cw * 0.25f, base_y), c1, &dark, (std::max)(0.9f, 1.2f * sc));
            DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                               D2D1::Point2F(cx - cw * 0.55f, base_y),
                               D2D1::Point2F(cx, base_y - ch * 1.25f),
                               D2D1::Point2F(cx + cw * 0.55f, base_y), c1, &dark, (std::max)(0.9f, 1.2f * sc));
            FillRoundRect(D2D1::RectF(cx - cw * 0.92f, base_y - 2.6f * sc, cx + cw * 0.92f, base_y + 1.2f * sc), 1.5f * sc, c1);
            // Center gem + sparkles
            brush_->SetColor(ColorFromHex(0xF23F43));
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, base_y - 0.8f * sc), (std::max)(1.3f, 1.7f * sc), (std::max)(1.3f, 1.7f * sc)), brush_.Get());
            DrawFourPointStar(rt_, brush_.Get(), cx + cw * 1.15f, base_y - ch * 0.9f, (2.2f + 1.1f * pulse) * sc, c2, 1.1f);
            break;
        }

        case DecorationStyle::LightningArcs: {
            float rr = radius + 2.4f * sc;
            brush_->SetColor(ColorFromHex(item.color1, 0.35f + 0.2f * pulse));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr, rr), brush_.Get(), (std::max)(1.5f, 2.2f * sc));
            int segs = 12;
            for (int i = 0; i < segs; ++i) {
                float a0 = spin * 2.2f + i * (2.0f * kPi / segs);
                float a1 = spin * 2.2f + (i + 1) * (2.0f * kPi / segs);
                float j0 = (i % 2 == 0 ? 1.0f : -1.0f) * (1.8f + (animate ? std::sin(t * 19.0f + i * 3.1f) * 1.4f : 0.0f)) * sc;
                float j1 = ((i + 1) % 2 == 0 ? 1.0f : -1.0f) * (1.8f + (animate ? std::sin(t * 19.0f + (i + 1) * 3.1f) * 1.4f : 0.0f)) * sc;
                brush_->SetColor((i % 2 == 0) ? c1 : c2);
                rt_->DrawLine(D2D1::Point2F(cx + std::cos(a0) * (rr + j0), cy + std::sin(a0) * (rr + j0)),
                              D2D1::Point2F(cx + std::cos(a1) * (rr + j1), cy + std::sin(a1) * (rr + j1)),
                              brush_.Get(), (std::max)(1.2f, 1.7f * sc));
            }
            break;
        }

        case DecorationStyle::GalaxySwirl: {
            float rr = radius + 2.6f * sc;
            brush_->SetColor(ColorFromHex(item.color1, 0.35f));
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rr + 1.5f * sc, rr + 1.5f * sc), brush_.Get(), (std::max)(2.4f, 4.0f * sc));
            for (int i = 0; i < 10; ++i) {
                float a = spin * 1.1f + i * (2.0f * kPi / 10.0f);
                float dist = rr + std::sin(a * 2.0f + t * 2.0f) * 1.8f * sc;
                float sz = (i % 3 == 0 ? 2.4f : 1.5f) * sc;
                brush_->SetColor(MixHex(item.color1, item.color2, static_cast<float>(i) / 10.0f, 0.92f));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + std::cos(a) * dist, cy + std::sin(a) * dist), (std::max)(1.2f, sz), (std::max)(1.2f, sz)), brush_.Get());
            }
            break;
        }

        case DecorationStyle::PixelHalo: {
            float r = radius + 3.0f * sc;
            float px_sz = (std::max)(2.4f, 3.4f * sc);
            for (int i = 0; i < 12; ++i) {
                float a = spin * 1.2f + i * (2.0f * kPi / 12.0f);
                float px = std::round((cx + std::cos(a) * r) / 2.0f) * 2.0f;
                float py = std::round((cy + std::sin(a) * r) / 2.0f) * 2.0f;
                brush_->SetColor((i % 2 == 0) ? c1 : c2);
                rt_->FillRectangle(D2D1::RectF(px - px_sz * 0.5f, py - px_sz * 0.5f, px + px_sz * 0.5f, py + px_sz * 0.5f), brush_.Get());
            }
            break;
        }

        default:
            break;
    }
}

// =========================================================================
// 3. ANIMATED PROFILE CARD EFFECTS (8 smooth 60fps overlay styles)
// =========================================================================
void DiscordUiRenderer::DrawProfileEffect(D2D1_RECT_F card_rc, const ProfileEffectItem& fx, float anim_time, bool animate) {
    if (fx.style == ProfileEffectStyle::None) return;
    float t = animate ? anim_time : 0.25f;
    float w = card_rc.right - card_rc.left;
    float h = card_rc.bottom - card_rc.top;
    if (w <= 4.0f || h <= 4.0f) return;

    rt_->PushAxisAlignedClip(card_rc, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    switch (fx.style) {
        case ProfileEffectStyle::Starfall: {
            for (int i = 0; i < 7; ++i) {
                float phase = std::fmod(t * (0.45f + 0.08f * i) + i * 0.19f, 1.0f);
                float sx = card_rc.left + std::fmod(i * 53.0f, w) + phase * 64.0f - 20.0f;
                float sy = card_rc.top - 10.0f + phase * (h + 24.0f);
                brush_->SetColor(ColorFromHex(fx.color1, 0.55f * (1.0f - phase * 0.5f)));
                rt_->DrawLine(D2D1::Point2F(sx - 18.0f, sy - 14.0f), D2D1::Point2F(sx, sy), brush_.Get(), 1.8f);
                brush_->SetColor(ColorFromHex(fx.color2, 0.90f));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), 2.0f, 2.0f), brush_.Get());
            }
            break;
        }
        case ProfileEffectStyle::SakuraDrift: {
            for (int i = 0; i < 14; ++i) {
                float phase = std::fmod(t * (0.20f + 0.03f * (i % 4)) + i * 0.13f, 1.0f);
                float sx = card_rc.left + std::fmod(i * 37.0f + 15.0f, w) + std::sin(t * 2.2f + i) * 14.0f;
                float sy = card_rc.top - 8.0f + phase * (h + 16.0f);
                brush_->SetColor(ColorFromHex((i % 2 == 0) ? fx.color1 : fx.color2, 0.65f));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), 4.2f, 2.2f), brush_.Get());
            }
            break;
        }
        case ProfileEffectStyle::CyberGrid: {
            float scan_y = card_rc.top + std::fmod(t * 58.0f, h);
            brush_->SetColor(ColorFromHex(fx.color1, 0.14f));
            for (float gx = card_rc.left + 20.0f; gx < card_rc.right; gx += 28.0f) {
                rt_->DrawLine(D2D1::Point2F(gx, card_rc.top), D2D1::Point2F(gx, card_rc.bottom), brush_.Get(), 1.0f);
            }
            for (float gy = card_rc.top + 20.0f; gy < card_rc.bottom; gy += 28.0f) {
                rt_->DrawLine(D2D1::Point2F(card_rc.left, gy), D2D1::Point2F(card_rc.right, gy), brush_.Get(), 1.0f);
            }
            brush_->SetColor(ColorFromHex(fx.color1, 0.55f));
            rt_->FillRectangle(D2D1::RectF(card_rc.left, scan_y, card_rc.right, scan_y + 2.5f), brush_.Get());
            break;
        }
        case ProfileEffectStyle::FloatingEmbers: {
            for (int i = 0; i < 16; ++i) {
                float phase = std::fmod(t * (0.28f + 0.04f * (i % 5)) + i * 0.11f, 1.0f);
                float sx = card_rc.left + std::fmod(i * 41.0f + 10.0f, w) + std::sin(t * 3.0f + i) * 9.0f;
                float sy = card_rc.bottom + 4.0f - phase * (h + 12.0f);
                float a = (1.0f - phase) * 0.85f;
                brush_->SetColor(ColorFromHex((i % 2 == 0) ? fx.color1 : fx.color2, a));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), 2.3f, 2.3f), brush_.Get());
            }
            break;
        }
        case ProfileEffectStyle::Snowfall: {
            for (int i = 0; i < 18; ++i) {
                float phase = std::fmod(t * (0.18f + 0.03f * (i % 4)) + i * 0.09f, 1.0f);
                float sx = card_rc.left + std::fmod(i * 31.0f + 12.0f, w) + std::sin(t * 1.8f + i) * 10.0f;
                float sy = card_rc.top - 4.0f + phase * (h + 8.0f);
                float r = (i % 3 == 0) ? 2.6f : 1.6f;
                brush_->SetColor(ColorFromHex((i % 2 == 0) ? fx.color1 : fx.color2, 0.65f));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), r, r), brush_.Get());
            }
            break;
        }
        case ProfileEffectStyle::AuroraWave: {
            for (int b = 0; b < 3; ++b) {
                float by = card_rc.top + 22.0f + b * 24.0f + std::sin(t * 1.6f + b) * 10.0f;
                brush_->SetColor(MixHex(fx.color1, fx.color2, b * 0.45f, 0.16f));
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(card_rc.left + w * (0.35f + 0.2f * std::sin(t + b)), by), w * 0.65f, 22.0f), brush_.Get());
            }
            break;
        }
        case ProfileEffectStyle::MatrixRain: {
            for (int i = 0; i < 12; ++i) {
                float phase = std::fmod(t * (0.42f + 0.06f * (i % 4)) + i * 0.17f, 1.0f);
                float sx = card_rc.left + 12.0f + i * (w / 12.0f);
                float sy = card_rc.top - 24.0f + phase * (h + 44.0f);
                brush_->SetColor(ColorFromHex(fx.color1, 0.38f));
                rt_->FillRectangle(D2D1::RectF(sx, sy - 24.0f, sx + 2.2f, sy), brush_.Get());
                brush_->SetColor(ColorFromHex(fx.color2, 0.85f));
                rt_->FillRectangle(D2D1::RectF(sx, sy - 4.0f, sx + 2.2f, sy), brush_.Get());
            }
            break;
        }
        case ProfileEffectStyle::SparkleBurst: {
            for (int i = 0; i < 10; ++i) {
                float tw = 0.35f + 0.65f * std::fabs(std::sin(t * 2.8f + i * 1.3f));
                float sx = card_rc.left + 18.0f + std::fmod(i * 47.0f, (std::max)(20.0f, w - 36.0f));
                float sy = card_rc.top + 14.0f + std::fmod(i * 39.0f, (std::max)(20.0f, h - 28.0f));
                DrawFourPointStar(rt_, brush_.Get(), sx, sy, 3.0f + 4.0f * tw, ColorFromHex((i % 2 == 0) ? fx.color1 : fx.color2, 0.35f + 0.6f * tw), 1.3f);
            }
            break;
        }
        default:
            break;
    }

    rt_->PopAxisAlignedClip();
}

// =========================================================================
// 4. FULL CUSTOMIZATION TAB VIEW (Decorations, Profile Effects, Create Studio + Live Preview)
// =========================================================================
void DiscordUiRenderer::RenderCustomizationView(AppState& state, const ThemePalette& p, float x0, float w, float h,
                                                float mx, float my, bool caret_visible) {
    auto& cust = state.customization;
    float x1 = x0 + w;
    brush_->SetColor(p.chat_bg);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, x1, h), brush_.Get());

    // Top 48px Header Bar (matches Friends / Shop header bar)
    D2D1_RECT_F hdr = D2D1::RectF(x0, kTitleBarH, x1, kTitleBarH + kHeaderH);
    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, kTitleBarH, x1, kTitleBarH + 1.0f), brush_.Get());
    DrawPaletteIcon(x0 + 24.0f, hdr.top + 24.0f, p.text_primary);
    DrawTextSimple("Customization", D2D1::RectF(x0 + 42.0f, hdr.top, x0 + 186.0f, hdr.bottom), fmt_header_.Get(), p.text_primary);

    const char* sub_labels[3] = {"Avatar Decorations", "Profile Effects", "Create Custom"};
    float sub_w[3] = {138.0f, 108.0f, 110.0f};
    float tx = x0 + 188.0f;
    for (int i = 0; i < 3; ++i) {
        D2D1_RECT_F tr = D2D1::RectF(tx, hdr.top + 10.0f, tx + sub_w[i], hdr.bottom - 10.0f);
        bool active = (cust.sub_tab == i);
        bool hov = PtInRectF(tr, mx, my);
        if (i == 2) {
            FillRoundRect(tr, 5.0f, active ? p.blurple : (hov ? ColorFromHex(0x4752C4) : p.active_bg));
            DrawTextSimple("+ Create Custom", tr, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
        } else {
            if (active || hov) FillRoundRect(tr, 5.0f, active ? p.active_bg : p.hover_bg);
            DrawTextSimple(sub_labels[i], tr, fmt_center_bold_.Get(), active ? p.text_primary : p.text_secondary);
        }
        AddHit(tr, "cust_tab", std::to_string(i));
        tx += sub_w[i] + 8.0f;
    }

    if (!cust.equipped_decoration_id.empty() || !cust.equipped_effect_id.empty()) {
        D2D1_RECT_F clr = D2D1::RectF(x1 - 122.0f, hdr.top + 10.0f, x1 - 14.0f, hdr.bottom - 10.0f);
        FillRoundRect(clr, 5.0f, PtInRectF(clr, mx, my) ? p.hover_bg : p.card_bg);
        DrawRoundRect(clr, 5.0f, p.border, 1.0f);
        DrawTextSimple("Reset Look", clr, fmt_center_bold_.Get(), p.text_secondary);
        AddHit(clr, "cust_clear_all");
    }

    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(x0, hdr.bottom - 1.0f, x1, hdr.bottom), brush_.Get());

    // Split into Left Catalog / Studio pane + Right Live Preview pane (modeled on Discord Shop preview!)
    bool show_preview = (w >= 720.0f);
    float preview_w = show_preview ? std::clamp(w * 0.37f, 320.0f, 390.0f) : 0.0f;
    float left_x1 = x1 - preview_w;
    float left_w = left_x1 - x0;

    std::string new_hovered_dec;
    std::string new_hovered_fx;

    // ---------------------------------------------------------------------
    // LEFT PANE: Avatar Decorations Grid | Profile Effects Grid | Create Studio
    // ---------------------------------------------------------------------
    rt_->PushAxisAlignedClip(D2D1::RectF(x0, hdr.bottom, left_x1, h), D2D1_ANTIALIAS_MODE_ALIASED);
    float pad = 20.0f;
    float y = hdr.bottom + 18.0f - cust.scroll_offset;

    if (!cust.status_banner.empty()) {
        D2D1_RECT_F br = D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 32.0f);
        FillRoundRect(br, 6.0f, ColorFromHex(0x23A55A, 0.18f));
        DrawRoundRect(br, 6.0f, ColorFromHex(0x23A55A, 0.55f), 1.0f);
        DrawTextSimple(cust.status_banner, D2D1::RectF(br.left + 12.0f, br.top, br.right - 12.0f, br.bottom), fmt_small_nowrap_.Get(), ColorFromHex(0x57F287));
        y += 42.0f;
    }

    if (cust.sub_tab == 0) {
        // Search bar + count subtitle
        D2D1_RECT_F sbox = D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 36.0f);
        FillRoundRect(sbox, 6.0f, p.chrome_bg);
        DrawRoundRect(sbox, 6.0f, cust.search_focused ? p.blurple : p.border, 1.0f);
        DrawSearchIcon(sbox.left + 16.0f, (sbox.top + sbox.bottom) * 0.5f, p.text_muted);
        std::string shown_q = cust.search_query + (cust.search_focused && caret_visible ? "|" : "");
        DrawTextSimple(cust.search_query.empty() && !cust.search_focused ? "Search avatar decorations (hover any card to play animation)" : shown_q,
                       D2D1::RectF(sbox.left + 32.0f, sbox.top, sbox.right - 34.0f, sbox.bottom),
                       fmt_small_nowrap_.Get(), cust.search_query.empty() ? p.text_muted : p.text_primary);
        AddHit(sbox, "cust_focus_search");
        if (!cust.search_query.empty()) {
            D2D1_RECT_F sx = D2D1::RectF(sbox.right - 28.0f, sbox.top + 6.0f, sbox.right - 6.0f, sbox.bottom - 6.0f);
            DrawTextSimple("X", sx, fmt_center_bold_.Get(), p.text_muted);
            AddHit(sx, "cust_clear_search");
        }
        y += 48.0f;

        std::string ql = cust.search_query;
        std::transform(ql.begin(), ql.end(), ql.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        std::vector<const AvatarDecorationItem*> visible;
        for (const auto& item : cust.decorations) {
            if (!ql.empty()) {
                std::string nl = item.name, cl = item.category;
                std::transform(nl.begin(), nl.end(), nl.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                std::transform(cl.begin(), cl.end(), cl.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (nl.find(ql) == std::string::npos && cl.find(ql) == std::string::npos) continue;
            }
            visible.push_back(&item);
        }

        DrawTextSimple("AVATAR DECORATIONS — " + std::to_string(visible.size()) + "  •  Hover to play animation",
                       D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 26.0f;

        int cols = (left_w >= 520.0f) ? 3 : 2;
        float gap = 14.0f;
        float card_w = (left_w - pad * 2.0f - gap * (cols - 1)) / static_cast<float>(cols);
        float card_h = 178.0f;

        for (size_t i = 0; i < visible.size(); ++i) {
            const auto& item = *visible[i];
            int col_i = static_cast<int>(i) % cols;
            int row_i = static_cast<int>(i) / cols;
            float cx0 = x0 + pad + col_i * (card_w + gap);
            float cy0 = y + row_i * (card_h + gap);
            D2D1_RECT_F card = D2D1::RectF(cx0, cy0, cx0 + card_w, cy0 + card_h);

            bool eq = (cust.equipped_decoration_id == item.id);
            bool hov = PtInRectF(card, mx, my) && my > hdr.bottom && my < h;
            if (hov) new_hovered_dec = item.id;

            if (card.bottom > hdr.bottom && card.top < h) {
                FillRoundRect(card, 10.0f, hov ? p.hover_bg : p.card_bg);
                DrawRoundRect(card, 10.0f, eq ? p.blurple : (hov ? ColorFromHex(item.color1, 0.85f) : p.border), eq ? 2.0f : 1.2f);

                // Subtle top preview well with color tint on hover
                D2D1_RECT_F well = D2D1::RectF(card.left + 8.0f, card.top + 8.0f, card.right - 8.0f, card.top + 104.0f);
                FillRoundRect(well, 8.0f, hov ? ColorFromHex(item.color1, 0.14f) : p.chrome_bg);

                // Avatar + Decoration — plays smooth 60fps animation on hover!
                float av_cx = (well.left + well.right) * 0.5f;
                float av_cy = (well.top + well.bottom) * 0.5f + 4.0f;
                DrawAvatar(av_cx, av_cy, 27.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
                           state.me.AvatarCdnPath(), false, state.me.status, p.chrome_bg);
                DrawAvatarDecoration(av_cx, av_cy, 27.0f, item, state.anim_time, hov);

                // Top-left tag ("CUSTOM" or category)
                D2D1_RECT_F tag_rc = D2D1::RectF(well.left + 6.0f, well.top + 6.0f, well.left + 62.0f, well.top + 22.0f);
                FillRoundRect(tag_rc, 4.0f, item.is_custom ? p.blurple : ColorFromHex(0x2B2D31, 0.85f));
                DrawTextSimple(item.is_custom ? "CUSTOM" : item.category, tag_rc, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));

                // Delete button on user-created custom decorations
                if (item.is_custom) {
                    D2D1_RECT_F del_rc = D2D1::RectF(well.right - 24.0f, well.top + 4.0f, well.right - 4.0f, well.top + 24.0f);
                    FillRoundRect(del_rc, 4.0f, PtInRectF(del_rc, mx, my) ? p.red : ColorFromHex(0x1E1F22, 0.85f));
                    DrawTextSimple("X", del_rc, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                    AddHit(del_rc, "cust_delete_dec", item.id);
                }

                // Name + Equip button
                DrawTextSimple(item.name, D2D1::RectF(card.left + 10.0f, card.top + 110.0f, card.right - 10.0f, card.top + 130.0f),
                               fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(hov ? "Playing animation..." : DecorationAnimName(item.anim),
                               D2D1::RectF(card.left + 10.0f, card.top + 129.0f, card.right - 10.0f, card.top + 144.0f),
                               fmt_small_nowrap_.Get(), hov ? ColorFromHex(item.color1) : p.text_muted);

                D2D1_RECT_F eq_btn = D2D1::RectF(card.left + 10.0f, card.bottom - 30.0f, card.right - 10.0f, card.bottom - 8.0f);
                FillRoundRect(eq_btn, 5.0f, eq ? p.green : (hov ? p.blurple : p.active_bg));
                DrawTextSimple(eq ? "Equipped ✓" : "Equip", eq_btn, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                AddHit(card, "cust_equip_dec", item.id);
            }
        }
        int total_rows = (static_cast<int>(visible.size()) + cols - 1) / cols;
        float content_h = (y + cust.scroll_offset - hdr.bottom) + total_rows * (card_h + gap) + 24.0f;
        cust.max_scroll = (std::max)(0.0f, content_h - (h - hdr.bottom));
    } else if (cust.sub_tab == 1) {
        // Profile Effects Grid
        DrawTextSimple("PROFILE EFFECTS — " + std::to_string(cust.effects.size()) + "  •  Hover to play effect",
                       D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 28.0f;

        int cols = (left_w >= 500.0f) ? 3 : 2;
        float gap = 14.0f;
        float card_w = (left_w - pad * 2.0f - gap * (cols - 1)) / static_cast<float>(cols);
        float card_h = 166.0f;

        for (size_t i = 0; i < cust.effects.size(); ++i) {
            const auto& fx = cust.effects[i];
            int col_i = static_cast<int>(i) % cols;
            int row_i = static_cast<int>(i) / cols;
            float cx0 = x0 + pad + col_i * (card_w + gap);
            float cy0 = y + row_i * (card_h + gap);
            D2D1_RECT_F card = D2D1::RectF(cx0, cy0, cx0 + card_w, cy0 + card_h);
            bool eq = (cust.equipped_effect_id == fx.id);
            bool hov = PtInRectF(card, mx, my) && my > hdr.bottom && my < h;
            if (hov) new_hovered_fx = fx.id;

            if (card.bottom > hdr.bottom && card.top < h) {
                FillRoundRect(card, 10.0f, hov ? p.hover_bg : p.card_bg);
                DrawRoundRect(card, 10.0f, eq ? p.blurple : (hov ? ColorFromHex(fx.color1) : p.border), eq ? 2.0f : 1.2f);

                D2D1_RECT_F mini = D2D1::RectF(card.left + 8.0f, card.top + 8.0f, card.right - 8.0f, card.top + 96.0f);
                FillRoundRect(mini, 7.0f, p.chrome_bg);
                FillRoundRect(D2D1::RectF(mini.left, mini.top, mini.right, mini.top + 32.0f), 7.0f, ColorFromHex(fx.color1, 0.28f));
                DrawProfileEffect(mini, fx, state.anim_time, hov);

                DrawTextSimple(fx.name, D2D1::RectF(card.left + 10.0f, card.top + 102.0f, card.right - 10.0f, card.top + 122.0f),
                               fmt_body_nowrap_.Get(), p.text_primary);
                DrawTextSimple(hov ? "Playing effect..." : "Hover to preview",
                               D2D1::RectF(card.left + 10.0f, card.top + 120.0f, card.right - 10.0f, card.top + 135.0f),
                               fmt_small_nowrap_.Get(), hov ? ColorFromHex(fx.color1) : p.text_muted);

                D2D1_RECT_F eq_btn = D2D1::RectF(card.left + 10.0f, card.bottom - 28.0f, card.right - 10.0f, card.bottom - 8.0f);
                FillRoundRect(eq_btn, 5.0f, eq ? p.green : (hov ? p.blurple : p.active_bg));
                DrawTextSimple(eq ? "Equipped ✓" : "Equip Effect", eq_btn, fmt_badge_.Get(), D2D1::ColorF(D2D1::ColorF::White));
                AddHit(card, "cust_equip_fx", fx.id);
            }
        }
        int total_rows = (static_cast<int>(cust.effects.size()) + cols - 1) / cols;
        float content_h = (y + cust.scroll_offset - hdr.bottom) + total_rows * (card_h + gap) + 24.0f;
        cust.max_scroll = (std::max)(0.0f, content_h - (h - hdr.bottom));
    } else {
        // Sub-tab 2: CREATE CUSTOM DECORATION STUDIO
        DrawTextSimple("CREATE NEW AVATAR DECORATION", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 20.0f), fmt_category_.Get(), p.text_muted);
        y += 26.0f;
        DrawTextSimple("Design your own animated decoration or load a local transparent PNG overlay. Preview updates live on the right!",
                       D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 34.0f), fmt_small_.Get(), p.text_secondary);
        y += 40.0f;

        // 1. Decoration Name input
        DrawTextSimple("DECORATION NAME", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 22.0f;
        D2D1_RECT_F name_rc = D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 36.0f);
        FillRoundRect(name_rc, 6.0f, p.chrome_bg);
        DrawRoundRect(name_rc, 6.0f, cust.creator_focus == 1 ? p.blurple : p.border, 1.2f);
        std::string nshow = cust.draft_name + (cust.creator_focus == 1 && caret_visible ? "|" : "");
        DrawTextSimple(cust.draft_name.empty() && cust.creator_focus != 1 ? "Enter decoration name..." : nshow,
                       D2D1::RectF(name_rc.left + 12.0f, name_rc.top, name_rc.right - 12.0f, name_rc.bottom),
                       fmt_body_nowrap_.Get(), cust.draft_name.empty() ? p.text_muted : p.text_primary);
        AddHit(name_rc, "cust_creator_focus", "1");
        y += 48.0f;

        // 2. Base Shape / Style selector grid
        DrawTextSimple("STYLE & FRAME", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 22.0f;
        int scols = (left_w >= 480.0f) ? 4 : 3;
        float sgap = 8.0f;
        float sw = (left_w - pad * 2.0f - sgap * (scols - 1)) / static_cast<float>(scols);
        for (int i = 0; i <= static_cast<int>(DecorationStyle::CustomPng); ++i) {
            int ci = i % scols, ri = i / scols;
            D2D1_RECT_F sr = D2D1::RectF(x0 + pad + ci * (sw + sgap), y + ri * 34.0f, x0 + pad + ci * (sw + sgap) + sw, y + ri * 34.0f + 28.0f);
            bool sel = (cust.draft_style == i);
            FillRoundRect(sr, 5.0f, sel ? p.blurple : (PtInRectF(sr, mx, my) ? p.hover_bg : p.card_bg));
            DrawRoundRect(sr, 5.0f, sel ? p.blurple : p.border, 1.0f);
            DrawTextSimple(DecorationStyleName(static_cast<DecorationStyle>(i)), sr, fmt_badge_.Get(), sel ? D2D1::ColorF(D2D1::ColorF::White) : p.text_secondary);
            AddHit(sr, "cust_draft_style", std::to_string(i));
        }
        int srows = (static_cast<int>(DecorationStyle::CustomPng) + 1 + scols - 1) / scols;
        y += srows * 34.0f + 12.0f;

        // Optional local PNG path when CustomPng selected
        if (cust.draft_style == static_cast<int>(DecorationStyle::CustomPng)) {
            DrawTextSimple("LOCAL TRANSPARENT PNG PATH", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
            y += 22.0f;
            D2D1_RECT_F prc = D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 36.0f);
            FillRoundRect(prc, 6.0f, p.chrome_bg);
            DrawRoundRect(prc, 6.0f, cust.creator_focus == 2 ? p.blurple : p.border, 1.2f);
            std::string pshow = cust.draft_png_path + (cust.creator_focus == 2 && caret_visible ? "|" : "");
            DrawTextSimple(cust.draft_png_path.empty() && cust.creator_focus != 2 ? "C:\\path\\to\\my_decoration.png" : pshow,
                           D2D1::RectF(prc.left + 12.0f, prc.top, prc.right - 12.0f, prc.bottom),
                           fmt_small_nowrap_.Get(), cust.draft_png_path.empty() ? p.text_muted : p.text_primary);
            AddHit(prc, "cust_creator_focus", "2");
            y += 46.0f;
        }

        // 3. Animation Type pills
        DrawTextSimple("ANIMATION", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 22.0f;
        float aw = (left_w - pad * 2.0f - 5.0f * 8.0f) / 6.0f;
        for (int i = 0; i < 6; ++i) {
            D2D1_RECT_F ar = D2D1::RectF(x0 + pad + i * (aw + 8.0f), y, x0 + pad + i * (aw + 8.0f) + aw, y + 28.0f);
            bool sel = (cust.draft_anim == i);
            FillRoundRect(ar, 5.0f, sel ? p.blurple : (PtInRectF(ar, mx, my) ? p.hover_bg : p.card_bg));
            DrawRoundRect(ar, 5.0f, sel ? p.blurple : p.border, 1.0f);
            DrawTextSimple(DecorationAnimName(static_cast<DecorationAnim>(i)), ar, fmt_badge_.Get(), sel ? D2D1::ColorF(D2D1::ColorF::White) : p.text_secondary);
            AddHit(ar, "cust_draft_anim", std::to_string(i));
        }
        y += 40.0f;

        // 4. Primary & Secondary Color Swatches
        DrawTextSimple("PRIMARY COLOR", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 22.0f;
        for (int i = 0; i < 10; ++i) {
            D2D1_RECT_F swr = D2D1::RectF(x0 + pad + i * 36.0f, y, x0 + pad + i * 36.0f + 28.0f, y + 28.0f);
            FillRoundRect(swr, 14.0f, ColorFromHex(kCreatorSwatchPalette[i]));
            if (cust.draft_color1_idx == i) DrawRoundRect(D2D1::RectF(swr.left - 2.0f, swr.top - 2.0f, swr.right + 2.0f, swr.bottom + 2.0f), 16.0f, D2D1::ColorF(D2D1::ColorF::White), 2.0f);
            AddHit(swr, "cust_draft_c1", std::to_string(i));
        }
        y += 40.0f;

        DrawTextSimple("SECONDARY COLOR", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 22.0f;
        for (int i = 0; i < 10; ++i) {
            D2D1_RECT_F swr = D2D1::RectF(x0 + pad + i * 36.0f, y, x0 + pad + i * 36.0f + 28.0f, y + 28.0f);
            FillRoundRect(swr, 14.0f, ColorFromHex(kCreatorSwatchPalette[i]));
            if (cust.draft_color2_idx == i) DrawRoundRect(D2D1::RectF(swr.left - 2.0f, swr.top - 2.0f, swr.right + 2.0f, swr.bottom + 2.0f), 16.0f, D2D1::ColorF(D2D1::ColorF::White), 2.0f);
            AddHit(swr, "cust_draft_c2", std::to_string(i));
        }
        y += 42.0f;

        // 5. Animation Speed presets
        DrawTextSimple("ANIMATION SPEED", D2D1::RectF(x0 + pad, y, left_x1 - pad, y + 18.0f), fmt_category_.Get(), p.text_muted);
        y += 22.0f;
        const char* spd_lbl[4] = {"Slow 0.5x", "Normal 1.0x", "Fast 1.7x", "Hyper 2.5x"};
        const char* spd_val[4] = {"0.5", "1.0", "1.7", "2.5"};
        float spw = (left_w - pad * 2.0f - 24.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            D2D1_RECT_F sp = D2D1::RectF(x0 + pad + i * (spw + 8.0f), y, x0 + pad + i * (spw + 8.0f) + spw, y + 30.0f);
            float v = static_cast<float>(std::atof(spd_val[i]));
            bool sel = std::fabs(cust.draft_speed - v) < 0.2f;
            FillRoundRect(sp, 5.0f, sel ? p.blurple : p.card_bg);
            DrawRoundRect(sp, 5.0f, sel ? p.blurple : p.border, 1.0f);
            DrawTextSimple(spd_lbl[i], sp, fmt_badge_.Get(), sel ? D2D1::ColorF(D2D1::ColorF::White) : p.text_secondary);
            AddHit(sp, "cust_draft_speed", spd_val[i]);
        }
        y += 46.0f;

        // 6. Save & Equip CTA
        D2D1_RECT_F save_btn = D2D1::RectF(x0 + pad, y, x0 + pad + 210.0f, y + 38.0f);
        FillRoundRect(save_btn, 6.0f, PtInRectF(save_btn, mx, my) ? ColorFromHex(0x4752C4) : p.blurple);
        DrawTextSimple("Create & Equip Decoration", save_btn, fmt_center_bold_.Get(), D2D1::ColorF(D2D1::ColorF::White));
        AddHit(save_btn, "cust_create_save");

        float content_h = (y + cust.scroll_offset - hdr.bottom) + 64.0f;
        cust.max_scroll = (std::max)(0.0f, content_h - (h - hdr.bottom));
    }

    rt_->PopAxisAlignedClip();

    // Update hover state for smooth next-frame tracking
    cust.hovered_decoration_id = new_hovered_dec;
    cust.hovered_effect_id = new_hovered_fx;

    // ---------------------------------------------------------------------
    // RIGHT PANE: LIVE ANIMATED PROFILE + CHAT MESSAGE PREVIEW (Screenshot #2!)
    // ---------------------------------------------------------------------
    if (!show_preview) return;

    brush_->SetColor(p.border);
    rt_->FillRectangle(D2D1::RectF(left_x1, hdr.bottom, left_x1 + 1.0f, h), brush_.Get());

    // Resolve which decoration and effect are currently previewed
    AvatarDecorationItem draft_item = cust.BuildDraftItem();
    const AvatarDecorationItem* preview_dec = nullptr;
    std::string preview_mode_label = "Equipped Preview";
    if (cust.sub_tab == 2) {
        preview_dec = &draft_item;
        preview_mode_label = "Live Studio Draft";
    } else if (!new_hovered_dec.empty()) {
        preview_dec = cust.FindDecoration(new_hovered_dec);
        preview_mode_label = "Hover Preview (Animating)";
    } else if (!cust.equipped_decoration_id.empty()) {
        preview_dec = cust.FindDecoration(cust.equipped_decoration_id);
        preview_mode_label = "Equipped Locally";
    } else if (!cust.decorations.empty()) {
        preview_dec = &cust.decorations[0];
        preview_mode_label = "Hover Any Card to Preview";
    }

    const ProfileEffectItem* preview_fx = nullptr;
    if (!new_hovered_fx.empty()) preview_fx = cust.FindEffect(new_hovered_fx);
    else if (!cust.equipped_effect_id.empty()) preview_fx = cust.FindEffect(cust.equipped_effect_id);

    // Subtle glowing backdrop tint clipped cleanly inside the right preview column
    D2D1_RECT_F pv_bg = D2D1::RectF(left_x1 + 1.0f, hdr.bottom, x1, h);
    rt_->PushAxisAlignedClip(pv_bg, D2D1_ANTIALIAS_MODE_ALIASED);
    brush_->SetColor(p.chrome_bg);
    rt_->FillRectangle(pv_bg, brush_.Get());
    uint32_t accent_rgb = preview_dec ? preview_dec->color1 : (preview_fx ? preview_fx->color1 : 0x5865F2);
    brush_->SetColor(ColorFromHex(accent_rgb, 0.08f));
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(left_x1 + preview_w * 0.5f, hdr.bottom + 180.0f), preview_w * 0.6f, 170.0f), brush_.Get());

    float px0 = left_x1 + 22.0f;
    float pw = preview_w - 44.0f;
    float py0 = hdr.bottom + 24.0f;

    // Preview header pill
    DrawTextSimple("LIVE PREVIEW", D2D1::RectF(px0, py0, px0 + 110.0f, py0 + 18.0f), fmt_category_.Get(), p.text_muted);
    D2D1_RECT_F mode_pill = D2D1::RectF(px0 + pw - 166.0f, py0 - 2.0f, px0 + pw, py0 + 18.0f);
    FillRoundRect(mode_pill, 9.0f, ColorFromHex(accent_rgb, 0.20f));
    DrawTextSimple(preview_mode_label, mode_pill, fmt_badge_.Get(), ColorFromHex(accent_rgb));
    py0 += 36.0f;

    // Cute animated critter topper peeking over top of profile card for Raccoon/Cat Ears!
    if (preview_dec && (preview_dec->style == DecorationStyle::RaccoonEars || preview_dec->style == DecorationStyle::CatEars)) {
        float tcx = px0 + pw * 0.5f;
        float peek_bob = std::sin(state.anim_time * 3.2f) * 2.0f;
        float tcy = py0 + 2.0f + peek_bob;
        D2D1_COLOR_F dark = ColorFromHex(0x16171C);
        D2D1_COLOR_F fur = ColorFromHex(preview_dec->color1);
        D2D1_COLOR_F inner = ColorFromHex(preview_dec->color2);
        // Ears
        DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                           D2D1::Point2F(tcx - 24.0f, tcy - 4.0f), D2D1::Point2F(tcx - 22.0f, tcy - 24.0f), D2D1::Point2F(tcx - 8.0f, tcy - 14.0f), fur, &dark, 1.4f);
        DrawFilledTriangle(d2d_factory_.Get(), rt_, brush_.Get(),
                           D2D1::Point2F(tcx + 24.0f, tcy - 4.0f), D2D1::Point2F(tcx + 22.0f, tcy - 24.0f), D2D1::Point2F(tcx + 8.0f, tcy - 14.0f), fur, &dark, 1.4f);
        // Head
        brush_->SetColor(dark);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tcx, tcy - 2.0f), 22.0f, 15.0f), brush_.Get());
        brush_->SetColor(fur);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tcx, tcy - 2.0f), 20.0f, 13.5f), brush_.Get());
        // Cute eyes & paws resting on banner top
        brush_->SetColor(ColorFromHex(0x111216));
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tcx - 8.0f, tcy - 3.0f), 3.2f, 3.6f), brush_.Get());
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tcx + 8.0f, tcy - 3.0f), 3.2f, 3.6f), brush_.Get());
        brush_->SetColor(inner);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tcx - 7.0f, tcy - 4.2f), 1.2f, 1.2f), brush_.Get());
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tcx + 9.0f, tcy - 4.2f), 1.2f, 1.2f), brush_.Get());
    }

    // Profile Card (modeled on Screenshot #2!)
    float card_h = 224.0f;
    D2D1_RECT_F pcard = D2D1::RectF(px0, py0, px0 + pw, py0 + card_h);
    FillRoundRect(pcard, 12.0f, p.chat_bg);
    DrawRoundRect(pcard, 12.0f, p.border, 1.0f);

    // Banner
    FillRoundRect(D2D1::RectF(pcard.left + 1.0f, pcard.top + 1.0f, pcard.right - 1.0f, pcard.top + 86.0f), 11.0f, ColorFromHex(state.me.banner_color));
    brush_->SetColor(p.chat_bg);
    rt_->FillRectangle(D2D1::RectF(pcard.left + 1.0f, pcard.top + 76.0f, pcard.right - 1.0f, pcard.top + 88.0f), brush_.Get());

    // Animated Profile Effect clipped to Profile Card!
    if (preview_fx) {
        DrawProfileEffect(pcard, *preview_fx, state.anim_time, true);
    }

    // Large Avatar + Animated Decoration + Status Dot
    float big_av_x = pcard.left + 52.0f;
    float big_av_y = pcard.top + 86.0f;
    brush_->SetColor(p.chat_bg);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(big_av_x, big_av_y), 39.0f, 39.0f), brush_.Get());
    DrawAvatar(big_av_x, big_av_y, 34.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
               state.me.AvatarCdnPath(), true, state.me.status, p.chat_bg);
    if (preview_dec) {
        DrawAvatarDecoration(big_av_x, big_av_y, 34.0f, *preview_dec, state.anim_time, true);
    }

    // User display name & handle
    DrawTextSimple(state.me.display_name, D2D1::RectF(pcard.left + 18.0f, pcard.top + 132.0f, pcard.right - 18.0f, pcard.top + 158.0f),
                   fmt_section_.Get(), p.text_primary);
    DrawTextSimple(state.me.username, D2D1::RectF(pcard.left + 18.0f, pcard.top + 158.0f, pcard.right - 18.0f, pcard.top + 176.0f),
                   fmt_small_nowrap_.Get(), p.text_muted);
    if (preview_dec) {
        DrawTextSimple(preview_dec->name + "  •  " + DecorationStyleName(preview_dec->style),
                       D2D1::RectF(pcard.left + 18.0f, pcard.top + 184.0f, pcard.right - 18.0f, pcard.top + 204.0f),
                       fmt_small_nowrap_.Get(), ColorFromHex(preview_dec->color1));
    }

    // Floating Chat Message Preview Card overlapping bottom-right (matches Screenshot #2!)
    float msg_y = pcard.bottom - 14.0f;
    D2D1_RECT_F mcard = D2D1::RectF(px0 + 10.0f, msg_y, px0 + pw + 6.0f, msg_y + 112.0f);
    FillRoundRect(mcard, 10.0f, ColorFromHex(0x0D0E12));
    DrawRoundRect(mcard, 10.0f, p.border, 1.0f);

    float small_av_x = mcard.left + 32.0f;
    float small_av_y = mcard.top + 32.0f;
    DrawAvatar(small_av_x, small_av_y, 18.0f, state.me.avatar_color, InitialsOf(state.me.display_name),
               state.me.AvatarCdnPath(), false, state.me.status, ColorFromHex(0x0D0E12));
    if (preview_dec) {
        DrawAvatarDecoration(small_av_x, small_av_y, 18.0f, *preview_dec, state.anim_time, true);
    }

    DrawTextSimple(state.me.display_name, D2D1::RectF(mcard.left + 60.0f, mcard.top + 12.0f, mcard.left + 170.0f, mcard.top + 30.0f),
                   fmt_body_bold_.Get(), p.text_primary);
    DrawTextSimple("Today at 1:52 PM", D2D1::RectF(mcard.left + 172.0f, mcard.top + 14.0f, mcard.right - 10.0f, mcard.top + 30.0f),
                   fmt_small_nowrap_.Get(), p.text_muted);
    DrawTextSimple("Look at my beautiful decoration", D2D1::RectF(mcard.left + 60.0f, mcard.top + 33.0f, mcard.right - 12.0f, mcard.top + 54.0f),
                   fmt_body_nowrap_.Get(), p.text_secondary);

    // Mini composer pill inside message preview (matches Screenshot #2!)
    D2D1_RECT_F mini_comp = D2D1::RectF(mcard.left + 12.0f, mcard.bottom - 38.0f, mcard.right - 12.0f, mcard.bottom - 10.0f);
    FillRoundRect(mini_comp, 7.0f, p.input_bg);
    DrawRoundRect(mini_comp, 7.0f, p.border, 1.0f);
    FillRoundRect(D2D1::RectF(mini_comp.left + 8.0f, mini_comp.top + 6.0f, mini_comp.left + 24.0f, mini_comp.bottom - 6.0f), 8.0f, p.text_muted);
    DrawSmileyIcon(mini_comp.right - 16.0f, (mini_comp.top + mini_comp.bottom) * 0.5f, p.text_muted);

    // Honest Visibility Scope Callout at bottom of Preview Pane
    float info_y = mcard.bottom + 16.0f;
    if (info_y + 92.0f < h) {
        D2D1_RECT_F info_box = D2D1::RectF(px0, info_y, px0 + pw, info_y + 92.0f);
        FillRoundRect(info_box, 8.0f, p.card_bg);
        DrawRoundRect(info_box, 8.0f, p.border, 1.0f);
        DrawTextSimple("Local Native Display", D2D1::RectF(info_box.left + 12.0f, info_box.top + 8.0f, info_box.right - 12.0f, info_box.top + 24.0f),
                       fmt_category_.Get(), p.text_primary);
        DrawTextSimple("Equipped decorations & effects animate everywhere in this client. Official Discord enforces server-side Shop ownership for other users.",
                       D2D1::RectF(info_box.left + 12.0f, info_box.top + 28.0f, info_box.right - 12.0f, info_box.bottom - 8.0f),
                       fmt_small_.Get(), p.text_muted);
    }
    rt_->PopAxisAlignedClip();
}

} // namespace discord
