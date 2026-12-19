/* skin.c - resource transplant engine.  SPDX-License-Identifier: MIT */
#include "skin.h"
#include "plat.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void logf_(const SkinJob *j, const char *fmt, ...)
{
    char buf[1024]; va_list ap;
    if (!j->log) return;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    j->log(j->ud, buf);
}

/* ------------------------------------------------ native source file cache */
typedef struct { char name[64]; PeResSet set; int tried, ok; } Src;
typedef struct { Src s[8]; int n; } SrcCache;

static Src *src_get(const SkinJob *j, SrcCache *c, const char *name)
{
    Src *s = NULL;
    for (int i = 0; i < c->n; i++) if (!strcmp(c->s[i].name, name)) { s = &c->s[i]; break; }
    if (!s) {
        if (c->n >= 8) return NULL;
        s = &c->s[c->n++];
        memset(s, 0, sizeof *s);
        snprintf(s->name, sizeof s->name, "%s", name);
    }
    if (!s->tried) {
        char *path = plat_join(j->native_dir, name), err[160] = "";
        uint8_t *buf; size_t n;
        s->tried = 1;
        if (path && !plat_read_file(path, &buf, &n)) {
            s->ok = pe_read_resources(buf, n, &s->set, err, sizeof err) == 0;
            if (!s->ok) logf_(j, "  ! cannot parse native %s: %s", name, err);
            free(buf);
        } else logf_(j, "  ! native file not found: %s", path ? path : name);
        free(path);
    }
    return s->ok ? s : NULL;
}
static void cache_free(SrcCache *c) { for (int i = 0; i < c->n; i++) pe_set_free(&c->s[i].set); }

/* ------------------------------------------------------------ backup logic */
static char *backup_path(const char *dir, const char *dll, int make_dir)
{
    char *bd = plat_join(dir, SKIN_BACKUP_DIR), *p;
    if (!bd) return NULL;
    if (make_dir) plat_mkdir(bd);
    p = plat_join(bd, dll);
    free(bd);
    return p;
}

static int ensure_backup(const SkinJob *j, const char *dir, const char *dll, const char *file)
{
    char *bp = backup_path(dir, dll, !j->dry_run);
    int r = 0;
    if (!bp) return -1;
    if (!plat_file_exists(bp)) {
        if (j->dry_run) logf_(j, "  (dry run) would back up %s", dll);
        else if (plat_copy_file(file, bp)) { logf_(j, "  ! cannot create backup %s", bp); r = -1; }
        else logf_(j, "  backup saved: %s", bp);
    }
    free(bp);
    return r;
}

/* ---------------------------------------------------- handled-name tracking */
typedef struct { MapKind kind; PeName n; } Handled;
typedef struct { Handled *h; size_t n, cap; } HList;

static void h_add(HList *l, MapKind k, PeName n)
{
    if (l->n == l->cap) {
        size_t nc = l->cap ? l->cap * 2 : 64;
        Handled *nh = realloc(l->h, nc * sizeof *nh);
        if (!nh) return;
        l->h = nh; l->cap = nc;
    }
    l->h[l->n].kind = k; l->h[l->n].n = n; l->n++;
}
static int h_has(const HList *l, MapKind k, PeName n)
{
    for (size_t i = 0; i < l->n; i++) if (l->h[i].kind == k && pe_name_eq(l->h[i].n, n)) return 1;
    return 0;
}

typedef struct { int icons, bitmaps, cursors, missing, errors; } Stats;

static int do_swap(PeResSet *dst, const PeResSet *src, MapKind k, PeName d, PeName s, int strip, char *err, size_t en)
{
    switch (k) {
    case MAP_ICON:   return pe_swap_group(dst, src, PE_RT_GROUP_ICON, PE_RT_ICON, d, s, strip, err, en);
    case MAP_CURSOR: return pe_swap_group(dst, src, PE_RT_GROUP_CURSOR, PE_RT_CURSOR, d, s, 0, err, en);
    default:         return pe_swap_plain(dst, src, PE_RT_BITMAP, d, s, err, en);
    }
}
static void count(Stats *st, MapKind k) { if (k == MAP_ICON) st->icons++; else if (k == MAP_BITMAP) st->bitmaps++; else st->cursors++; }

