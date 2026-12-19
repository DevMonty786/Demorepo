/* peres.c - see peres.h.  SPDX-License-Identifier: MIT */
#include "peres.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ utils */
static void seterr(char *err, size_t n, const char *fmt, ...)
{
    va_list ap;
    if (!err || !n) return;
    va_start(ap, fmt);
    vsnprintf(err, n, fmt, ap);
    va_end(ap);
}
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p)
{ return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t align_up(uint32_t v, uint32_t a) { return a ? (uint32_t)(((uint64_t)v + a - 1) / a * a) : v; }

static size_t u16len(const uint16_t *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static uint16_t *u16dup(const uint16_t *s)
{
    size_t n; uint16_t *r;
    if (!s) return NULL;
    n = u16len(s);
    r = malloc((n + 1) * 2);
    if (r) memcpy(r, s, (n + 1) * 2);
    return r;
}
static uint16_t up16(uint16_t c) { return (c >= 'a' && c <= 'z') ? (uint16_t)(c - 32) : c; }

/* ------------------------------------------------------------- name utils */
PeName pe_name_id(uint32_t id) { PeName n; n.id = id; n.str = NULL; return n; }

int pe_name_eq(PeName a, PeName b)
{
    if (!a.str != !b.str) return 0;
    if (!a.str) return a.id == b.id;
    for (size_t i = 0;; i++) {
        if (up16(a.str[i]) != up16(b.str[i])) return 0;
        if (!a.str[i]) return 1;
    }
}

uint16_t *pe_utf16_from_ascii(const char *s)
{
    size_t n = strlen(s), i;
    uint16_t *r = malloc((n + 1) * 2);
    if (!r) return NULL;
    for (i = 0; i <= n; i++) r[i] = (unsigned char)s[i];
    return r;
}

void pe_name_to_ascii(PeName n, char *buf, size_t len)
{
    size_t i;
    if (!len) return;
    if (!n.str) { snprintf(buf, len, "%u", (unsigned)n.id); return; }
    for (i = 0; n.str[i] && i + 1 < len; i++) buf[i] = n.str[i] < 128 ? (char)n.str[i] : '?';
    buf[i] = 0;
}

/* -------------------------------------------------------------- set mgmt */
void pe_set_init(PeResSet *s) { memset(s, 0, sizeof *s); }

static void item_free(PeItem *it)
{
    free(it->type_str); free(it->name_str); free(it->data);
    memset(it, 0, sizeof *it);
}

void pe_set_free(PeResSet *s)
{
    for (size_t i = 0; i < s->count; i++) item_free(&s->items[i]);
    free(s->items);
    memset(s, 0, sizeof *s);
}

PeItem *pe_set_add(PeResSet *s, const PeItem *src)
{
    PeItem *d;
    if (s->count == s->cap) {
        size_t nc = s->cap ? s->cap * 2 : 64;
        PeItem *ni = realloc(s->items, nc * sizeof *ni);
        if (!ni) return NULL;
        s->items = ni; s->cap = nc;
    }
    d = &s->items[s->count];
    *d = *src;
    d->type_str = u16dup(src->type_str);
    d->name_str = u16dup(src->name_str);
    d->data = malloc(src->size ? src->size : 1);
    if ((src->type_str && !d->type_str) || (src->name_str && !d->name_str) || !d->data) {
        free(d->type_str); free(d->name_str); free(d->data);
        return NULL;
    }
    if (src->size) memcpy(d->data, src->data, src->size);
    s->count++;
    return d;
}

void pe_set_remove_at(PeResSet *s, size_t idx)
{
    if (idx >= s->count) return;
    item_free(&s->items[idx]);
    memmove(&s->items[idx], &s->items[idx + 1], (s->count - idx - 1) * sizeof(PeItem));
    s->count--;
}

static PeName item_name(const PeItem *it) { PeName n; n.id = it->name; n.str = it->name_str; return n; }

size_t pe_set_remove_name(PeResSet *s, uint32_t type, PeName name)
{
    size_t removed = 0;
    for (size_t i = 0; i < s->count;) {
        PeItem *it = &s->items[i];
        if (!it->type_str && it->type == type && pe_name_eq(item_name(it), name)) {
            pe_set_remove_at(s, i); removed++;
        } else i++;
    }
    return removed;
}

PeItem *pe_set_find(const PeResSet *s, uint32_t type, PeName name)
{
    PeItem *best = NULL;
    int best_rank = 99;
    for (size_t i = 0; i < s->count; i++) {
        PeItem *it = &s->items[i];
        int rank;
        if (it->type_str || it->type != type || !pe_name_eq(item_name(it), name)) continue;
        rank = it->lang == 0x409 ? 0 : it->lang == 0 ? 1 : 2;
        if (rank < best_rank) { best = it; best_rank = rank; }
    }
    return best;
}

uint32_t pe_set_next_id(const PeResSet *s, uint32_t type)
{
    uint32_t m = 0;
    for (size_t i = 0; i < s->count; i++)
        if (!s->items[i].type_str && s->items[i].type == type && !s->items[i].name_str && s->items[i].name > m)
            m = s->items[i].name;
    return m + 1;
}

/* ------------------------------------------------------------- PE parsing */
typedef struct {
    char     name[9];
    uint32_t vsize, va, rawsize, rawptr, chars;
} Sec;

typedef struct {
    const uint8_t *b; size_t n;
    uint32_t pe, coff, opt, sectab, ddoff, ndd;
    uint32_t falign, salign, size_headers, size_image;
    uint16_t nsec, optsize;
    int      is64;
    Sec      sec[96];
} Pe;

static int pe_parse(const uint8_t *b, size_t n, Pe *pe, char *err, size_t en)
{
    uint16_t magic;
    memset(pe, 0, sizeof *pe);
    pe->b = b; pe->n = n;
    if (n < 0x100 || b[0] != 'M' || b[1] != 'Z') { seterr(err, en, "not a PE file (no MZ header)"); return -1; }
    pe->pe = rd32(b + 0x3c);
    if (pe->pe > n || n - pe->pe < 24 || memcmp(b + pe->pe, "PE\0\0", 4)) { seterr(err, en, "not a PE file (no PE signature)"); return -1; }
    pe->coff = pe->pe + 4;
    pe->nsec = rd16(b + pe->coff + 2);
    pe->optsize = rd16(b + pe->coff + 16);
    pe->opt = pe->coff + 20;
    if (pe->opt + (size_t)pe->optsize > n || pe->optsize < 96) { seterr(err, en, "truncated optional header"); return -1; }
    magic = rd16(b + pe->opt);
    if (magic != 0x10b && magic != 0x20b) { seterr(err, en, "unknown optional header magic 0x%x", magic); return -1; }
    pe->is64 = magic == 0x20b;
    if (pe->optsize < (pe->is64 ? 112u : 96u)) { seterr(err, en, "optional header too small"); return -1; }
    pe->salign = rd32(b + pe->opt + 32);
    pe->falign = rd32(b + pe->opt + 36);
    pe->size_image = rd32(b + pe->opt + 56);
    pe->size_headers = rd32(b + pe->opt + 60);
    pe->ndd = rd32(b + pe->opt + (pe->is64 ? 108 : 92));
    pe->ddoff = pe->opt + (pe->is64 ? 112 : 96);
    if (pe->ndd > 16) pe->ndd = 16;
    if (pe->ddoff + pe->ndd * 8 > pe->opt + pe->optsize) pe->ndd = (pe->opt + pe->optsize - pe->ddoff) / 8;
    if (!pe->salign || !pe->falign || (pe->falign & (pe->falign - 1)) || (pe->salign & (pe->salign - 1))) {
        seterr(err, en, "invalid alignment values"); return -1;
    }
    if (!pe->nsec || pe->nsec > 96) { seterr(err, en, "bad section count %u", pe->nsec); return -1; }
    pe->sectab = pe->opt + pe->optsize;
    if (pe->sectab + 40u * pe->nsec > n || pe->size_headers > n) { seterr(err, en, "truncated section table"); return -1; }
    for (unsigned i = 0; i < pe->nsec; i++) {
        const uint8_t *h = b + pe->sectab + 40 * i;
        Sec *s = &pe->sec[i];
        memcpy(s->name, h, 8); s->name[8] = 0;
        s->vsize = rd32(h + 8); s->va = rd32(h + 12);
        s->rawsize = rd32(h + 16); s->rawptr = rd32(h + 20);
        s->chars = rd32(h + 36);
        if (s->rawsize && (s->rawptr > n || s->rawsize > n - s->rawptr)) {
            /* tolerate slightly overlong rawsize on the last section */
            if (s->rawptr <= n) s->rawsize = (uint32_t)(n - s->rawptr);
            else { seterr(err, en, "section %s outside file", s->name); return -1; }
        }
    }
    return 0;
}

static const uint8_t *rva_ptr(const Pe *pe, uint32_t rva, uint32_t len)
{
    for (unsigned i = 0; i < pe->nsec; i++) {
        const Sec *s = &pe->sec[i];
        if (s->rawsize && rva >= s->va && rva - s->va < s->rawsize) {
            uint32_t off = rva - s->va;
            if (len > s->rawsize - off) return NULL;
            return pe->b + s->rawptr + off;
        }
    }
    return NULL;
}

/* ----------------------------------------------------------- tree reading */
typedef struct { const Pe *pe; uint32_t base; PeResSet *out; char *err; size_t en; size_t total; } RCtx;

static uint16_t *read_str(RCtx *c, uint32_t off)
{
    const uint8_t *p = rva_ptr(c->pe, c->base + off, 2);
    uint32_t len; uint16_t *r;
    if (!p) return NULL;
    len = rd16(p);
    p = rva_ptr(c->pe, c->base + off + 2, len * 2);
    if (!p) return NULL;
    r = malloc((len + 1) * 2);
    if (!r) return NULL;
    for (uint32_t i = 0; i < len; i++) r[i] = rd16(p + 2 * i);
    r[len] = 0;
    return r;
}

static int read_dir(RCtx *c, uint32_t doff, int level, const PeItem *proto)
{
    const uint8_t *d = rva_ptr(c->pe, c->base + doff, 16), *e;
    unsigned total;
    if (!d) { seterr(c->err, c->en, "corrupt resource directory"); return -1; }
    total = rd16(d + 12) + rd16(d + 14);
    e = rva_ptr(c->pe, c->base + doff + 16, total * 8);
    if (!e) { seterr(c->err, c->en, "corrupt resource directory entries"); return -1; }
    for (unsigned i = 0; i < total; i++) {
        uint32_t name = rd32(e + 8 * i), off = rd32(e + 8 * i + 4);
        uint32_t id = 0; uint16_t *str = NULL;
        PeItem cur = *proto;
        int r;
        if (name & 0x80000000u) {
            str = read_str(c, name & 0x7fffffffu);
            if (!str) { seterr(c->err, c->en, "corrupt resource name"); return -1; }
        } else id = name;
        if (level == 0) { cur.type = id; cur.type_str = str; }
        else if (level == 1) { cur.name = id; cur.name_str = str; }
        else { cur.lang = id; free(str); str = NULL; }

        if (off & 0x80000000u) {
            if (level >= 2) { free(str); seterr(c->err, c->en, "resource tree too deep"); return -1; }
            r = read_dir(c, off & 0x7fffffffu, level + 1, &cur);
        } else {
            const uint8_t *de;
            uint32_t size;
            const uint8_t *data;
            if (level != 2) { free(str); seterr(c->err, c->en, "resource tree too shallow"); return -1; }
            de = rva_ptr(c->pe, c->base + off, 16);
            if (!de) { seterr(c->err, c->en, "corrupt resource data entry"); return -1; }
            size = rd32(de + 4);
            if (size > (64u << 20) || ++c->total > 200000) { seterr(c->err, c->en, "resource too large"); return -1; }
            data = size ? rva_ptr(c->pe, rd32(de), size) : (const uint8_t *)"";
            if (!data) { seterr(c->err, c->en, "resource data outside image"); return -1; }
            cur.size = size; cur.data = (uint8_t *)data; cur.codepage = rd32(de + 8);
            r = pe_set_add(c->out, &cur) ? 0 : -1;
            if (r) seterr(c->err, c->en, "out of memory");
        }
        free(str);
        if (r) return -1;
    }
    return 0;
}

int pe_read_resources(const uint8_t *file, size_t size, PeResSet *out, char *err, size_t errlen)
{
    Pe pe; RCtx c; PeItem proto;
    pe_set_init(out);
    if (pe_parse(file, size, &pe, err, errlen)) return -1;
    if (pe.ndd <= 2 || !rd32(file + pe.ddoff + 16)) return 0;       /* no resources */
    c.pe = &pe; c.base = rd32(file + pe.ddoff + 16); c.out = out; c.err = err; c.en = errlen; c.total = 0;
    memset(&proto, 0, sizeof proto);
    if (read_dir(&c, 0, 0, &proto)) { pe_set_free(out); return -1; }
    return 0;
}

/* ----------------------------------------------------------- tree writing */
typedef struct { uint8_t *p; size_t n, cap; int oom; } Buf;
typedef struct { size_t entry; const uint16_t *s; } PStr;
typedef struct { size_t de; const PeItem *it; } PData;
typedef struct { Buf b; PStr *strs; size_t ns, cs; PData *dat; size_t nd, cd; } WCtx;

static size_t b_alloc(Buf *b, size_t len, size_t al)
{
    size_t off = (b->n + al - 1) / al * al, need = off + len;
    if (b->oom) return 0;
    if (need > b->cap) {
        size_t nc = b->cap ? b->cap : 4096;
        uint8_t *np;
        while (nc < need) nc *= 2;
        np = realloc(b->p, nc);
        if (!np) { b->oom = 1; return 0; }
        b->p = np; b->cap = nc;
    }
    memset(b->p + b->n, 0, need - b->n);
    b->n = need;
    return off;
}

static int cmp_key(uint32_t ia, const uint16_t *sa, uint32_t ib, const uint16_t *sb)
{
    if (sa && !sb) return -1;
    if (!sa && sb) return 1;
    if (sa) {
        for (size_t i = 0;; i++) {
            uint16_t x = up16(sa[i]), y = up16(sb[i]);
            if (x != y) return x < y ? -1 : 1;
            if (!x) return 0;
        }
    }
    return ia < ib ? -1 : ia > ib ? 1 : 0;
}

static int cmp_item(const void *a, const void *b)
{
    const PeItem *x = *(PeItem *const *)a, *y = *(PeItem *const *)b;
    int r = cmp_key(x->type, x->type_str, y->type, y->type_str);
    if (r) return r;
    r = cmp_key(x->name, x->name_str, y->name, y->name_str);
    if (r) return r;
    return x->lang < y->lang ? -1 : x->lang > y->lang;
}

static int same_key(const PeItem *a, const PeItem *b, int level)
{
    if (level == 0) return !cmp_key(a->type, a->type_str, b->type, b->type_str);
    if (level == 1) return !cmp_key(a->name, a->name_str, b->name, b->name_str);
    return a->lang == b->lang;
}

static size_t write_dir(WCtx *w, const PeItem **it, size_t lo, size_t hi, int level)
{
    size_t ng = 0, nn = 0, i, j, k = 0, dir;
    for (i = lo; i < hi; i = j) {
        j = i + 1;
        while (j < hi && same_key(it[i], it[j], level)) j++;
        ng++;
        if ((level == 0 && it[i]->type_str) || (level == 1 && it[i]->name_str)) nn++;
    }
    dir = b_alloc(&w->b, 16 + 8 * ng, 4);
    if (w->b.oom) return 0;
    wr16(w->b.p + dir + 12, (uint32_t)nn);
    wr16(w->b.p + dir + 14, (uint32_t)(ng - nn));
    for (i = lo; i < hi; i = j, k++) {
        size_t eoff = dir + 16 + 8 * k;
        const PeItem *f = it[i];
        uint32_t id; const uint16_t *str;
        j = i + 1;
        while (j < hi && same_key(it[i], it[j], level)) j++;
        if (level < 2) {
            size_t child = write_dir(w, it, i, j, level + 1);
            if (w->b.oom) return 0;
            wr32(w->b.p + eoff + 4, 0x80000000u | (uint32_t)child);
        } else {
            size_t de = b_alloc(&w->b, 16, 4);
            if (w->b.oom) return 0;
            wr32(w->b.p + eoff + 4, (uint32_t)de);
            if (w->nd == w->cd) {
                size_t nc = w->cd ? w->cd * 2 : 256;
                PData *np = realloc(w->dat, nc * sizeof *np);
                if (!np) { w->b.oom = 1; return 0; }
                w->dat = np; w->cd = nc;
            }
            w->dat[w->nd].de = de; w->dat[w->nd].it = f; w->nd++;
        }
        if (level == 0) { id = f->type; str = f->type_str; }
        else if (level == 1) { id = f->name; str = f->name_str; }
        else { id = f->lang; str = NULL; }
        if (str) {
            if (w->ns == w->cs) {
                size_t nc = w->cs ? w->cs * 2 : 64;
                PStr *np = realloc(w->strs, nc * sizeof *np);
                if (!np) { w->b.oom = 1; return 0; }
                w->strs = np; w->cs = nc;
            }
            w->strs[w->ns].entry = eoff; w->strs[w->ns].s = str; w->ns++;
        } else wr32(w->b.p + eoff, id);
    }
    return dir;
}

/* Builds the raw .rsrc contents for a section placed at base_rva. */
static int build_rsrc(const PeResSet *rs, uint32_t base_rva, Buf *out, char *err, size_t en)
{
    WCtx w; const PeItem **idx; size_t n = 0;
    memset(&w, 0, sizeof w);
    idx = malloc((rs->count + 1) * sizeof *idx);
    if (!idx) { seterr(err, en, "out of memory"); return -1; }
    for (size_t i = 0; i < rs->count; i++) idx[n++] = &rs->items[i];
    qsort(idx, n, sizeof *idx, cmp_item);
    if (n) write_dir(&w, idx, 0, n, 0);
    else { size_t d = b_alloc(&w.b, 16, 4); (void)d; }
    for (size_t i = 0; i < w.ns && !w.b.oom; i++) {
        size_t len = u16len(w.strs[i].s), so = b_alloc(&w.b, len * 2 + 2, 2);
        if (w.b.oom) break;
        wr16(w.b.p + so, (uint32_t)len);
        for (size_t k = 0; k < len; k++) wr16(w.b.p + so + 2 + 2 * k, w.strs[i].s[k]);
        wr32(w.b.p + w.strs[i].entry, 0x80000000u | (uint32_t)so);
    }
    for (size_t i = 0; i < w.nd && !w.b.oom; i++) {
        const PeItem *it = w.dat[i].it;
        size_t d = b_alloc(&w.b, it->size, 4);
        if (w.b.oom) break;
        if (it->size) memcpy(w.b.p + d, it->data, it->size);
        wr32(w.b.p + w.dat[i].de, base_rva + (uint32_t)d);
        wr32(w.b.p + w.dat[i].de + 4, it->size);
        wr32(w.b.p + w.dat[i].de + 8, it->codepage);
    }
    free(idx); free(w.strs); free(w.dat);
    if (w.b.oom) { free(w.b.p); seterr(err, en, "out of memory"); return -1; }
    *out = w.b;
    return 0;
}

static uint32_t pe_checksum(const uint8_t *p, size_t n, size_t csum_off)
{
    uint64_t sum = 0;
    for (size_t i = 0; i < n; i += 2) {
        uint32_t w;
        if (i == csum_off || i == csum_off + 2) continue;
        w = (i + 1 < n) ? (uint32_t)(p[i] | (p[i + 1] << 8)) : p[i];
        sum += w;
    }
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return (uint32_t)sum + (uint32_t)n;
}

static int is_rsrc_name(const char *s) { return !strncmp(s, ".rsrc", 5); }

typedef struct { uint32_t va, rawsize, newptr; int valid; } NewSec;

static int newoff_of_rva(const NewSec *ns, size_t n, uint32_t rva, uint32_t *off)
{
    for (size_t i = 0; i < n; i++)
        if (ns[i].valid && ns[i].rawsize && rva >= ns[i].va && rva - ns[i].va < ns[i].rawsize) {
            *off = ns[i].newptr + (rva - ns[i].va); return 1;
        }
    return 0;
}

static int cmp_u32pair(const void *a, const void *b)
{
    const uint32_t *x = a, *y = b;
    return x[0] < y[0] ? -1 : x[0] > y[0];
}

int pe_write_resources(const uint8_t *file, size_t fsize, const PeResSet *rs,
                       uint8_t **out, size_t *outsize, char *err, size_t en)
{
    Pe pe; Buf blob; uint8_t *o = NULL;
    int old = -1;
    unsigned keep[96], nkeep = 0;
    uint32_t drva, orig_end, cur, va_end = 0, rva_new, rsz, rptr, total, symptr, new_symptr = 0, tail_len = 0, tail_off = 0;
    uint32_t newptr[96];
    NewSec ns[96];
    uint32_t order[96 * 2];   /* (rawptr, index) pairs */
    unsigned nord = 0;
    uint32_t table_end, limit;

    *out = NULL; *outsize = 0;
    if (pe_parse(file, fsize, &pe, err, en)) return -1;
    if (pe.ndd <= 2) { seterr(err, en, "PE has no data directory for resources"); return -1; }
    drva = rd32(file + pe.ddoff + 16);

    if (drva) {
        for (unsigned i = 0; i < pe.nsec; i++) {
            const Sec *s = &pe.sec[i];
            uint32_t span = s->vsize > s->rawsize ? s->vsize : s->rawsize;
            if (drva >= s->va && drva - s->va < span) { if (is_rsrc_name(s->name)) old = (int)i; break; }
        }
    }
    for (unsigned i = 0; i < pe.nsec; i++) if ((int)i != old) keep[nkeep++] = i;

    /* room for the section table? */
    limit = pe.size_headers;
    for (unsigned i = 0; i < pe.nsec; i++)
        if (pe.sec[i].rawsize && pe.sec[i].rawptr && pe.sec[i].rawptr < limit) limit = pe.sec[i].rawptr;
    table_end = pe.sectab + 40u * (nkeep + 1);
    if (table_end > limit) { seterr(err, en, "no room in PE headers for another section"); return -1; }

    /* compact layout of the remaining sections */
    orig_end = pe.size_headers;
    for (unsigned i = 0; i < pe.nsec; i++)
        if (pe.sec[i].rawsize && pe.sec[i].rawptr + pe.sec[i].rawsize > orig_end) orig_end = pe.sec[i].rawptr + pe.sec[i].rawsize;
    for (unsigned k = 0; k < nkeep; k++) {
        const Sec *s = &pe.sec[keep[k]];
        newptr[k] = s->rawptr;
        if (s->rawsize) { order[nord * 2] = s->rawptr; order[nord * 2 + 1] = k; nord++; }
        uint32_t span = s->vsize > s->rawsize ? s->vsize : s->rawsize;
        uint32_t e = s->va + align_up(span, pe.salign);
        if (e > va_end) va_end = e;
    }
    qsort(order, nord, 8, cmp_u32pair);
    cur = pe.size_headers;
    for (unsigned q = 0; q < nord; q++) {
        unsigned k = order[q * 2 + 1];
        cur = align_up(cur, pe.falign);
        newptr[k] = cur;
        cur += pe.sec[keep[k]].rawsize;
    }
    rva_new = align_up(va_end, pe.salign);
    if (build_rsrc(rs, rva_new, &blob, err, en)) return -1;
    rsz = align_up((uint32_t)blob.n, pe.falign);
    rptr = align_up(cur, pe.falign);
    total = rptr + rsz;

    symptr = rd32(file + pe.coff + 8);
    if (symptr && symptr >= orig_end && orig_end < fsize) {
        tail_len = (uint32_t)(fsize - orig_end); tail_off = total;
        new_symptr = tail_off + (symptr - orig_end);
        total += tail_len;
    }
    o = calloc(total ? total : 1, 1);
    if (!o) { free(blob.p); seterr(err, en, "out of memory"); return -1; }
    memcpy(o, file, pe.size_headers);
    for (unsigned k = 0; k < nkeep; k++) {
        const Sec *s = &pe.sec[keep[k]];
        uint8_t *h = o + pe.sectab + 40 * k;
        memcpy(h, file + pe.sectab + 40 * keep[k], 40);
        if (s->rawsize) { memcpy(o + newptr[k], file + s->rawptr, s->rawsize); wr32(h + 20, newptr[k]); }
        ns[k].va = s->va; ns[k].rawsize = s->rawsize; ns[k].newptr = newptr[k]; ns[k].valid = 1;
    }
    {   /* new .rsrc section header */
        uint8_t *h = o + pe.sectab + 40 * nkeep;
        memset(h, 0, 40);
        memcpy(h, ".rsrc", 5);
        wr32(h + 8, (uint32_t)blob.n); wr32(h + 12, rva_new);
        wr32(h + 16, rsz); wr32(h + 20, rptr);
        wr32(h + 36, 0x40000040u);
        memcpy(o + rptr, blob.p, blob.n);
    }
    /* zero stale section headers (when count shrank - cannot happen, but be safe) */
    for (unsigned i = nkeep + 1; i < pe.nsec; i++) memset(o + pe.sectab + 40 * i, 0, 40);
    wr16(o + pe.coff + 2, nkeep + 1);

    wr32(o + pe.opt + 56, align_up(rva_new + (uint32_t)blob.n, pe.salign));
    {   /* SizeOfInitializedData */
        uint64_t init = rsz;
        for (unsigned k = 0; k < nkeep; k++)
            if (pe.sec[keep[k]].chars & 0x40) init += align_up(pe.sec[keep[k]].rawsize, pe.falign);
        wr32(o + pe.opt + 8, (uint32_t)init);
    }
    wr32(o + pe.ddoff + 16, rva_new);
    wr32(o + pe.ddoff + 20, (uint32_t)blob.n);
    if (pe.ndd > 4) { wr32(o + pe.ddoff + 32, 0); wr32(o + pe.ddoff + 36, 0); }   /* signature is void now */
    if (tail_len) {
        memcpy(o + tail_off, file + orig_end, tail_len);
        wr32(o + pe.coff + 8, new_symptr);
    } else if (symptr) { wr32(o + pe.coff + 8, 0); wr32(o + pe.coff + 12, 0); }

    if (pe.ndd > 6) {   /* keep debug directory file pointers valid */
        uint32_t drv = rd32(o + pe.ddoff + 48), dsz = rd32(o + pe.ddoff + 52), dof;
        if (drv && newoff_of_rva(ns, nkeep, drv, &dof)) {
            for (uint32_t e = 0; e + 28 <= dsz && dof + e + 28 <= total; e += 28) {
                uint8_t *de = o + dof + e;
                uint32_t arva = rd32(de + 20), nof;
                if (arva && newoff_of_rva(ns, nkeep, arva, &nof)) wr32(de + 24, nof);
            }
        }
    }
    if (rd32(file + pe.opt + 64)) wr32(o + pe.opt + 64, pe_checksum(o, total, pe.opt + 64));

    free(blob.p);
    *out = o; *outsize = total;
    return 0;
}

/* ------------------------------------------------------- icon group edits */
int pe_group_entries(const PeResSet *s, const PeItem *grp, uint32_t leaf_type,
                     PeGroupEntry *out, int max)
{
    unsigned count;
    if (!grp || grp->size < 6 || rd16(grp->data + 2) < 1) return -1;
    count = rd16(grp->data + 4);
    if (grp->size < 6 + 14u * count) return -1;
    for (unsigned i = 0; i < count && (int)i < max; i++) {
        const uint8_t *e = grp->data + 6 + 14 * i;
        PeGroupEntry *o = &out[i];
        PeItem *leaf;
        o->width = e[0] ? e[0] : 256; o->height = e[1] ? e[1] : 256;
        o->bitcount = rd16(e + 6); o->bytes = rd32(e + 8); o->id = rd16(e + 12);
        if (leaf_type == PE_RT_CURSOR) { o->width = rd16(e); o->height = rd16(e + 2) / 2; o->bitcount = rd16(e + 6); }
        leaf = pe_set_find(s, leaf_type, pe_name_id(o->id));
        o->is_png = leaf_type == PE_RT_ICON && leaf && leaf->size > 8 && !memcmp(leaf->data, "\x89PNG", 4);
    }
    return (int)count < max ? (int)count : max;
}

static PeItem *add_leaf(PeResSet *dst, uint32_t type, uint32_t id, const PeItem *from, uint32_t lang)
{
    PeItem it = *from;
    it.type = type; it.type_str = NULL; it.name = id; it.name_str = NULL; it.lang = lang;
    return pe_set_add(dst, &it);
}

int pe_swap_group(PeResSet *dst, const PeResSet *src, uint32_t gtype, uint32_t ltype,
                  PeName dname, PeName sname, int strip_png, char *err, size_t en)
{
    PeItem *sg = pe_set_find(src, gtype, sname), *dg;
    uint32_t lang, cp;
    unsigned count, kept = 0;
    uint8_t *gd;
    PeItem ng;
    int use_strip = 0;

    if (!sg) return 1;
    if (sg->size < 6 || rd16(sg->data + 2) < 1) { seterr(err, en, "source group is malformed"); return -1; }
    count = rd16(sg->data + 4);
    if (!count || sg->size < 6 + 14u * count) { seterr(err, en, "source group is malformed"); return -1; }

    dg = pe_set_find(dst, gtype, dname);
    lang = dg ? dg->lang : sg->lang; cp = dg ? dg->codepage : sg->codepage;

    if (strip_png && ltype == PE_RT_ICON) {    /* only strip if something non-PNG remains */
        unsigned nonpng = 0;
        for (unsigned i = 0; i < count; i++) {
            PeItem *l = pe_set_find(src, ltype, pe_name_id(rd16(sg->data + 6 + 14 * i + 12)));
            if (l && !(l->size > 8 && !memcmp(l->data, "\x89PNG", 4))) nonpng++;
        }
        use_strip = nonpng > 0;
    }
    gd = malloc(6 + 14 * (size_t)count);
    if (!gd) { seterr(err, en, "out of memory"); return -1; }
    memcpy(gd, sg->data, 6);
    {   /* take a copy of everything we need before touching dst */
        PeResSet staged; pe_set_init(&staged);
        for (unsigned i = 0; i < count; i++) {
            const uint8_t *e = sg->data + 6 + 14 * i;
            PeItem *leaf = pe_set_find(src, ltype, pe_name_id(rd16(e + 12)));
            if (!leaf) continue;                               /* dangling entry */
            if (use_strip && leaf->size > 8 && !memcmp(leaf->data, "\x89PNG", 4)) continue;
            memcpy(gd + 6 + 14 * kept, e, 14);
            if (!pe_set_add(&staged, leaf)) { free(gd); pe_set_free(&staged); seterr(err, en, "out of memory"); return -1; }
            kept++;
        }
        if (!kept) { free(gd); pe_set_free(&staged); seterr(err, en, "source group has no usable images"); return -1; }
        pe_set_remove_name(dst, gtype, dname);
        wr16(gd + 4, kept);
        {
            uint32_t next = pe_set_next_id(dst, ltype);
            for (unsigned i = 0; i < kept; i++) {
                if (!add_leaf(dst, ltype, next, &staged.items[i], lang)) { free(gd); pe_set_free(&staged); seterr(err, en, "out of memory"); return -1; }
                wr16(gd + 6 + 14 * i + 12, next);
                next++;
            }
        }
        pe_set_free(&staged);
    }
    memset(&ng, 0, sizeof ng);
    ng.type = gtype; ng.name = dname.id; ng.name_str = (uint16_t *)dname.str;
    ng.lang = lang; ng.codepage = cp; ng.data = gd; ng.size = 6 + 14 * kept;
    if (!pe_set_add(dst, &ng)) { free(gd); seterr(err, en, "out of memory"); return -1; }
    free(gd);
    return 0;
}

int pe_swap_plain(PeResSet *dst, const PeResSet *src, uint32_t type, PeName dname, PeName sname,
                  char *err, size_t en)
{
    PeItem *s = pe_set_find(src, type, sname), *d, n;
    uint32_t lang, cp;
    uint8_t *copy;
    if (!s) return 1;
    d = pe_set_find(dst, type, dname);
    lang = d ? d->lang : s->lang; cp = d ? d->codepage : s->codepage;
    copy = malloc(s->size ? s->size : 1);
    if (!copy) { seterr(err, en, "out of memory"); return -1; }
    if (s->size) memcpy(copy, s->data, s->size);
    pe_set_remove_name(dst, type, dname);
    memset(&n, 0, sizeof n);
    n.type = type; n.name = dname.id; n.name_str = (uint16_t *)dname.str;
    n.lang = lang; n.codepage = cp; n.data = copy; n.size = s->size;
    if (!pe_set_add(dst, &n)) { free(copy); seterr(err, en, "out of memory"); return -1; }
    free(copy);
    return 0;
}

void pe_gc_leaves(PeResSet *s, uint32_t gtype, uint32_t ltype)
{
    uint8_t *used = calloc(8192, 1);
    int have_group = 0;
    if (!used) return;
    for (size_t i = 0; i < s->count; i++) {
        PeItem *g = &s->items[i];
        if (g->type_str || g->type != gtype || g->size < 6) continue;
        have_group = 1;
        unsigned c = rd16(g->data + 4);
        if (g->size < 6 + 14u * c) continue;
        for (unsigned k = 0; k < c; k++) { unsigned id = rd16(g->data + 6 + 14 * k + 12); used[id >> 3] |= (uint8_t)(1u << (id & 7)); }
    }
    if (have_group)
        for (size_t i = 0; i < s->count;) {
            PeItem *l = &s->items[i];
            if (!l->type_str && l->type == ltype && !l->name_str && l->name < 65536 &&
                !(used[l->name >> 3] & (1u << (l->name & 7)))) pe_set_remove_at(s, i);
            else i++;
        }
    free(used);
}
