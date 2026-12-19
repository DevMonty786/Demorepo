// MsstyleEditorXP core: PE resource reader/writer, INI model, BMP codec.
// Pure standard C++17, no Windows API, so it is unit-tested on Linux and
// reused unchanged by the Win32 front end.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <stdexcept>
#include <algorithm>
#include <cstring>

namespace xp {

using Bytes = std::vector<uint8_t>;
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

inline uint16_t u16(const Bytes& b, size_t o) { if (o + 2 > b.size()) throw Error("Damaged file (read past end)."); return (uint16_t)(b[o] | (b[o + 1] << 8)); }
inline uint32_t u32(const Bytes& b, size_t o) { if (o + 4 > b.size()) throw Error("Damaged file (read past end)."); return (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) | ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24); }
inline int32_t i32(const Bytes& b, size_t o) { return (int32_t)u32(b, o); }
inline void w16(Bytes& b, size_t o, uint32_t v) { b.at(o) = v & 255; b.at(o + 1) = (v >> 8) & 255; }
inline void w32(Bytes& b, size_t o, uint32_t v) { w16(b, o, v & 0xffff); w16(b, o + 2, v >> 16); }
inline uint32_t align(uint32_t v, uint32_t a) { return (v + a - 1) / a * a; }

// ---------- resources ----------
struct Key {
    bool isStr = false; uint32_t id = 0; std::string str;
    static Key I(uint32_t i) { Key k; k.id = i; return k; }
    static Key S(const std::string& s) { Key k; k.isStr = true; k.str = s; return k; }
    std::string upper() const { std::string s = str; for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
    std::string text() const { return isStr ? str : std::to_string(id); }
    bool operator<(const Key& o) const {  // PE order: named entries first (case-insensitive), then ids
        if (isStr != o.isStr) return isStr;
        return isStr ? upper() < o.upper() : id < o.id;
    }
    bool operator==(const Key& o) const { return isStr == o.isStr && (isStr ? upper() == o.upper() : id == o.id); }
};
struct Resource { Key type, name; uint32_t lang = 1033, codepage = 0; Bytes data; };

struct Section { std::string name; uint32_t va = 0, vsize = 0, rsize = 0, raw = 0; size_t hdr = 0; };
struct PEInfo { size_t pe = 0, opt = 0, dd = 0; uint32_t nsec = 0, sectionAlign = 0x1000, fileAlign = 0x200, rsrcRva = 0; std::vector<Section> sections; };

PEInfo parsePE(const Bytes& buf);
std::vector<Resource> readResources(const Bytes& buf, const PEInfo& info);
Bytes buildRsrc(const std::vector<Resource>& res, uint32_t rva);
Bytes writePE(const Bytes& orig, const std::vector<Resource>& res);
uint32_t peChecksum(const Bytes& b, size_t csOff);

// ---------- text / INI ----------
enum class Enc { Ansi, Utf8, Utf16 };
struct Line { char t = 'o'; /* s=section p=prop o=other */ std::string name, key, value, comment, raw; bool hasRaw = true; };
struct IniSection { std::string name, key; size_t line = 0, last = 0; };

struct IniFile {
    size_t resIndex = 0;     // index in Theme::resources
    Enc enc = Enc::Ansi;
    std::vector<Line> lines;
    std::vector<IniSection> sections;
    void index();
    const IniSection* find(const std::string& sec) const;
    // returns pointer to the property line or nullptr
    const Line* prop(const std::string& sec, const std::string& key) const;
    void setProp(const std::string& sec, const std::string& key, const std::string& value);
    void removeProp(const std::string& sec, const std::string& key);
    void addSection(const std::string& name);
    void removeSection(const std::string& name);
    std::string text() const;
    void setText(const std::string& t);
};
std::string normKey(const std::string& s);                // lowercase, no spaces
std::string decodeText(const Bytes& b, Enc& enc);          // to UTF-8 internally
Bytes encodeText(const std::string& utf8, Enc enc);
void parseIni(const std::string& text, std::vector<Line>& out);

// ---------- BMP ----------
struct Image { int w = 0, h = 0, bpp = 0; std::vector<uint8_t> rgba; bool headerless = false; };
Image decodeBmp(const Bytes& b);                           // throws xp::Error
Bytes encodeBmp(const uint8_t* rgba, int w, int h, bool fileHeader);
bool looksLikeImage(const Bytes& b);

// ---------- theme ----------
struct Theme {
    Bytes original;
    std::vector<Resource> resources;
    std::vector<IniFile> files;          // TEXTFILE resources, parsed
    std::vector<size_t> images;          // indexes of image resources
};
Theme loadXP(const Bytes& buf);
Bytes saveXP(Theme& t);                  // flushes INI edits, rewrites the PE
void flushFile(Theme& t, size_t fileIdx);
const Resource* findImage(const Theme& t, const std::string& fileName, const Resource& iniRes, size_t* idxOut = nullptr);
Bytes buildSample();

// ---------- colours ----------
bool parseColor(const std::string& v, int rgb[3]);                       // "r g b" or "r, g, b"
std::string formatColor(int r, int g, int b, const std::string& like);   // keeps the comma style of `like`
bool isColorProp(const std::string& key, const std::string& value);
void rgb2hsl(int r, int g, int b, double& h, double& s, double& l);      // h 0..360, s/l 0..1
void hsl2rgb(double h, double s, double l, int& r, int& g, int& b);
struct Tint { double hue = 0, sat = 1, light = 1; };                     // hue shift in degrees, sat/light multipliers
void tintRGB(const Tint& t, int& r, int& g, int& b);
// Recolour every colour property of every INI file (and optionally every bitmap). Returns how many values changed.
size_t recolorTheme(Theme& t, const Tint& tint, bool images);

// Replace one exact RGB colour with another in all INI colour values (and, optionally, bitmap pixels).
size_t replaceColor(Theme& t, const int from[3], const int to[3], bool images);

} // namespace xp
