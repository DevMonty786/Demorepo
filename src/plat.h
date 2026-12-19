/* plat.h - tiny file/path abstraction (UTF-8 paths).  SPDX-License-Identifier: MIT */
#ifndef PLAT_H
#define PLAT_H
#include <stddef.h>
#include <stdint.h>

int   plat_read_file(const char *path, uint8_t **buf, size_t *size);       /* 0 ok */
int   plat_write_file_atomic(const char *path, const uint8_t *buf, size_t size); /* tmp + rename */
int   plat_copy_file(const char *src, const char *dst);                    /* overwrites */
int   plat_file_exists(const char *path);
int   plat_mkdir(const char *path);                                        /* ok if exists */
char *plat_join(const char *a, const char *b);                             /* malloc'ed */
#endif
