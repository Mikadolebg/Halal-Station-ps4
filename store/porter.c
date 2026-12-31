#include "shelf_parts.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "clock.h"
#include "file.h"
#include "http.h"
#include "paths.h"
#include "trace.h"

/* The thread that brings packages and has the console install them. A
   package is written beside the others with ".part" at the end of its
   name, checked, then renamed: the installer never sees one that is not
   whole. */

#define g g_shelf

#define TIMEOUT_MS   20000
#define TRIES        5
#define COPY_BYTES   (1u << 20)
#define PATH_MOST    512
#define STATUS_PART  206
#ifndef PAUSE_MS /* the tests do not wait that long */
#define PAUSE_MS     1500 /* before the second try, twice as long before the next */
#endif
#ifndef LOOK_MS
#define LOOK_MS      150  /* between two looks at the console's installer */
#endif
#define SETTLE_MS    30000 /* it says it is done a little before the app is there */
#ifndef STUCK_MS
#define STUCK_MS     (5 * 60 * 1000) /* without any progress, it will not end */
#endif

/* What it is asked for, on its own: the slots move when a catalog comes. */
struct job
{
    char id[CATALOG_ID], title_id[10], name[64];
    int removing, carried;
    struct release what;
    int trouble;
    unsigned code;
};

/* ------------------------------------------------------------------ */
/* What the screen is told                                             */

/* The work on it is over: how it ended, and what the console has of it
   now, both at once. */
static void tell(const struct job* job, int task)
{
    pthread_mutex_lock(&g.lock);
    struct slot* s = shelf_slot(job->id);
    if(s)
    {
        shelf_scan_one(s);
        s->task = task;
        s->trouble = job->trouble;
        s->code = job->code;
    }
    g.changed = 1;
    pthread_mutex_unlock(&g.lock);
}

static void tell_progress(const struct job* job, uint64_t done, uint64_t total)
{
    pthread_mutex_lock(&g.lock);
    struct slot* s = shelf_slot(job->id);
    if(s)
    {
        s->done = done;
        s->total = total;
    }
    pthread_mutex_unlock(&g.lock);
}

static int stopped(void)
{
    pthread_mutex_lock(&g.lock);
    int stop = g.stop || g.end;
    pthread_mutex_unlock(&g.lock);
    return stop;
}

/* The app closes: not the same as someone who gives up. */
static int leaving(void)
{
    pthread_mutex_lock(&g.lock);
    int end = g.end;
    pthread_mutex_unlock(&g.lock);
    return end;
}

static void pause_ms(int ms)
{
    for(; ms > 0 && !stopped(); ms -= 50)
        usleep(50 * 1000);
}

/* ------------------------------------------------------------------ */
/* Bringing a package                                                  */

struct delivery
{
    const struct job* job;
    int fd;
    uint64_t done;
    struct sha256 sha;
    int trouble;
};

static int put(struct delivery* d, const void* data, size_t len)
{
    const uint8_t* p = data;
    if(d->done + len > d->job->what.size)
    {
        d->trouble = TROUBLE_DAMAGED;
        return -1;
    }
    sha256_add(&d->sha, data, len);
    for(size_t left = len; left;)
    {
        ssize_t n = write(d->fd, p, left);
        if(n < 0 && errno == EINTR)
            continue;
        if(n <= 0)
        {
            trace("shelf: %s cannot be written (errno %d)", d->job->id, errno);
            d->trouble = TROUBLE_DISK;
            return -1;
        }
        p += n;
        left -= (size_t)n;
    }
    d->done += len;
    tell_progress(d->job, d->done, d->job->what.size);
    return 0;
}

/* From nothing. */
static int begin_again(struct delivery* d)
{
    d->done = 0;
    sha256_begin(&d->sha);
    return ftruncate(d->fd, 0) == 0 && lseek(d->fd, 0, SEEK_SET) == 0 ? 0 : -1;
}

static int arrive(void* ctx, const struct http_response* rs)
{
    struct delivery* d = ctx;
    if(rs->status == STATUS_PART && rs->from == (int64_t)d->done)
        return 0;
    if(rs->status == STATUS_PART)
        return -1;
    return d->done ? begin_again(d) : 0; /* a server that sends all of it */
}