static void auto_pass(const SkinJob *j, PeResSet *dst, const PeResSet *src, MapKind k, uint32_t type,
                      const HList *handled, Stats *st)
{
    PeName *names = NULL; size_t nn = 0;
    char err[160], nm[96];
    for (size_t i = 0; i < dst->count; i++) {
        PeItem *it = &dst->items[i];
        PeName n; n.id = it->name; n.str = it->name_str;
        if (it->type_str || it->type != type || h_has(handled, k, n)) continue;
        names = realloc(names, (nn + 1) * sizeof *names);
        if (!names) return;
        names[nn++] = n;                 /* pointers stay valid: dst is only edited by swap below */
    }
    /* swapping reorders dst->items, so take private copies of the names first */
    {
        PeName *cp = calloc(nn ? nn : 1, sizeof *cp);
        if (!cp) { free(names); return; }
        for (size_t i = 0; i < nn; i++) {
            cp[i].id = names[i].id;
            if (names[i].str) {
                size_t l = 0; while (names[i].str[l]) l++;
                uint16_t *d = malloc((l + 1) * 2);
                if (d) { memcpy(d, names[i].str, (l + 1) * 2); cp[i].str = d; }
            }
        }
        free(names); names = cp;
    }
    for (size_t i = 0; i < nn; i++) {
        int r = do_swap(dst, src, k, names[i], names[i], j->strip_png, err, sizeof err);
        pe_name_to_ascii(names[i], nm, sizeof nm);
        if (r == 0) count(st, k);
        else if (r < 0) { logf_(j, "  ! %s: %s", nm, err); st->errors++; }
        else st->missing++;
        free((void *)names[i].str);
    }
    free(names);
}

static const char *kind_name(MapKind k) { return k == MAP_ICON ? "icon" : k == MAP_BITMAP ? "bitmap" : "cursor"; }

static int patch_one(const SkinJob *j, const MapTarget *t, const char *dir)
{
    char *wpath = plat_join(dir, t->dll), err[200] = "";
    uint8_t *buf = NULL, *outbuf = NULL; size_t n = 0, outn = 0;
    PeResSet dst; SrcCache cache; HList handled; Stats st;
    int rc = 1;
    memset(&cache, 0, sizeof cache); memset(&handled, 0, sizeof handled); memset(&st, 0, sizeof st);
    pe_set_init(&dst);
    if (!wpath) return 1;

    if (t->install_only) {
        char *spath = plat_join(j->native_dir, t->source);
        if (!spath || !plat_file_exists(spath)) { logf_(j, "[%s] %s: native file missing, skipped", dir, t->source); free(spath); free(wpath); return 0; }
        if (plat_file_exists(wpath)) ensure_backup(j, dir, t->dll, wpath);
        if (j->dry_run) logf_(j, "[%s] (dry run) would install %s", dir, t->dll);
        else if (plat_copy_file(spath, wpath)) { logf_(j, "[%s] ! cannot install %s", dir, t->dll); free(spath); free(wpath); return 1; }
        else logf_(j, "[%s] installed %s (native, unmodified)", dir, t->dll);
        free(spath); free(wpath);
        return 0;
    }

    if (plat_read_file(wpath, &buf, &n)) { logf_(j, "[%s] %s not found, skipped", dir, t->dll); free(wpath); return 0; }
    if (pe_read_resources(buf, n, &dst, err, sizeof err)) { logf_(j, "[%s] ! %s: %s", dir, t->dll, err); goto done; }
    logf_(j, "[%s] patching %s (%u resources)", dir, t->dll, (unsigned)dst.count);

    /* 1. explicit rules */
    for (size_t i = 0; i < t->nrules; i++) {
        const MapRule *r = &t->rules[i];
        PeName d, s; Src *src; int res; char nm[96];
        d.id = r->dst_id; d.str = r->dst_str;
        h_add(&handled, r->kind, d);
        if (r->skip) continue;
        s.id = r->src_id; s.str = r->src_str;
        src = src_get(j, &cache, r->src_file[0] ? r->src_file : t->source);
        pe_name_to_ascii(d, nm, sizeof nm);
        if (!src) { st.errors++; continue; }
        res = do_swap(&dst, &src->set, r->kind, d, s, j->strip_png, err, sizeof err);
        if (res == 0) count(&st, r->kind);
        else if (res > 0) { logf_(j, "  - %s %s: not present in %s", kind_name(r->kind), nm, src->name); st.missing++; }
        else { logf_(j, "  ! %s %s: %s", kind_name(r->kind), nm, err); st.errors++; }
    }
    /* 2. automatic same-id matching */
    if (t->auto_icon || t->auto_bitmap || t->auto_cursor) {
        Src *src = src_get(j, &cache, t->source);
        if (!src) st.errors++;
        else {
            if (t->auto_icon)   auto_pass(j, &dst, &src->set, MAP_ICON,   PE_RT_GROUP_ICON,   &handled, &st);
            if (t->auto_bitmap) auto_pass(j, &dst, &src->set, MAP_BITMAP, PE_RT_BITMAP,       &handled, &st);
            if (t->auto_cursor) auto_pass(j, &dst, &src->set, MAP_CURSOR, PE_RT_GROUP_CURSOR, &handled, &st);
        }
    }
    pe_gc_leaves(&dst, PE_RT_GROUP_ICON, PE_RT_ICON);
    pe_gc_leaves(&dst, PE_RT_GROUP_CURSOR, PE_RT_CURSOR);
    logf_(j, "  replaced: %d icon groups, %d bitmaps, %d cursors; %d without counterpart, %d errors",
          st.icons, st.bitmaps, st.cursors, st.missing, st.errors);
    if (!(st.icons + st.bitmaps + st.cursors)) {
        logf_(j, st.errors ? "  nothing replaced because of errors; file left untouched" : "  nothing to replace, file left untouched");
        rc = st.errors ? 1 : 0; goto done;
    }

    if (pe_write_resources(buf, n, &dst, &outbuf, &outn, err, sizeof err)) { logf_(j, "  ! rebuild failed: %s", err); goto done; }
    {   /* paranoia: the new image must parse and hold the same number of resources */
        PeResSet chk;
        if (pe_read_resources(outbuf, outn, &chk, err, sizeof err) || chk.count != dst.count) {
            logf_(j, "  ! verification of rebuilt image failed (%s); original left untouched", err);
            pe_set_free(&chk); goto done;
        }
        pe_set_free(&chk);
    }
    if (ensure_backup(j, dir, t->dll, wpath)) goto done;
    if (j->dry_run) { logf_(j, "  (dry run) would write %u bytes", (unsigned)outn); rc = 0; goto done; }
    if (plat_write_file_atomic(wpath, outbuf, outn)) { logf_(j, "  ! cannot write %s (is it read-only?)", wpath); goto done; }
    logf_(j, "  written (%u bytes)", (unsigned)outn);
    rc = 0;
done:
    free(handled.h); free(buf); free(outbuf); free(wpath);
    pe_set_free(&dst); cache_free(&cache);
    return rc;
}

