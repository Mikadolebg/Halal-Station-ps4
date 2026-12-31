#ifndef HALAL_INSTALLER_H
#define HALAL_INSTALLER_H

#include <stdint.h>

/* The console's own installer, as the shelf calls it (store/shelf.h):
   store/installer_ps4.c on the console, a made-up one in the tests. Each
   call says 0 for done; anything else is a refusal, and *code is what the
   console gave for it. */
struct installer
{
    /* Gives it a package, by a path the system sees too: *task is the
       work it began. An app that is there already is replaced: what it
       keeps in /user/home stays. */
    int (*begin)(const char* path, const char* title_id, const char* content_id, const char* name, int* task, unsigned* code);
    /* Where it is: 1 while it goes on, 0 once it is done, -1 when it
       failed. */
    int (*look)(int task, uint64_t* done, uint64_t* total, unsigned* code);
    int (*remove)(const char* title_id, unsigned* code);
    /* Starts an app in the place of this one. */
    int (*open)(const char* title_id, unsigned* code);
};

/* The console's. Its libraries load with the first app installed or
   removed: that is refused, with the console's number, when they do not. */
const struct installer* installer_ps4(void);
/* Gives back the rights it took (before the console runs another
   program). */
void installer_ps4_leave(void);

#endif