static int receive(void* ctx, const void* data, size_t len)
{
    return put(ctx, data, len);
}

/* What an earlier try left is read again: its place in the SHA-256. */
static int go_on(struct delivery* d, uint8_t* buf)
{
    d->done = 0;
    sha256_begin(&d->sha);
    for(uint64_t at = 0;;)
    {
        size_t n = file_pread(d->fd, buf, COPY_BYTES, at);
        if(!n)
            break;
        if(d->done + n > d->job->what.size)
            return begin_again(d);
        sha256_add(&d->sha, buf, n);
        at += n;
        d->done = at;
    }
    tell_progress(d->job, d->done, d->job->what.size);
    return lseek(d->fd, (off_t)d->done, SEEK_SET) >= 0 ? 0 : -1;
}

/* Copies the package this one carries. */
static void copy(struct delivery* d, uint8_t* buf)
{
    int from = open(d->job->what.url, O_RDONLY);
    d->trouble = TROUBLE_DAMAGED;
    if(from < 0)
    {
        trace("shelf: %s cannot be opened (errno %d)", d->job->what.url, errno);
        return;
    }
    d->trouble = TROUBLE_NONE;
    while(!stopped() && d->done < d->job->what.size)
    {
        size_t n = file_pread(from, buf, COPY_BYTES, d->done);
        if(!n)
        {
            d->trouble = TROUBLE_DAMAGED;
            break;
        }
        if(put(d, buf, n) != 0)
            break;
    }
    close(from);
}

/* What is downloaded has to come from who it says, and to be known by its
   SHA-256. Only the tests have a server without TLS. */
static int trusted(const struct release* r)
{
    return r->has_sha && (strncmp(r->url, "https://", 8) == 0 || strncmp(g.setup.releases, "http://", 7) == 0);
}

/* Downloads it. A connection that breaks is opened again where it was, as
   long as something comes. */
static void download(struct delivery* d)
{
    struct http_response* rs = malloc(sizeof(*rs));
    int tries = 0;
    if(!trusted(&d->job->what))
    {
        trace("shelf: %s: no SHA-256, or not an https address", d->job->id);
        d->trouble = TROUBLE_DAMAGED;
        free(rs);
        return;
    }
    /* All of it may be there already. */
    d->trouble = d->done < d->job->what.size ? TROUBLE_NO_ANSWER : TROUBLE_NONE;
    while(rs && shelf_connected() && !stopped() && d->done < d->job->what.size && tries < TRIES)
    {
        uint64_t before = d->done;
        struct http_request rq = {.url = d->job->what.url, .from = d->done ? (int64_t)d->done : -1, .to = -1, .head = arrive, .body = receive,
                                  .ctx = d, .slot = &g.porter_conn, .timeout_ms = TIMEOUT_MS};
        d->trouble = TROUBLE_NONE;
        int rc = http_get(&rq, rs);
        if(d->trouble == TROUBLE_DISK || d->trouble == TROUBLE_DAMAGED)
            break;
        tries = d->done > before ? 0 : tries + 1;
        if(d->done == d->job->what.size)
            break;
        trace("shelf: %s stopped at %llu of %llu (%d, status %d)", d->job->id, (unsigned long long)d->done,
              (unsigned long long)d->job->what.size, rc, rs->status);
        d->trouble = TROUBLE_NO_ANSWER;
        pause_ms(PAUSE_MS << (tries ? tries - 1 : 0));
    }
    free(rs);
}

static void path_of(const struct job* job, const char* end, char out[PATH_MOST])
{
    snprintf(out, PATH_MOST, HALAL_DOWNLOADS "/%s-%d%s", job->title_id, job->what.build, end);
}

/* The packages of other versions of the same app are not needed any
   more. */
