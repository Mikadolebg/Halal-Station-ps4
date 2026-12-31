#include "gallery.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "maker.h"
#include "shelf.h"
#include "thread.h"
#include "trace.h"

#define PICTURES    192
#define HANDS       2 /* threads that bring them */
#define STACK_BYTES (512u << 10)
#define COMES_UP    0.28f /* seconds */
#define NAP_US      60000 /* between two looks for an image that is being fetched */

#ifdef HALAL_TESTS
int gallery_lag_us; /* each image takes that much longer: a computer is faster than the console */
char gallery_missed[RECIPE_MOST]; /* the last one that was not there */
#endif

enum picture_state
{
    NOTHING,
    WANTED,
    COMING, /* the shelf fetches it */
    READY,
    LOST
};

struct picture
{
    char name[RECIPE_MOST];
    int state;
    struct sprite sprite;
    float shown;      /* 0 to 1 */
    unsigned used;    /* the last frame that asked for it, */
    unsigned seen;    /* and the last one that showed it */
    unsigned tries;   /* to have it, while it is fetched */
    unsigned order;   /* when it was asked for the first time */
    int needed;       /* by the screen, and not only expected */
    int small;        /* it is quickly made */
    int busy;         /* a thread is on it */
};

static struct
{
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t hands[HANDS];
    int open, end; /* open: how many of them */
    const struct archive* art;
    size_t most;
    struct picture pictures[PICTURES];
    unsigned frame, drawn; /* now, and when the screen was last drawn */
    unsigned orders;
    int came, ahead, missing;
    int full; /* or nearly */
} g = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};

static size_t bytes_of(const struct sprite* s)
{
    return s ? (size_t)s->w * (size_t)s->h * 4 + bytes_of(s->half) : 0;
}

/* Unpacks the image of that name: 1, 0 while it is on its way, or -1. */
static int unpack(const char* name, struct sprite* out)
{
    size_t len = 0;
    uint8_t* data = NULL;
    const uint8_t* packed = g.art ? archive_find(g.art, name, &len) : NULL;
    if(!packed)
    {
        int rc = shelf_image(name, &data, &len);
        if(rc <= 0)
            return rc;
        packed = data;
    }
    int ok = sprite_read(out, packed, len, 1) == 0;
    free(data);
    if(!ok)
        trace("gallery: %s cannot be read", name);
    return ok ? 1 : -1;
}

/* Unpacks it, or makes it of others (app/maker.h): its state after that. */
static int bring(const char* name, struct sprite* out)
{
    int rc = maker_knows(name) ? maker_make(name, out, unpack) : unpack(name, out);
    return rc == 1 ? READY : rc == 0 ? COMING : LOST;
}

/* a before b: what the screen needs first, and of that what it asked for
   last, which is what one looks at; then the small ones, the icons, which
   one sees go missing; then in their order. */
static int goes_before(const struct picture* a, const struct picture* b)
{
    if(a->tries != b->tries) /* each of those that are fetched in its turn */
        return a->tries < b->tries;
    if(a->needed != b->needed)
        return a->needed;
    if(a->needed && a->used != b->used)
        return a->used > b->used;
    if(a->small != b->small)
        return a->small;
    return a->order < b->order;
}

/* One nobody is on. g.lock held. */
static struct picture* next_one(int state)
{
    struct picture* best = NULL;
    for(int i = 0; i < PICTURES; i++)
    {
        struct picture* p = &g.pictures[i];
        if(p->state == state && !p->busy && (!best || goes_before(p, best)))
            best = p;
    }
    return best;
}

static struct picture* find(const char* name)
{
    for(int i = 0; i < PICTURES; i++)
        if(g.pictures[i].state != NOTHING && strcmp(g.pictures[i].name, name) == 0)
            return &g.pictures[i];
    return NULL;
}

static void* work(void* unused)
{
    char name[RECIPE_MOST];
    thread_rank(RANK_PAGES);
    pthread_mutex_lock(&g.lock);
    while(!g.end)
    {
        struct picture* p = next_one(WANTED);
        int nap = !p && (p = next_one(COMING)) != NULL;
        if(!p)
        {
            pthread_cond_wait(&g.wake, &g.lock);
            continue;
        }
        memcpy(name, p->name, sizeof(name));
        p->busy = 1;
        pthread_mutex_unlock(&g.lock);
        if(nap)
            usleep(NAP_US);
        struct sprite s = {0};
        int state = bring(name, &s);
#ifdef HALAL_TESTS
        usleep((useconds_t)gallery_lag_us);
#endif
        pthread_mutex_lock(&g.lock);
        p = find(name);
        if(p && (p->state == WANTED || p->state == COMING))
        {
            p->state = state;
            p->tries += state == COMING;
            p->busy = 0;
            p->sprite = s;
            p->shown = p->needed ? 0 : 1;
            g.came |= state == READY && p->needed;
        }
        else
            sprite_free(&s);
    }
    pthread_mutex_unlock(&g.lock);
    return unused;
}

int gallery_open(const struct archive* art, size_t bytes)
{
    g.art = art;
    g.most = bytes;
    g.end = 0;
    for(g.open = 0; g.open < HANDS; g.open++)
        if(thread_start(&g.hands[g.open], STACK_BYTES, work, NULL) != 0)
            break;
    return g.open ? 0 : -1;
}

