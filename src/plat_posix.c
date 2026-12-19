/* plat_posix.c - used for native Linux test builds.  SPDX-License-Identifier: MIT */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include "plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int plat_read_file(const char *path, uint8_t **buf, size_t *size)
{
    FILE *f = fopen(path, "rb");
    long n; uint8_t *b;
    if (!f) return -1;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return -1; }
    b = malloc(n ? (size_t)n : 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return -1; }
    fclose(f);
    *buf = b; *size = (size_t)n;
    return 0;
}

int plat_write_file_atomic(const char *path, const uint8_t *buf, size_t size)
{
    size_t l = strlen(path);
    char *tmp = malloc(l + 16);
    FILE *f;
    int ok;
    if (!tmp) return -1;
    snprintf(tmp, l + 16, "%s.wstmp", path);
    f = fopen(tmp, "wb");
    if (!f) { free(tmp); return -1; }
    ok = fwrite(buf, 1, size, f) == size;
    ok = (fclose(f) == 0) && ok;
    if (ok) ok = rename(tmp, path) == 0;
    if (!ok) remove(tmp);
    free(tmp);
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

int plat_file_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }
int plat_mkdir(const char *path) { return mkdir(path, 0755) == 0 || plat_file_exists(path) ? 0 : -1; }

char *plat_join(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    char *r = malloc(la + lb + 2);
    if (!r) return NULL;
    memcpy(r, a, la);
    if (la && a[la - 1] != '/' && a[la - 1] != '\\') r[la++] = '/';
    memcpy(r + la, b, lb + 1);
    return r;
}
#endif