int skin_apply(const SkinJob *j)
{
    int fails = 0;
    for (size_t d = 0; d < j->nwine; d++)
        for (size_t i = 0; i < j->profile->ntargets; i++) {
            if (j->enabled && !j->enabled[i]) continue;
            fails += patch_one(j, &j->profile->targets[i], j->wine_dirs[d]);
        }
    logf_(j, fails ? "Finished with %d problem(s)." : "Finished OK. Restart the Wine server (wineboot -k) so running programs reload the DLLs.", fails);
    return fails;
}

int skin_restore(const SkinJob *j)
{
    int fails = 0;
    for (size_t d = 0; d < j->nwine; d++)
        for (size_t i = 0; i < j->profile->ntargets; i++) {
            const MapTarget *t = &j->profile->targets[i];
            char *bp, *wp;
            if (j->enabled && !j->enabled[i]) continue;
            bp = backup_path(j->wine_dirs[d], t->dll, 0);
            wp = plat_join(j->wine_dirs[d], t->dll);
            if (bp && wp && plat_file_exists(bp)) {
                if (j->dry_run) logf_(j, "[%s] (dry run) would restore %s", j->wine_dirs[d], t->dll);
                else if (plat_copy_file(bp, wp)) { logf_(j, "[%s] ! cannot restore %s", j->wine_dirs[d], t->dll); fails++; }
                else logf_(j, "[%s] restored %s", j->wine_dirs[d], t->dll);
            }
            free(bp); free(wp);
        }
    return fails;
}

int skin_scan_target(const SkinJob *j, const MapTarget *t, char *status, size_t len)
{
    char *sp = plat_join(j->native_dir ? j->native_dir : "", t->source);
    int have_src = sp && j->native_dir && j->native_dir[0] && plat_file_exists(sp), found = 0, backed = 0;
    free(sp);
    for (size_t d = 0; d < j->nwine; d++) {
        char *wp = plat_join(j->wine_dirs[d], t->dll), *bp = backup_path(j->wine_dirs[d], t->dll, 0);
        if (wp && plat_file_exists(wp)) found++;
        if (bp && plat_file_exists(bp)) backed++;
        free(wp); free(bp);
    }
    if (!have_src) snprintf(status, len, "native %s missing", t->source);
    else if (!found && !t->install_only) snprintf(status, len, "Wine %s not found", t->dll);
    else snprintf(status, len, "%s%s", t->install_only ? "ready (copy)" : "ready", backed ? " - backup exists" : "");
    return have_src && (found || t->install_only);
}
