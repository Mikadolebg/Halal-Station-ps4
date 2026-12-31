#include "shelf.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "conn.h"
#include "file.h"
#include "manifest.h" /* sha256_read */
#include "package.h"
#include "paths.h"
#include "shelf_parts.h"
#include "thread.h"
#include "trace.h"

struct shelf g_shelf = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};
#define g g_shelf

#define FRESH_S     3600 /* what was heard less than an hour ago is still good */
#define STACK_BYTES (1u << 20)

/* ------------------------------------------------------------------ */
/* What the two threads and the screen share, g.lock held              */

struct slot* shelf_slot(const char* id)
{
    for(int i = 0; i < g.nslots; i++)
        if(strcmp(g.slots[i].id, id) == 0)
            return &g.slots[i];
    return NULL;
}

struct heard* shelf_heard(const char* id, int make)
{
    for(int i = 0; i < g.nheard; i++)
        if(strcmp(g.heard[i].id, id) == 0)
            return &g.heard[i];
    if(!make || g.nheard == CATALOG_APPS)
        return NULL;
    struct heard* h = &g.heard[g.nheard++];
    memset(h, 0, sizeof(*h));
    snprintf(h->id, sizeof(h->id), "%s", id);
    return h;
}

/* The best there is for that app: the latest version; of two that are the
   same, the one that is here already, then the one that can be checked. */
const struct release* shelf_best(const struct slot* s, int* carried)
{
    const struct heard* h = shelf_heard(s->id, 0);
    const struct release* r = &s->known;
    if(h && (h->live.build > r->build || (h->live.build == r->build && (h->live.has_sha || !r->has_sha))))
        r = &h->live;
    *carried = h && h->carried.build && h->carried.build >= r->build;
    return *carried ? &h->carried : r;
}

void shelf_scan_one(struct slot* s)
{
    s->here = package_installed(&s->package, s->title_id, s->later[0] ? s->later : NULL);
}

/* ------------------------------------------------------------------ */
/* The catalog shown                                                   */

/* The slots of the catalog that comes, with what was going on in the ones
   it replaces. */
static void set_slots(const struct catalog* c)
{
    static struct slot was[CATALOG_APPS];
    int nwas = g.nslots;
    memcpy(was, g.slots, sizeof(was));
    memset(g.slots, 0, sizeof(g.slots));
    g.nslots = c->napps;
    for(int i = 0; i < c->napps; i++)
    {
        const struct catalog_app* a = &c->apps[i];
        struct slot* s = &g.slots[i];
        for(int k = 0; k < nwas; k++)
            if(strcmp(was[k].id, a->id) == 0)
                *s = was[k];
        snprintf(s->id, sizeof(s->id), "%s", a->id);
        snprintf(s->title_id, sizeof(s->title_id), "%s", a->title_id);
        snprintf(s->name, sizeof(s->name), "%s", a->name);
        snprintf(s->later, sizeof(s->later), "%s%s", a->later ? HALAL_ROOT : "", a->later ? a->later : "");
        s->known = a->known;
        shelf_scan_one(s);
    }
}

/* Shows the catalog of that text, which is kept: 0, or -1. */
static int show(char* text, size_t len)
{
    struct catalog c;
    if(catalog_read(&c, text, len, g.lang) != 0)
        return -1;
    pthread_mutex_lock(&g.lock);
    set_slots(&c);
    memcpy(g.date, c.date, sizeof(g.date));
    pthread_mutex_unlock(&g.lock);
    catalog_free(&g.catalog);
    g.catalog = c;
    if(g.text != text)
        free(g.text);
    g.text = text;
    g.text_len = len;
    return 0;
}

const struct catalog* shelf_catalog(void)
{
    return &g.catalog;
}

enum shelf_change shelf_step(void)
{
    pthread_mutex_lock(&g.lock);
    char* text = g.next;
    size_t len = g.next_len;
    int changed = g.changed;
    g.next = NULL;
    g.changed = 0;
    pthread_mutex_unlock(&g.lock);
    if(text && show(text, len) == 0)
        return SHELF_CATALOG;
    free(text);
    return changed ? SHELF_NEWS : SHELF_SAME;
}

void shelf_language(const char* lang)
{
    snprintf(g.lang, sizeof(g.lang), "%s", lang);
    show(g.text, g.text_len);
}

/* The catalog of the package, or the one kept from the last time when it
   is later. */