static void tidy(const struct job* job)
{
    char path[PATH_MOST + 256], own[64];
    DIR* dir = opendir(HALAL_DOWNLOADS);
    snprintf(own, sizeof(own), "%s-%d.", job->title_id, job->what.build);
    for(struct dirent* e; dir && (e = readdir(dir));)
    {
        size_t n = strlen(job->title_id);
        if(strncmp(e->d_name, job->title_id, n) != 0 || strncmp(e->d_name, own, strlen(own)) == 0)
            continue;
        /* A later one that the network cut waits for its next try. */
        if(e->d_name[n] == '-' && atoi(e->d_name + n + 1) > job->what.build)
            continue;
        snprintf(path, sizeof(path), HALAL_DOWNLOADS "/%s", e->d_name);
        unlink(path);
    }
    if(dir)
        closedir(dir);
}

/* Is what came what was announced: a package of that app. */
static int right_one(const struct delivery* d, const char* path)
{
    struct package p;
    uint8_t sha[SHA256_SIZE];
    struct sha256 all = d->sha;
    sha256_end(&all, sha);
    if(d->done != d->job->what.size || (d->job->what.has_sha && memcmp(sha, d->job->what.sha, sizeof(sha)) != 0))
        return 0;
    return package_read(&p, path) == 0 && strcmp(p.title_id, d->job->title_id) == 0;
}

/* Puts the whole package at path: 0, or -1 with job->trouble (none when
   it was stopped). */
