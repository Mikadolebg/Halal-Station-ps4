#include "crew.h"

#include <pthread.h>

#include "thread.h"

#define MAX_HELPERS 5
#define WORTH_IT    60000 /* pixels: below, waking the others takes longer */
#define PARTS       12    /* small ones: whoever is late takes fewer */
#define STACK_BYTES (256u << 10)

static pthread_t g_helpers[MAX_HELPERS];
static int g_count, g_quit;
static pthread_t g_owner; /* the thread they help */
static pthread_mutex_t g_lock;
static pthread_cond_t g_begin, g_end;

/* The work under way: written under g_lock while nobody is on it. */
static struct
{
    void (*work)(const void* ctx, int y0, int y1);
    const void* ctx;
    int y0, rows;
    int next;       /* the next part to take */
    int busy;       /* helpers on it */
    unsigned order; /* goes up with each one */
} g_job;

static void take_parts(void)
{
    for(int i; (i = __atomic_fetch_add(&g_job.next, 1, __ATOMIC_RELAXED)) < PARTS;)
    {
        int a = g_job.y0 + g_job.rows * i / PARTS, b = g_job.y0 + g_job.rows * (i + 1) / PARTS;
        if(b > a)
            g_job.work(g_job.ctx, a, b);
    }
}

static void* help(void* unused)
{
    (void)unused;
    unsigned done = 0;
    pthread_mutex_lock(&g_lock);
    for(;;)
    {
        while(!g_quit && (g_job.order == done || __atomic_load_n(&g_job.next, __ATOMIC_RELAXED) >= PARTS))
        {
            done = g_job.order;
            pthread_cond_wait(&g_begin, &g_lock);
        }
        if(g_quit)
            break;
        done = g_job.order;
        g_job.busy++;
        pthread_mutex_unlock(&g_lock);
        take_parts();
        pthread_mutex_lock(&g_lock);
        if(--g_job.busy == 0)
            pthread_cond_signal(&g_end);
    }
    pthread_mutex_unlock(&g_lock);
    return 0;
}

int crew_start(int helpers)
{
    if(pthread_mutex_init(&g_lock, 0) != 0 || pthread_cond_init(&g_begin, 0) != 0 || pthread_cond_init(&g_end, 0) != 0)
        return -1;
    g_quit = 0;
    g_owner = pthread_self();
    g_job.next = PARTS;
    for(g_count = 0; g_count < helpers && g_count < MAX_HELPERS; g_count++)
        if(thread_start(&g_helpers[g_count], STACK_BYTES, help, 0) != 0)
            break;
    return g_count ? 0 : -1;
}

void crew_stop(void)
{
    if(!g_count)
        return;
    pthread_mutex_lock(&g_lock);
    g_quit = 1;
    pthread_cond_broadcast(&g_begin);
    pthread_mutex_unlock(&g_lock);
    for(int i = 0; i < g_count; i++)
        pthread_join(g_helpers[i], 0);
    g_count = 0;
}

void crew_rows(int y0, int y1, int width, void (*work)(const void* ctx, int y0, int y1), const void* ctx)
{
    if(y1 <= y0)
        return;
    if(!g_count || (y1 - y0) * width < WORTH_IT || !pthread_equal(pthread_self(), g_owner))
    {
        work(ctx, y0, y1);
        return;
    }
    pthread_mutex_lock(&g_lock);
    g_job.work = work;
    g_job.ctx = ctx;
    g_job.y0 = y0;
    g_job.rows = y1 - y0;
    __atomic_store_n(&g_job.next, 0, __ATOMIC_RELAXED);
    g_job.order++;
    pthread_cond_broadcast(&g_begin);
    pthread_mutex_unlock(&g_lock);
    take_parts();
    /* A helper that wakes up from here on finds no part left. */
    pthread_mutex_lock(&g_lock);
    while(g_job.busy)
        pthread_cond_wait(&g_end, &g_lock);
    pthread_mutex_unlock(&g_lock);
}
