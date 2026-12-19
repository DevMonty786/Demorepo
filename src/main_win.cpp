// Msstyle Editor XP - native Win32 front end (plain GDI + common controls, no extra runtime needed).
// Built with MinGW-w64, statically linked, so it runs on Windows XP..11 and under Wine / Winlator.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _USE_MATH_DEFINES
#define NOMINMAX
#include <algorithm>
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "xpcore.hpp"
#include "hexgrid.hpp"

// ------------------------------------------------------------------ utils
static std::wstring W(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w;
}
static std::string U(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
static std::string trimS(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && isspace((unsigned char)s[a])) a++; while (b > a && isspace((unsigned char)s[b - 1])) b--; return s.substr(a, b - a); }
static std::string lowerS(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static std::wstring getText(HWND h) { int n = GetWindowTextLengthW(h); std::wstring w((size_t)n + 1, L'\0'); GetWindowTextW(h, &w[0], n + 1); w.resize((size_t)n); return w; }
static bool readFile(const std::wstring& path, xp::Bytes& out) {
    FILE* f = _wfopen(path.c_str(), L"rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n < 0) { fclose(f); return false; }
    out.resize((size_t)n); size_t got = n ? fread(out.data(), 1, (size_t)n, f) : 0; fclose(f); return got == (size_t)n;
}
static bool writeFile(const std::wstring& path, const xp::Bytes& d) {
    FILE* f = _wfopen(path.c_str(), L"wb"); if (!f) return false;
    size_t put = d.empty() ? 0 : fwrite(d.data(), 1, d.size(), f); bool ok = fclose(f) == 0; return ok && put == d.size();
}
static std::wstring baseName(const std::wstring& p) { size_t k = p.find_last_of(L"\\/"); return k == std::wstring::npos ? p : p.substr(k + 1); }
static COLORREF cref(const int c[3]) { return RGB(c[0], c[1], c[2]); }

// ------------------------------------------------------------------ app state
enum { ID_FILES = 101, ID_TREE, ID_PROPS, ID_TAB, ID_IMGS, ID_SRC, ID_APPLYSRC, ID_EXPORT, ID_REPLACE, ID_EDITP, ID_ADDP, ID_DELP, ID_DELSEC, ID_ADDSEC,
       IDM_OPEN = 201, IDM_SAMPLE, IDM_SAVE, IDM_EXIT, IDM_UNDO, IDM_REDO, IDM_RECOLOR, IDM_REPLCOL, IDM_ABOUT, IDM_ADDBASE = 400 };

struct Snap { std::vector<std::vector<xp::Line>> lines; std::shared_ptr<std::vector<xp::Bytes>> imgs; };
struct App {
    xp::Theme theme; bool loaded = false, dirty = false; size_t fileIdx = 0; std::string sel; std::wstring path = L"sample.msstyles";
    std::vector<Snap> undo, redo; std::shared_ptr<std::vector<xp::Bytes>> imgSnap;
    std::vector<std::string> secNames; std::vector<std::string> rowKeys;
    std::map<size_t, std::pair<bool, xp::Image>> imgCache;
    int imgSel = -1;
} A;
static HINSTANCE hInst; static HWND hMain, hFiles, hTree, hProps, hPrev, hTab, hImgs, hImgView, hSrc, hApplySrc, hExport, hReplace, hEditP, hAddP, hDelP, hDelSec, hAddSec;
static HFONT hFont; static HACCEL hAccel;
static const wchar_t* APPNAME = L"Msstyle Editor XP";

static xp::IniFile& F() { return A.theme.files[A.fileIdx]; }
struct Target { std::string cls, part, state; };
static Target parseSec(const std::string& name) {
    Target t; std::string n = trimS(name); size_t lp = n.find('(');
    if (lp != std::string::npos) { size_t rp = n.find(')', lp); t.state = trimS(n.substr(lp + 1, rp == std::string::npos ? std::string::npos : rp - lp - 1)); n = trimS(n.substr(0, lp)); }
    size_t dot = n.find('.');
    if (dot != std::string::npos) { t.cls = trimS(n.substr(0, dot)); t.part = trimS(n.substr(dot + 1)); } else t.cls = n;
    return t;
}
static std::string secName(const Target& t) { return t.cls + (t.part.empty() ? "" : "." + t.part) + (t.state.empty() ? "" : "(" + t.state + ")"); }
static const xp::Line* rawLine(const std::string& cls, const std::string& part, const std::string& state, const std::string& prop) {
    std::vector<std::string> keys;
    if (!part.empty() && !state.empty()) keys.push_back(cls + "." + part + "(" + state + ")");
    if (!part.empty()) keys.push_back(cls + "." + part);
    if (!state.empty() && part.empty()) keys.push_back(cls + "(" + state + ")");
    keys.push_back(cls);
    for (auto& k : keys) if (const xp::Line* l = F().prop(k, prop)) return l;
    return nullptr;
}
static std::string rawv(const Target& t, const std::string& prop) { const xp::Line* l = rawLine(t.cls, t.part, t.state, prop); return l ? l->value : ""; }
static std::vector<int> numsOf(const std::string& v) {
    std::vector<int> o; size_t i = 0;
    while (i < v.size()) { while (i < v.size() && !(isdigit((unsigned char)v[i]) || v[i] == '-')) i++; if (i >= v.size()) break; o.push_back(atoi(v.c_str() + i)); i++; while (i < v.size() && isdigit((unsigned char)v[i])) i++; }
    return o;
}

// ------------------------------------------------------------------ software preview renderer
struct Canvas { uint32_t* p; int stride, x0, y0, w, h; void put(int x, int y, uint32_t c) { if (x < 0 || y < 0 || x >= w || y >= h) return; p[(size_t)(y0 + y) * stride + x0 + x] = c; } uint32_t get(int x, int y) const { return p[(size_t)(y0 + y) * stride + x0 + x]; } };
static uint32_t blend(uint32_t dst, int r, int g, int b, int a) {
    int dr = (dst >> 16) & 255, dg = (dst >> 8) & 255, db = dst & 255;
    return (uint32_t)(((dr + (r - dr) * a / 255) << 16) | ((dg + (g - dg) * a / 255) << 8) | (db + (b - db) * a / 255));
}
static bool inShape(int x, int y, int w, int h, int type, int rad) {
    if (x < 0 || y < 0 || x >= w || y >= h) return false;
    if (type == 2) { double cx = (w - 1) / 2.0, cy = (h - 1) / 2.0, rx = w / 2.0, ry = h / 2.0, dx = (x - cx) / rx, dy = (y - cy) / ry; return dx * dx + dy * dy <= 1.0; }
    if (type == 1 && rad > 0) { int r = std::min(rad, std::min(w, h) / 2); int cx = x < r ? r : x >= w - r ? w - r - 1 : x, cy = y < r ? r : y >= h - r ? h - r - 1 : y; int dx = x - cx, dy = y - cy; return dx * dx + dy * dy <= r * r + r * 0.6; }
    return true;
}
static int mapAxis(int d, int dl, int m1, int m2, int sl) {
    if (dl <= 0 || sl <= 0) return -1;
    double k = (m1 + m2 > dl) ? (double)dl / (m1 + m2) : 1.0; int a = (int)(m1 * k), b = (int)(m2 * k);
    if (d < a) return std::min(m1 - 1, (int)(d / k));
    if (d >= dl - b) { int e = dl - 1 - d; return sl - 1 - std::min(m2 - 1, (int)(e / k)); }
    int dm = dl - a - b, sm = sl - m1 - m2; if (dm <= 0 || sm <= 0) return std::min(sl - 1, m1);
    return m1 + (int)((long long)(d - a) * sm / dm);
}
static const xp::Image* imageFor(const std::string& file) {
    if (file.empty() || !A.loaded) return nullptr;
    size_t idx = 0; const xp::Resource* r = xp::findImage(A.theme, file, A.theme.resources[F().resIndex], &idx); if (!r) return nullptr;
    auto it = A.imgCache.find(idx);
    if (it == A.imgCache.end()) { xp::Image im; bool ok = true; try { im = xp::decodeBmp(r->data); } catch (...) { ok = false; } it = A.imgCache.emplace(idx, std::make_pair(ok, std::move(im))).first; }
    return it->second.first ? &it->second.second : nullptr;
}
static bool renderBg(Canvas& c, const Target& t, int frame) {
    std::string file = rawv(t, "ImageFile"); if (file.empty()) file = rawv(t, "ImageFile1");
    std::string bg = lowerS(rawv(t, "BgType"));
    if (bg.empty()) bg = !file.empty() ? "imagefile" : (!rawv(t, "FillColor").empty() || !rawv(t, "BorderColor").empty()) ? "borderfill" : "none";
    int W_ = c.w, H_ = c.h;
    if (bg == "imagefile" && !file.empty()) {
        const xp::Image* im = imageFor(file); if (!im) return true;
        int count = std::max(1, atoi(rawv(t, "ImageCount").c_str())); bool horiz = lowerS(rawv(t, "ImageLayout")) == "horizontal";
        int fi = std::min(std::max(frame, 1), count) - 1, sw = horiz ? im->w / count : im->w, sh = horiz ? im->h : im->h / count;
        if (sw <= 0 || sh <= 0) return true;
        int sx0 = horiz ? fi * sw : 0, sy0 = horiz ? 0 : fi * sh;
        bool key = false; int kc[3] = {255, 0, 255}; { std::string tv = lowerS(rawv(t, "Transparent")); key = tv == "true" || tv == "1" || tv == "yes"; std::string tc = rawv(t, "TransparentColor"); if (!tc.empty()) xp::parseColor(tc, kc); }
        std::string type = lowerS(rawv(t, "SizingType")); std::vector<int> m = numsOf(rawv(t, "SizingMargins")); m.resize(4, 0);
        int ml = std::min(std::max(m[0], 0), sw), mr = std::min(std::max(m[1], 0), sw - ml), mt = std::min(std::max(m[2], 0), sh), mb = std::min(std::max(m[3], 0), sh - mt);
        int dx0 = 0, dy0 = 0, dw = W_, dh = H_;
        if (type == "truesize") { dw = std::min(sw, W_); dh = std::min(sh, H_); dx0 = (W_ - dw) / 2; dy0 = (H_ - dh) / 2; }
        for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
            int sx, sy;
            if (type == "truesize") { sx = x; sy = y; } else { sx = mapAxis(x, dw, ml, mr, sw); sy = mapAxis(y, dh, mt, mb, sh); }
            if (sx < 0 || sy < 0 || sx >= sw || sy >= sh) continue;
            const uint8_t* p = &im->rgba[((size_t)(sy0 + sy) * im->w + sx0 + sx) * 4];
            if (key && p[0] == kc[0] && p[1] == kc[1] && p[2] == kc[2]) continue;
            if (p[3] == 0) continue;
            c.put(dx0 + x, dy0 + y, p[3] == 255 ? (uint32_t)((p[0] << 16) | (p[1] << 8) | p[2]) : blend(c.get(dx0 + x, dy0 + y), p[0], p[1], p[2], p[3]));
        }
        return true;
    }
    if (bg == "borderfill") {
        int bs = rawv(t, "BorderSize").empty() ? 1 : atoi(rawv(t, "BorderSize").c_str()); std::string bt = lowerS(rawv(t, "BorderType"));
        int type = bt == "ellipse" ? 2 : bt == "roundrect" ? 1 : 0, rad = atoi(rawv(t, "RoundCornerWidth").c_str()) / 2;
        int fc[3], bc[3], g1[3], g2[3]; bool hf = xp::parseColor(rawv(t, "FillColor"), fc), hb = xp::parseColor(rawv(t, "BorderColor"), bc);
        bool hg = xp::parseColor(rawv(t, "GradientColor1"), g1) && xp::parseColor(rawv(t, "GradientColor2"), g2); std::string ft = lowerS(rawv(t, "FillType"));
        bool vert = ft == "vertgradient", horz = ft == "horzgradient";
        for (int y = 0; y < H_; y++) for (int x = 0; x < W_; x++) {
            if (!inShape(x, y, W_, H_, type, rad)) continue;
            bool border = bs > 0 && !inShape(x - bs, y - bs, W_ - 2 * bs, H_ - 2 * bs, type, rad);
            if (border) { if (hb) c.put(x, y, (uint32_t)((bc[0] << 16) | (bc[1] << 8) | bc[2])); continue; }
            if (hg && (vert || horz)) { double f = vert ? (double)y / std::max(1, H_ - 1) : (double)x / std::max(1, W_ - 1); int r = (int)(g1[0] + (g2[0] - g1[0]) * f), g = (int)(g1[1] + (g2[1] - g1[1]) * f), b = (int)(g1[2] + (g2[2] - g1[2]) * f); c.put(x, y, (uint32_t)((r << 16) | (g << 8) | b)); }
            else if (hf) c.put(x, y, (uint32_t)((fc[0] << 16) | (fc[1] << 8) | fc[2]));
        }
        return true;
    }
    return false;
}
struct Cell { std::string state; int frame; std::wstring label; bool selected; };
static std::vector<Cell> buildCells() {
    std::vector<Cell> out; if (!A.loaded || A.sel.empty()) return out;
    Target t = parseSec(A.sel);
    if (t.part.empty()) { out.push_back({t.state, 1, W(t.cls), true}); return out; }
    std::string file = rawv(t, "ImageFile"); int count = std::max(1, atoi(rawv(t, "ImageCount").c_str()));
    if (!file.empty() && count > 1) { for (int i = 1; i <= std::min(count, 24); i++) out.push_back({t.state, i, L"Frame " + std::to_wstring(i), false}); return out; }
    out.push_back({"", 1, L"(base)", t.state.empty()});
    for (auto& s : F().sections) { Target o = parseSec(s.name); if (!o.state.empty() && lowerS(o.cls) == lowerS(t.cls) && lowerS(o.part) == lowerS(t.part)) out.push_back({o.state, 1, W(o.state), lowerS(o.state) == lowerS(t.state)}); }
    return out;
}
static const int CELLW = 112, CELLH = 44, CELLGAP = 14, LABELH = 16;
static LRESULT CALLBACK PrevProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc); int w = rc.right, hh = rc.bottom;
        if (w > 0 && hh > 0) {
            BITMAPINFO bi; ZeroMemory(&bi, sizeof bi); bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -hh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr; HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (bmp && bits) {
                HDC mem = CreateCompatibleDC(dc); HGDIOBJ old = SelectObject(mem, bmp); uint32_t* px = (uint32_t*)bits;
                for (size_t i = 0; i < (size_t)w * hh; i++) px[i] = 0xF2F2F2;
                std::vector<Cell> cells = buildCells(); struct Pos { int x, y; }; std::vector<Pos> pos; int x = 12, y = 12;
                Target base = A.loaded && !A.sel.empty() ? parseSec(A.sel) : Target();
                for (auto& c : cells) {
                    if (x + CELLW > w - 8 && x > 12) { x = 12; y += CELLH + LABELH + CELLGAP; }
                    pos.push_back({x, y}); Canvas cv{px, w, x, y, std::min(CELLW, w - x), std::min(CELLH, hh - y)};
                    if (cv.w > 0 && cv.h > 0) { Target t = base; t.state = c.state.empty() && c.label == L"(base)" ? "" : c.state; renderBg(cv, t, c.frame); }
                    x += CELLW + CELLGAP;
                }
                GdiFlush(); SelectObject(mem, hFont); SetBkMode(mem, TRANSPARENT);
                for (size_t i = 0; i < cells.size(); i++) {
                    Target t = base; t.state = cells[i].state; RECT r = {pos[i].x, pos[i].y, pos[i].x + CELLW, pos[i].y + CELLH};
                    int tc[3] = {0, 0, 0}; if (!xp::parseColor(rawv(t, "TextColor"), tc)) { tc[0] = tc[1] = tc[2] = 0; }
                    if (!base.part.empty() || true) { SetTextColor(mem, cref(tc)); DrawTextW(mem, L"Sample", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
                    RECT lr = {pos[i].x, pos[i].y + CELLH + 1, pos[i].x + CELLW + CELLGAP, pos[i].y + CELLH + LABELH}; SetTextColor(mem, RGB(90, 90, 90));
                    DrawTextW(mem, cells[i].label.c_str(), -1, &lr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                    if (cells[i].selected) { HPEN pen = CreatePen(PS_SOLID, 2, RGB(0, 120, 215)); HGDIOBJ op = SelectObject(mem, pen), ob = SelectObject(mem, GetStockObject(NULL_BRUSH)); Rectangle(mem, r.left - 3, r.top - 3, r.right + 3, r.bottom + 3); SelectObject(mem, op); SelectObject(mem, ob); DeleteObject(pen); }
                }
                if (cells.empty()) { RECT r = {12, 12, w - 12, 60}; SetTextColor(mem, RGB(90, 90, 90)); DrawTextW(mem, L"Open a .msstyles file (File > Open) or choose File > Open sample, then pick a section on the left.", -1, &r, DT_WORDBREAK); }
                BitBlt(dc, 0, 0, w, hh, mem, 0, 0, SRCCOPY); SelectObject(mem, old); DeleteDC(mem);
            }
            if (bmp) DeleteObject(bmp);
        }
        EndPaint(h, &ps); return 0; }
    }
    return DefWindowProcW(h, m, wp, lp);
}
// image viewer (selected bitmap, scaled to fit, alpha over checkerboard)
static LRESULT CALLBACK ImgViewProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc); int w = rc.right, hh = rc.bottom;
        if (w > 0 && hh > 0) {
            BITMAPINFO bi; ZeroMemory(&bi, sizeof bi); bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -hh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            std::vector<uint32_t> px((size_t)w * hh);
            for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) px[(size_t)y * w + x] = (((x / 8) + (y / 8)) & 1) ? 0xFFFFFF : 0xDDDDDD;
            const xp::Image* im = nullptr; xp::Image local; bool ok = false;
            if (A.loaded && A.imgSel >= 0 && A.imgSel < (int)A.theme.images.size()) { try { local = xp::decodeBmp(A.theme.resources[A.theme.images[A.imgSel]].data); ok = true; } catch (...) {} }
            if (ok) {
                im = &local; double k = std::min((double)w / im->w, (double)hh / im->h); if (k > 8) k = 8; if (k >= 1) k = std::floor(k);
                int dw = std::max(1, (int)(im->w * k)), dh = std::max(1, (int)(im->h * k)), ox = (w - dw) / 2, oy = std::max(0, (hh - dh) / 2);
                for (int y = 0; y < dh && oy + y < hh; y++) for (int x = 0; x < dw; x++) {
                    int sx = std::min(im->w - 1, (int)(x / k)), sy = std::min(im->h - 1, (int)(y / k)); const uint8_t* p = &im->rgba[((size_t)sy * im->w + sx) * 4];
                    uint32_t& d = px[(size_t)(oy + y) * w + ox + x]; if (p[3]) d = blend(d, p[0], p[1], p[2], p[3]);
                }
            }
            SetDIBitsToDevice(dc, 0, 0, w, hh, 0, 0, 0, hh, px.data(), &bi, DIB_RGB_COLORS);
        }
        EndPaint(h, &ps); return 0; }
    }
    return DefWindowProcW(h, m, wp, lp);
}

