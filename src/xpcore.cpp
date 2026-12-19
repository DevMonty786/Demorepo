#include "xpcore.hpp"
#include <deque>
#include <cmath>
#include <cstdio>

namespace xp {

// ============================================================ PE
PEInfo parsePE(const Bytes& buf) {
    if (buf.size() < 0x100 || u16(buf, 0) != 0x5a4d) throw Error("This is not a .msstyles file (no MZ header).");
    PEInfo in; in.pe = u32(buf, 0x3c);
    if (in.pe + 24 > buf.size() || u32(buf, in.pe) != 0x4550) throw Error("This is not a .msstyles file (no PE header).");
    in.nsec = u16(buf, in.pe + 6);
    uint32_t optSize = u16(buf, in.pe + 20); in.opt = in.pe + 24;
    uint16_t magic = u16(buf, in.opt);
    in.dd = in.opt + (magic == 0x20b ? 112 : 96);
    in.sectionAlign = u32(buf, in.opt + 32); in.fileAlign = u32(buf, in.opt + 36);
    if (in.sectionAlign == 0 || in.fileAlign == 0) throw Error("Damaged PE header.");
    if (in.nsec > 96) throw Error("Damaged PE header (too many sections).");
    size_t tab = in.opt + optSize;
    for (uint32_t i = 0; i < in.nsec; i++) {
        size_t h = tab + (size_t)i * 40; Section s; s.hdr = h;
        for (int k = 0; k < 8; k++) { char c = (char)buf.at(h + k); if (c) s.name += c; }
        s.vsize = u32(buf, h + 8); s.va = u32(buf, h + 12); s.rsize = u32(buf, h + 16); s.raw = u32(buf, h + 20);
        in.sections.push_back(s);
    }
    in.rsrcRva = u32(buf, in.dd + 16);
    if (!in.rsrcRva) throw Error("The file has no resource section.");
    return in;
}
static size_t rvaToOff(const PEInfo& in, uint32_t rva) {
    for (auto& s : in.sections) if (rva >= s.va && rva < s.va + std::max(s.vsize, s.rsize)) return (size_t)rva - s.va + s.raw;
    throw Error("Damaged file: address outside every section.");
}
static std::string utf8FromU16(uint32_t cp) {
    std::string o;
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xc0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { o += (char)(0xe0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
    else { o += (char)(0xf0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 63)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
    return o;
}
static std::string fromUtf16(const Bytes& b, size_t o, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; i++) {
        uint32_t c = u16(b, o + i * 2);
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < n) { uint32_t d = u16(b, o + (i + 1) * 2); if (d >= 0xdc00 && d < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00); i++; } }
        s += utf8FromU16(c);
    }
    return s;
}
static Bytes toUtf16(const std::string& s) {
    Bytes o;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i]; uint32_t cp; int n;
        if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; } else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else if ((c >> 3) == 30) { cp = c & 7; n = 4; } else { cp = 0xfffd; n = 1; }
        for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 63);
        i += n;
        if (cp >= 0x10000) { cp -= 0x10000; uint32_t a = 0xd800 + (cp >> 10), b = 0xdc00 + (cp & 1023); o.push_back(a & 255); o.push_back(a >> 8); o.push_back(b & 255); o.push_back(b >> 8); }
        else { o.push_back(cp & 255); o.push_back(cp >> 8); }
    }
    return o;
}

