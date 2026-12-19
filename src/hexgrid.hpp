// Hexagonal colour picker geometry. Portable (no Windows API) so it is unit-tested.
// Pointy-top hexagons in axial coordinates; angle = hue, ring = saturation, `value` = brightness.
#pragma once
#include "xpcore.hpp"
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
namespace xp {
struct HexCell { int q, r; double cx, cy; int rgb[3]; };
struct HexGrid {
    int radius = 6; double size = 14, ox = 0, oy = 0, value = 1.0;
    std::vector<HexCell> cells;
    static int ringOf(int q, int r) { return std::max({std::abs(q), std::abs(r), std::abs(q + r)}); }
    void build() {
        cells.clear(); const double s3 = std::sqrt(3.0);
        for (int r = -radius; r <= radius; r++) for (int q = -radius; q <= radius; q++) {
            int ring = ringOf(q, r); if (ring > radius) continue;
            HexCell c; c.q = q; c.r = r;
            double x = size * s3 * (q + r / 2.0), y = size * 1.5 * r; c.cx = ox + x; c.cy = oy + y;
            double hue = ring == 0 ? 0 : std::atan2(y, x) * 180.0 / M_PI; if (hue < 0) hue += 360;
            hsv2rgb(hue, (double)ring / radius, value, c.rgb); cells.push_back(c);
        }
    }
    static void hsv2rgb(double h, double s, double v, int out[3]) {
        double c = v * s, hp = std::fmod(h, 360.0) / 60.0, x = c * (1 - std::fabs(std::fmod(hp, 2.0) - 1)), r = 0, g = 0, b = 0;
        if (hp < 1) { r = c; g = x; } else if (hp < 2) { r = x; g = c; } else if (hp < 3) { g = c; b = x; } else if (hp < 4) { g = x; b = c; } else if (hp < 5) { r = x; b = c; } else { r = c; b = x; }
        double m = v - c; out[0] = (int)std::lround((r + m) * 255); out[1] = (int)std::lround((g + m) * 255); out[2] = (int)std::lround((b + m) * 255);
    }
    // corner i (0..5) of a cell, for drawing the hexagon outline
    void corner(const HexCell& c, int i, double& px, double& py, double shrink = 0.0) const {
        double a = (60.0 * i - 30.0) * M_PI / 180.0, rr = size - shrink; px = c.cx + rr * std::cos(a); py = c.cy + rr * std::sin(a);
    }
    const HexCell* hit(double px, double py) const {
        const double s3 = std::sqrt(3.0); double x = px - ox, y = py - oy;
        double fq = (s3 / 3 * x - y / 3) / size, fr = (2.0 / 3 * y) / size, fs = -fq - fr;
        double rq = std::round(fq), rr = std::round(fr), rs = std::round(fs);
        double dq = std::fabs(rq - fq), dr = std::fabs(rr - fr), ds = std::fabs(rs - fs);
        if (dq > dr && dq > ds) rq = -rr - rs; else if (dr > ds) rr = -rq - rs;
        for (auto& c : cells) if (c.q == (int)rq && c.r == (int)rr) return &c;
        return nullptr;
    }
    double width() const { return size * std::sqrt(3.0) * (2 * radius + 1); }
    double height() const { return size * (1.5 * 2 * radius + 2); }
};
} // namespace xp
