/* regtweaks.h - registry settings Wine actually reads.  SPDX-License-Identifier: MIT */
#ifndef REGTWEAKS_H
#define REGTWEAKS_H
#include "skin.h"

typedef struct RegOptions {
    const char *win_version;     /* "win7" | "win10" | "win11" | NULL = leave alone       */
    int         icon_size;       /* shell icon size in px (32/48/64), 0 = leave alone      */
    const char *theme_msstyles;  /* Windows path of a user-supplied .msstyles, or NULL     */
} RegOptions;

typedef struct RegItem {
    int         hklm;            /* 1 = HKEY_LOCAL_MACHINE, 0 = HKEY_CURRENT_USER */
    const char *key;
    const char *name;
    char        value[520];
} RegItem;

#define REG_MAX_ITEMS 8
size_t regtweaks_build(const RegOptions *o, RegItem *out, size_t max);
/* Portable: text of a .reg file for these settings (malloc'ed). */
char  *regtweaks_make_reg_text(const RegOptions *o);
/* Windows/Wine only: write the values, saving previous ones into a .reg backup. */
int    regtweaks_apply(const RegOptions *o, const char *backup_reg_path, SkinLog log, void *ud);
#endif