std::vector<Resource> readResources(const Bytes& buf, const PEInfo& info) {
    size_t base = rvaToOff(info, info.rsrcRva); std::vector<Resource> out;
    auto nameOf = [&](uint32_t v) -> Key {
        if (v & 0x80000000u) { size_t o = base + (v & 0x7fffffffu); return Key::S(fromUtf16(buf, o + 2, u16(buf, o))); }
        return Key::I(v);
    };
    struct W { const Bytes& buf; const PEInfo& info; size_t base; std::vector<Resource>& out; decltype(nameOf)& nameFn;
        void walk(size_t off, std::vector<Key> path) {
            if (path.size() > 2) throw Error("Damaged resource tree.");
            size_t n = (size_t)u16(buf, base + off + 12) + u16(buf, base + off + 14);
            for (size_t i = 0; i < n; i++) {
                size_t e = base + off + 16 + i * 8; Key id = nameFn(u32(buf, e)); uint32_t ptr = u32(buf, e + 4);
                auto p2 = path; p2.push_back(id);
                if (ptr & 0x80000000u) walk(ptr & 0x7fffffffu, p2);
                else {
                    if (path.size() != 2) throw Error("Damaged resource tree.");
                    size_t d = base + ptr; size_t o = rvaToOff(info, u32(buf, d)); uint32_t len = u32(buf, d + 4);
                    if (o + len > buf.size()) throw Error("Damaged file: resource data past end of file.");
                    Resource r; r.type = path[0]; r.name = path[1]; r.lang = id.id; r.codepage = u32(buf, d + 8);
                    r.data.assign(buf.begin() + o, buf.begin() + o + len); out.push_back(std::move(r));
                }
            }
        } } w{buf, info, base, out, nameOf};
    w.walk(0, {});
    return out;
}

namespace {
struct Leaf { const Resource* res; uint32_t off = 0, dataOff = 0; };
struct Node;
struct Entry { Key key; Node* child = nullptr; Leaf* leaf = nullptr; uint32_t strOff = 0; };
struct Node { std::vector<Entry> entries; uint32_t off = 0; };
}
Bytes buildRsrc(const std::vector<Resource>& resources, uint32_t rva) {
    // group: type -> name -> lang
    std::map<Key, std::map<Key, std::map<uint32_t, const Resource*>>> root;
    for (auto& r : resources) root[r.type][r.name][r.lang] = &r;
    std::deque<Node> nodes; std::deque<Leaf> leaves; std::vector<Node*> dirs; std::vector<Entry*> strings; std::vector<Leaf*> leafList;
    auto mk = [&]() -> Node* { nodes.emplace_back(); dirs.push_back(&nodes.back()); return &nodes.back(); };
    Node* rootN = mk();
    for (auto& [tk, names] : root) {
        rootN->entries.push_back({tk}); Entry& te = rootN->entries.back();
        te.child = mk();
        for (auto& [nk, langs] : names) {
            te.child->entries.push_back({nk}); Entry& ne = te.child->entries.back();
            ne.child = mk();
            for (auto& [lang, res] : langs) {
                leaves.push_back({res}); Leaf* l = &leaves.back(); leafList.push_back(l);
                ne.child->entries.push_back({Key::I(lang)}); ne.child->entries.back().leaf = l;
            }
        }
    }
    // dirs vector holds stable pointers (deque). Entries vectors may have reallocated while building, so
    // collect string entries only after building is complete.
    for (Node* d : dirs) for (auto& e : d->entries) if (e.key.isStr) strings.push_back(&e);
    uint32_t off = 0;
    for (Node* d : dirs) { d->off = off; off += 16 + (uint32_t)d->entries.size() * 8; }
    for (Leaf* l : leafList) { l->off = off; off += 16; }
    for (Entry* s : strings) { s->strOff = off; off += 2 + (uint32_t)toUtf16(s->key.str).size(); }
    off = align(off, 8);
    for (Leaf* l : leafList) { l->dataOff = off; off = align(off + (uint32_t)l->res->data.size(), 8); }
    Bytes out(off, 0);
    for (Node* d : dirs) {
        uint32_t named = 0; for (auto& e : d->entries) if (e.key.isStr) named++;
        w16(out, d->off + 12, named); w16(out, d->off + 14, (uint32_t)d->entries.size() - named);
        for (size_t i = 0; i < d->entries.size(); i++) {
            auto& e = d->entries[i]; size_t p = d->off + 16 + i * 8;
            w32(out, p, e.key.isStr ? (e.strOff | 0x80000000u) : e.key.id);
            w32(out, p + 4, e.child ? (e.child->off | 0x80000000u) : e.leaf->off);
        }
    }
    for (Leaf* l : leafList) {
        w32(out, l->off, rva + l->dataOff); w32(out, l->off + 4, (uint32_t)l->res->data.size()); w32(out, l->off + 8, l->res->codepage);
        std::copy(l->res->data.begin(), l->res->data.end(), out.begin() + l->dataOff);
    }
    for (Entry* s : strings) {
        Bytes u = toUtf16(s->key.str); w16(out, s->strOff, (uint32_t)u.size() / 2);
        std::copy(u.begin(), u.end(), out.begin() + s->strOff + 2);
    }
    return out;
}

