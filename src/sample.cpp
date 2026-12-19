// Built-in sample theme (an Ubuntu-style XP visual style), generated in memory.
#include "xpcore.hpp"
#include <functional>
#include <array>
#include <cmath>
#include <cstdlib>
namespace xp {
using RGB = std::array<int, 3>;
static Bytes packPE(const std::vector<Resource>& resources) {
    Bytes rsrc = buildRsrc(resources, 0x1000);
    uint32_t rsize = align((uint32_t)rsrc.size(), 0x200), relocVa = 0x1000 + align((uint32_t)rsrc.size(), 0x1000);
    Bytes out(0x200 + rsize + 0x200, 0);
    w16(out, 0, 0x5a4d); w32(out, 0x3c, 0x40); w32(out, 0x40, 0x4550);
    w16(out, 0x44, 0x14c); w16(out, 0x46, 2); w16(out, 0x54, 224); w16(out, 0x56, 0x2102);
    size_t o = 0x58;
    w16(out, o, 0x10b); w32(out, o + 8, rsize); w32(out, o + 28, 0x10000000); w32(out, o + 32, 0x1000); w32(out, o + 36, 0x200);
    w16(out, o + 40, 6); w16(out, o + 48, 6); w32(out, o + 56, relocVa + 0x1000); w32(out, o + 60, 0x200); w16(out, o + 68, 2);
    w32(out, o + 72, 0x40000); w32(out, o + 76, 0x1000); w32(out, o + 80, 0x100000); w32(out, o + 84, 0x1000); w32(out, o + 92, 16);
    w32(out, o + 96 + 16, 0x1000); w32(out, o + 96 + 20, (uint32_t)rsrc.size()); w32(out, o + 96 + 40, relocVa); w32(out, o + 96 + 44, 8);
    auto sec = [&](int i, const char* name, uint32_t vs, uint32_t va, uint32_t rs, uint32_t raw, uint32_t ch) {
        size_t h = o + 224 + i * 40; for (size_t k = 0; name[k]; k++) out[h + k] = name[k];
        w32(out, h + 8, vs); w32(out, h + 12, va); w32(out, h + 16, rs); w32(out, h + 20, raw); w32(out, h + 36, ch); };
    sec(0, ".rsrc", (uint32_t)rsrc.size(), 0x1000, rsize, 0x200, 0x40000040); sec(1, ".reloc", 8, relocVa, 0x200, 0x200 + rsize, 0x42000040);
    std::copy(rsrc.begin(), rsrc.end(), out.begin() + 0x200); w32(out, 0x200 + rsize + 4, 8);
    w32(out, o + 64, peChecksum(out, o + 64));
    return out;
}
struct Frames { int w, h; std::vector<uint8_t> px; };
static Frames frames(int w, int fh, int n, const std::function<RGB(int, int, int, int, int)>& fn) {
    int h = fh * n; Frames f{w, h, std::vector<uint8_t>((size_t)w * h * 4)};
    for (int k = 0; k < n; k++) for (int y = 0; y < fh; y++) for (int x = 0; x < w; x++) {
        RGB c = fn(k, x, y, w, fh); size_t o = ((size_t)(k * fh + y) * w + x) * 4; f.px[o] = c[0]; f.px[o + 1] = c[1]; f.px[o + 2] = c[2]; f.px[o + 3] = 255; }
    return f;
}
static RGB mix(RGB a, RGB b, double t) { return {(int)std::lround(a[0] + (b[0] - a[0]) * t), (int)std::lround(a[1] + (b[1] - a[1]) * t), (int)std::lround(a[2] + (b[2] - a[2]) * t)}; }
static bool roundedBox(int x, int y, int w, int h, int r) {
    int cx = x < r ? r : x >= w - r ? w - r - 1 : x, cy = y < r ? r : y >= h - r ? h - r - 1 : y;
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r + r * 0.6;
}
Bytes buildSample() {
    const RGB OR{233, 84, 32}, AU{44, 0, 30}, GR{246, 245, 244}, BD{185, 182, 178}, MAG{255, 0, 255};
    Frames cap = frames(8, 30, 3, [&](int f, int, int y, int, int h) { return f == 0 ? mix({240, 119, 70}, OR, (double)y / h) : f == 1 ? mix({205, 205, 205}, {185, 185, 185}, (double)y / h) : RGB{220, 220, 220}; });
    Frames btn = frames(24, 24, 5, [&](int f, int x, int y, int w, int h) -> RGB {
        if (!roundedBox(x, y, w, h, 5)) return MAG;
        bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1 || !roundedBox(x - 1, y - 1, w - 2, h - 2, 4);
        RGB base[5] = {{246, 245, 244}, {253, 233, 224}, OR, {236, 236, 236}, {246, 245, 244}};
        if (edge) return (f == 1 || f == 4) ? OR : f == 2 ? RGB{165, 57, 15} : BD;
        return mix(base[f], f == 2 ? RGB{200, 70, 20} : RGB{225, 223, 220}, (double)y / h * (f == 2 ? 1 : .5)); });
    Frames close = frames(21, 21, 5, [&](int f, int x, int y, int w, int h) -> RGB {
        if (!roundedBox(x, y, w, h, 4)) return MAG;
        bool cross = (std::abs(x - y) < 2 && x > 5 && x < 15) || (std::abs(x + y - 20) < 2 && x > 5 && x < 15);
        if (cross) return f == 3 ? RGB{200, 200, 200} : RGB{255, 255, 255};
        RGB c[5] = {{233, 84, 32}, {243, 107, 61}, {165, 57, 15}, {180, 180, 180}, {190, 150, 140}}; return c[f]; });
    std::string ini;
    auto rgb = [](RGB a) { return std::to_string(a[0]) + " " + std::to_string(a[1]) + " " + std::to_string(a[2]); };
    using P = std::vector<std::pair<std::string, std::string>>;
    auto sec = [&](const std::string& name, const P& props = {}) { ini += "[" + name + "]\r\n"; for (auto& [k, v] : props) ini += k + " = " + v + "\r\n"; ini += "\r\n"; };
    auto fill = [&](const std::string& f, const std::string& b, P extra = {}) { P p{{"BgType", "BorderFill"}, {"FillColor", f}, {"BorderColor", b}, {"BorderSize", "1"}}; for (auto& e : extra) { bool rep = false; for (auto& q : p) if (q.first == e.first) { q.second = e.second; rep = true; } if (!rep) p.push_back(e); } return p; };
    auto img = [&](const std::string& file, int cnt, const std::string& sizing, const std::string& margins, P extra = {}) {
        P p{{"BgType", "ImageFile"}, {"ImageFile", file}, {"ImageCount", std::to_string(cnt)}, {"ImageLayout", "Vertical"}, {"SizingType", sizing}};
        if (!margins.empty()) p.push_back({"SizingMargins", margins});
        for (auto& e : extra) p.push_back(e);
        return p; };
    sec("Documentation", {{"DisplayName", "Ubuntu-style sample (XP format)"}, {"Author", "Msstyle Editor"}});
    sec("SysMetrics", {{"ActiveCaption", rgb(OR)}, {"InactiveCaption", "190 190 190"}, {"Window", "255 255 255"}, {"WindowText", "34 34 34"}, {"ButtonFace", rgb(GR)}, {"Highlight", rgb(OR)}, {"HighlightText", "255 255 255"}, {"Menu", "255 255 255"}, {"CaptionFont", "Ubuntu, 10, bold"}, {"MsgBoxFont", "Tahoma, 8"}});
    sec("Window", {{"TextColor", "34 34 34"}});
    sec("Window.Caption", img("caption.bmp", 3, "Stretch", "2, 2, 4, 4", {{"TextColor", "255 255 255"}, {"ContentMargins", "34, 0, 0, 0"}}));
    sec("Window.Caption(Inactive)", {{"TextColor", "90 90 90"}}); sec("Window.Caption(Disabled)", {{"TextColor", "150 150 150"}});
    for (const char* p : {"FrameLeft", "FrameRight", "FrameBottom"}) { sec(std::string("Window.") + p, fill(rgb(OR), rgb(OR), {{"BorderSize", "0"}})); sec(std::string("Window.") + p + "(Inactive)", {{"FillColor", "190 190 190"}, {"BorderColor", "190 190 190"}}); }
    sec("Window.Dialog", fill(rgb(GR), rgb(GR), {{"BorderSize", "0"}}));
    for (const char* p : {"MinButton", "MaxButton", "CloseButton"}) sec(std::string("Window.") + p, img("closebutton.bmp", 5, "TrueSize", "", {{"Transparent", "True"}, {"TransparentColor", "255 0 255"}}));
    sec("Button", {{"TextColor", "34 34 34"}});
    sec("Button.PushButton", img("button.bmp", 5, "Stretch", "6, 6, 6, 6", {{"ContentMargins", "6, 6, 4, 4"}, {"Transparent", "True"}, {"TransparentColor", "255 0 255"}, {"TextColor", "34 34 34"}}));
    sec("Button.PushButton(Pressed)", {{"TextColor", "255 255 255"}}); sec("Button.PushButton(Disabled)", {{"TextColor", "146 149 149"}});
    sec("Button.CheckBox", fill("255 255 255", "150 150 150", {{"TextColor", "34 34 34"}}));
    for (const char* s : {"CheckedNormal", "CheckedHot", "CheckedPressed"}) sec(std::string("Button.CheckBox(") + s + ")", {{"FillColor", rgb(OR)}, {"BorderColor", "165 57 15"}});
    for (const char* s : {"UncheckedHot", "UncheckedPressed"}) sec(std::string("Button.CheckBox(") + s + ")", {{"BorderColor", rgb(OR)}});
    sec("Button.CheckBox(UncheckedDisabled)", {{"FillColor", "236 236 236"}, {"BorderColor", "200 200 200"}, {"TextColor", "146 149 149"}});
    sec("Button.RadioButton", fill("255 255 255", "150 150 150", {{"BorderType", "Ellipse"}, {"TextColor", "34 34 34"}}));
    for (const char* s : {"CheckedNormal", "CheckedHot", "CheckedPressed"}) sec(std::string("Button.RadioButton(") + s + ")", {{"FillColor", rgb(OR)}, {"BorderColor", "165 57 15"}});
    sec("Button.GroupBox", fill(rgb(GR), rgb(BD), {{"BorderType", "RoundRect"}, {"RoundCornerWidth", "8"}, {"RoundCornerHeight", "8"}, {"TextColor", "119 33 111"}}));
    sec("Edit.EditText", fill("255 255 255", rgb(BD), {{"TextColor", "34 34 34"}, {"ContentMargins", "4, 4, 2, 2"}}));
    sec("Edit.EditText(Focused)", {{"BorderColor", rgb(OR)}}); sec("Edit.EditText(Disabled)", {{"FillColor", "236 236 236"}, {"TextColor", "146 149 149"}});
    sec("ComboBox.Border", fill("255 255 255", rgb(BD), {{"TextColor", "34 34 34"}}));
    sec("ComboBox.DropDownButton", fill("235 233 231", rgb(BD))); sec("ComboBox.DropDownButton(Hot)", {{"FillColor", "253 233 224"}, {"BorderColor", rgb(OR)}}); sec("ComboBox.DropDownButton(Pressed)", {{"FillColor", rgb(OR)}});
    for (const char* p : {"Up", "Down"}) { std::string n = std::string("Spin.") + p; sec(n, fill("235 233 231", rgb(BD))); sec(n + "(Hot)", {{"FillColor", "253 233 224"}, {"BorderColor", rgb(OR)}}); sec(n + "(Pressed)", {{"FillColor", rgb(OR)}}); }
    sec("Progress.Bar", fill("235 233 231", rgb(BD), {{"BorderType", "RoundRect"}, {"RoundCornerWidth", "6"}, {"RoundCornerHeight", "6"}}));
    sec("Progress.Chunk", fill(rgb(OR), "165 57 15", {{"BorderType", "RoundRect"}, {"RoundCornerWidth", "4"}, {"RoundCornerHeight", "4"}}));
    sec("TrackBar.Track", fill("220 218 215", rgb(BD)));
    sec("TrackBar.Thumb", fill(rgb(OR), "165 57 15", {{"BorderType", "RoundRect"}, {"RoundCornerWidth", "6"}, {"RoundCornerHeight", "6"}}));
    sec("Tab.TabItem", fill("235 233 231", rgb(BD), {{"TextColor", "34 34 34"}})); sec("Tab.TabItem(Hot)", {{"FillColor", "253 233 224"}}); sec("Tab.TabItem(Selected)", {{"FillColor", "255 255 255"}, {"BorderColor", rgb(OR)}});
    sec("Tab.Pane", fill("255 255 255", rgb(BD))); sec("Tab.Body", fill("255 255 255", rgb(BD)));
    sec("ScrollBar.ArrowBtn", fill("235 233 231", rgb(BD))); sec("ScrollBar.ArrowBtn(UpHot)", {{"FillColor", "253 233 224"}});
    sec("ScrollBar.ThumbBtnVert", fill("200 197 193", "150 150 150")); sec("ScrollBar.ThumbBtnHorz", fill("200 197 193", "150 150 150"));
    for (const char* n : {"LowerTrackVert", "UpperTrackVert", "LowerTrackHorz", "UpperTrackHorz"}) sec(std::string("ScrollBar.") + n, fill("244 243 242", "244 243 242"));
    sec("Header.HeaderItem", fill("240 239 238", rgb(BD), {{"TextColor", "34 34 34"}})); sec("Header.HeaderItem(Hot)", {{"FillColor", "253 233 224"}});
    sec("ListView.ListItem", {{"BgType", "None"}, {"TextColor", "34 34 34"}}); sec("ListView.ListItem(Selected)", fill(rgb(OR), rgb(OR), {{"TextColor", "255 255 255"}})); sec("ListView.ListItem(Hot)", fill("253 233 224", rgb(OR)));
    sec("TreeView.TreeItem", {{"BgType", "None"}, {"TextColor", "34 34 34"}}); sec("TreeView.TreeItem(Selected)", fill(rgb(OR), rgb(OR), {{"TextColor", "255 255 255"}}));
    sec("Toolbar.Button", fill(rgb(GR), rgb(GR), {{"TextColor", "34 34 34"}})); sec("Toolbar.Button(Hot)", {{"FillColor", "253 233 224"}, {"BorderColor", rgb(OR)}}); sec("Toolbar.Button(Pressed)", {{"FillColor", rgb(OR)}, {"TextColor", "255 255 255"}});
    sec("Rebar.Band", fill(rgb(GR), rgb(GR))); sec("Rebar.Gripper", fill("200 197 193", "200 197 193"));
    sec("Status.Pane", fill("240 239 238", rgb(BD), {{"TextColor", "34 34 34"}}));
    sec("ExplorerBar.HeaderBackground", fill(rgb(OR), rgb(OR), {{"TextColor", "255 255 255"}})); sec("ExplorerBar.NormalGroupBackground", fill("255 255 255", rgb(BD)));
    sec("ExplorerBar.NormalGroupHead", fill("119 33 111", "119 33 111", {{"TextColor", "255 255 255"}}));
    sec("Menu.BarBackground", fill("255 255 255", "255 255 255")); sec("Menu.BarItem", {{"BgType", "None"}, {"TextColor", "34 34 34"}}); sec("Menu.BarItem(Hot)", fill(rgb(OR), rgb(OR), {{"TextColor", "255 255 255"}}));
    sec("Menu.PopupBackground", fill("255 255 255", rgb(BD))); sec("Menu.PopupItem", {{"BgType", "None"}, {"TextColor", "34 34 34"}}); sec("Menu.PopupItem(Hot)", fill(rgb(OR), rgb(OR), {{"TextColor", "255 255 255"}})); sec("Menu.PopupItem(Disabled)", {{"TextColor", "146 149 149"}});
    sec("Menu.PopupGutter", fill("240 239 238", "240 239 238"));
    sec("Tooltip.Standard", fill("51 51 51", "51 51 51", {{"TextColor", "255 255 255"}}));
    sec("Tooltip.Balloon", fill("51 51 51", "51 51 51", {{"BorderType", "RoundRect"}, {"RoundCornerWidth", "8"}, {"RoundCornerHeight", "8"}, {"TextColor", "255 255 255"}}));
    sec("TaskBar.BackgroundBottom", fill(rgb(AU), "94 39 80", {{"TextColor", "255 255 255"}})); sec("TaskBand.GroupCount", {{"TextColor", "255 255 255"}});
    sec("TaskBand.FlashButton", fill("119 33 111", "94 39 80", {{"TextColor", "255 255 255"}}));
    sec("TrayNotify.Background", fill("62 0 42", "62 0 42")); sec("Clock.Time", {{"BgType", "None"}, {"TextColor", "255 255 255"}});
    sec("StartPanel.UserPane", fill(rgb(OR), rgb(OR), {{"TextColor", "255 255 255"}})); sec("StartPanel.ProgList", fill("255 255 255", "255 255 255", {{"TextColor", "34 34 34"}}));
    sec("StartPanel.PlacesList", fill("240 239 238", "240 239 238", {{"TextColor", "34 34 34"}})); sec("StartPanel.Logoff", fill(rgb(AU), rgb(AU), {{"TextColor", "255 255 255"}}));
    auto mkres = [](Key type, const char* name, Bytes d) { Resource r; r.type = type; r.name = Key::S(name); r.lang = 1033; r.data = std::move(d); return r; };
    std::vector<Resource> res;
    res.push_back(mkres(Key::S("TEXTFILE"), "NORMALCOLOR_INI", encodeText(ini, Enc::Ansi)));
    res.push_back(mkres(Key::S("TEXTFILE"), "THEMES_INI", encodeText("[ColorSchemes]\r\nNormalColor = Ubuntu\r\n", Enc::Ansi)));
    res.push_back(mkres(Key::S("IMAGE"), "NORMALCOLOR_CAPTION_BMP", encodeBmp(cap.px.data(), cap.w, cap.h, true)));
    res.push_back(mkres(Key::S("IMAGE"), "NORMALCOLOR_BUTTON_BMP", encodeBmp(btn.px.data(), btn.w, btn.h, true)));
    res.push_back(mkres(Key::I(2), "NORMALCOLOR_CLOSEBUTTON_BMP", encodeBmp(close.px.data(), close.w, close.h, false)));
    return packPE(res);
}
} // namespace xp