static int first_catalog(void)
{
    size_t len = 0, kept_len = 0;
    const uint8_t* packed = archive_find(g.setup.bundle, "catalog.json", &len);
    char *text = packed ? malloc(len + 1) : NULL, *kept = file_load(HALAL_CACHE "/catalog.json", CATALOG_BYTES, &kept_len);
    struct catalog a = {0}, b = {0};
    if(text)
    {
        memcpy(text, packed, len);
        text[len] = 0;
    }
    int ok = text && catalog_read(&a, text, len, "en") == 0, later = kept && catalog_read(&b, kept, kept_len, "en") == 0;
    later = later && (!ok || strcmp(b.date, a.date) > 0);
    catalog_free(&a);
    catalog_free(&b);
    if(later)
    {
        free(text);
        text = kept;
        len = kept_len;
    }
    else
        free(kept);
    if((ok || later) && show(text, len) == 0)
        return 0;
    free(text);
    return -1;
}

/* packages/list: a line for each package this one carries,
   "<id> <version> <size> <SHA-256> <file>". */
static void read_carried(void)
{
    char path[512], id[CATALOG_ID], version[RELEASE_VERSION], sha[2 * SHA256_SIZE + 1], file[ARCHIVE_NAME];
    unsigned long long size;
    int used = 0;
    if(!g.setup.carried)
        return;
    snprintf(path, sizeof(path), "%s/list", g.setup.carried);
    char* text = file_load(path, 16384, NULL);
    for(const char* p = text; p && sscanf(p, "%55s %15s %llu %64[0-9a-f] %55s %n", id, version, &size, sha, file, &used) == 5; p += used)
    {
        struct heard* h = catalog_name_ok(file) ? shelf_heard(id, 1) : NULL;
        if(!h)
            continue;
        struct release* r = &h->carried;
        r->build = release_build(version);
        r->size = size;
        r->has_sha = strlen(sha) == 2 * SHA256_SIZE && sha256_read(sha, r->sha) == 0;
        snprintf(r->version, sizeof(r->version), "%s", version);
        snprintf(r->url, sizeof(r->url), "%s/%s", g.setup.carried, file);
        trace("shelf: %s %s came with the package", id, version);
    }
    free(text);
}

/* ------------------------------------------------------------------ */
/* Opening and closing                                                 */

int shelf_connected(void)
{
    return conn_global_init(g.setup.roots, g.setup.roots_len) == 0;
}

int shelf_open(const struct shelf_setup* setup)
{
    g.setup = *setup;
    snprintf(g.lang, sizeof(g.lang), "%s", setup->lang);
    conn_slot_init(&g.scout_conn);
    conn_slot_init(&g.porter_conn);
    mkdir(HALAL_CACHE, 0777);
    mkdir(HALAL_DOWNLOADS, 0777);
    read_carried();
    if(first_catalog() != 0)
        return -1;
    shelf_recall_releases();
    g.end = 0;
    g.scouting = thread_start(&g.scout, STACK_BYTES, shelf_scout, NULL) == 0;
    g.porting = thread_start(&g.porter, STACK_BYTES, shelf_porter, NULL) == 0;
    if(!g.scouting || !g.porting)
        trace("shelf: a thread did not start (%d, %d)", g.scouting, g.porting);
    return 0;
}

void shelf_close(void)
{
    pthread_mutex_lock(&g.lock);
    g.end = 1;
    pthread_cond_broadcast(&g.wake);
    pthread_mutex_unlock(&g.lock);
    conn_abort(&g.scout_conn);
    conn_abort(&g.porter_conn);
    if(g.scouting)
        pthread_join(g.scout, NULL);
    if(g.porting)
        pthread_join(g.porter, NULL);
    catalog_free(&g.catalog);
    free(g.text);
    free(g.next);
    g.text = g.next = NULL;
    g.nslots = g.nheard = g.nimages = g.scouting = g.porting = g.refresh = g.changed = 0;
    g.news = NEWS_NONE;
    g.asked_at = 0;
}

/* ------------------------------------------------------------------ */
/* What the screen asks                                                */