void gallery_close(void)
{
    pthread_mutex_lock(&g.lock);
    g.end = 1;
    pthread_cond_broadcast(&g.wake);
    pthread_mutex_unlock(&g.lock);
    while(g.open > 0)
        pthread_join(g.hands[--g.open], NULL);
    for(int i = 0; i < PICTURES; i++)
        sprite_free(&g.pictures[i].sprite);
    memset(g.pictures, 0, sizeof(g.pictures));
}

/* The picture nobody has asked for the longest, of those that are not on
   the screen; those that are ready alone, or all. g.lock held. */
static struct picture* oldest(int ready)
{
    struct picture* old = NULL;
    for(int i = 0; i < PICTURES; i++)
    {
        struct picture* p = &g.pictures[i];
        int shown = p->needed && p->seen >= g.drawn;
        if(p->state != NOTHING && (p->state == READY || !ready) && !shown && p->used < g.frame && (!old || p->used < old->used))
            old = p;
    }
    return old;
}

/* A slot for a new picture. g.lock held. */
static struct picture* room(void)
{
    for(int i = 0; i < PICTURES; i++)
        if(g.pictures[i].state == NOTHING)
            return &g.pictures[i];
    struct picture* old = oldest(0);
    if(old)
    {
        sprite_free(&old->sprite);
        memset(old, 0, sizeof(*old));
    }
    return old;
}

static const struct sprite* ask_for(const char* name, int* alpha, int needed)
{
    const struct sprite* s = NULL;
    float shown = 0;
    if(alpha)
        *alpha = 0;
    if(!name || !name[0])
        return NULL;
    pthread_mutex_lock(&g.lock);
    struct picture* p = find(name);
    if(!p && (p = room()))
    {
        snprintf(p->name, sizeof(p->name), "%s", name);
        p->state = WANTED;
        p->order = ++g.orders;
        p->small = maker_quick(name);
        pthread_cond_broadcast(&g.wake);
    }
    if(p)
    {
        p->used = g.frame;
        if(needed && !g.ahead)
        {
            p->needed = 1;
            p->seen = g.frame;
        }
        s = p->state == READY ? &p->sprite : NULL;
        shown = p->shown;
    }
    int missing = needed && (!p || p->state == WANTED);
    g.missing += missing;
#ifdef HALAL_TESTS
    if(missing)
        snprintf(gallery_missed, sizeof(gallery_missed), "%s", name);
#endif
    pthread_mutex_unlock(&g.lock);
    if(alpha)
        *alpha = s ? (int)(shown * (2 - shown) * 256.0f) : 0;
    return s;
}

const struct sprite* gallery_get(const char* name, int* alpha)
{
    return ask_for(name, alpha, 1);
}

void gallery_expect(const char* name)
{
    ask_for(name, NULL, 0);
}

void gallery_ahead(int on)
{
    pthread_mutex_lock(&g.lock);
    g.ahead = on;
    if(on)
        g.missing = 0;
    pthread_mutex_unlock(&g.lock);
}

void gallery_forget(void)
{
    pthread_mutex_lock(&g.lock);
    for(int i = 0; i < PICTURES; i++)
        if(g.pictures[i].state == WANTED && !g.pictures[i].needed && !g.pictures[i].busy)
            memset(&g.pictures[i], 0, sizeof(g.pictures[i]));
    pthread_mutex_unlock(&g.lock);
}

int gallery_idle(void)
{
    int idle = 1;
    pthread_mutex_lock(&g.lock);
    for(int i = 0; i < PICTURES; i++)
        idle &= g.pictures[i].state != WANTED;
    pthread_mutex_unlock(&g.lock);
    return idle;
}

int gallery_full(void)
{
    pthread_mutex_lock(&g.lock);
    int full = g.full;
    pthread_mutex_unlock(&g.lock);
    return full;
}

int gallery_missing(void)
{
    pthread_mutex_lock(&g.lock);
    int missing = g.missing;
    pthread_mutex_unlock(&g.lock);
    return missing;
}

void gallery_drawing(void)
{
    pthread_mutex_lock(&g.lock);
    g.drawn = g.frame;
    g.missing = 0;
    pthread_mutex_unlock(&g.lock);
}

int gallery_step(float dt)
{
    pthread_mutex_lock(&g.lock);
    int moved = g.came;
    size_t all = 0;
    g.came = 0;
    for(int i = 0; i < PICTURES; i++)
    {
        struct picture* p = &g.pictures[i];
        all += p->state == READY ? bytes_of(&p->sprite) : 0;
        if(p->state != READY || p->shown >= 1.0f || p->used != g.frame)
            continue;
        p->shown = p->shown + dt / COMES_UP > 1.0f ? 1.0f : p->shown + dt / COMES_UP;
        moved = 1;
    }
    while(all > g.most)
    {
        struct picture* old = oldest(1);
        if(!old)
            break;
        all -= bytes_of(&old->sprite);
        sprite_free(&old->sprite);
        memset(old, 0, sizeof(*old));
    }
    g.full = all > g.most / 8 * 7;
    g.frame++;
    pthread_mutex_unlock(&g.lock);
    return moved;
}

void gallery_retry(void)
{
    pthread_mutex_lock(&g.lock);
    for(int i = 0; i < PICTURES; i++)
        if(g.pictures[i].state == LOST)
            g.pictures[i].state = WANTED;
    pthread_cond_broadcast(&g.wake);
    pthread_mutex_unlock(&g.lock);
}

void gallery_wait(void)
{
    while(!gallery_idle())
        usleep(1000);
}