uint32_t peChecksum(const Bytes& b, size_t csOff) {
    uint32_t sum = 0;
    for (size_t i = 0; i < b.size(); i += 2) {
        if (i == csOff || i == csOff + 2) continue;
        sum += b[i] | ((i + 1 < b.size() ? b[i + 1] : 0) << 8);
        sum = (sum & 0xffff) + (sum >> 16);
    }
    return ((sum & 0xffff) + (sum >> 16)) + (uint32_t)b.size();
}

Bytes writePE(const Bytes& orig, const std::vector<Resource>& res) {
    PEInfo info = parsePE(orig);
    std::vector<size_t> byVa(info.sections.size()); for (size_t i = 0; i < byVa.size(); i++) byVa[i] = i;
    std::sort(byVa.begin(), byVa.end(), [&](size_t a, size_t b) { return info.sections[a].va < info.sections[b].va; });
    long idx = -1; for (size_t i = 0; i < byVa.size(); i++) if (info.sections[byVa[i]].va == info.rsrcRva) idx = (long)i;
    if (idx < 0) throw Error("Unsupported layout: resources do not start a section.");
    size_t rsI = byVa[idx]; const Section rs = info.sections[rsI];
    Bytes data = buildRsrc(res, rs.va);
    uint64_t nextVa = (size_t)(idx + 1) < byVa.size() ? info.sections[byVa[idx + 1]].va : ~0ull;
    uint64_t need = align(rs.va + (uint32_t)data.size(), info.sectionAlign);
    uint32_t delta = need > nextVa ? (uint32_t)(need - nextVa) : 0;
    std::vector<size_t> rawOrder; for (size_t i = 0; i < info.sections.size(); i++) if (info.sections[i].rsize) rawOrder.push_back(i);
    if (rawOrder.empty()) throw Error("Unsupported layout: no raw sections.");
    std::sort(rawOrder.begin(), rawOrder.end(), [&](size_t a, size_t b) { return info.sections[a].raw < info.sections[b].raw; });
    size_t firstRaw = info.sections[rawOrder[0]].raw, endRaw = 0;
    for (size_t i : rawOrder) endRaw = std::max<size_t>(endRaw, (size_t)info.sections[i].raw + info.sections[i].rsize);
    if (endRaw > orig.size()) throw Error("Damaged file: section past end of file.");
    uint32_t certOff = u32(orig, info.dd + 32), certSize = u32(orig, info.dd + 36);
    Bytes overlay(orig.begin() + endRaw, orig.end());
    if (certOff && certSize && certOff >= endRaw && (size_t)certOff + certSize <= orig.size()) {
        overlay.assign(orig.begin() + endRaw, orig.begin() + certOff);
        overlay.insert(overlay.end(), orig.begin() + certOff + certSize, orig.end());
    }
    Bytes out(orig.begin(), orig.begin() + firstRaw);
    struct P { size_t raw, rsize; }; std::map<size_t, P> placed; size_t raw = firstRaw;
    for (size_t i : rawOrder) {
        const Section& s = info.sections[i];
        Bytes body = (i == rsI) ? data : Bytes(orig.begin() + s.raw, orig.begin() + s.raw + s.rsize);
        size_t rsz = align((uint32_t)body.size(), info.fileAlign); body.resize(rsz, 0);
        placed[i] = {raw, rsz}; out.insert(out.end(), body.begin(), body.end()); raw += rsz;
    }
    out.insert(out.end(), overlay.begin(), overlay.end());
    uint32_t imageEnd = 0;
    for (size_t i = 0; i < info.sections.size(); i++) {
        const Section& s = info.sections[i]; auto it = placed.find(i);
        uint32_t va = s.va > rs.va ? s.va + delta : s.va, vsize = i == rsI ? (uint32_t)data.size() : s.vsize;
        w32(out, s.hdr + 8, vsize); w32(out, s.hdr + 12, va);
        if (it != placed.end()) { w32(out, s.hdr + 16, (uint32_t)it->second.rsize); w32(out, s.hdr + 20, (uint32_t)it->second.raw); }
        imageEnd = std::max(imageEnd, va + std::max(vsize, it != placed.end() ? (uint32_t)it->second.rsize : 0u));
    }
    w32(out, info.opt + 56, align(imageEnd, info.sectionAlign));
    w32(out, info.dd + 20, (uint32_t)data.size());
    w32(out, info.dd + 32, 0); w32(out, info.dd + 36, 0);
    if (delta) for (int i = 0; i < 16; i++) {
        if (i == 2 || i == 4) continue;
        uint32_t va = u32(out, info.dd + i * 8);
        if (va > rs.va) w32(out, info.dd + i * 8, va + delta);
    }
    w32(out, info.opt + 64, 0);
    w32(out, info.opt + 64, peChecksum(out, info.opt + 64));
    return out;
}

