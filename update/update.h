#ifndef HALAL_UPDATE_H
#define HALAL_UPDATE_H

#include <stdint.h>

#include "install.h"

/* Looking for a later version of the app and bringing it, on a thread of
   its own. Nothing is downloaded but the list of what the latest version
   is made of, until update_fetch() is called; nothing is ever started
   here (update/install.h). */

/* Where the releases are: LATEST/Halal-Station.manifest, and
   VERSION/Halal-Station.update with the pieces. */
#define UPDATE_RELEASES "https://github.com/Mikadolebg/Halal-Station-ps4/releases"

enum update_state
{
    UPDATE_IDLE,
    UPDATE_CHECKING,
    UPDATE_NONE,    /* this is the latest one */
    UPDATE_FOUND,   /* a later one: version, bytes (0: it was brought already) */
    UPDATE_LOADING, /* done of bytes */
    UPDATE_READY,   /* it can start */
    UPDATE_FAILED   /* why */
};

enum update_failure
{
    UPDATE_NO_ANSWER = 1, /* no network, or the server does not answer */
    UPDATE_DAMAGED,       /* what came is not what was announced */
    UPDATE_DISK,          /* it cannot be written */
    UPDATE_PACKAGE        /* it needs a later package, to be installed by hand */
};

struct update_status
{
    int state;
    int why;
    int asked; /* the last check was asked for, not the one of the start */
    char version[VERSION_BYTES];
    uint64_t bytes, done;
};

/* in stays the caller's, and as it is. releases: UPDATE_RELEASES, or where
   the tests put theirs. roots: the certificates trusted, as PEM. */
void update_setup(const struct install* in, const char* releases, const char* roots, size_t roots_len);
/* asked: by the user, who then hears that there is nothing, or no network;
   a version that was given up here is found again. */
void update_check(int asked);
/* Brings the version found. */
void update_fetch(void);
/* Stops what is under way; what came stays for the next time. */
void update_cancel(void);
struct update_status update_status(void);
/* Stops, and waits for the thread to end. */
void update_end(void);

#endif
