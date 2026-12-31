#ifndef HALAL_PACKAGE_H
#define HALAL_PACKAGE_H

#include <stdint.h>

/* What a PS4 package says about itself: its header, and the param.sfo in
   it. The console keeps the package of each app it has as app.pkg. */

struct package
{
    char content_id[37]; /* IV0000-QRAN00001_00-QURANPS400000000 */
    char title_id[10];   /* QRAN00001 */
    char title[128];
    int build;           /* 110 for 01.10 (store/release.h) */
    uint64_t size;       /* of the file */
};

/* 0, or -1 when it is not a whole package. */
int package_read(struct package* p, const char* path);

/* The app with that title ID, as the console has it: 1, or 0 when it does
   not. later: the folder of the versions an app that updates itself puts
   beside its package (update/install.h), or NULL. */
int package_installed(struct package* p, const char* title_id, const char* later);

/* 1 for four capitals and five digits. */
int package_title_ok(const char* title_id);

#endif