// ============================================================ text
static const uint16_t CP1252_HI[32] = {0x20AC,0x81,0x201A,0x0192,0x201E,0x2026,0x2020,0x2021,0x02C6,0x2030,0x0160,0x2039,0x0152,0x8D,0x017D,0x8F,
                                       0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x02DC,0x2122,0x0161,0x203A,0x0153,0x9D,0x017E,0x0178};
std::string decodeText(const Bytes& b, Enc& enc) {
    if (b.size() >= 2 && b[0] == 0xff && b[1] == 0xfe) { enc = Enc::Utf16; return fromUtf16(b, 2, (b.size() - 2) / 2); }
    if (b.size() >= 3 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf) { enc = Enc::Utf8; return std::string(b.begin() + 3, b.end()); }
    enc = Enc::Ansi; size_t n = b.size(); while (n && b[n - 1] == 0) n--;
    std::string s;
    for (size_t i = 0; i < n; i++) { uint8_t c = b[i]; s += c < 0x80 ? std::string(1, (char)c) : utf8FromU16(c >= 0xa0 ? c : CP1252_HI[c - 0x80]); }
    return s;
}
Bytes encodeText(const std::string& s, Enc enc) {
    Bytes out;
    if (enc == Enc::Utf16) { out = {0xff, 0xfe}; Bytes u = toUtf16(s); out.insert(out.end(), u.begin(), u.end()); return out; }
    if (enc == Enc::Utf8) { out = {0xef, 0xbb, 0xbf}; out.insert(out.end(), s.begin(), s.end()); return out; }
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i]; uint32_t cp; int n;
        if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; } else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else if ((c >> 3) == 30) { cp = c & 7; n = 4; } else { cp = '?'; n = 1; }
        for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 63);
        i += n; uint8_t o = '?';
        if (cp < 0x80 || (cp >= 0xa0 && cp <= 0xff)) o = (uint8_t)cp;
        else for (int k = 0; k < 32; k++) if (CP1252_HI[k] == cp) { o = (uint8_t)(0x80 + k); break; }
        out.push_back(o);
    }
    return out;
}

// ============================================================ INI
static std::string trim(const std::string& s) { size_t a = 0, b = s.size(); while (a < b && isspace((unsigned char)s[a])) a++; while (b > a && isspace((unsigned char)s[b - 1])) b--; return s.substr(a, b - a); }
std::string normKey(const std::string& s) { std::string o; for (char c : s) if (!isspace((unsigned char)c)) o += (char)tolower((unsigned char)c); return o; }
static std::string lower(const std::string& s) { std::string o = s; for (auto& c : o) c = (char)tolower((unsigned char)c); return o; }