static int bring(struct job* job, char path[PATH_MOST])
{
    char part[PATH_MOST];
    path_of(job, ".pkg", path);
    path_of(job, ".part", part);
    tidy(job);
    /* A whole one the console refused the last time: it is only read again. */
    rename(path, part);
    struct delivery d = {.job = job, .fd = open(part, O_RDWR | O_CREAT, 0666)};
    uint8_t* buf = malloc(COPY_BYTES);
    if(d.fd < 0 || !buf || go_on(&d, buf) != 0)
        d.trouble = TROUBLE_DISK;
    else if(job->carried)
        copy(&d, buf);
    else
        download(&d);
    free(buf);
    int stop = stopped();
    if(d.fd >= 0 && fsync(d.fd) != 0 && !d.trouble)
        d.trouble = TROUBLE_DISK;
    if(d.fd >= 0)
        close(d.fd);
    if(!d.trouble && !stop && !right_one(&d, part))
        d.trouble = TROUBLE_DAMAGED;
    if(!d.trouble && !stop && rename(part, path) != 0)
        d.trouble = TROUBLE_DISK;
    /* What is damaged, or not wanted any more, does not stay; what the
       network cut goes on from there the next time. */
    if(stop ? !leaving() : d.trouble == TROUBLE_DAMAGED || d.trouble == TROUBLE_DISK)
        unlink(part);
    job->trouble = stop ? TROUBLE_NONE : d.trouble;
    return stop || d.trouble ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* Installing it                                                       */

static int is_here(const struct job* job, uint64_t size)
{
    struct package p;
    return package_installed(&p, job->title_id, NULL) && (!size || p.size == size);
}

/* Until the app is where the console keeps them. */
static int settled(const struct job* job)
{
    for(long long end = clock_now_ms() + SETTLE_MS; clock_now_ms() < end; usleep(LOOK_MS * 1000))
        if(is_here(job, job->what.size))
            return 1;
    return 0;
}

static int refused(struct job* job, const char* what, unsigned code)
{
    trace("shelf: %s: %s refused (0x%08x)", job->id, what, code);
    job->trouble = TROUBLE_REFUSED;
    job->code = code;
    return -1;
}

static int install(struct job* job, const char* path)
{
    const struct installer* in = g.setup.installer;
    struct package p;
    unsigned code = 0;
    int work = -1;
    if(!in)
        return refused(job, "the installer", 0);
    if(package_read(&p, path) != 0 || in->begin(path, job->title_id, p.content_id, job->name, &work, &code) != 0)
        return refused(job, "the package", code);
    uint64_t done = 0, total = 0, last = 0;
    int rc;
    long long moved = clock_now_ms();
    while((rc = in->look(work, &done, &total, &code)) > 0)
    {
        long long now = clock_now_ms();
        if(done != last)
            moved = now;
        last = done;
        if(now - moved > STUCK_MS)
            return refused(job, "the installation, which stands still,", 0);
        tell_progress(job, done, total ? total : job->what.size);
        usleep(LOOK_MS * 1000);
    }
    if(rc < 0)
        return refused(job, "the installation", code);
    if(!settled(job))
        trace("shelf: %s is said to be installed, and is not seen", job->id);
    unlink(path);
    return 0;
}

/* ------------------------------------------------------------------ */

/* The first one asked for. g.lock held. */
static struct slot* next_one(void)
{
    struct slot* first = NULL;
    for(int i = 0; i < g.nslots; i++)
        if(g.slots[i].task == TASK_WAITING && (!first || g.slots[i].order < first->order))
            first = &g.slots[i];
    return first;
}

/* g.lock held. */
static void take_job(struct slot* s, struct job* job)
{
    memset(job, 0, sizeof(*job));
    memcpy(job->id, s->id, sizeof(job->id));
    memcpy(job->title_id, s->title_id, sizeof(job->title_id));
    memcpy(job->name, s->name, sizeof(job->name));
    job->removing = s->removing;
    job->what = *shelf_best(s, &job->carried);
    s->task = s->removing ? TASK_REMOVING : TASK_BRINGING;
    s->done = 0;
    s->total = job->what.size;
    g.stop = 0;
    g.changed = 1;
    conn_slot_reset(&g.porter_conn);
}

/* When the network fails and an earlier version came with this package,
   that one is installed. */
static int fall_back(struct job* job)
{
    pthread_mutex_lock(&g.lock);
    const struct heard* h = shelf_heard(job->id, 0);
    struct slot* s = shelf_slot(job->id);
    int yes = !job->carried && job->trouble == TROUBLE_NO_ANSWER && h && h->carried.build && s && !s->here;
    if(yes)
    {
        job->what = h->carried;
        job->carried = 1;
        job->trouble = TROUBLE_NONE;
    }
    pthread_mutex_unlock(&g.lock);
    return yes;
}

/* From here on, it cannot be stopped any more: 0 when it was, just
   before. */
static int commit(const struct job* job)
{
    pthread_mutex_lock(&g.lock);
    struct slot* s = shelf_slot(job->id);
    int go = !g.stop && !g.end;
    if(go && s)
    {
        s->task = TASK_INSTALLING;
        s->done = 0;
        s->total = job->what.size;
        g.changed = 1;
    }
    pthread_mutex_unlock(&g.lock);
    return go;
}

static void do_install(struct job* job)
{
    char path[PATH_MOST];
    trace("shelf: %s %s, %s", job->id, job->what.version, job->carried ? "from this package" : "from GitHub");
    int rc = bring(job, path);
    if(rc != 0 && fall_back(job))
        rc = bring(job, path);
    if(rc != 0)
    {
        tell(job, job->trouble ? TASK_FAILED : TASK_NONE);
        return;
    }
    if(!commit(job))
    {
        unlink(path);
        tell(job, TASK_NONE);
        return;
    }
    tell(job, install(job, path) == 0 ? TASK_DONE : TASK_FAILED);
}

static void do_remove(struct job* job)
{
    unsigned code = 0;
    if(!g.setup.installer || g.setup.installer->remove(job->title_id, &code) != 0)
        refused(job, "the removal", code);
    else
        for(long long end = clock_now_ms() + SETTLE_MS; is_here(job, 0) && clock_now_ms() < end;)
            usleep(LOOK_MS * 1000);
    tell(job, job->trouble ? TASK_FAILED : TASK_NONE);
}

void* shelf_porter(void* unused)
{
    struct job job;
    pthread_mutex_lock(&g.lock);
    while(!g.end)
    {
        struct slot* s = next_one();
        if(!s)
        {
            pthread_cond_wait(&g.wake, &g.lock);
            continue;
        }
        take_job(s, &job);
        pthread_mutex_unlock(&g.lock);
        if(job.removing)
            do_remove(&job);
        else
            do_install(&job);
        pthread_mutex_lock(&g.lock);
    }
    pthread_mutex_unlock(&g.lock);
    return unused;
}