void shelf_look(int i, struct shelf_app* out)
{
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&g.lock);
    if(i >= 0 && i < g.nslots)
    {
        const struct slot* s = &g.slots[i];
        out->here = s->here;
        out->build = s->package.build;
        if(s->here && s->package.build)
            shelf_version_text(s->package.build, out->version);
        out->offer = *shelf_best(s, &out->carried);
        out->newer = s->here && s->package.build && out->offer.build > s->package.build;
        out->task = s->task;
        out->trouble = s->trouble;
        out->code = s->code;
        out->done = s->done;
        out->total = s->total;
    }
    pthread_mutex_unlock(&g.lock);
}

/* 110 is 1.1, 92 is 0.9.2. */
void shelf_version_text(int build, char out[RELEASE_VERSION])
{
    int a = build / 100, b = build / 10 % 10, c = build % 10;
    if(c)
        snprintf(out, RELEASE_VERSION, "%d.%d.%d", a, b, c);
    else
        snprintf(out, RELEASE_VERSION, "%d.%d", a, b);
}

static int at_work(int task)
{
    return task == TASK_WAITING || task == TASK_BRINGING || task == TASK_INSTALLING || task == TASK_REMOVING;
}

static void ask(int i, int removing)
{
    pthread_mutex_lock(&g.lock);
    struct slot* s = i >= 0 && i < g.nslots ? &g.slots[i] : NULL;
    if(s && !at_work(s->task))
    {
        int carried;
        const struct release* r = shelf_best(s, &carried);
        s->task = TASK_WAITING;
        s->trouble = TROUBLE_NONE;
        s->code = 0;
        s->removing = removing;
        s->order = ++g.orders;
        s->done = 0;
        s->total = r->size;
        if(!removing && !r->build)
        {
            s->task = TASK_FAILED;
            s->trouble = TROUBLE_NOTHING;
        }
        pthread_cond_broadcast(&g.wake);
    }
    pthread_mutex_unlock(&g.lock);
}

void shelf_install(int i)
{
    ask(i, 0);
}

void shelf_remove(int i)
{
    ask(i, 1);
}

void shelf_cancel(int i)
{
    pthread_mutex_lock(&g.lock);
    struct slot* s = i >= 0 && i < g.nslots ? &g.slots[i] : NULL;
    if(s && s->task == TASK_WAITING)
        s->task = TASK_NONE;
    else if(s && s->task == TASK_BRINGING)
    {
        g.stop = 1;
        conn_abort(&g.porter_conn);
    }
    pthread_mutex_unlock(&g.lock);
}

void shelf_seen(int i)
{
    pthread_mutex_lock(&g.lock);
    if(i >= 0 && i < g.nslots && (g.slots[i].task == TASK_DONE || g.slots[i].task == TASK_FAILED))
        g.slots[i].task = TASK_NONE;
    pthread_mutex_unlock(&g.lock);
}

int shelf_start(int i, unsigned* code)
{
    char title_id[10] = "";
    *code = 0;
    pthread_mutex_lock(&g.lock);
    if(i >= 0 && i < g.nslots && g.slots[i].here)
        memcpy(title_id, g.slots[i].title_id, sizeof(title_id));
    pthread_mutex_unlock(&g.lock);
    return title_id[0] && g.setup.installer ? g.setup.installer->open(title_id, code) : -1;
}

int shelf_busy(void)
{
    int busy = 0;
    pthread_mutex_lock(&g.lock);
    for(int i = 0; i < g.nslots; i++)
        busy |= at_work(g.slots[i].task);
    pthread_mutex_unlock(&g.lock);
    return busy;
}

void shelf_scan(void)
{
    pthread_mutex_lock(&g.lock);
    for(int i = 0; i < g.nslots; i++)
        if(!at_work(g.slots[i].task))
            shelf_scan_one(&g.slots[i]);
    g.changed = 1;
    pthread_mutex_unlock(&g.lock);
}

void shelf_refresh(int asked)
{
    pthread_mutex_lock(&g.lock);
    long long now = (long long)time(NULL);
    int stale = !g.asked_at || now - g.asked_at > FRESH_S || now < g.asked_at;
    if(g.news != NEWS_ASKING && (asked || stale) && g.scouting)
    {
        g.news = NEWS_ASKING;
        g.refresh = 1;
        g.changed = 1;
        pthread_cond_broadcast(&g.wake);
    }
    pthread_mutex_unlock(&g.lock);
}

int shelf_news(void)
{
    pthread_mutex_lock(&g.lock);
    int news = g.news;
    pthread_mutex_unlock(&g.lock);
    return news;
}
