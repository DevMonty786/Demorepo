#include "../src/xpcore.hpp"
#include "../src/hexgrid.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
using namespace xp;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(int argc, char**) {
    Bytes s = buildSample();
    Theme t = loadXP(s);
    CHECK(t.files.size() == 2); CHECK(t.images.size() == 3);
    IniFile* ini = nullptr; for (auto& f : t.files) if (t.resources[f.resIndex].name.str == "NORMALCOLOR_INI") ini = &f;
    CHECK(ini);
    CHECK(ini->find("Button.PushButton") != nullptr);
    const Line* p = ini->prop("Window.Caption", "ImageFile"); CHECK(p && p->value == "caption.bmp");
    const Resource* im = findImage(t, "button.bmp", t.resources[ini->resIndex]);
    CHECK(im && im->name.str == "NORMALCOLOR_BUTTON_BMP");
    const Resource* cb = findImage(t, "closebutton.bmp", t.resources[ini->resIndex]);
    CHECK(cb && cb->name.str == "NORMALCOLOR_CLOSEBUTTON_BMP");
    Image d = decodeBmp(im->data); CHECK(d.w == 24 && d.h == 120 && d.bpp == 32);
    Image d2 = decodeBmp(cb->data); CHECK(d2.w == 21 && d2.h == 105 && d2.headerless);
    CHECK(d.rgba[0] == 255 && d.rgba[1] == 0 && d.rgba[2] == 255);  // magenta corner key colour

    // edit + roundtrip
    ini->setProp("Button.PushButton", "TextColor", "1 2 3");
    ini->setProp("Brand.New", "FillColor", "9 9 9");
    ini->removeProp("Window", "TextColor");
    Bytes out = saveXP(t);
    Theme t2 = loadXP(out);
    IniFile* i2 = nullptr; for (auto& f : t2.files) if (t2.resources[f.resIndex].name.str == "NORMALCOLOR_INI") i2 = &f;
    CHECK(i2->prop("Button.PushButton", "TextColor")->value == "1 2 3");
    CHECK(i2->prop("Brand.New", "FillColor")->value == "9 9 9");
    CHECK(i2->prop("Window", "TextColor") == nullptr);
    CHECK(i2->find("Window.Caption") != nullptr);
    // other resources untouched
    CHECK(t2.resources.size() == t.resources.size());

    // untouched save is byte-stable for resource payloads
    Theme t3 = loadXP(s); Bytes o3 = saveXP(t3); Theme t4 = loadXP(o3);
    bool same = true; for (size_t i = 0; i < t3.resources.size(); i++) { bool f = false; for (auto& r : t4.resources) if (r.name == t3.resources[i].name && r.type == t3.resources[i].type && r.data == t3.resources[i].data) f = true; same &= f; }
    CHECK(same);

    // replace image with a much bigger one -> .rsrc grows past .reloc (section shifting path)
    Theme t5 = loadXP(s); std::vector<uint8_t> big(256 * 2048 * 4, 200);
    size_t bi = t5.images[0]; t5.resources[bi].data = encodeBmp(big.data(), 256, 2048, true);
    Bytes o5 = saveXP(t5); Theme t6 = loadXP(o5);
    PEInfo pi = parsePE(o5); CHECK(pi.sections.size() == 2); CHECK(pi.sections[1].va >= pi.sections[0].va + pi.sections[0].vsize);
    Image d6 = decodeBmp(t6.resources[t6.images[0]].data); CHECK(d6.w == 256 && d6.h == 2048);
    // checksum stored equals recomputed
    CHECK(u32(o5, pi.opt + 64) == peChecksum(o5, pi.opt + 64));

    // INI text editing + encodings
    Enc e; std::string txt = decodeText(encodeText("[A]\r\nx = caf\xc3\xa9\r\n", Enc::Ansi), e); CHECK(e == Enc::Ansi && txt.find("caf\xc3\xa9") != std::string::npos);
    IniFile f; f.setText("; c\r\n[Sec One]\r\nKey=1 ; note\r\n\r\n[B]\r\nz=2\r\n"); CHECK(f.prop("sec one", "key")->value == "1");
    f.setProp("Sec One", "New", "5"); CHECK(f.prop("Sec One", "New")->value == "5");
    f.removeSection("Sec One"); CHECK(!f.find("Sec One") && f.find("B"));

    // garbage input never crashes
    for (int n = 0; n < 200; n++) { Bytes g = s; for (int k = 0; k < 8; k++) g[rand() % g.size()] = rand(); try { Theme x = loadXP(g); saveXP(x); } catch (const Error&) {} catch (const std::out_of_range&) {} }
    try { loadXP(Bytes(10, 0)); CHECK(false); } catch (const Error&) {}

    // colours
    int c[3]; CHECK(parseColor("12, 34 ,56", c) && c[0]==12 && c[1]==34 && c[2]==56); CHECK(!parseColor("1 2", c)); CHECK(!parseColor("1 2 300", c)); CHECK(!parseColor("Tahoma, 8", c));
    CHECK(formatColor(1,2,3,"9, 9, 9") == "1, 2, 3" && formatColor(1,2,3,"9 9 9") == "1 2 3");
    CHECK(isColorProp("FillColor","1 2 3") && !isColorProp("SizingMargins","1, 2, 3"));
    { int r=233,g=84,b=32; double h,sa,l; rgb2hsl(r,g,b,h,sa,l); int r2,g2,b2; hsl2rgb(h,sa,l,r2,g2,b2); CHECK(std::abs(r-r2)<=1&&std::abs(g-g2)<=1&&std::abs(b-b2)<=1); }
    { Theme tc = loadXP(s); Tint ti; ti.hue = 120; size_t n = recolorTheme(tc, ti, true); CHECK(n > 50);
      IniFile* f0 = nullptr; for (auto& f : tc.files) if (f.find("Window.Caption")) f0 = &f;
      int a[3]; parseColor(f0->prop("SysMetrics","ActiveCaption")->value, a); CHECK(a[1] > a[0] && a[1] > a[2]);   // orange -> green
      Bytes o = saveXP(tc); Theme t7 = loadXP(o); Image im7 = decodeBmp(t7.resources[t7.images[0]].data); CHECK(im7.rgba[0]==255 && im7.rgba[1]==0 && im7.rgba[2]==255); }
    { HexGrid g; g.size = 14; g.ox = 100; g.oy = 100; g.value = 1; g.build(); CHECK(g.cells.size() == 127);
      const HexCell* c0 = g.hit(100, 100); CHECK(c0 && c0->q == 0 && c0->r == 0 && c0->rgb[0] == 255 && c0->rgb[1] == 255 && c0->rgb[2] == 255);
      for (auto& c : g.cells) { const HexCell* h = g.hit(c.cx, c.cy); CHECK(h && h->q == c.q && h->r == c.r); }
      CHECK(g.hit(5000, 5000) == nullptr);
      const HexCell* red = g.hit(100 + 14 * 1.7320508 * 6, 100); CHECK(red && red->rgb[0] == 255 && red->rgb[1] == 0 && red->rgb[2] == 0);
      g.value = 0.5; g.build(); CHECK(g.hit(100, 100)->rgb[0] == 128); }
    { Theme tr = loadXP(s); int from[3] = {233, 84, 32}, to[3] = {10, 20, 30}; size_t n = replaceColor(tr, from, to, true); CHECK(n > 5);
      IniFile* f0 = nullptr; for (auto& f : tr.files) if (f.find("Window.Caption")) f0 = &f;
      CHECK(f0->prop("SysMetrics", "ActiveCaption")->value == "10 20 30"); CHECK(f0->prop("SysMetrics", "InactiveCaption")->value == "190 190 190"); }
    if (argc > 1) { std::ofstream("sample.msstyles", std::ios::binary).write((const char*)s.data(), s.size()); }
    printf(fails ? "%d FAILED\n" : "ALL TESTS PASSED\n", fails); return fails ? 1 : 0;
}
