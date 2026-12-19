/* plat_win.c - Windows / Wine implementation (wide-char APIs, UTF-8 in/out). SPDX-License-Identifier: MIT */
#ifdef _WIN32
#include "plat.h"
#include <windows.h>
#include <stdlib.h>
#include <string.h>

static wchar_t *to_w(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc(n * sizeof(wchar_t)) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

int plat_read_file(const char *path, uint8_t **buf, size_t *size)
{
    wchar_t *w = to_w(path);
    HANDLE h; LARGE_INTEGER sz; uint8_t *b; DWORD got = 0;
    if (!w) return -1;
    h = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return -1;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 0x7fffffffLL) { CloseHandle(h); return -1; }
    b = malloc(sz.QuadPart ? (size_t)sz.QuadPart : 1);
    if (!b || (sz.QuadPart && (!ReadFile(h, b, (DWORD)sz.QuadPart, &got, NULL) || got != (DWORD)sz.QuadPart))) {
        free(b); CloseHandle(h); return -1;
    }
    CloseHandle(h);
    *buf = b; *size = (size_t)sz.QuadPart;
    return 0;
}

int plat_write_file_atomic(const char *path, const uint8_t *buf, size_t size)
{
    wchar_t *w = to_w(path), *tmp;
    HANDLE h; DWORD put = 0; int ok;
    size_t l;
    if (!w) return -1;
    l = wcslen(w);
    tmp = malloc((l + 16) * sizeof(wchar_t));
    if (!tmp) { free(w); return -1; }
    wcscpy(tmp, w); wcscat(tmp, L".wstmp");
    h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { free(w); free(tmp); return -1; }
    ok = size == 0 || (WriteFile(h, buf, (DWORD)size, &put, NULL) && put == (DWORD)size);
    ok = CloseHandle(h) && ok;
    if (ok) ok = MoveFileExW(tmp, w, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
    if (!ok) DeleteFileW(tmp);
    free(w); free(tmp);
    return ok ? 0 : -1;
}

int plat_copy_file(const char *src, const char *dst)
{
    uint8_t *b; size_t n; int r;
    if (plat_read_file(src, &b, &n)) return -1;
    r = plat_write_file_atomic(dst, b, n);
    free(b);
    return r;
}

int plat_file_exists(const char *path)
{
    wchar_t *w = to_w(path); DWORD a;
    if (!w) return 0;
    a = GetFileAttributesW(w); free(w);
    return a != INVALID_FILE_ATTRIBUTES;
}

int plat_mkdir(const char *path)
{
    wchar_t *w = to_w(path); int ok;
    if (!w) return -1;
    ok = CreateDirectoryW(w, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
    free(w);
    return ok ? 0 : -1;
}

char *plat_join(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    char *r = malloc(la + lb + 2);
    if (!r) return NULL;
    memcpy(r, a, la);
    if (la && a[la - 1] != '/' && a[la - 1] != '\\') r[la++] = '\\';
    memcpy(r + la, b, lb + 1);
    return r;
}
#endif