void parseIni(const std::string& text, std::vector<Line>& out) {
    out.clear(); size_t i = 0, n = text.size();
    while (i <= n) {
        size_t j = i; while (j < n && text[j] != '\r' && text[j] != '\n') j++;
        std::string raw = text.substr(i, j - i);
        Line l; l.raw = raw; l.hasRaw = true; std::string t = trim(raw);
        size_t rb;
        if (!t.empty() && t[0] == '[' && (rb = t.find(']')) != std::string::npos) { l.t = 's'; l.name = trim(t.substr(1, rb - 1)); }
        else if (!t.empty() && t[0] != '=' && t[0] != ';' && t[0] != '#' && t[0] != '[' && t.find('=') != std::string::npos) {
            size_t eq = t.find('='); l.t = 'p'; l.key = trim(t.substr(0, eq)); std::string v = trim(t.substr(eq + 1));
            size_t sc = v.find(';'); if (sc != std::string::npos) { l.comment = trim(v.substr(sc)); v = v.substr(0, sc); }
            l.value = trim(v);
        }
        out.push_back(std::move(l));
        if (j >= n) break;
        if (text[j] == '\r' && j + 1 < n && text[j + 1] == '\n') j++;
        i = j + 1; if (i == n) { Line e; e.raw = ""; out.push_back(e); break; }
    }
}
static std::string lineText(const Line& l) {
    if (l.hasRaw) return l.raw;
    if (l.t == 's') return "[" + l.name + "]";
    return l.key + " = " + l.value + (l.comment.empty() ? "" : " " + l.comment);
}
void IniFile::index() {
    sections.clear(); long cur = -1;
    for (size_t i = 0; i < lines.size(); i++) {
        auto& l = lines[i];
        if (l.t == 's') { IniSection s; s.name = l.name; s.key = normKey(l.name); s.line = i; s.last = i; sections.push_back(s); cur = (long)sections.size() - 1; }
        else if (cur >= 0 && (!l.hasRaw || !trim(l.raw).empty())) sections[cur].last = i;
    }
}
const IniSection* IniFile::find(const std::string& sec) const { std::string k = normKey(sec); for (auto& s : sections) if (s.key == k) return &s; return nullptr; }
const Line* IniFile::prop(const std::string& sec, const std::string& key) const {
    const IniSection* s = find(sec); if (!s) return nullptr; std::string k = lower(key);
    size_t end = lines.size(); for (auto& o : sections) if (o.line > s->line) { end = std::min(end, o.line); }
    for (size_t i = s->line + 1; i < end; i++) if (lines[i].t == 'p' && lower(lines[i].key) == k) return &lines[i];
    return nullptr;
}
static Line mkSec(const std::string& n) { Line l; l.t = 's'; l.name = n; l.hasRaw = false; return l; }
static Line mkBlank() { Line l; l.t = 'o'; l.raw = ""; return l; }
static void trimBlank(std::vector<Line>& v) { while (!v.empty() && v.back().hasRaw && v.back().raw.empty() && v.back().t == 'o') v.pop_back(); }
void IniFile::setProp(const std::string& sec, const std::string& key, const std::string& value) {
    const IniSection* s = find(sec);
    if (!s) {
        trimBlank(lines); lines.push_back(mkBlank()); lines.push_back(mkSec(sec));
        Line p; p.t = 'p'; p.key = key; p.value = value; p.hasRaw = false; lines.push_back(p); lines.push_back(mkBlank());
    } else {
        const Line* e = prop(sec, key);
        if (e) { Line* m = const_cast<Line*>(e); m->value = value; m->hasRaw = false; }
        else { Line p; p.t = 'p'; p.key = key; p.value = value; p.hasRaw = false; lines.insert(lines.begin() + s->last + 1, p); }
    }
    index();
}
void IniFile::removeProp(const std::string& sec, const std::string& key) {
    const Line* e = prop(sec, key); if (!e) return; lines.erase(lines.begin() + (e - &lines[0])); index();
}
void IniFile::addSection(const std::string& name) {
    if (find(name)) return;
    trimBlank(lines); lines.push_back(mkBlank()); lines.push_back(mkSec(name)); lines.push_back(mkBlank()); index();
}
void IniFile::removeSection(const std::string& name) {
    const IniSection* s = find(name); if (!s) return; size_t from = s->line, to = lines.size();
    for (auto& o : sections) if (o.line > from) to = std::min(to, o.line);
    lines.erase(lines.begin() + from, lines.begin() + to); index();
}
std::string IniFile::text() const { std::string o; for (size_t i = 0; i < lines.size(); i++) { if (i) o += "\r\n"; o += lineText(lines[i]); } return o; }
void IniFile::setText(const std::string& t) { parseIni(t, lines); index(); }

