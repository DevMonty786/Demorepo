/* regtweaks.c - SPDX-License-Identifier: MIT
 *
 * Only keys that the Wine sources (see docs/ICON_RESEARCH.md) really read:
 *   HKCU\Software\Wine               "Version"          global Windows version
 *   HKCU\Control Panel\Desktop\WindowMetrics "Shell Icon Size"  (REG_SZ) shell32/iconcache.c
 *   HKCU\Software\Microsoft\Windows\CurrentVersion\ThemeManager
 *        ThemeActive / DllName / ColorName / SizeName           uxtheme/system.c
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "regtweaks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put(RegItem *r, int hklm, const char *key, const char *name, const char *val)
{ r->hklm = hklm; r->key = key; r->name = name; snprintf(r->value, sizeof r->value, "%s", val); }

size_t regtweaks_build(const RegOptions *o, RegItem *out, size_t max)
{
    size_t n = 0;
    static const char *TM = "Software\\Microsoft\\Windows\\CurrentVersion\\ThemeManager";
    if (max < REG_MAX_ITEMS) return 0;
    if (o->win_version && *o->win_version) put(&out[n++], 0, "Software\\Wine", "Version", o->win_version);
    if (o->icon_size > 0) {
        char b[16]; snprintf(b, sizeof b, "%d", o->icon_size);
        put(&out[n++], 0, "Control Panel\\Desktop\\WindowMetrics", "Shell Icon Size", b);
    }
    if (o->theme_msstyles && *o->theme_msstyles) {
        put(&out[n++], 0, TM, "ThemeActive", "1");
        put(&out[n++], 0, TM, "DllName", o->theme_msstyles);
        put(&out[n++], 0, TM, "ColorName", "NormalColor");
        put(&out[n++], 0, TM, "SizeName", "NormalSize");
    }
    return n;
}

static void esc(FILE *f, const char *s)
{ for (; *s; s++) { if (*s == '\\' || *s == '"') fputc('\\', f); fputc(*s, f); } }


char *regtweaks_make_reg_text(const RegOptions *o)
{
#ifdef _WIN32
    (void)o; return NULL;     /* on Windows/Wine use regtweaks_apply() instead */
#else
    RegItem it[REG_MAX_ITEMS]; size_t n = regtweaks_build(o, it, REG_MAX_ITEMS), i;
    char *buf = NULL, *last = NULL; size_t len = 0;
    FILE *f = open_memstream(&buf, &len);
    if (!f) return NULL;
    fputs("REGEDIT4\n", f);
    for (i = 0; i < n; i++) {
        char hdr[256];
        snprintf(hdr, sizeof hdr, "%s\\%s", it[i].hklm ? "HKEY_LOCAL_MACHINE" : "HKEY_CURRENT_USER", it[i].key);
        if (!last || strcmp(last, hdr)) { fprintf(f, "\n[%s]\n", hdr); free(last); last = strdup(hdr); }
        fputc('"', f); esc(f, it[i].name); fputs("\"=\"", f); esc(f, it[i].value); fputs("\"\n", f);
    }
    free(last);
    fclose(f);
    return buf;
#endif
}

#ifdef _WIN32
#include <windows.h>

static wchar_t *to_w(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc((size_t)n * sizeof(wchar_t)) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

#define BK_CAP 16384
static void bk_cat(wchar_t *dst, const wchar_t *s)
{
    size_t have = wcslen(dst), add = wcslen(s);
    if (have + add + 1 < BK_CAP) wcscpy(dst + have, s);
}
static void bk_cat_escaped(wchar_t *dst, const wchar_t *s)
{
    for (; *s; s++) {
        wchar_t two[3] = { 0, 0, 0 };
        if (*s == L'\\' || *s == L'"') { two[0] = L'\\'; two[1] = *s; } else two[0] = *s;
        bk_cat(dst, two);
    }
}

int regtweaks_apply(const RegOptions *o, const char *backup_path, SkinLog log, void *ud)
{
    RegItem it[REG_MAX_ITEMS];
    size_t n = regtweaks_build(o, it, REG_MAX_ITEMS);
    wchar_t *bk = calloc(BK_CAP, sizeof(wchar_t));
    int fails = 0;
    char msg[600];
    if (!bk) return 1;
    bk_cat(bk, L"Windows Registry Editor Version 5.00\r\n");

    for (size_t i = 0; i < n; i++) {
        HKEY root = it[i].hklm ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, k = NULL;
        wchar_t *key = to_w(it[i].key), *name = to_w(it[i].name), *val = to_w(it[i].value);
        wchar_t old[1024];
        DWORD osz = sizeof old, type = 0;
        LONG st;
        int had;
        if (!key || !name || !val) { fails++; free(key); free(name); free(val); continue; }
        st = RegCreateKeyExW(root, key, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &k, NULL);
        if (st != ERROR_SUCCESS) {
            snprintf(msg, sizeof msg, "! cannot open registry key %s (error %ld)", it[i].key, (long)st);
            if (log) log(ud, msg);
            fails++; free(key); free(name); free(val); continue;
        }
        memset(old, 0, sizeof old);
        had = RegQueryValueExW(k, name, NULL, &type, (BYTE *)old, &osz) == ERROR_SUCCESS && type == REG_SZ;
        old[1023] = 0;

        bk_cat(bk, L"\r\n[");
        bk_cat(bk, it[i].hklm ? L"HKEY_LOCAL_MACHINE\\" : L"HKEY_CURRENT_USER\\");
        bk_cat(bk, key);
        bk_cat(bk, L"]\r\n\"");
        bk_cat_escaped(bk, name);
        bk_cat(bk, L"\"=");
        if (had) { bk_cat(bk, L"\""); bk_cat_escaped(bk, old); bk_cat(bk, L"\"\r\n"); }
        else bk_cat(bk, L"-\r\n");

        st = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
        RegCloseKey(k);
        snprintf(msg, sizeof msg, st == ERROR_SUCCESS ? "set %s\\%s = %s" : "! failed to set %s\\%s = %s",
                 it[i].key, it[i].name, it[i].value);
        if (log) log(ud, msg);
        if (st != ERROR_SUCCESS) fails++;
        free(key); free(name); free(val);
    }
    if (backup_path && n) {
        wchar_t *bp = to_w(backup_path);
        HANDLE f = bp ? CreateFileW(bp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL) : INVALID_HANDLE_VALUE;
        if (f != INVALID_HANDLE_VALUE) {
            const WORD bom = 0xFEFF; DWORD w;
            WriteFile(f, &bom, 2, &w, NULL);
            WriteFile(f, bk, (DWORD)(wcslen(bk) * sizeof(wchar_t)), &w, NULL);
            CloseHandle(f);
            snprintf(msg, sizeof msg, "previous values saved to %s (double-click it to undo)", backup_path);
            if (log) log(ud, msg);
        } else if (log) log(ud, "! could not write the registry backup file");
        free(bp);
    }
    free(bk);
    return fails;
}
#else
int regtweaks_apply(const RegOptions *o, const char *b, SkinLog log, void *ud)
{
    (void)o; (void)b;
    if (log) log(ud, "Registry tweaks can only be applied on Windows/Wine. Use 'reg-export' to get a .reg file.");
    return 1;
}
#endif
