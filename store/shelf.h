#ifndef HALAL_SHELF_H
#define HALAL_SHELF_H

#include <stddef.h>
#include <stdint.h>

#include "archive.h"
#include "catalog.h"
#include "installer.h"

/* The apps on the shelf: the catalog, what the console has of it, and the
   work that brings the rest. Two threads do it: one asks what is new (the
   catalog, the last releases, images), the other brings packages and has
   the console install them, one after the other. The screen only calls the
   functions below, which never wait. */

/* Where the catalog is, with its images beside it, and where GitHub says
   what the last release of a repository is. */
#define SHELF_SOURCE   "https://raw.githubusercontent.com/Mikadolebg/Halal-Station-ps4/master/catalog"
#define SHELF_RELEASES "https://api.github.com/repos"

struct shelf_setup
{
    const struct archive* bundle; /* the catalog and the images of the package */
    const char* carried;   /* the folder of the packages that came with this one, or NULL */
    const char* source;    /* SHELF_SOURCE, or the tests' */
    const char* releases;  /* SHELF_RELEASES, or the tests' */
    const char* roots;     /* the certificates trusted, as PEM */
    size_t roots_len;
    const char* lang;
    const struct installer* installer; /* NULL: nothing can be installed */
};

/* 0, or -1 without a catalog to show. */
int shelf_open(const struct shelf_setup* setup);
void shelf_close(void);

/* The catalog shown. It only changes in shelf_step() and in
   shelf_language(), which the thread of the screen calls. */
const struct catalog* shelf_catalog(void);
/* Takes what came since the last call. */
enum shelf_change
{
    SHELF_SAME,
    SHELF_NEWS,   /* something is new of the apps shown */
    SHELF_CATALOG /* another catalog is shown: the apps may be others, or elsewhere */
};
enum shelf_change shelf_step(void);
void shelf_language(const char* lang);

enum shelf_task
{
    TASK_NONE,
    TASK_WAITING,    /* for the ones before it */
    TASK_BRINGING,   /* done of total */
    TASK_INSTALLING, /* done of total, by the console */
    TASK_REMOVING,
    TASK_DONE,       /* until shelf_seen() */
    TASK_FAILED      /* trouble; the same */
};

enum shelf_trouble
{
    TROUBLE_NONE,
    TROUBLE_NO_ANSWER, /* no network, or the server does not answer */
    TROUBLE_DAMAGED,   /* what came is not what was announced */
    TROUBLE_DISK,      /* it cannot be written: no room, most of the time */
    TROUBLE_REFUSED,   /* by the console: code */
    TROUBLE_NOTHING    /* there is nothing to install */
};

struct shelf_app
{
    int here;                      /* the console has it, */
    int build;                     /* in that version (store/release.h) */
    char version[RELEASE_VERSION]; /* "" when it is not known */
    struct release offer;          /* what there is to install; version "" for nothing */
    int carried;                   /* and it is in this package */
    int newer;                     /* the offer is later than what the console has */
    int task, trouble;
    unsigned code;
    uint64_t done, total;
};

/* What is known of the app i of the catalog. */
void shelf_look(int i, struct shelf_app* out);

void shelf_install(int i);
void shelf_remove(int i);
/* Takes it off the list, or stops its download. The console's own work is
   not interrupted. */
void shelf_cancel(int i);
/* Forgets TASK_DONE and TASK_FAILED. */
void shelf_seen(int i);
/* Starts it in the place of this app: 0, or -1 with what the console
   said. */
int shelf_start(int i, unsigned* code);
/* Work goes on: the console must not go to sleep. */
int shelf_busy(void);
/* Looks again at what the console has: apps come and go while this one is
   behind. */
void shelf_scan(void);

enum shelf_news
{
    NEWS_NONE,
    NEWS_ASKING,
    NEWS_FRESH, /* the catalog and the releases are those of now */
    NEWS_LOST   /* no answer: what is shown is what was known */
};
/* Asks for the catalog and the last releases. asked: by the user; else no
   more than once an hour. */
void shelf_refresh(int asked);
int shelf_news(void);

/* An image of the catalog: 1 with its bytes, which are the caller's to
   free, 0 when it is on its way, -1 when there is none. Any thread. */
int shelf_image(const char* name, uint8_t** data, size_t* len);

#endif