// ============================================================ BMP
bool looksLikeImage(const Bytes& b) {
    if (b.size() < 20) return false;
    if (b[0] == 0x42 && b[1] == 0x4d) return true;
    if (b[0] == 0x89 && b[1] == 0x50) return true;
    uint32_t h = u32(b, 0); return h == 40 || h == 108 || h == 124;
}
Image decodeBmp(const Bytes& b) {
    if (b.size() < 40) throw Error("Image too small");
    if (b[0] == 0x89) throw Error("PNG preview is not supported");
    size_t off = (b[0] == 0x42 && b[1] == 0x4d) ? 14 : 0; uint32_t hs = u32(b, off);
    if (hs < 40) throw Error("Old BMP header");
    int w = i32(b, off + 4), hh = i32(b, off + 8), h = std::abs(hh), bpp = u16(b, off + 14); uint32_t comp = u32(b, off + 16);
    if (!w || !h || w < 0 || w > 16384 || h > 16384) throw Error("Bad size");
    if (comp != 0 && comp != 3) throw Error("Compressed BMP is not supported");
    if (bpp != 1 && bpp != 2 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) throw Error("Unsupported bit depth");
    uint32_t used = u32(b, off + 32), pal = bpp <= 8 ? (used ? used : (1u << bpp)) : 0; size_t palOff = off + hs;
    size_t data = off == 14 ? u32(b, 10) : palOff + (size_t)pal * 4 + (comp == 3 && hs == 40 ? 12 : 0);
    size_t stride = (((size_t)w * bpp + 31) >> 5) * 4;
    Image im; im.w = w; im.h = h; im.bpp = bpp; im.headerless = off == 0; im.rgba.assign((size_t)w * h * 4, 0);
    auto at = [&](size_t i) -> uint8_t { return i < b.size() ? b[i] : 0; };
    bool alpha = false;
    for (int y = 0; y < h; y++) {
        size_t row = data + (size_t)(hh > 0 ? h - 1 - y : y) * stride;
        for (int x = 0; x < w; x++) {
            size_t o = ((size_t)y * w + x) * 4; int r, g, bl, a = 255;
            if (bpp == 32) { size_t p = row + (size_t)x * 4; bl = at(p); g = at(p + 1); r = at(p + 2); a = at(p + 3); if (a) alpha = true; }
            else if (bpp == 24) { size_t p = row + (size_t)x * 3; bl = at(p); g = at(p + 1); r = at(p + 2); }
            else if (bpp == 16) { int v = at(row + x * 2) | (at(row + x * 2 + 1) << 8); r = ((v >> 10) & 31) * 255 / 31; g = ((v >> 5) & 31) * 255 / 31; bl = (v & 31) * 255 / 31; }
            else { int per = 8 / bpp; int byte = at(row + x / per); int sh = 8 - bpp * (x % per + 1); int idx = (byte >> sh) & ((1 << bpp) - 1); size_t p = palOff + (size_t)idx * 4; bl = at(p); g = at(p + 1); r = at(p + 2); }
            im.rgba[o] = (uint8_t)r; im.rgba[o + 1] = (uint8_t)g; im.rgba[o + 2] = (uint8_t)bl; im.rgba[o + 3] = (uint8_t)a;
        }
    }
    if (bpp == 32 && !alpha) for (size_t i = 3; i < im.rgba.size(); i += 4) im.rgba[i] = 255;
    return im;
}
Bytes encodeBmp(const uint8_t* rgba, int w, int h, bool fileHeader) {
    size_t px = (size_t)w * h * 4, hdr = fileHeader ? 14 : 0; Bytes out(hdr + 40 + px, 0);
    if (fileHeader) { out[0] = 0x42; out[1] = 0x4d; w32(out, 2, (uint32_t)out.size()); w32(out, 10, 54); }
    size_t o = hdr; w32(out, o, 40); w32(out, o + 4, w); w32(out, o + 8, h); w16(out, o + 12, 1); w16(out, o + 14, 32); w32(out, o + 20, (uint32_t)px);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t s = ((size_t)y * w + x) * 4, d = o + 40 + ((size_t)(h - 1 - y) * w + x) * 4;
        out[d] = rgba[s + 2]; out[d + 1] = rgba[s + 1]; out[d + 2] = rgba[s]; out[d + 3] = rgba[s + 3];
    }
    return out;
}

