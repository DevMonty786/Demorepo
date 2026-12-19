/*
 * peres.h - minimal, dependency-free PE resource reader/writer.
 *
 * Reads the resource tree of any PE32 / PE32+ file (Wine builtin or native
 * Windows DLL), lets you edit it in memory, and writes a new PE image with a
 * rebuilt .rsrc section.  No Win32 API is used, so the same code runs on
 * Windows, inside Wine/Winlator, and natively on Linux (for tests).
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef PERES_H
#define PERES_H

#include <stddef.h>
#include <stdint.h>

#define PE_RT_CURSOR       1
#define PE_RT_BITMAP       2
#define PE_RT_ICON         3
#define PE_RT_GROUP_CURSOR 12
#define PE_RT_GROUP_ICON   14

/* One leaf resource: (type, name, language) -> data */
typedef struct PeItem {
    uint32_t  type;      uint16_t *type_str;   /* type_str != NULL: named type  */
    uint32_t  name;      uint16_t *name_str;   /* name_str != NULL: named item  */
    uint32_t  lang;
    uint32_t  codepage;
    uint8_t  *data;
    uint32_t  size;
} PeItem;

typedef struct PeResSet {
    PeItem *items;
    size_t  count, cap;
} PeResSet;

/* A resource name: numeric id, or (if str != NULL) a UTF-16 string. */
typedef struct PeName {
    uint32_t        id;
    const uint16_t *str;
} PeName;

/* ---- set management ---------------------------------------------------- */
void     pe_set_init(PeResSet *s);
void     pe_set_free(PeResSet *s);
PeItem  *pe_set_add(PeResSet *s, const PeItem *src);        /* deep copy */
void     pe_set_remove_at(PeResSet *s, size_t idx);
size_t   pe_set_remove_name(PeResSet *s, uint32_t type, PeName name); /* all languages */
PeItem  *pe_set_find(const PeResSet *s, uint32_t type, PeName name);  /* best language */
uint32_t pe_set_next_id(const PeResSet *s, uint32_t type);

/* ---- name helpers ------------------------------------------------------ */
int       pe_name_eq(PeName a, PeName b);                   /* case-insensitive */
PeName    pe_name_id(uint32_t id);
uint16_t *pe_utf16_from_ascii(const char *s);               /* malloc'ed */
void      pe_name_to_ascii(PeName n, char *buf, size_t len);/* "123" or "NAME" */

/* ---- file level -------------------------------------------------------- */
/* Return 0 on success, -1 on error (message in err). */
int pe_read_resources(const uint8_t *file, size_t size, PeResSet *out,
                      char *err, size_t errlen);
int pe_write_resources(const uint8_t *file, size_t size, const PeResSet *rs,
                       uint8_t **out, size_t *outsize, char *err, size_t errlen);

/* ---- high level edits -------------------------------------------------- */
/* Replace an icon/cursor group (and its leaf images) in dst by the group of
 * the same kind from src.  Leaf ids are renumbered.  If strip_png is set,
 * PNG-compressed icon sizes are skipped (unless that would empty the group).
 * Returns 0 ok, 1 source group missing, -1 error. */
int pe_swap_group(PeResSet *dst, const PeResSet *src, uint32_t group_type,
                  uint32_t leaf_type, PeName dname, PeName sname,
                  int strip_png, char *err, size_t errlen);

/* Replace a plain resource (bitmap etc.).  0 ok, 1 source missing, -1 error */
int pe_swap_plain(PeResSet *dst, const PeResSet *src, uint32_t type,
                  PeName dname, PeName sname, char *err, size_t errlen);

/* Drop RT_ICON / RT_CURSOR leaves that no group references any more. */
void pe_gc_leaves(PeResSet *s, uint32_t group_type, uint32_t leaf_type);

/* Inspect a group: fills up to max entries; returns entry count or -1. */
typedef struct PeGroupEntry {
    uint16_t width, height, bitcount;
    uint32_t bytes;
    uint16_t id;
    int      is_png;
} PeGroupEntry;
int pe_group_entries(const PeResSet *s, const PeItem *grp, uint32_t leaf_type,
                     PeGroupEntry *out, int max);

#endif