// ------------------------------------------------------------------ modal dialog plumbing
static bool g_done = false, g_ok = false;
static HWND mk(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, DWORD ex, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, hInst, nullptr);
    if (c) SendMessageW(c, WM_SETFONT, (WPARAM)hFont, TRUE); return c;
}
static HWND makeDialog(HWND parent, const wchar_t* cls, const wchar_t* title, int cw, int ch) {
    DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, ex = WS_EX_DLGMODALFRAME; RECT r = {0, 0, cw, ch}; AdjustWindowRectEx(&r, st, FALSE, ex);
    int w = r.right - r.left, h = r.bottom - r.top; RECT pr; GetWindowRect(parent, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2, y = pr.top + ((pr.bottom - pr.top) - h) / 2; if (x < 0) x = 0; if (y < 0) y = 0;
    return CreateWindowExW(ex, cls, title, st, x, y, w, h, parent, nullptr, hInst, nullptr);
}
static void runModal(HWND parent, HWND d) {
    g_done = false; EnableWindow(parent, FALSE); ShowWindow(d, SW_SHOW); UpdateWindow(d);
    MSG m; while (!g_done) { BOOL r = GetMessageW(&m, nullptr, 0, 0); if (r <= 0) { if (r == 0) PostQuitMessage((int)m.wParam); break; } if (!IsDialogMessageW(d, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    EnableWindow(parent, TRUE); DestroyWindow(d); SetForegroundWindow(parent);
}

// ---- one-line text input
static std::wstring in_title, in_label, in_value;
static LRESULT CALLBACK InputProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    static HWND ed;
    switch (m) {
    case WM_CREATE:
        mk(h, L"STATIC", in_label.c_str(), 0, 0, 12, 10, 396, 18, 0);
        ed = mk(h, L"EDIT", in_value.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 12, 32, 396, 24, 300);
        mk(h, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 240, 70, 80, 26, IDOK);
        mk(h, L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, 0, 328, 70, 80, 26, IDCANCEL);
        SetFocus(ed); SendMessageW(ed, EM_SETSEL, 0, -1); return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { in_value = getText(ed); g_ok = true; g_done = true; return 0; }
        if (LOWORD(wp) == IDCANCEL) { g_done = true; return 0; }
        break;
    case WM_CLOSE: g_done = true; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static bool askText(HWND parent, const wchar_t* title, const wchar_t* label, std::string& value) {
    in_title = title; in_label = label; in_value = W(value); g_ok = false;
    HWND d = makeDialog(parent, L"XPInput", title, 420, 108); if (!d) return false; runModal(parent, d);
    if (g_ok) value = U(in_value); return g_ok;
}

// ---- colour dialog: hexagonal picker + brightness + greys + presets + hex/RGB boxes
struct Preset { const wchar_t* name; int r, g, b; };
static const Preset PRESETS[] = {
    {L"Luna blue", 0, 84, 227}, {L"Luna blue dark", 0, 60, 166}, {L"Luna blue light", 61, 149, 255}, {L"Luna caption blue", 10, 36, 106},
    {L"Olive green", 147, 160, 112}, {L"Olive dark", 86, 102, 56}, {L"Olive light", 214, 223, 170}, {L"Start green", 56, 170, 55},
    {L"Silver", 224, 223, 227}, {L"Silver dark", 153, 151, 181}, {L"Royale blue", 41, 76, 214}, {L"Close red", 199, 70, 40},
    {L"Classic face", 236, 233, 216}, {L"Highlight blue", 49, 106, 197}, {L"Ubuntu orange", 233, 84, 32}, {L"Aubergine", 119, 33, 111},
    {L"Dark aubergine", 44, 0, 30}, {L"Warm grey", 174, 167, 159}, {L"Black", 0, 0, 0}, {L"White", 255, 255, 255},
    {L"Grey 25%", 64, 64, 64}, {L"Grey 50%", 128, 128, 128}, {L"Grey 75%", 192, 192, 192}, {L"Charcoal", 54, 69, 79},
    {L"Red", 220, 20, 60}, {L"Orange", 255, 140, 0}, {L"Gold", 255, 200, 0}, {L"Lime", 124, 252, 0},
    {L"Green", 34, 139, 34}, {L"Teal", 0, 128, 128}, {L"Cyan", 0, 200, 255}, {L"Sky blue", 135, 206, 235},
    {L"Navy", 0, 0, 128}, {L"Indigo", 75, 0, 130}, {L"Purple", 128, 0, 128}, {L"Pink", 255, 105, 180},
    {L"Brown", 139, 69, 19}, {L"Beige", 245, 245, 220}, {L"Mint", 152, 255, 152}, {L"Salmon", 250, 128, 114},
    {L"Maroon", 128, 0, 0}, {L"Slate", 112, 128, 144}, {L"Lavender", 230, 230, 250}, {L"Peach", 255, 218, 185},
    {L"Dark mode background", 32, 32, 32}, {L"Dark mode panel", 45, 45, 45}, {L"Dark mode text", 230, 230, 230}, {L"Transparency key (magenta)", 255, 0, 255}};
static const int NPRESET = (int)(sizeof(PRESETS) / sizeof(PRESETS[0])), PCOLS = 8, PCELL = 26, PPITCH = 30, PX = 330, PY = 10, GREYY = 316, GREYN = 12;
struct ColorState { xp::HexGrid grid; int cur[3] = {0, 0, 0}, old[3] = {0, 0, 0}, selQ = -999, selR = -999, hover = -1; bool busy = false; HWND hHex = 0, hR = 0, hG = 0, hB = 0, hTrack = 0; std::wstring title; };
static ColorState* CS = nullptr;
static void csSetCur(int r, int g, int b, int skipId) {
    CS->cur[0] = r; CS->cur[1] = g; CS->cur[2] = b; CS->busy = true; wchar_t buf[32];
    if (skipId != 101) { wsprintfW(buf, L"#%02X%02X%02X", r, g, b); SetWindowTextW(CS->hHex, buf); }
    if (skipId != 102) { wsprintfW(buf, L"%d", r); SetWindowTextW(CS->hR, buf); }
    if (skipId != 103) { wsprintfW(buf, L"%d", g); SetWindowTextW(CS->hG, buf); }
    if (skipId != 104) { wsprintfW(buf, L"%d", b); SetWindowTextW(CS->hB, buf); }
    CS->busy = false;
}
static void csPick(HWND h, int x, int y) {
    const xp::HexCell* c = CS->grid.hit(x, y);
    if (c) { CS->selQ = c->q; CS->selR = c->r; csSetCur(c->rgb[0], c->rgb[1], c->rgb[2], 0); InvalidateRect(h, nullptr, FALSE); return; }
    if (y >= GREYY && y < GREYY + 22 && x >= 10 && x < 10 + GREYN * 25) { int v = (x - 10) / 25 * 255 / (GREYN - 1); CS->selQ = CS->selR = -999; csSetCur(v, v, v, 0); InvalidateRect(h, nullptr, FALSE); return; }
    if (x >= PX && y >= PY) { int col = (x - PX) / PPITCH, row = (y - PY) / PPITCH, i = row * PCOLS + col; if (col < PCOLS && i < NPRESET && (x - PX) % PPITCH < PCELL && (y - PY) % PPITCH < PCELL) { CS->selQ = CS->selR = -999; csSetCur(PRESETS[i].r, PRESETS[i].g, PRESETS[i].b, 0); InvalidateRect(h, nullptr, FALSE); } }
}
static LRESULT CALLBACK ColorProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        CS->grid.radius = 6; CS->grid.size = 13; CS->grid.value = 1.0; CS->grid.ox = 10 + CS->grid.width() / 2; CS->grid.oy = 10 + 13 + 1.5 * 6 * 13; CS->grid.build();
        CS->hTrack = mk(h, TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, 0, 80, 278, 232, 28, 105);
        SendMessageW(CS->hTrack, TBM_SETRANGE, TRUE, MAKELONG(5, 100)); SendMessageW(CS->hTrack, TBM_SETPOS, TRUE, 100);
        CS->hHex = mk(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 372, 278, 90, 22, 101);
        CS->hR = mk(h, L"EDIT", L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 352, 312, 40, 22, 102);
        CS->hG = mk(h, L"EDIT", L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 418, 312, 40, 22, 103);
        CS->hB = mk(h, L"EDIT", L"", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 484, 312, 40, 22, 104);
        SendMessageW(CS->hHex, EM_LIMITTEXT, 7, 0); for (HWND e : {CS->hR, CS->hG, CS->hB}) SendMessageW(e, EM_LIMITTEXT, 3, 0);
        mk(h, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 410, 360, 80, 28, IDOK);
        mk(h, L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, 0, 498, 360, 80, 28, IDCANCEL);
        csSetCur(CS->cur[0], CS->cur[1], CS->cur[2], 0); return 0; }
    case WM_HSCROLL:
        if ((HWND)lp == CS->hTrack) { int v = (int)SendMessageW(CS->hTrack, TBM_GETPOS, 0, 0); CS->grid.value = v / 100.0; CS->grid.build(); InvalidateRect(h, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: SetCapture(h); csPick(h, (short)LOWORD(lp), (short)HIWORD(lp)); return 0;
    case WM_LBUTTONUP: if (GetCapture() == h) ReleaseCapture(); return 0;
    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (wp & MK_LBUTTON) { if (CS->grid.hit(x, y)) csPick(h, x, y); }
        int hv = -1; if (x >= PX && y >= PY) { int col = (x - PX) / PPITCH, row = (y - PY) / PPITCH, i = row * PCOLS + col; if (col < PCOLS && i < NPRESET) hv = i; }
        if (hv != CS->hover) { CS->hover = hv; RECT r = {PX, 196, 580, 216}; InvalidateRect(h, &r, FALSE); }
        return 0; }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDOK) { g_ok = true; g_done = true; return 0; }
        if (id == IDCANCEL) { g_done = true; return 0; }
        if (HIWORD(wp) == EN_CHANGE && !CS->busy) {
            if (id == 101) { std::wstring t = getText(CS->hHex); if (!t.empty() && t[0] == L'#') t = t.substr(1); if (t.size() == 6) { wchar_t* e = nullptr; unsigned long v = wcstoul(t.c_str(), &e, 16); if (e && !*e) { CS->selQ = CS->selR = -999; csSetCur((v >> 16) & 255, (v >> 8) & 255, v & 255, 101); InvalidateRect(h, nullptr, FALSE); } } }
            else if (id >= 102 && id <= 104) { int c[3]; HWND es[3] = {CS->hR, CS->hG, CS->hB}; for (int i = 0; i < 3; i++) { c[i] = _wtoi(getText(es[i]).c_str()); if (c[i] > 255) c[i] = 255; if (c[i] < 0) c[i] = 0; } CS->selQ = CS->selR = -999; csSetCur(c[0], c[1], c[2], id); InvalidateRect(h, nullptr, FALSE); }
        }
        break; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc); HDC mem = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); HGDIOBJ ob = SelectObject(mem, bm);
        FillRect(mem, &rc, GetSysColorBrush(COLOR_BTNFACE)); SelectObject(mem, hFont); SetBkMode(mem, TRANSPARENT);
        HPEN seam = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNFACE)); HGDIOBJ op = SelectObject(mem, seam);
        for (auto& c : CS->grid.cells) {
            POINT pt[6]; for (int i = 0; i < 6; i++) { double px, py; CS->grid.corner(c, i, px, py); pt[i].x = (LONG)std::lround(px); pt[i].y = (LONG)std::lround(py); }
            HBRUSH br = CreateSolidBrush(RGB(c.rgb[0], c.rgb[1], c.rgb[2])); HGDIOBJ obr = SelectObject(mem, br); Polygon(mem, pt, 6); SelectObject(mem, obr); DeleteObject(br);
        }
        if (CS->selQ != -999) for (auto& c : CS->grid.cells) if (c.q == CS->selQ && c.r == CS->selR) {
            POINT pt[6]; for (int i = 0; i < 6; i++) { double px, py; CS->grid.corner(c, i, px, py); pt[i].x = (LONG)std::lround(px); pt[i].y = (LONG)std::lround(py); }
            HPEN sp = CreatePen(PS_SOLID, 3, RGB(0, 0, 0)); SelectObject(mem, sp); HGDIOBJ nb = SelectObject(mem, GetStockObject(NULL_BRUSH)); Polygon(mem, pt, 6); SelectObject(mem, nb); SelectObject(mem, seam); DeleteObject(sp);
        }
        SelectObject(mem, op); DeleteObject(seam);
        for (int i = 0; i < GREYN; i++) { RECT r = {10 + i * 25, GREYY, 10 + i * 25 + 25, GREYY + 22}; int v = i * 255 / (GREYN - 1); HBRUSH br = CreateSolidBrush(RGB(v, v, v)); FillRect(mem, &r, br); DeleteObject(br); }
        for (int i = 0; i < NPRESET; i++) { int col = i % PCOLS, row = i / PCOLS; RECT r = {PX + col * PPITCH, PY + row * PPITCH, PX + col * PPITCH + PCELL, PY + row * PPITCH + PCELL}; HBRUSH br = CreateSolidBrush(RGB(PRESETS[i].r, PRESETS[i].g, PRESETS[i].b)); FillRect(mem, &r, br); DeleteObject(br); FrameRect(mem, &r, (HBRUSH)GetStockObject(i == CS->hover ? BLACK_BRUSH : GRAY_BRUSH)); }
        { RECT r = {PX, 198, 580, 216}; std::wstring nm = CS->hover >= 0 ? PRESETS[CS->hover].name : L"Presets: click a swatch"; SetTextColor(mem, RGB(0, 0, 0)); DrawTextW(mem, nm.c_str(), -1, &r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX); }
        { RECT a = {PX, 232, PX + 70, 272}, b = {PX + 80, 232, PX + 150, 272}; HBRUSH b1 = CreateSolidBrush(cref(CS->old)), b2 = CreateSolidBrush(cref(CS->cur)); FillRect(mem, &a, b1); FillRect(mem, &b, b2); DeleteObject(b1); DeleteObject(b2);
          FrameRect(mem, &a, (HBRUSH)GetStockObject(BLACK_BRUSH)); FrameRect(mem, &b, (HBRUSH)GetStockObject(BLACK_BRUSH)); SetTextColor(mem, RGB(0, 0, 0));
          TextOutW(mem, PX, 216, L"Current", 7); TextOutW(mem, PX + 80, 216, L"New", 3); }
        SetTextColor(mem, RGB(0, 0, 0));
        TextOutW(mem, 10, 284, L"Brightness", 10); TextOutW(mem, PX, 282, L"Hex", 3); TextOutW(mem, PX, 316, L"R", 1); TextOutW(mem, PX + 66, 316, L"G", 1); TextOutW(mem, PX + 132, 316, L"B", 1);
        TextOutW(mem, 10, GREYY - 16, L"Greys", 5); TextOutW(mem, 10, 346, L"Hexagon: hue = angle, saturation = distance from centre.", 54);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY); SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem); EndPaint(h, &ps); return 0; }
    case WM_CLOSE: g_done = true; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static bool pickColor(HWND parent, const wchar_t* title, int rgb[3]) {
    ColorState st; st.title = title; for (int i = 0; i < 3; i++) st.cur[i] = st.old[i] = rgb[i]; CS = &st; g_ok = false;
    HWND d = makeDialog(parent, L"XPColor", title, 590, 400); if (!d) { CS = nullptr; return false; }
    runModal(parent, d); bool ok = g_ok; if (ok) for (int i = 0; i < 3; i++) rgb[i] = st.cur[i]; CS = nullptr; return ok;
}

