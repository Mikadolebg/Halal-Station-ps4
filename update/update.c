#include "update.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "conn.h"
#include "http.h"
#include "trace.h"

#define TIMEOUT_MS  15000
#define TRIES       4
#define GAP         (128u << 10)  /* fewer bytes than that between two pieces are downloaded with them: a request costs more */
#define STATUS_GONE 404
#define STACK_BYTES (1u << 20)
#ifndef PAUSE_MS /* the tests do not wait that long */
#define PAUSE_MS    1500          /* before the second try, twice as long before the next */
#endif

enum order
{
    NOTHING,
    CHECK,
    FETCH,
    END
};

static struct
{
    pthread_mutex_t lock;
    pthread_cond_t cond;
    pthread_t thread;
    int started, order, connected;
    struct update_status status;
    struct conn_slot slot;

    const struct install* in;
    char releases[HTTP_MAX_URL / 2];
    const char* roots;
    size_t roots_len;

    /* The version found; the thread's alone. */
    char* text;
    size_t len;
    struct manifest found;
} g = {.lock = PTHREAD_MUTEX_INITIALIZER, .cond = PTHREAD_COND_INITIALIZER};

static void set_state(int state, int why)
{
    pthread_mutex_lock(&g.lock);
    g.status.state = state;
    g.status.why = why;
    pthread_mutex_unlock(&g.lock);
}

struct update_status update_status(void)
{
    pthread_mutex_lock(&g.lock);
    struct update_status s = g.status;
    pthread_mutex_unlock(&g.lock);
    return s;
}

/* Waits, unless it is stopped meanwhile. */
static void pause_ms(int ms)
{
    for(; ms > 0 && !conn_slot_aborted(&g.slot); ms -= 50)
        usleep(50 * 1000);
}

/* ------------------------------------------------------------------ */
/* Checking                                                            */

static int collect(void* ctx, const void* data, size_t len)
{
    (void)ctx;
    if(g.len + len > MANIFEST_BYTES)
        return -1;
    memcpy(g.text + g.len, data, len);
    g.len += len;
    return 0;
}

static void drop_found(void)
{
    manifest_free(&g.found);
    free(g.text);
    g.text = NULL;
    g.len = 0;
}

static int connected(void)
{
    if(!g.connected)
        g.connected = conn_global_init(g.roots, g.roots_len) == 0;
    return g.connected;
}

/* What the latest release is made of, into g.found: 0, 1 when there is
   none, or -1 with *why. */
static int get_manifest(int* why)
{
    char url[HTTP_MAX_URL];
    struct http_response rs = {0};
    drop_found();
    *why = UPDATE_NO_ANSWER;
    g.text = malloc(MANIFEST_BYTES);
    if(!g.text || !connected())
        return -1;
    snprintf(url, sizeof(url), "%s/latest/download/Halal-Station.manifest", g.releases);
    struct http_request rq = {.url = url, .from = -1, .to = -1, .body = collect, .slot = &g.slot, .timeout_ms = TIMEOUT_MS};
    int rc = http_get(&rq, &rs);
    if(rc == HTTP_ERR_STATUS && rs.status == STATUS_GONE)
        return 1; /* released without updates */
    if(rc != HTTP_OK)
    {
        trace("update: no list of files (%d, status %d)", rc, rs.status);
        return -1;
    }
    *why = UPDATE_DAMAGED;
    if(manifest_parse(&g.found, g.text, g.len) == 0)
        return 0;
    trace("update: the list of files is damaged (%zu bytes)", g.len);
    return -1;
}

static void check(void)
{
    int why, rc = get_manifest(&why), asked = update_status().asked;
    if(rc < 0)
    {
        drop_found();
        set_state(UPDATE_FAILED, why);
        return;
    }
    int later = rc == 0 && g.found.build > g.in->build && (asked || !install_refused(g.in, g.found.build));
    trace("update: running %d, the latest is %d%s", g.in->build, g.found.build, later ? "" : ": nothing to do");
    if(!later)
    {
        drop_found();
        set_state(UPDATE_NONE, 0);
        return;
    }
    int package = g.found.package > g.in->packed.build, ready = !package && install_ready(g.in, &g.found, g.text, g.len);
    uint64_t bytes = ready ? 0 : install_missing(g.in, &g.found);
    pthread_mutex_lock(&g.lock);
    snprintf(g.status.version, sizeof(g.status.version), "%s", g.found.version);
    g.status.bytes = bytes;
    g.status.done = 0;
    g.status.state = package ? UPDATE_FAILED : UPDATE_FOUND;
    g.status.why = package ? UPDATE_PACKAGE : 0;
    pthread_mutex_unlock(&g.lock);
}

