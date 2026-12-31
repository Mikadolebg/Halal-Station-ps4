#include "shelf_parts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "file.h"
#include "http.h"
#include "paths.h"
#include "trace.h"

/* The thread that asks what is new: the catalog, the last release of each
   app, the images that are not in the package. */

#define g g_shelf

#define TIMEOUT_MS    15000
#define ANSWER_MOST   (2u << 20)
#define IMAGE_MOST    (4u << 20)
#define IMAGES_FOLDER HALAL_CACHE "/images"

/* An answer kept whole in memory. */
struct answer
{
    char* data;
    size_t len, most;
};

static int collect(void* ctx, const void* data, size_t len)
{
    struct answer* a = ctx;
    if(a->len + len > a->most)
        return -1;
    char* more = realloc(a->data, a->len + len + 1);
    if(!more)
        return -1;
    a->data = more;
    memcpy(a->data + a->len, data, len);
    a->len += len;
    a->data[a->len] = 0;
    return 0;
}

/* The whole of what is at url: allocated, or NULL with the status of the
   answer, 0 when there was none. */
static char* get(const char* url, size_t most, size_t* len, int* status)
{
    struct answer a = {.most = most};
    struct http_response* rs = calloc(1, sizeof(*rs));
    int rc = HTTP_ERR_CONNECT;
    *status = 0;
    if(rs && shelf_connected())
    {
        struct http_request rq = {.url = url, .from = -1, .to = -1, .body = collect, .ctx = &a, .slot = &g.scout_conn, .timeout_ms = TIMEOUT_MS};
        rc = http_get(&rq, rs);
        *status = rs->status;
    }
    free(rs);
    if(rc == HTTP_OK && a.data)
    {
        *len = a.len;
        return a.data;
    }
    free(a.data);
    return NULL;
}

/* ------------------------------------------------------------------ */

/* The catalog of now, handed to the screen when it is a later one: 0, or
   -1 without an answer. *apps: what it holds, for the releases. */
static int ask_catalog(struct catalog* apps)
{
    char url[HTTP_MAX_URL];
    size_t len = 0;
    int status;
    snprintf(url, sizeof(url), "%s/catalog.json", g.setup.source);
    char* text = get(url, CATALOG_BYTES, &len, &status);
    if(!text)
        return -1;
    if(catalog_read(apps, text, len, "en") != 0)
    {
        trace("shelf: the catalog cannot be read (%zu bytes)", len);
        free(text);
        return -1;
    }
    trace("shelf: catalog of %s, %d apps", apps->date, apps->napps);
    pthread_mutex_lock(&g.lock);
    int later = strcmp(apps->date, g.date) > 0;
    pthread_mutex_unlock(&g.lock);
    if(!later) /* GitHub may still give the one before for a few minutes */
    {
        free(text);
        return 0;
    }
    if(file_replace(HALAL_CACHE "/catalog.json", text, len, 0644) != 0)
        trace("shelf: the catalog is not kept");
    pthread_mutex_lock(&g.lock);
    free(g.next);
    g.next = text;
    g.next_len = len;
    pthread_mutex_unlock(&g.lock);
    return 0;
}

static void release_path(const char* id, char out[512])
{
    snprintf(out, 512, HALAL_CACHE "/release-%s.json", id);
}

static void hear(const char* id, const struct release* r)
{
    pthread_mutex_lock(&g.lock);
    struct heard* h = shelf_heard(id, 1);
    if(h)
        h->live = *r;
    g.changed = 1;
    pthread_mutex_unlock(&g.lock);
}

void shelf_recall_releases(void)
{
    for(int i = 0; i < g.nslots; i++)
    {
        char path[512];
        size_t len;
        struct release r;
        release_path(g.slots[i].id, path);
        char* text = file_load(path, ANSWER_MOST, &len);
        if(text && release_read(&r, text, len) == 0)
            hear(g.slots[i].id, &r);
        free(text);
    }
}

/* 0, or -1 when GitHub did not answer. An app without a release is not a
   failure. */
static int ask_release(const struct catalog_app* a)
{
    char url[HTTP_MAX_URL], path[512];
    size_t len;
    int status;
    struct release r;
    snprintf(url, sizeof(url), "%s/%s/releases/latest", g.setup.releases, a->repo);
    char* text = get(url, ANSWER_MOST, &len, &status);
    if(!text)
    {
        trace("shelf: no release of %s (status %d)", a->id, status);
        return status == 404 ? 0 : -1;
    }
    if(release_read(&r, text, len) == 0)
    {
        trace("shelf: %s, last release %s, %llu bytes", a->id, r.version, (unsigned long long)r.size);
        hear(a->id, &r);
        release_path(a->id, path);
        file_replace(path, text, len, 0644);
    }
    free(text);
    return 0;
}