// ---- whole-theme recolour dialog
struct TintPreset { const wchar_t* name; int hue, sat, light; };
static const TintPreset TINTS[] = {{L"No change", 0, 100, 100}, {L"Hue +30", 30, 100, 100}, {L"Hue +60", 60, 100, 100}, {L"Hue +120", 120, 100, 100}, {L"Hue +180 (opposite)", 180, 100, 100},
    {L"Hue -60", -60, 100, 100}, {L"Hue -120", -120, 100, 100}, {L"Silver (nearly grey)", 0, 12, 105}, {L"Muted", 0, 60, 100}, {L"Vivid", 0, 150, 100}, {L"Dark", 0, 100, 55}, {L"Darker", 0, 100, 40}, {L"Light", 0, 100, 135}};
static xp::Tint tintOut; static bool tintImages = true;
static void tintLabels(HWND h) { wchar_t b[64]; for (int i = 0; i < 3; i++) { int v = (int)SendMessageW(GetDlgItem(h, 211 + i), TBM_GETPOS, 0, 0); wsprintfW(b, i == 0 ? L"%d deg" : L"%d %%", v); SetWindowTextW(GetDlgItem(h, 221 + i), b); } }
static LRESULT CALLBACK TintProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        mk(h, L"STATIC", L"Preset", 0, 0, 12, 14, 60, 18, 0);
        HWND cb = mk(h, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 80, 10, 240, 240, 210);
        for (auto& t : TINTS) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)t.name); SendMessageW(cb, CB_SETCURSEL, 0, 0);
        const wchar_t* names[3] = {L"Hue shift", L"Saturation", L"Lightness"}; int mn[3] = {-180, 0, 20}, mx[3] = {180, 200, 180}, def[3] = {0, 100, 100};
        for (int i = 0; i < 3; i++) {
            mk(h, L"STATIC", names[i], 0, 0, 12, 52 + i * 38, 70, 18, 0);
            HWND tb = mk(h, TRACKBAR_CLASSW, L"", WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, 0, 84, 48 + i * 38, 180, 28, 211 + i);
            SendMessageW(tb, TBM_SETRANGE, TRUE, MAKELONG(mn[i], mx[i])); SendMessageW(tb, TBM_SETPOS, TRUE, def[i]);
            mk(h, L"STATIC", L"", 0, 0, 270, 52 + i * 38, 60, 18, 221 + i);
        }
        mk(h, L"BUTTON", L"Also recolour the images (bitmaps)", WS_TABSTOP | BS_AUTOCHECKBOX, 0, 12, 166, 300, 20, 230); SendMessageW(GetDlgItem(h, 230), BM_SETCHECK, BST_CHECKED, 0);
        mk(h, L"STATIC", L"Applies to every colour in the theme. Use Edit > Undo to revert.", 0, 0, 12, 192, 318, 18, 0);
        mk(h, L"BUTTON", L"Apply", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 160, 220, 80, 26, IDOK); mk(h, L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, 0, 248, 220, 80, 26, IDCANCEL);
        tintLabels(h); return 0; }
    case WM_HSCROLL: tintLabels(h); return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == 210 && HIWORD(wp) == CBN_SELCHANGE) { int i = (int)SendMessageW(GetDlgItem(h, 210), CB_GETCURSEL, 0, 0); if (i >= 0 && i < (int)(sizeof(TINTS) / sizeof(TINTS[0]))) { SendMessageW(GetDlgItem(h, 211), TBM_SETPOS, TRUE, TINTS[i].hue); SendMessageW(GetDlgItem(h, 212), TBM_SETPOS, TRUE, TINTS[i].sat); SendMessageW(GetDlgItem(h, 213), TBM_SETPOS, TRUE, TINTS[i].light); tintLabels(h); } return 0; }
        if (LOWORD(wp) == IDOK) { tintOut.hue = (double)SendMessageW(GetDlgItem(h, 211), TBM_GETPOS, 0, 0); tintOut.sat = SendMessageW(GetDlgItem(h, 212), TBM_GETPOS, 0, 0) / 100.0; tintOut.light = SendMessageW(GetDlgItem(h, 213), TBM_GETPOS, 0, 0) / 100.0; tintImages = SendMessageW(GetDlgItem(h, 230), BM_GETCHECK, 0, 0) == BST_CHECKED; g_ok = true; g_done = true; return 0; }
        if (LOWORD(wp) == IDCANCEL) { g_done = true; return 0; }
        break;
    case WM_CLOSE: g_done = true; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static bool askTint(HWND parent) { g_ok = false; HWND d = makeDialog(parent, L"XPTint", L"Recolour whole theme", 340, 258); if (!d) return false; runModal(parent, d); return g_ok; }