/* ------------------------------------------------------------------ */
/* Bringing it                                                         */

/* A stretch of the pack under way: the pieces in it, one after the
   other. */
struct stretch
{
    struct assembly* a;
    int next;       /* the first piece not whole yet */
    uint64_t at;    /* the place in the pack of the byte that comes next */
    uint8_t* piece; /* what came of it */
    size_t held;
    int why;
};

static int same_place(const struct missing* a, const struct missing* b)
{
    return a->piece->at == b->piece->at && a->piece->size == b->piece->size;
}

/* A piece is whole: it goes wherever it is wanted. */
static int put_piece(struct stretch* s)
{
    const struct missing* one = &s->a->missing[s->next];
    do
    {
        uint8_t sha[SHA256_SIZE];
        if(assembly_put(s->a, &s->a->missing[s->next], s->piece) != 0)
        {
            sha256_of(s->piece, one->piece->size, sha);
            s->why = memcmp(sha, one->piece->sha, sizeof(sha)) ? UPDATE_DAMAGED : UPDATE_DISK;
            return -1;
        }
        s->next++;
    } while(s->next < s->a->nmissing && same_place(one, &s->a->missing[s->next]));
    s->held = 0;
    pthread_mutex_lock(&g.lock);
    g.status.done += one->piece->size;
    pthread_mutex_unlock(&g.lock);
    return 0;
}

static int receive(void* ctx, const void* data, size_t len)
{
    struct stretch* s = ctx;
    const uint8_t* p = data;
    while(len && s->next < s->a->nmissing)
    {
        const struct piece* one = s->a->missing[s->next].piece;
        uint64_t wanted = one->at + s->held;
        /* What lies between two pieces is passed over. */
        size_t n = wanted > s->at ? (size_t)(wanted - s->at < len ? wanted - s->at : len) : one->size - s->held < len ? one->size - s->held : len;
        if(wanted <= s->at)
        {
            memcpy(s->piece + s->held, p, n);
            s->held += n;
        }
        s->at += n;
        p += n;
        len -= n;
        if(s->held == one->size && put_piece(s) != 0)
            return -1;
    }
    return 0;
}

/* A server that sends another part than the one asked for. */
static int right_part(void* ctx, const struct http_response* rs)
{
    const struct stretch* s = ctx;
    return rs->status == 206 && rs->from == (int64_t)s->at ? 0 : -1;
}

/* The end of the stretch that starts with that piece. */
static uint64_t stretch_end(const struct assembly* a, int first)
{
    uint64_t end = a->missing[first].piece->at + a->missing[first].piece->size;
    for(int i = first + 1; i < a->nmissing && a->missing[i].piece->at <= end + GAP; i++)
    {
        uint64_t to = a->missing[i].piece->at + a->missing[i].piece->size;
        end = to > end ? to : end;
    }
    return end;
}

/* All the pieces missing: 0, or -1 with *why. A connection that breaks is
   opened again where it was. */
static int get_pieces(struct assembly* a, int* why)
{
    char url[HTTP_MAX_URL];
    struct stretch s = {.a = a, .piece = malloc(PIECE_BYTES)};
    snprintf(url, sizeof(url), "%s/download/v%s/Halal-Station.update", g.releases, a->m->version);
    int tries = 0;
    *why = UPDATE_NO_ANSWER;
    while(s.piece && s.next < a->nmissing && tries < TRIES && !conn_slot_aborted(&g.slot))
    {
        struct http_response rs = {0};
        int before = s.next;
        s.held = 0;
        s.at = a->missing[s.next].piece->at;
        struct http_request rq = {.url = url, .from = (int64_t)s.at, .to = (int64_t)stretch_end(a, s.next) - 1, .head = right_part,
                                  .body = receive, .ctx = &s, .slot = &g.slot, .timeout_ms = TIMEOUT_MS};
        int rc = http_get(&rq, &rs);
        if(s.why == UPDATE_DISK)
        {
            *why = s.why;
            break;
        }
        tries = s.next > before ? 0 : tries + 1; /* as long as something comes */
        if(rc == HTTP_OK && s.next > before)
            continue;
        trace("update: the pieces stopped (%d, status %d), %d of %d there", rc, rs.status, s.next, a->nmissing);
        *why = s.why ? s.why : UPDATE_NO_ANSWER;
        s.why = 0;
        pause_ms(PAUSE_MS << (tries ? tries - 1 : 0));
    }
    int all = s.piece && s.next == a->nmissing;
    free(s.piece);
    return all ? 0 : -1;
}

