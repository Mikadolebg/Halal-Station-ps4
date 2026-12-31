#ifndef HALAL_SHELF_PARTS_H
#define HALAL_SHELF_PARTS_H

#include <pthread.h>

#include "conn.h"
#include "package.h"
#include "shelf.h"

/* What store/shelf.c, scout.c and porter.c share. */

#define CATALOG_ID  ARCHIVE_NAME
#define IMAGES_MOST 96

/* An app of the catalog shown, as the threads see it. */
struct slot
{
    char id[CATALOG_ID], title_id[10], name[64], later[256];
    struct release known;
    int here;
    struct package package; /* the console's, when it is here */
    int task, trouble, removing;
    unsigned code;
    uint64_t done, total;
    unsigned order; /* the first asked for is the first served */
};

/* What was heard of an app, whatever the catalog shown. */
struct heard
{
    char id[CATALOG_ID];
    struct release live;    /* its last release */
    struct release carried; /* the one in this package: its url is a path */
};

enum image_state
{
    IMAGE_WANTED,
    IMAGE_HERE, /* in the cache */
    IMAGE_LOST  /* not found this time */
};

struct image
{
    char name[ARCHIVE_NAME];
    int state;
};

struct shelf
{
    pthread_mutex_t lock; /* everything below, but what is said to be the screen's */
    pthread_cond_t wake;
    struct shelf_setup setup; /* never changes once it is open */
    int end;

    /* The screen's: only its thread touches them. */
    struct catalog catalog;
    char* text;
    size_t text_len;
    char lang[16];

    struct slot slots[CATALOG_APPS];
    int nslots;
    struct heard heard[CATALOG_APPS];
    int nheard;
    unsigned orders;
    int changed;

    char date[32]; /* of the catalog shown */
    char* next; /* a later one, for the screen to take */
    size_t next_len;

    pthread_t scout;
    int scouting, refresh, news;
    long long asked_at; /* seconds: the last time everything answered */
    struct image images[IMAGES_MOST];
    int nimages;
    struct conn_slot scout_conn;

    pthread_t porter;
    int porting, stop;
    struct conn_slot porter_conn;
};

extern struct shelf g_shelf;

/* With g_shelf.lock held: NULL when there is none (make: it is added). */
struct slot* shelf_slot(const char* id);
struct heard* shelf_heard(const char* id, int make);
const struct release* shelf_best(const struct slot* s, int* carried);
void shelf_scan_one(struct slot* s);

/* TLS is ready: 1, or 0. */
int shelf_connected(void);
void shelf_version_text(int build, char out[RELEASE_VERSION]);

/* The releases kept from the last time. */
void shelf_recall_releases(void);
void* shelf_scout(void* unused);
void* shelf_porter(void* unused);

#endif
