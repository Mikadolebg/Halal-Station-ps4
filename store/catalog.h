#ifndef HALAL_CATALOG_H
#define HALAL_CATALOG_H

#include <stddef.h>
#include <stdint.h>

#include "release.h"

/* The apps Halal Station knows: catalog/catalog.json of its repository,
   read again from there each time. An app added to it shows on every
   console, without a new version of Halal Station (docs/catalog.md).

   Images are named after what they hold (tools/catalog.py): the same name
   is always the same image, so that one that is here is never fetched
   again. */

#define CATALOG_FORMAT     "halal-station/1"
#define CATALOG_BYTES      (1u << 20)
#define CATALOG_APPS       24
#define CATALOG_SCREENS    8
#define CATALOG_FEATURES   8
#define CATALOG_COMPANIONS 4

struct screen
{
    const char* image;
    const char* says;
};

/* What goes with an app, on another device. */
struct companion
{
    const char* name;
    const char* kind; /* "android", "web" or "pdf" */
    const char* says;
    const char* url;  /* where a phone gets it: shown as a QR code */
    const char* image;
};

struct catalog_app
{
    const char* id;       /* "quran" */
    const char* title_id; /* "QRAN00001" */
    const char* name;
    const char* arabic;
    const char* repo;     /* "Mikadolebg/Quran-ps4" */
    const char* line;     /* what it is, in a few words */
    const char* about;
    const char* icon;     /* its own, square: the one of the home screen of the console */
    const char* later;    /* where it keeps the versions it fetched itself, or NULL */
    uint32_t color;       /* 0xffRRGGBB: its light */
    int coming;           /* announced, not released yet */
    struct release known; /* its last release when the catalog was written; version "" for none */
    const char* features[CATALOG_FEATURES];
    int nfeatures;
    struct screen screens[CATALOG_SCREENS];
    int nscreens;
    struct companion companions[CATALOG_COMPANIONS];
    int ncompanions;
};

struct catalog
{
    struct catalog_app apps[CATALOG_APPS];
    int napps;
    char date[32]; /* when it was written: the later of two is the good one */
    char* words; /* what all the texts above point into */
    size_t used, room;
};

/* Reads it in that language ("fr"), English where it lacks a text: 0, or
   -1 when it is not a catalog. An app that cannot be read is left out. */
int catalog_read(struct catalog* c, const char* text, size_t len, const char* lang);
void catalog_free(struct catalog* c);
/* The app of that id, or NULL. */
const struct catalog_app* catalog_find(const struct catalog* c, const char* id);

/* Letters, digits, dots, - and _, not a dot first: a name that stays in
   the folder it is put in. */
int catalog_name_ok(const char* name);

#endif
