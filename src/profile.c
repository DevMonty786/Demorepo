/* profile.c - parser for .map profile files.  SPDX-License-Identifier: MIT
 *
 * Syntax (one directive per line, ';' or '#' start a comment):
 *   profile Windows 10
 *   [shell32.dll]                  ; Wine DLL to edit
 *   source shell32.dll             ; native file to take resources from
 *   auto icon on|off               ; replace every icon group whose id exists in both
 *   auto bitmap on|off
 *   auto cursor on|off
 *   icon   4  = 3                  ; wine icon group 4  <- native group 3
 *   icon   8  = imageres.dll:27    ; ... from another native file
 *   bitmap IDB_STD_SMALL = IDB_STD_SMALL
 *   cursor 5  = 7
 *   skip icon 148                  ; never touch this one (also: skip bitmap/cursor)
 *   install                        ; copy native file as-is into the Wine folder
 */
#include "profile.h"
#include "plat.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void seterr(char *e, size_t n, int line, const char *msg)
{ if (e && n) snprintf(e, n, "line %d: %s", line, msg); }

static char *trim(char *s)
{
    char *e;
    while (isspace((unsigned char)*s)) s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

/* "123" / "0x7B" -> id ; anything else -> upper-case string name */
static int parse_name(const char *t, uint32_t *id, uint16_t **str)
{
    char *end; unsigned long v;
    *str = NULL; *id = 0;
    if (!*t) return -1;
    v = strtoul(t, &end, 0);
    if (*end == 0 && end != t) { *id = (uint32_t)v; return 0; }
    {
        char *u = strdup(t);
        if (!u) return -1;
        for (char *c = u; *c; c++) *c = (char)toupper((unsigned char)*c);
        *str = pe_utf16_from_ascii(u);
        free(u);
        return *str ? 0 : -1;
    }
}

static MapTarget *add_target(Profile *p)
{
    MapTarget *t;
    if (p->ntargets == p->captargets) {
        size_t nc = p->captargets ? p->captargets * 2 : 8;
        MapTarget *n = realloc(p->targets, nc * sizeof *n);
        if (!n) return NULL;
        p->targets = n; p->captargets = nc;
    }
    t = &p->targets[p->ntargets++];
    memset(t, 0, sizeof *t);
    return t;
}

static MapRule *add_rule(MapTarget *t)
{
    MapRule *r;
    if (t->nrules == t->caprules) {
        size_t nc = t->caprules ? t->caprules * 2 : 32;
        MapRule *n = realloc(t->rules, nc * sizeof *n);
        if (!n) return NULL;
        t->rules = n; t->caprules = nc;
    }
    r = &t->rules[t->nrules++];
    memset(r, 0, sizeof *r);
    return r;
}

static int onoff(const char *s) { return !strcmp(s, "on") || !strcmp(s, "1") || !strcmp(s, "yes"); }

int profile_load_text(const char *text, Profile *p, char *err, size_t en)
{
    char *copy = strdup(text), *line, *save = NULL;
    MapTarget *cur = NULL;
    int ln = 0;
    memset(p, 0, sizeof *p);
    if (!copy) return -1;
    for (line = copy; line; line = save) {
        char *nl = strchr(line, '\n'), *s, *c;
        ln++;
        if (nl) { *nl = 0; save = nl + 1; } else save = NULL;
        for (c = line; *c; c++) if (*c == ';' || *c == '#') { *c = 0; break; }
        s = trim(line);
        if (!*s) continue;

        if (!strncmp(s, "profile ", 8)) { snprintf(p->name, sizeof p->name, "%s", trim(s + 8)); continue; }
        if (*s == '[') {
            char *e = strchr(s, ']');
            if (!e) { seterr(err, en, ln, "missing ']'"); goto fail; }
            *e = 0;
            cur = add_target(p);
            if (!cur) goto fail;
            snprintf(cur->dll, sizeof cur->dll, "%s", trim(s + 1));
            snprintf(cur->source, sizeof cur->source, "%s", cur->dll);
            cur->auto_icon = cur->auto_bitmap = cur->auto_cursor = 0;
            continue;
        }
        if (!cur) { seterr(err, en, ln, "directive outside a [dll] section"); goto fail; }

        if (!strncmp(s, "source ", 7)) { snprintf(cur->source, sizeof cur->source, "%s", trim(s + 7)); continue; }
        if (!strcmp(s, "install")) { cur->install_only = 1; continue; }
        if (!strncmp(s, "auto ", 5)) {
            char kind[16] = "", val[16] = "";
            sscanf(s + 5, "%15s %15s", kind, val);
            if (!strcmp(kind, "icon")) cur->auto_icon = onoff(val);
            else if (!strcmp(kind, "bitmap")) cur->auto_bitmap = onoff(val);
            else if (!strcmp(kind, "cursor")) cur->auto_cursor = onoff(val);
            else { seterr(err, en, ln, "auto: expected icon|bitmap|cursor"); goto fail; }
            continue;
        }
        {
            MapRule *r; char kind[16] = ""; int skip = 0; char *rest = s, *eq;
            if (!strncmp(s, "skip ", 5)) { skip = 1; rest = trim(s + 5); }
            if (sscanf(rest, "%15s", kind) != 1) { seterr(err, en, ln, "bad directive"); goto fail; }
            rest = trim(rest + strlen(kind));
            r = add_rule(cur);
            if (!r) goto fail;
            r->skip = skip;
            if (!strcmp(kind, "icon")) r->kind = MAP_ICON;
            else if (!strcmp(kind, "bitmap")) r->kind = MAP_BITMAP;
            else if (!strcmp(kind, "cursor")) r->kind = MAP_CURSOR;
            else { seterr(err, en, ln, "unknown directive"); goto fail; }
            eq = strchr(rest, '=');
            if (skip) {
                if (parse_name(rest, &r->dst_id, &r->dst_str)) { seterr(err, en, ln, "bad resource name"); goto fail; }
                continue;
            }
            if (!eq) { seterr(err, en, ln, "expected 'wine = native'"); goto fail; }
            *eq = 0;
            {
                char *lhs = trim(rest), *rhs = trim(eq + 1), *colon = strchr(rhs, ':');
                if (colon) { *colon = 0; snprintf(r->src_file, sizeof r->src_file, "%s", trim(rhs)); rhs = trim(colon + 1); }
                if (parse_name(lhs, &r->dst_id, &r->dst_str) || parse_name(rhs, &r->src_id, &r->src_str)) {
                    seterr(err, en, ln, "bad resource name"); goto fail;
                }
            }
        }
    }
    free(copy);
    return 0;
fail:
    free(copy);
    profile_free(p);
    return -1;
}

int profile_load_file(const char *path, Profile *p, char *err, size_t en)
{
    uint8_t *b; size_t n; char *t; int r;
    if (plat_read_file(path, &b, &n)) { if (err) snprintf(err, en, "cannot read %s", path); return -1; }
    t = malloc(n + 1);
    if (!t) { free(b); return -1; }
    memcpy(t, b, n); t[n] = 0; free(b);
    r = profile_load_text(t, p, err, en);
    free(t);
    return r;
}

void profile_free(Profile *p)
{
    for (size_t i = 0; i < p->ntargets; i++) {
        for (size_t k = 0; k < p->targets[i].nrules; k++) {
            free(p->targets[i].rules[k].dst_str);
            free(p->targets[i].rules[k].src_str);
        }
        free(p->targets[i].rules);
    }
    free(p->targets);
    memset(p, 0, sizeof *p);
}