static void fetch(void)
{
    struct assembly a;
    int why = UPDATE_DISK;
    if(!g.found.nfiles || g.found.package > g.in->packed.build || !connected())
    {
        set_state(UPDATE_FAILED, UPDATE_NO_ANSWER);
        return;
    }
    if(install_ready(g.in, &g.found, g.text, g.len))
    {
        set_state(UPDATE_READY, 0);
        return;
    }
    if(assembly_open(&a, g.in, &g.found, g.text, g.len) != 0)
    {
        set_state(UPDATE_FAILED, why);
        return;
    }
    pthread_mutex_lock(&g.lock);
    g.status.bytes = a.bytes;
    g.status.done = 0;
    pthread_mutex_unlock(&g.lock);
    trace("update: %s, %d pieces to download, %llu bytes", g.found.version, a.nmissing, (unsigned long long)a.bytes);
    int rc = get_pieces(&a, &why);
    if(rc == 0)
    {
        why = UPDATE_DISK;
        rc = assembly_finish(&a);
    }
    assembly_close(&a);
    if(rc != 0 && conn_slot_aborted(&g.slot))
        set_state(UPDATE_FOUND, 0); /* stopped: it can be asked for again */
    else
        set_state(rc ? UPDATE_FAILED : UPDATE_READY, rc ? why : 0);
}

/* ------------------------------------------------------------------ */

static void* work(void* arg)
{
    (void)arg;
    pthread_mutex_lock(&g.lock);
    while(g.order != END)
    {
        int order = g.order;
        if(order == NOTHING)
        {
            pthread_cond_wait(&g.cond, &g.lock);
            continue;
        }
        g.order = NOTHING;
        pthread_mutex_unlock(&g.lock);
        if(order == CHECK)
            check();
        else
            fetch();
        pthread_mutex_lock(&g.lock);
    }
    pthread_mutex_unlock(&g.lock);
    return NULL;
}

void update_setup(const struct install* in, const char* releases, const char* roots, size_t roots_len)
{
    g.in = in;
    snprintf(g.releases, sizeof(g.releases), "%s", releases);
    g.roots = roots;
    g.roots_len = roots_len;
    conn_slot_init(&g.slot);
    memset(&g.status, 0, sizeof(g.status));
}

/* The handshakes and the long addresses want more room than a thread has
   by default on the console. */
static int start_thread(void)
{
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, STACK_BYTES);
    int rc = pthread_create(&g.thread, &attr, work, NULL);
    pthread_attr_destroy(&attr);
    return rc;
}

/* The state says at once what was asked for. */
static void give_order(int order, int state)
{
    pthread_mutex_lock(&g.lock);
    int busy = g.status.state == UPDATE_CHECKING || g.status.state == UPDATE_LOADING;
    if(g.in && !busy)
    {
        conn_slot_reset(&g.slot);
        g.order = order;
        g.status.state = state;
        g.status.why = 0;
        if(!g.started && start_thread() != 0)
        {
            g.order = NOTHING;
            g.status.state = UPDATE_FAILED;
            g.status.why = UPDATE_NO_ANSWER;
        }
        else
            g.started = 1;
        pthread_cond_signal(&g.cond);
    }
    pthread_mutex_unlock(&g.lock);
}

void update_check(int asked)
{
    pthread_mutex_lock(&g.lock);
    g.status.asked = asked;
    pthread_mutex_unlock(&g.lock);
    give_order(CHECK, UPDATE_CHECKING);
}

void update_fetch(void)
{
    give_order(FETCH, UPDATE_LOADING);
}

void update_cancel(void)
{
    conn_abort(&g.slot);
}

void update_end(void)
{
    if(!g.started)
        return;
    pthread_mutex_lock(&g.lock);
    g.order = END;
    pthread_cond_signal(&g.cond);
    pthread_mutex_unlock(&g.lock);
    conn_abort(&g.slot);
    pthread_join(g.thread, NULL);
    g.started = 0;
    drop_found();
}
