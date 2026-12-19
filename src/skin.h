/* skin.h - apply / restore engine.  SPDX-License-Identifier: MIT */
#ifndef SKIN_H
#define SKIN_H
#include "profile.h"

typedef void (*SkinLog)(void *ud, const char *msg);

typedef struct SkinJob {
    const char    *native_dir;     /* folder with the user's own Windows DLLs        */
    const char   **wine_dirs;      /* folders holding Wine DLLs to patch              */
    size_t         nwine;
    const Profile *profile;
    const int     *enabled;        /* per profile target; NULL = all                  */
    int            strip_png;      /* skip PNG-compressed icon sizes                  */
    int            dry_run;        /* do everything except writing files              */
    SkinLog        log;
    void          *ud;
} SkinJob;

/* Returns the number of failed (dll, folder) operations; 0 = everything fine. */
int skin_apply(const SkinJob *job);
int skin_restore(const SkinJob *job);

/* For UIs: short status text for one target ("ready", "source missing", ...).
 * Returns 1 if the target can be applied somewhere, 0 otherwise. */
int skin_scan_target(const SkinJob *job, const MapTarget *t, char *status, size_t len);

#define SKIN_BACKUP_DIR ".wineskin-backup"
#endif