// ------------------------------------------------------------------ undo / edit plumbing
static Snap takeSnap() {
    Snap s; for (auto& f : A.theme.files) s.lines.push_back(f.lines);
    if (!A.imgSnap) { A.imgSnap = std::make_shared<std::vector<xp::Bytes>>(); for (size_t i : A.theme.images) A.imgSnap->push_back(A.theme.resources[i].data); }
    s.imgs = A.imgSnap; return s;
}
static void restoreSnap(const Snap& s) {
    for (size_t i = 0; i < A.theme.files.size() && i < s.lines.size(); i++) { A.theme.files[i].lines = s.lines[i]; A.theme.files[i].index(); }
    for (size_t i = 0; i < A.theme.images.size() && i < s.imgs->size(); i++) A.theme.resources[A.theme.images[i]].data = (*s.imgs)[i];
    A.imgSnap = s.imgs; A.imgCache.clear();
}
static void updateTitle() { std::wstring t = std::wstring(A.dirty ? L"* " : L"") + baseName(A.path) + L" - " + APPNAME; SetWindowTextW(hMain, t.c_str()); }
static void showTab(int i) {
    int src = i == 1; for (HWND c : {hImgs, hImgView, hExport, hReplace}) ShowWindow(c, src ? SW_HIDE : SW_SHOW);
    for (HWND c : {hSrc, hApplySrc}) ShowWindow(c, src ? SW_SHOW : SW_HIDE);
}
static void populateProps() {
    ListView_DeleteAllItems(hProps); A.rowKeys.clear(); if (!A.loaded || A.sel.empty()) return;
    const xp::IniSection* s = F().find(A.sel); if (!s) return;
    size_t end = F().lines.size(); for (auto& o : F().sections) if (o.line > s->line) end = std::min(end, o.line);
    int row = 0;
    for (size_t i = s->line + 1; i < end; i++) {
        const xp::Line& l = F().lines[i]; if (l.t != 'p') continue;
        std::wstring k = W(l.key), v = W(l.value); LVITEMW it; ZeroMemory(&it, sizeof it); it.mask = LVIF_TEXT; it.iItem = row; it.pszText = (LPWSTR)k.c_str();
        int at = (int)SendMessageW(hProps, LVM_INSERTITEMW, 0, (LPARAM)&it);
        ListView_SetItemText(hProps, at, 1, (LPWSTR)v.c_str()); ListView_SetItemText(hProps, at, 2, (LPWSTR)(xp::isColorProp(l.key, l.value) ? L"        " : L""));
        A.rowKeys.push_back(l.key); row++;
    }
}
static void populateImages() {
    ListView_DeleteAllItems(hImgs); if (!A.loaded) return;
    int row = 0;
    for (size_t idx : A.theme.images) {
        std::wstring n = W(A.theme.resources[idx].name.text()), sz = L"?", bp = L""; try { xp::Image im = xp::decodeBmp(A.theme.resources[idx].data); sz = std::to_wstring(im.w) + L"x" + std::to_wstring(im.h); bp = std::to_wstring(im.bpp); } catch (...) { sz = L"(no preview)"; }
        LVITEMW it; ZeroMemory(&it, sizeof it); it.mask = LVIF_TEXT; it.iItem = row; it.pszText = (LPWSTR)n.c_str(); int at = (int)SendMessageW(hImgs, LVM_INSERTITEMW, 0, (LPARAM)&it);
        ListView_SetItemText(hImgs, at, 1, (LPWSTR)sz.c_str()); ListView_SetItemText(hImgs, at, 2, (LPWSTR)bp.c_str()); row++;
    }
    A.imgSel = -1;
}
static void populateSource() { if (!A.loaded) { SetWindowTextW(hSrc, L""); return; } SetWindowTextW(hSrc, W(F().text()).c_str()); }
static bool g_inTree = false;
static void populateTree() {
    g_inTree = true; TreeView_DeleteAllItems(hTree); A.secNames.clear();
    if (A.loaded) {
        std::map<std::string, HTREEITEM> groups; HTREEITEM selItem = nullptr;
        for (auto& s : F().sections) {
            Target t = parseSec(s.name); std::string k = lowerS(t.cls);
            if (!groups.count(k)) { std::wstring wn = W(t.cls); TVINSERTSTRUCTW ins; ZeroMemory(&ins, sizeof ins); ins.hParent = TVI_ROOT; ins.hInsertAfter = TVI_LAST; ins.item.mask = TVIF_TEXT | TVIF_PARAM; ins.item.pszText = (LPWSTR)wn.c_str(); ins.item.lParam = -1; groups[k] = (HTREEITEM)SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ins); }
            std::wstring label = t.part.empty() ? L"(class)" : W(t.part); if (!t.state.empty()) label += L"  (" + W(t.state) + L")";
            TVINSERTSTRUCTW ins; ZeroMemory(&ins, sizeof ins); ins.hParent = groups[k]; ins.hInsertAfter = TVI_LAST; ins.item.mask = TVIF_TEXT | TVIF_PARAM; ins.item.pszText = (LPWSTR)label.c_str(); ins.item.lParam = (LPARAM)A.secNames.size();
            HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ins); if (s.name == A.sel) selItem = it; A.secNames.push_back(s.name);
        }
        if (selItem) { TreeView_SelectItem(hTree, selItem); TreeView_EnsureVisible(hTree, selItem); }
    }
    g_inTree = false;
}
static void refreshAll(bool tree) {
    if (tree) populateTree(); populateProps(); populateImages(); populateSource(); InvalidateRect(hPrev, nullptr, FALSE); InvalidateRect(hImgView, nullptr, FALSE); updateTitle();
    EnableMenuItem(GetMenu(hMain), IDM_UNDO, MF_BYCOMMAND | (A.undo.empty() ? MF_GRAYED : MF_ENABLED)); EnableMenuItem(GetMenu(hMain), IDM_REDO, MF_BYCOMMAND | (A.redo.empty() ? MF_GRAYED : MF_ENABLED));
}
enum Kind { K_PROPS, K_STRUCT, K_IMAGES };
template <class Fn> static void edit(Kind k, Fn fn) {
    if (!A.loaded) return;
    A.undo.push_back(takeSnap()); if (A.undo.size() > 60) A.undo.erase(A.undo.begin()); A.redo.clear();
    fn(); A.dirty = true; if (k == K_IMAGES) { A.imgSnap.reset(); A.imgCache.clear(); }
    if (!F().find(A.sel)) A.sel.clear();
    if (k == K_PROPS) { populateProps(); InvalidateRect(hPrev, nullptr, FALSE); populateSource(); updateTitle(); EnableMenuItem(GetMenu(hMain), IDM_UNDO, MF_BYCOMMAND | MF_ENABLED); EnableMenuItem(GetMenu(hMain), IDM_REDO, MF_BYCOMMAND | MF_GRAYED); }
    else refreshAll(k == K_STRUCT || k == K_IMAGES);
}
static void doUndo(bool redo) {
    auto& from = redo ? A.redo : A.undo; auto& to = redo ? A.undo : A.redo; if (!A.loaded || from.empty()) return;
    to.push_back(takeSnap()); Snap s = from.back(); from.pop_back(); restoreSnap(s); A.dirty = true; if (!F().find(A.sel)) A.sel.clear(); refreshAll(true);
}
static void selectSection(const std::string& n) { A.sel = n; populateProps(); InvalidateRect(hPrev, nullptr, FALSE); }
static void fillFiles() {
    SendMessageW(hFiles, CB_RESETCONTENT, 0, 0);
    for (auto& f : A.theme.files) { std::wstring n = W(A.theme.resources[f.resIndex].name.text()) + L"  (" + std::to_wstring(f.sections.size()) + L" sections)"; SendMessageW(hFiles, CB_ADDSTRING, 0, (LPARAM)n.c_str()); }
    SendMessageW(hFiles, CB_SETCURSEL, (WPARAM)A.fileIdx, 0);
}
static void pickDefaultSection() { A.sel.clear(); for (auto& s : F().sections) if (s.name.find('.') != std::string::npos) { A.sel = s.name; break; } if (A.sel.empty() && !F().sections.empty()) A.sel = F().sections[0].name; }
static bool confirmDiscard() { return !A.dirty || MessageBoxW(hMain, L"Discard the unsaved changes?", APPNAME, MB_YESNO | MB_ICONQUESTION) == IDYES; }
static void loadBytes(const xp::Bytes& b, const std::wstring& path) {
    try {
        xp::Theme t = xp::loadXP(b); A.theme = std::move(t);
    } catch (const std::exception& e) { MessageBoxW(hMain, W(e.what()).c_str(), APPNAME, MB_OK | MB_ICONERROR); return; }
    A.loaded = true; A.path = path; A.dirty = false; A.undo.clear(); A.redo.clear(); A.imgSnap.reset(); A.imgCache.clear(); A.imgSel = -1;
    size_t best = 0; for (size_t i = 0; i < A.theme.files.size(); i++) if (A.theme.files[i].lines.size() > A.theme.files[best].lines.size()) best = i;
    A.fileIdx = best; fillFiles(); pickDefaultSection(); refreshAll(true);
}
static void openPath(const std::wstring& p) {
    if (!confirmDiscard()) return; xp::Bytes b; if (!readFile(p, b)) { MessageBoxW(hMain, L"Could not read that file.", APPNAME, MB_OK | MB_ICONERROR); return; }
    loadBytes(b, p);
}
static const wchar_t FILTER_STYLE[] = L"Windows XP styles (*.msstyles)\0*.msstyles\0All files (*.*)\0*.*\0";
static bool fileDialog(bool save, const wchar_t* filter, const wchar_t* defExt, std::wstring& path) {
    wchar_t buf[MAX_PATH * 2]; lstrcpynW(buf, path.c_str(), MAX_PATH * 2); OPENFILENAMEW o; ZeroMemory(&o, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = hMain; o.lpstrFile = buf; o.nMaxFile = MAX_PATH * 2; o.lpstrFilter = filter; o.lpstrDefExt = defExt;
    o.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o); if (ok) path = buf; return ok != FALSE;
}
static void cmdOpen() { std::wstring p; if (!confirmDiscard()) return; if (fileDialog(false, FILTER_STYLE, L"msstyles", p)) { bool d = A.dirty; A.dirty = false; openPath(p); if (!A.loaded) A.dirty = d; } }
static void cmdSave() {
    if (!A.loaded) return;
    std::wstring name = baseName(A.path); size_t dot = name.find_last_of(L'.'); if (dot != std::wstring::npos) name = name.substr(0, dot); if (name.size() > 7 && name.compare(name.size() - 7, 7, L"-edited") == 0) name.resize(name.size() - 7);
    std::wstring p = name + L"-edited.msstyles"; if (!fileDialog(true, FILTER_STYLE, L"msstyles", p)) return;
    try { xp::Bytes out = xp::saveXP(A.theme); xp::loadXP(out); if (!writeFile(p, out)) throw xp::Error("Could not write the file."); A.dirty = false; A.path = p; updateTitle(); MessageBoxW(hMain, (L"Saved " + baseName(p)).c_str(), APPNAME, MB_OK | MB_ICONINFORMATION); }
    catch (const std::exception& e) { MessageBoxW(hMain, (L"Could not save: " + W(e.what())).c_str(), APPNAME, MB_OK | MB_ICONERROR); }
}
static void cmdSample() { if (!confirmDiscard()) return; A.dirty = false; loadBytes(xp::buildSample(), L"sample.msstyles"); }