// ============================================================ theme
static bool isType(const Key& k, const char* n) { return k.isStr && k.upper() == n; }
Theme loadXP(const Bytes& buf) {
    PEInfo info = parsePE(buf); Theme t; t.original = buf; t.resources = readResources(buf, info);
    for (size_t i = 0; i < t.resources.size(); i++) {
        auto& r = t.resources[i];
        if (isType(r.type, "TEXTFILE")) { IniFile f; f.resIndex = i; std::string txt = decodeText(r.data, f.enc); parseIni(txt, f.lines); f.index(); t.files.push_back(std::move(f)); }
        else if (looksLikeImage(r.data)) t.images.push_back(i);
    }
    if (t.files.empty()) {
        for (auto& r : t.resources) if (isType(r.type, "CMAP")) throw Error("This is a Windows Vista or later style. This editor only supports Windows XP styles.");
        throw Error("No TEXTFILE resources found, so this is not a Windows XP visual style.");
    }
    return t;
}
void flushFile(Theme& t, size_t i) { auto& f = t.files[i]; t.resources[f.resIndex].data = encodeText(f.text(), f.enc); }
Bytes saveXP(Theme& t) { for (size_t i = 0; i < t.files.size(); i++) flushFile(t, i); return writePE(t.original, t.resources); }

static std::string fileKey(const std::string& s) {
    size_t p = s.find_last_of("\\/"); std::string b = p == std::string::npos ? s : s.substr(p + 1), o;
    for (char c : b) { c = (char)toupper((unsigned char)c); o += isalnum((unsigned char)c) ? c : '_'; } return o;
}
static bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }
const Resource* findImage(const Theme& t, const std::string& fileName, const Resource& iniRes, size_t* idxOut) {
    std::string k = fileKey(fileName), pre = iniRes.name.isStr ? iniRes.name.upper() : iniRes.name.text();
    if (endsWith(pre, "_INI")) pre.resize(pre.size() - 4); else if (endsWith(pre, "INI")) pre.resize(pre.size() - 3);
    const Resource* best = nullptr; int score = 0;
    for (size_t idx : t.images) {
        const Resource& r = t.resources[idx]; std::string n = r.name.isStr ? r.name.upper() : r.name.text(); int s = 0;
        if (n == k) s = 5; else if (endsWith(n, "_" + k)) s = 3; else if (endsWith(n, k)) s = 1;
        if (s && !pre.empty() && n.compare(0, pre.size() + 1, pre + "_") == 0) s += 2;
        if (s > score) { score = s; best = &r; if (idxOut) *idxOut = idx; }
    }
    return best;
}

} // namespace xp
