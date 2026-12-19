/* profile.h - icon mapping profiles (.map files).  SPDX-License-Identifier: MIT */
#ifndef PROFILE_H
#define PROFILE_H
#include "peres.h"

typedef enum { MAP_ICON, MAP_BITMAP, MAP_CURSOR } MapKind;

typedef struct MapRule {
    MapKind   kind;
    uint16_t *dst_str;  uint32_t dst_id;     /* Wine resource   */
    uint16_t *src_str;  uint32_t src_id;     /* native resource */
    char      src_file[64];                  /* "" = target's default source */
    int       skip;                          /* leave Wine's original alone  */
} MapRule;

typedef struct MapTarget {
    char     dll[64];            /* Wine DLL to edit, e.g. shell32.dll          */
    char     source[64];         /* default native file to read from            */
    int      auto_icon, auto_bitmap, auto_cursor;   /* match by identical id/name */
    int      install_only;       /* copy native file verbatim (imageres etc.)   */
    MapRule *rules; size_t nrules, caprules;
} MapTarget;

typedef struct Profile {
    char       name[128];
    MapTarget *targets; size_t ntargets, captargets;
} Profile;

int  profile_load_file(const char *path, Profile *p, char *err, size_t errlen);
int  profile_load_text(const char *text, Profile *p, char *err, size_t errlen);
void profile_free(Profile *p);
#endif