// ------------------------------------------------------------------ property actions
struct PD { const wchar_t* key; const wchar_t* def; };
static const PD ADDP[] = {{L"FillColor", L"255 255 255"}, {L"BorderColor", L"0 0 0"}, {L"TextColor", L"0 0 0"}, {L"GradientColor1", L"255 255 255"}, {L"GradientColor2", L"200 200 200"}, {L"EdgeLightColor", L"255 255 255"},
    {L"EdgeHighlightColor", L"255 255 255"}, {L"EdgeShadowColor", L"128 128 128"}, {L"EdgeDkShadowColor", L"64 64 64"}, {L"EdgeFillColor", L"236 233 216"}, {L"TransparentColor", L"255 0 255"}, {L"ShadowColor", L"0 0 0"}, {L"GlowColor", L"255 255 255"}, {L"TextShadowColor", L"0 0 0"},
    {L"BgType", L"BorderFill"}, {L"BorderType", L"Rect"}, {L"FillType", L"Solid"}, {L"BorderSize", L"1"}, {L"RoundCornerWidth", L"0"}, {L"RoundCornerHeight", L"0"}, {L"ImageFile", L"image.bmp"}, {L"ImageCount", L"1"}, {L"ImageLayout", L"Vertical"},
    {L"SizingType", L"Stretch"}, {L"SizingMargins", L"0, 0, 0, 0"}, {L"ContentMargins", L"0, 0, 0, 0"}, {L"Transparent", L"False"}, {L"Font", L"Tahoma, 8"}};
