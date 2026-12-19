#include "xpcore.hpp"
#include <cmath>
#include <cstdlib>
namespace xp {
static std::string low(const std::string& s) { std::string o = s; for (auto& c : o) c = (char)tolower((unsigned char)c); return o; }
bool parseColor(const std::string& v, int rgb[3]) {
    int n = 0; size_t i = 0; int tmp[4];
    while (i < v.size()) {
        while (i < v.size() && (v[i] == ' ' || v[i] == ',' || v[i] == '\t')) i++;
        if (i >= v.size()) break;
        if (!isdigit((unsigned char)v[i])) return false;
        long x = 0; while (i < v.size() && isdigit((unsigned char)v[i])) { x = x * 10 + (v[i] - '0'); if (x > 100000) return false; i++; }
        if (n >= 4) return false;
        tmp[n++] = (int)x;
    }
    if (n != 3) return false;
    for (int k = 0; k < 3; k++) { if (tmp[k] > 255) return false; rgb[k] = tmp[k]; }
    return true;
}
std::string formatColor(int r, int g, int b, const std::string& like) {
    const char* sep = like.find(',') != std::string::npos ? ", " : " ";
    return std::to_string(r) + sep + std::to_string(g) + sep + std::to_string(b);
}
bool isColorProp(const std::string& key, const std::string& value) {
    std::string k = low(key); int c[3];
    if (k.find("margin") != std::string::npos || k.find("size") != std::string::npos || k.find("offset") != std::string::npos || k.find("font") != std::string::npos) return false;
    return parseColor(value, c);
}
void rgb2hsl(int r, int g, int b, double& h, double& s, double& l) {
    double R = r / 255.0, G = g / 255.0, B = b / 255.0, mx = std::max({R, G, B}), mn = std::min({R, G, B}), d = mx - mn;
    l = (mx + mn) / 2; h = 0; s = 0;
    if (d > 1e-9) {
        s = l > 0.5 ? d / (2 - mx - mn) : d / (mx + mn);
        if (mx == R) h = (G - B) / d + (G < B ? 6 : 0); else if (mx == G) h = (B - R) / d + 2; else h = (R - G) / d + 4;
        h *= 60;
    }
}
static double hue2(double p, double q, double t) { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1.0 / 6) return p + (q - p) * 6 * t; if (t < 0.5) return q; if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6; return p; }
void hsl2rgb(double h, double s, double l, int& r, int& g, int& b) {
    h = std::fmod(std::fmod(h, 360) + 360, 360) / 360;
    double R, G, B;
    if (s <= 1e-9) R = G = B = l; else { double q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q; R = hue2(p, q, h + 1.0 / 3); G = hue2(p, q, h); B = hue2(p, q, h - 1.0 / 3); }
    auto cv = [](double x) { int v = (int)std::lround(x * 255); return v < 0 ? 0 : v > 255 ? 255 : v; };
    r = cv(R); g = cv(G); b = cv(B);
}
void tintRGB(const Tint& t, int& r, int& g, int& b) {
    double h, s, l; rgb2hsl(r, g, b, h, s, l);
    h += t.hue; s = std::min(1.0, std::max(0.0, s * t.sat));
    l = t.light <= 1 ? l * t.light : l + (1 - l) * (t.light - 1);
    hsl2rgb(h, s, std::min(1.0, std::max(0.0, l)), r, g, b);
}
size_t recolorTheme(Theme& t, const Tint& tint, bool images) {
    size_t n = 0;
    for (auto& f : t.files) {
        for (auto& l : f.lines) {
            if (l.t != 'p' || !isColorProp(l.key, l.value)) continue;
            int c[3]; parseColor(l.value, c); int r = c[0], g = c[1], b = c[2];
            if (r == 255 && g == 0 && b == 255) continue;               // transparency key stays magenta
            tintRGB(tint, r, g, b); l.value = formatColor(r, g, b, l.value); l.hasRaw = false; n++;
        }
        f.index();
    }
    if (images) for (size_t idx : t.images) {
        Resource& res = t.resources[idx];
        try {
            Image im = decodeBmp(res.data);
            for (size_t i = 0; i < im.rgba.size(); i += 4) {
                int r = im.rgba[i], g = im.rgba[i + 1], b = im.rgba[i + 2];
                if (r == 255 && g == 0 && b == 255) continue;
                tintRGB(tint, r, g, b); im.rgba[i] = (uint8_t)r; im.rgba[i + 1] = (uint8_t)g; im.rgba[i + 2] = (uint8_t)b;
            }
            res.data = encodeBmp(im.rgba.data(), im.w, im.h, !im.headerless); n++;
        } catch (const Error&) { /* PNG or compressed: left untouched */ }
    }
    return n;
}
size_t replaceColor(Theme& t, const int from[3], const int to[3], bool images) {
    size_t n = 0;
    for (auto& f : t.files) {
        for (auto& l : f.lines) {
            if (l.t != 'p' || !isColorProp(l.key, l.value)) continue;
            int c[3]; parseColor(l.value, c);
            if (c[0] == from[0] && c[1] == from[1] && c[2] == from[2]) { l.value = formatColor(to[0], to[1], to[2], l.value); l.hasRaw = false; n++; }
        }
        f.index();
    }
    if (images) for (size_t idx : t.images) {
        Resource& res = t.resources[idx];
        try {
            Image im = decodeBmp(res.data); bool ch = false;
            for (size_t i = 0; i < im.rgba.size(); i += 4)
                if (im.rgba[i] == from[0] && im.rgba[i + 1] == from[1] && im.rgba[i + 2] == from[2]) { im.rgba[i] = (uint8_t)to[0]; im.rgba[i + 1] = (uint8_t)to[1]; im.rgba[i + 2] = (uint8_t)to[2]; ch = true; }
            if (ch) { res.data = encodeBmp(im.rgba.data(), im.w, im.h, !im.headerless); n++; }
        } catch (const Error&) {}
    }
    return n;
}
} // namespace xp