static int ended(void)
{
    pthread_mutex_lock(&g.lock);
    int end = g.end;
    pthread_mutex_unlock(&g.lock);
    return end;
}

static void refresh(void)
{
    struct catalog* apps = calloc(1, sizeof(*apps));
    int lost = !apps || ask_catalog(apps) != 0;
    /* A catalog that answers and releases that do not (GitHub answers so
       many times an hour): the ones the catalog knows are shown. */
    int silent = 0;
    for(int i = 0; !lost && i < apps->napps && !ended(); i++)
        silent += ask_release(&apps->apps[i]) != 0;
    if(silent)
        trace("shelf: %d releases not heard", silent);
    if(apps)
        catalog_free(apps);
    free(apps);
    pthread_mutex_lock(&g.lock);
    g.news = lost ? NEWS_LOST : NEWS_FRESH;
    if(!lost && !silent)
        g.asked_at = (long long)time(NULL);
    g.changed = 1;
    /* What could not be had before may be there now. */
    for(int i = 0; !lost && i < g.nimages; i++)
        if(g.images[i].state == IMAGE_LOST)
            g.images[i].state = IMAGE_WANTED;
    pthread_mutex_unlock(&g.lock);
}

/* ------------------------------------------------------------------ */
/* Images                                                              */

int shelf_image(const char* name, uint8_t** data, size_t* len)
{
    char path[512];
    if(!name || !catalog_name_ok(name))
        return -1;
    const uint8_t* packed = archive_find(g.setup.bundle, name, len);
    if(packed)
    {
        if(!(*data = malloc(*len + 1)))
            return -1;
        memcpy(*data, packed, *len);
        return 1;
    }
    snprintf(path, sizeof(path), IMAGES_FOLDER "/%s", name);
    if((*data = (uint8_t*)file_load(path, IMAGE_MOST, len)))
        return 1;
    int state = IMAGE_LOST;
    pthread_mutex_lock(&g.lock);
    struct image* im = NULL;
    for(int i = 0; i < g.nimages; i++)
        if(strcmp(g.images[i].name, name) == 0)
            im = &g.images[i];
    if(!im && g.nimages < IMAGES_MOST)
    {
        im = &g.images[g.nimages++];
        snprintf(im->name, sizeof(im->name), "%s", name);
        im->state = IMAGE_WANTED;
        pthread_cond_broadcast(&g.wake);
    }
    if(im)
        state = im->state;
    pthread_mutex_unlock(&g.lock);
    return state == IMAGE_LOST ? -1 : 0;
}

/* The next image wanted: 1 with its name. g.lock held. */
static int next_image(char name[ARCHIVE_NAME])
{
    for(int i = 0; i < g.nimages; i++)
        if(g.images[i].state == IMAGE_WANTED)
        {
            memcpy(name, g.images[i].name, ARCHIVE_NAME);
            return 1;
        }
    return 0;
}

static void bring_image(const char* name)
{
    char url[HTTP_MAX_URL], path[512];
    size_t len;
    int status;
    mkdir(IMAGES_FOLDER, 0777);
    snprintf(url, sizeof(url), "%s/images/%s", g.setup.source, name);
    snprintf(path, sizeof(path), IMAGES_FOLDER "/%s", name);
    char* data = get(url, IMAGE_MOST, &len, &status);
    int ok = data && file_replace(path, data, len, 0644) == 0;
    free(data);
    pthread_mutex_lock(&g.lock);
    for(int i = 0; i < g.nimages; i++)
        if(strcmp(g.images[i].name, name) == 0)
            g.images[i].state = ok ? IMAGE_HERE : IMAGE_LOST;
    g.changed = 1;
    pthread_mutex_unlock(&g.lock);
}

/* ------------------------------------------------------------------ */

void* shelf_scout(void* unused)
{
    char name[ARCHIVE_NAME];
    pthread_mutex_lock(&g.lock);
    while(!g.end)
    {
        if(g.refresh)
        {
            g.refresh = 0;
            pthread_mutex_unlock(&g.lock);
            refresh();
        }
        else if(next_image(name))
        {
            pthread_mutex_unlock(&g.lock);
            bring_image(name);
        }
        else
        {
            pthread_cond_wait(&g.wake, &g.lock);
            continue;
        }
        pthread_mutex_lock(&g.lock);
    }
    pthread_mutex_unlock(&g.lock);
    return unused;
}