static const int NCOLORPROPS = 14, NADDP = (int)(sizeof(ADDP) / sizeof(ADDP[0]));
static void editRow(int row) {
    if (!A.loaded || row < 0 || row >= (int)A.rowKeys.size()) return;
    std::string key = A.rowKeys[(size_t)row], sec = A.sel; const xp::Line* l = F().prop(sec, key); if (!l) return; std::string val = l->value;
    if (xp::isColorProp(key, val)) {
        int c[3]; xp::parseColor(val, c); std::wstring title = L"Colour: " + W(key) + L"  [" + W(sec) + L"]";
        if (pickColor(hMain, title.c_str(), c)) { std::string nv = xp::formatColor(c[0], c[1], c[2], val); edit(K_PROPS, [&] { F().setProp(sec, key, nv); }); }
    } else {
        std::string nv = val; std::wstring label = W(key) + L" in [" + W(sec) + L"]:";
        if (askText(hMain, L"Edit value", label.c_str(), nv)) edit(K_PROPS, [&] { F().setProp(sec, key, trimS(nv)); });
    }
}
static int selRow() { return ListView_GetNextItem(hProps, -1, LVNI_SELECTED); }
static void cmdAddProp() {
    if (!A.loaded || A.sel.empty()) return; HMENU m = CreatePopupMenu(), sub = CreatePopupMenu();
    for (int i = 0; i < NCOLORPROPS; i++) AppendMenuW(m, MF_STRING, IDM_ADDBASE + i, ADDP[i].key);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr); for (int i = NCOLORPROPS; i < NADDP; i++) AppendMenuW(sub, MF_STRING, IDM_ADDBASE + i, ADDP[i].key);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, L"Other properties");
    RECT r; GetWindowRect(hAddP, &r); int id = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom, 0, hMain, nullptr); DestroyMenu(m);
    if (id < IDM_ADDBASE || id >= IDM_ADDBASE + NADDP) return;
    std::string key = U(ADDP[id - IDM_ADDBASE].key), def = U(ADDP[id - IDM_ADDBASE].def), sec = A.sel;
    if (!F().prop(sec, key)) edit(K_PROPS, [&] { F().setProp(sec, key, def); });
    populateProps(); for (size_t i = 0; i < A.rowKeys.size(); i++) if (lowerS(A.rowKeys[i]) == lowerS(key)) { ListView_SetItemState(hProps, (int)i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); editRow((int)i); break; }
}
static void cmdDelProp() { int r = selRow(); if (r < 0 || r >= (int)A.rowKeys.size()) return; std::string key = A.rowKeys[(size_t)r], sec = A.sel; edit(K_PROPS, [&] { F().removeProp(sec, key); }); }
static void cmdAddSec() { if (!A.loaded) return; std::string n = A.sel.empty() ? "Button.PushButton(Hot)" : A.sel; if (!askText(hMain, L"Add section", L"Section name (Class.Part(State)):", n)) return; n = trimS(n); if (n.empty()) return; edit(K_STRUCT, [&] { F().addSection(n); }); A.sel = n; populateTree(); populateProps(); InvalidateRect(hPrev, nullptr, FALSE); }
static void cmdDelSec() { if (!A.loaded || A.sel.empty()) return; if (MessageBoxW(hMain, (L"Delete the whole section [" + W(A.sel) + L"]?").c_str(), APPNAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return; std::string n = A.sel; edit(K_STRUCT, [&] { F().removeSection(n); }); }
static void cmdRecolor() {
    if (!A.loaded) return; if (!askTint(hMain)) return; xp::Tint t = tintOut; bool im = tintImages; size_t n = 0;
    edit(im ? K_IMAGES : K_STRUCT, [&] { n = xp::recolorTheme(A.theme, t, im); });
    wchar_t b[128]; wsprintfW(b, L"Recoloured %d values and images.", (int)n); MessageBoxW(hMain, b, APPNAME, MB_OK | MB_ICONINFORMATION);
}
static void cmdReplaceColor() {
    if (!A.loaded) return; int from[3] = {233, 84, 32}, to[3] = {0, 84, 227};
    if (!pickColor(hMain, L"Replace everywhere: pick the colour to find", from)) return; to[0] = from[0]; to[1] = from[1]; to[2] = from[2];
    if (!pickColor(hMain, L"Replace everywhere: pick the new colour", to)) return; size_t n = 0;
    edit(K_IMAGES, [&] { n = xp::replaceColor(A.theme, from, to, true); });
    wchar_t b[128]; wsprintfW(b, L"Replaced the colour in %d places (values and images).", (int)n); MessageBoxW(hMain, b, APPNAME, MB_OK | MB_ICONINFORMATION);
}
static xp::Bytes asBmpFile(const xp::Bytes& d) {
    if (d.size() > 2 && d[0] == 0x42 && d[1] == 0x4d) return d;
    uint32_t hs = xp::u32(d, 0), comp = xp::u32(d, 16), used = xp::u32(d, 32); unsigned bpp = xp::u16(d, 14); uint32_t pal = bpp <= 8 ? (used ? used : (1u << bpp)) : 0;
    uint32_t off = 14 + hs + pal * 4 + (comp == 3 && hs == 40 ? 12 : 0); xp::Bytes o(14 + d.size(), 0); o[0] = 0x42; o[1] = 0x4d; xp::w32(o, 2, (uint32_t)o.size()); xp::w32(o, 10, off); std::copy(d.begin(), d.end(), o.begin() + 14); return o;
}
static void cmdExport() {
    if (A.imgSel < 0 || A.imgSel >= (int)A.theme.images.size()) return; const xp::Resource& r = A.theme.resources[A.theme.images[(size_t)A.imgSel]];
    std::wstring p = W(lowerS(r.name.text())) + L".bmp"; static const wchar_t flt[] = L"Bitmap (*.bmp)\0*.bmp\0"; if (!fileDialog(true, flt, L"bmp", p)) return;
    try { if (!writeFile(p, asBmpFile(r.data))) throw xp::Error("Could not write the file."); } catch (const std::exception& e) { MessageBoxW(hMain, W(e.what()).c_str(), APPNAME, MB_OK | MB_ICONERROR); }
}
static void cmdReplaceImg() {
    if (A.imgSel < 0 || A.imgSel >= (int)A.theme.images.size()) return; size_t ri = A.theme.images[(size_t)A.imgSel];
    std::wstring p; static const wchar_t flt[] = L"Bitmap (*.bmp)\0*.bmp\0"; if (!fileDialog(false, flt, L"bmp", p)) return;
    xp::Bytes b; if (!readFile(p, b)) { MessageBoxW(hMain, L"Could not read that file.", APPNAME, MB_OK | MB_ICONERROR); return; }
    try {
        xp::Image nw = xp::decodeBmp(b), old; bool had = true; try { old = xp::decodeBmp(A.theme.resources[ri].data); } catch (...) { had = false; }
        if (had && (nw.w != old.w || nw.h != old.h) && MessageBoxW(hMain, L"The new picture has a different size than the old one. Styles expect the original size (all state frames stacked). Replace anyway?", APPNAME, MB_YESNO | MB_ICONWARNING) != IDYES) return;
        bool headerless = had && A.theme.resources[ri].data.size() > 1 && A.theme.resources[ri].data[0] != 0x42;
        int keep = A.imgSel; xp::Bytes enc = xp::encodeBmp(nw.rgba.data(), nw.w, nw.h, !headerless); edit(K_IMAGES, [&] { A.theme.resources[ri].data = enc; });
        if (keep >= 0) ListView_SetItemState(hImgs, keep, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    } catch (const std::exception& e) { MessageBoxW(hMain, (L"That file is not a readable bitmap: " + W(e.what())).c_str(), APPNAME, MB_OK | MB_ICONERROR); }
}
static void cmdApplySrc() { if (!A.loaded) return; std::string t = U(getText(hSrc)); edit(K_STRUCT, [&] { F().setText(t); }); }

// ------------------------------------------------------------------ main window
static void layout() {
    RECT rc; GetClientRect(hMain, &rc); int W_ = rc.right, H_ = rc.bottom, L = 270, R = 370; if (W_ < 900) { L = 220; R = 300; }
    MoveWindow(hFiles, 4, 4, L - 8, 240, TRUE); MoveWindow(hTree, 0, 32, L, H_ - 32, TRUE);
    int px = W_ - R; MoveWindow(hProps, px, 0, R, H_ - 76, TRUE); int bw = (R - 20) / 3;
    MoveWindow(hEditP, px + 4, H_ - 70, bw, 28, TRUE); MoveWindow(hAddP, px + 8 + bw, H_ - 70, bw, 28, TRUE); MoveWindow(hDelP, px + 12 + 2 * bw, H_ - 70, bw, 28, TRUE);
    MoveWindow(hAddSec, px + 4, H_ - 38, (R - 12) / 2, 28, TRUE); MoveWindow(hDelSec, px + 8 + (R - 12) / 2, H_ - 38, (R - 12) / 2, 28, TRUE);
    int cx = L + 4, cw = px - cx - 4, ph = std::max(120, H_ * 40 / 100); MoveWindow(hPrev, cx, 0, cw, ph, TRUE);
    MoveWindow(hTab, cx, ph + 4, cw, H_ - ph - 4, TRUE); RECT tr = {0, 0, cw, H_ - ph - 4}; TabCtrl_AdjustRect(hTab, FALSE, &tr); int ix = cx + tr.left + 2, iy = ph + 4 + tr.top + 2, iw = tr.right - tr.left - 4, ih = tr.bottom - tr.top - 4;
    int lw = std::max(160, iw * 45 / 100); MoveWindow(hImgs, ix, iy, lw, ih - 34, TRUE); MoveWindow(hImgView, ix + lw + 6, iy, iw - lw - 6, ih - 34, TRUE);
    MoveWindow(hExport, ix, iy + ih - 30, 110, 28, TRUE); MoveWindow(hReplace, ix + 118, iy + ih - 30, 130, 28, TRUE);
    MoveWindow(hSrc, ix, iy, iw, ih - 34, TRUE); MoveWindow(hApplySrc, ix, iy + ih - 30, 150, 28, TRUE);
}
static HMENU buildMenu() {
    HMENU bar = CreateMenu(), f = CreatePopupMenu(), e = CreatePopupMenu(), hlp = CreatePopupMenu();
    AppendMenuW(f, MF_STRING, IDM_OPEN, L"&Open...\tCtrl+O"); AppendMenuW(f, MF_STRING, IDM_SAMPLE, L"Open &sample theme"); AppendMenuW(f, MF_STRING, IDM_SAVE, L"&Save as...\tCtrl+S"); AppendMenuW(f, MF_SEPARATOR, 0, nullptr); AppendMenuW(f, MF_STRING, IDM_EXIT, L"E&xit");
    AppendMenuW(e, MF_STRING | MF_GRAYED, IDM_UNDO, L"&Undo\tCtrl+Z"); AppendMenuW(e, MF_STRING | MF_GRAYED, IDM_REDO, L"&Redo\tCtrl+Y"); AppendMenuW(e, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(e, MF_STRING, IDM_RECOLOR, L"Re&colour whole theme (presets, hue, saturation)..."); AppendMenuW(e, MF_STRING, IDM_REPLCOL, L"&Replace one colour everywhere...");
    AppendMenuW(hlp, MF_STRING, IDM_ABOUT, L"&About");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)f, L"&File"); AppendMenuW(bar, MF_POPUP, (UINT_PTR)e, L"&Edit"); AppendMenuW(bar, MF_POPUP, (UINT_PTR)hlp, L"&Help"); return bar;
}
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        hMain = h; DWORD cs = WS_TABSTOP;
        hFiles = mk(h, L"COMBOBOX", L"", cs | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 4, 4, 200, 240, ID_FILES);
        hTree = mk(h, WC_TREEVIEWW, L"", cs | WS_BORDER | TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS, 0, 0, 32, 200, 300, ID_TREE);
        hProps = mk(h, WC_LISTVIEWW, L"", cs | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 0, 0, 0, 300, 300, ID_PROPS);
        ListView_SetExtendedListViewStyle(hProps, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        { const wchar_t* cn[3] = {L"Property", L"Value", L"Colour"}; int cw[3] = {120, 150, 56}; for (int i = 0; i < 3; i++) { LVCOLUMNW c; ZeroMemory(&c, sizeof c); c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)cn[i]; c.cx = cw[i]; SendMessageW(hProps, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&c); } }
        hPrev = CreateWindowExW(WS_EX_CLIENTEDGE, L"XPPreview", L"", WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, h, nullptr, hInst, nullptr);
        hTab = mk(h, WC_TABCONTROLW, L"", cs | WS_CLIPSIBLINGS, 0, 0, 0, 100, 100, ID_TAB);
        { TCITEMW t; ZeroMemory(&t, sizeof t); t.mask = TCIF_TEXT; t.pszText = (LPWSTR)L"Images"; SendMessageW(hTab, TCM_INSERTITEMW, 0, (LPARAM)&t); t.pszText = (LPWSTR)L"Source text"; SendMessageW(hTab, TCM_INSERTITEMW, 1, (LPARAM)&t); }
        hImgs = mk(h, WC_LISTVIEWW, L"", cs | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 0, 0, 0, 100, 100, ID_IMGS);
        ListView_SetExtendedListViewStyle(hImgs, LVS_EX_FULLROWSELECT);
        { const wchar_t* cn[3] = {L"Image", L"Size", L"Bits"}; int cw[3] = {200, 90, 40}; for (int i = 0; i < 3; i++) { LVCOLUMNW c; ZeroMemory(&c, sizeof c); c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)cn[i]; c.cx = cw[i]; SendMessageW(hImgs, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&c); } }
        hImgView = CreateWindowExW(WS_EX_CLIENTEDGE, L"XPImgView", L"", WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, h, nullptr, hInst, nullptr);
        hExport = mk(h, L"BUTTON", L"Export...", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_EXPORT); hReplace = mk(h, L"BUTTON", L"Replace image...", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_REPLACE);
        hSrc = mk(h, L"EDIT", L"", cs | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOHSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 0, 100, 100, ID_SRC);
        SendMessageW(hSrc, EM_SETLIMITTEXT, 0x7FFFFFF0, 0); { HFONT mono = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, L"Courier New"); if (mono) SendMessageW(hSrc, WM_SETFONT, (WPARAM)mono, TRUE); }
        hApplySrc = mk(h, L"BUTTON", L"Apply source text", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_APPLYSRC);
        hEditP = mk(h, L"BUTTON", L"Edit / colour...", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_EDITP); hAddP = mk(h, L"BUTTON", L"Add property v", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_ADDP); hDelP = mk(h, L"BUTTON", L"Remove", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_DELP);
        hAddSec = mk(h, L"BUTTON", L"Add section...", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_ADDSEC); hDelSec = mk(h, L"BUTTON", L"Delete section", cs | BS_PUSHBUTTON, 0, 0, 0, 100, 26, ID_DELSEC);
        SendMessageW(hTree, WM_SETFONT, (WPARAM)hFont, TRUE); showTab(0); DragAcceptFiles(h, TRUE); return 0; }
    case WM_SIZE: if (wp != SIZE_MINIMIZED && hTab) layout(); return 0;
    case WM_GETMINMAXINFO: { MINMAXINFO* mi = (MINMAXINFO*)lp; mi->ptMinTrackSize.x = 760; mi->ptMinTrackSize.y = 480; return 0; }
    case WM_DROPFILES: { wchar_t buf[MAX_PATH * 2]; if (DragQueryFileW((HDROP)wp, 0, buf, MAX_PATH * 2)) openPath(buf); DragFinish((HDROP)wp); return 0; }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        switch (id) {
        case IDM_OPEN: cmdOpen(); return 0; case IDM_SAMPLE: cmdSample(); return 0; case IDM_SAVE: cmdSave(); return 0; case IDM_EXIT: SendMessageW(h, WM_CLOSE, 0, 0); return 0;
        case IDM_UNDO: doUndo(false); return 0; case IDM_REDO: doUndo(true); return 0; case IDM_RECOLOR: cmdRecolor(); return 0; case IDM_REPLCOL: cmdReplaceColor(); return 0;
        case IDM_ABOUT: MessageBoxW(h, L"Msstyle Editor XP\nNative Win32 editor for Windows XP .msstyles visual styles.\nEdit any colour with the hexagonal picker, presets, or recolour the whole theme.\nWork on a copy of the original file.", APPNAME, MB_OK | MB_ICONINFORMATION); return 0;
        case ID_FILES: if (code == CBN_SELCHANGE && A.loaded) { int i = (int)SendMessageW(hFiles, CB_GETCURSEL, 0, 0); if (i >= 0 && i < (int)A.theme.files.size()) { A.fileIdx = (size_t)i; A.imgCache.clear(); pickDefaultSection(); refreshAll(true); } } return 0;
        case ID_EDITP: editRow(selRow()); return 0; case ID_ADDP: cmdAddProp(); return 0; case ID_DELP: cmdDelProp(); return 0; case ID_ADDSEC: cmdAddSec(); return 0; case ID_DELSEC: cmdDelSec(); return 0;
        case ID_EXPORT: cmdExport(); return 0; case ID_REPLACE: cmdReplaceImg(); return 0; case ID_APPLYSRC: cmdApplySrc(); return 0;
        }
        break; }
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh->hwndFrom == hTree && nh->code == TVN_SELCHANGED && !g_inTree) { NMTREEVIEWW* t = (NMTREEVIEWW*)lp; int i = (int)t->itemNew.lParam; if (i >= 0 && i < (int)A.secNames.size()) selectSection(A.secNames[(size_t)i]); return 0; }
        if (nh->hwndFrom == hProps && nh->code == NM_DBLCLK) { NMITEMACTIVATE* ia = (NMITEMACTIVATE*)lp; editRow(ia->iItem); return 0; }
        if (nh->hwndFrom == hProps && nh->code == NM_CUSTOMDRAW) {
            NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)lp;
            switch (cd->nmcd.dwDrawStage) {
            case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
            case CDDS_ITEMPREPAINT: return CDRF_NOTIFYSUBITEMDRAW;
            case CDDS_ITEMPREPAINT | CDDS_SUBITEM: {
                cd->clrText = CLR_DEFAULT; cd->clrTextBk = CLR_DEFAULT;
                if (cd->iSubItem == 2 && cd->nmcd.dwItemSpec < A.rowKeys.size()) { const xp::Line* l = F().prop(A.sel, A.rowKeys[cd->nmcd.dwItemSpec]); int c[3]; if (l && xp::parseColor(l->value, c)) { cd->clrTextBk = cref(c); cd->clrText = cref(c); } }
                return CDRF_NEWFONT; }
            }
            return CDRF_DODEFAULT;
        }
        if (nh->hwndFrom == hImgs && nh->code == LVN_ITEMCHANGED) { NMLISTVIEW* lv = (NMLISTVIEW*)lp; if ((lv->uChanged & LVIF_STATE) && (lv->uNewState & LVIS_SELECTED)) { A.imgSel = lv->iItem; InvalidateRect(hImgView, nullptr, FALSE); } return 0; }
        if (nh->hwndFrom == hTab && nh->code == TCN_SELCHANGE) { showTab(TabCtrl_GetCurSel(hTab)); return 0; }
        break; }
    case WM_CLOSE: if (!confirmDiscard()) return 0; DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static bool regClass(const wchar_t* name, WNDPROC proc, HBRUSH bg, bool arrow = true) {
    WNDCLASSW wc; ZeroMemory(&wc, sizeof wc); wc.lpfnWndProc = proc; wc.hInstance = hInst; wc.lpszClassName = name; wc.hCursor = LoadCursorW(nullptr, arrow ? IDC_ARROW : IDC_CROSS); wc.hbrBackground = bg; return RegisterClassW(&wc) != 0;
}
int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR, int show) {
    hInst = hi; INITCOMMONCONTROLSEX ic; ic.dwSize = sizeof ic; ic.dwICC = ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES; InitCommonControlsEx(&ic);
    hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HBRUSH face = GetSysColorBrush(COLOR_BTNFACE);
    bool ok = regClass(L"XPMain", MainProc, face) && regClass(L"XPPreview", PrevProc, nullptr) && regClass(L"XPImgView", ImgViewProc, nullptr) && regClass(L"XPInput", InputProc, face) && regClass(L"XPColor", ColorProc, nullptr, false) && regClass(L"XPTint", TintProc, face);
    if (!ok) { MessageBoxW(nullptr, L"Could not register window classes.", APPNAME, MB_OK | MB_ICONERROR); return 1; }
    ACCEL ac[4] = {{FCONTROL | FVIRTKEY, 'O', IDM_OPEN}, {FCONTROL | FVIRTKEY, 'S', IDM_SAVE}, {FCONTROL | FVIRTKEY, 'Z', IDM_UNDO}, {FCONTROL | FVIRTKEY, 'Y', IDM_REDO}}; hAccel = CreateAcceleratorTableW(ac, 4);
    HWND w = CreateWindowExW(0, L"XPMain", APPNAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1180, 720, nullptr, buildMenu(), hi, nullptr);
    if (!w) { MessageBoxW(nullptr, L"Could not create the window.", APPNAME, MB_OK | MB_ICONERROR); return 1; }
    ShowWindow(w, show); UpdateWindow(w); layout();
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) { xp::Bytes b; if (readFile(argv[1], b)) loadBytes(b, argv[1]); } else loadBytes(xp::buildSample(), L"sample.msstyles");
    if (argv) LocalFree(argv);
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0) > 0) { if (!TranslateAcceleratorW(hMain, hAccel, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    return (int)msg.wParam;
}
