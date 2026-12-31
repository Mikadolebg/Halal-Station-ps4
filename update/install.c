#include "install.h"

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "file.h"
#include "trace.h"

#define LIST_MOST  8
#define KEPT       2            /* versions: the running one, and the one before */
#define READ_AGAIN (16u << 20)  /* a file up to that size is checked at every start; larger ones, their size */
#define PROGRAM    "eboot.bin"
#define MANIFEST   "manifest"

/* What is in versions/ changes hands under it: one thread puts a version
   there while the other tidies up. */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

/* A line of versions/list. */
struct entry
{
    int build;
    char version[VERSION_BYTES];
    uint8_t sha[SHA256_SIZE]; /* of its manifest */
};

/* ------------------------------------------------------------------ */
/* Paths and small files                                               */

static void in_versions(const struct install* in, const char* name, char out[INSTALL_PATH])
{
    snprintf(out, INSTALL_PATH, "%s/%s", in->versions, name);
}

static void in_version(const struct install* in, int build, const char* name, char out[INSTALL_PATH])
{
    snprintf(out, INSTALL_PATH, "%s/%d/%s", in->versions, build, name);
}

static void in_package(const struct install* in, const char* name, char out[INSTALL_PATH])
{
    snprintf(out, INSTALL_PATH, "%s/%s", in->package, name);
}

static int is_there(const char* path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* A folder of ours: files only. */
static void remove_folder(const char* path)
{
    char one[INSTALL_PATH + 256 + 2];
    DIR* d = opendir(path);
    for(struct dirent* e; d && (e = readdir(d));)
    {
        if(strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        snprintf(one, sizeof(one), "%s/%s", path, e->d_name);
        unlink(one);
    }
    if(d)
        closedir(d);
    rmdir(path);
}

/* The versions there are, the latest first: how many. */
static int read_list(const struct install* in, struct entry list[LIST_MOST])
{
    char path[INSTALL_PATH], sha[2 * SHA256_SIZE + 1];
    in_versions(in, "list", path);
    char* text = file_load(path, 4096, NULL);
    int n = 0, used = 0;
    for(const char* p = text; p && n < LIST_MOST; p += used)
    {
        struct entry e = {0};
        used = 0;
        if(sscanf(p, "%d %15s %64[0-9a-f] %n", &e.build, e.version, sha, &used) != 3 || !used)
            break;
        if(e.build > 0 && strlen(sha) == 2 * SHA256_SIZE && sha256_read(sha, e.sha) == 0)
            list[n++] = e;
    }
    free(text);
    return n;
}

static int write_list(const struct install* in, const struct entry* list, int n)
{
    char path[INSTALL_PATH], text[LIST_MOST * 128], sha[2 * SHA256_SIZE + 1];
    int len = 0;
    text[0] = 0;
    for(int i = 0; i < n; i++)
    {
        sha256_text(list[i].sha, sha);
        len += snprintf(text + len, sizeof(text) - (size_t)len, "%d %s %s\n", list[i].build, list[i].version, sha);
    }
    in_versions(in, "list", path);
    return file_replace(path, text, (size_t)len, 0644);
}

static void forget(const struct install* in, int build)
{
    struct entry list[LIST_MOST];
    char path[INSTALL_PATH];
    int n = read_list(in, list), kept = 0;
    for(int i = 0; i < n; i++)
        if(list[i].build != build)
            list[kept++] = list[i];
    if(write_list(in, list, kept) != 0)
        trace("update: the list of versions is not written");
    snprintf(path, sizeof(path), "%s/%d", in->versions, build);
    remove_folder(path);
}

/* "<build> <number>" in a file of versions/: the number, 0 when it is
   about another build. */
static int read_note(const struct install* in, const char* name, int build)
{
    char path[INSTALL_PATH];
    int of = 0, v = 0;
    in_versions(in, name, path);
    char* text = file_load(path, 64, NULL);
    if(text && sscanf(text, "%d %d", &of, &v) != 2)
        v = 0;
    free(text);
    return of == build ? v : 0;
}

static int write_note(const struct install* in, const char* name, int build, int v)
{
    char path[INSTALL_PATH], text[64];
    in_versions(in, name, path);
    return file_replace(path, text, (size_t)snprintf(text, sizeof(text), "%d %d\n", build, v), 0644);
}

/* ------------------------------------------------------------------ */
/* What is installed                                                   */

/* sha, unless NULL, is what the manifest must be. */
static int load_manifest(struct manifest* m, const char* path, const uint8_t* sha)
{
    size_t len = 0;
    uint8_t got[SHA256_SIZE];
    char* text = file_load(path, MANIFEST_BYTES, &len);
    int rc = text ? 0 : -1;
    if(text && sha)
    {
        sha256_of(text, len, got);
        rc = memcmp(got, sha, sizeof(got)) ? -1 : 0;
    }
    rc = rc ? rc : manifest_parse(m, text, len);
    free(text);
    return rc;
}

int install_open(struct install* in)
{
    char path[INSTALL_PATH];
    memset(&in->packed, 0, sizeof(in->packed));
    memset(&in->running, 0, sizeof(in->running));
    in_package(in, MANIFEST, path);
    if(load_manifest(&in->packed, path, NULL) != 0)
        return -1;
    int packaged = in->build == in->packed.build;
    if(!packaged)
        in_version(in, in->build, MANIFEST, path);
    if(load_manifest(&in->running, path, NULL) != 0 || in->running.build != in->build)
    {
        install_close(in);
        return -1;
    }
    return 0;
}

void install_close(struct install* in)
{
    manifest_free(&in->packed);
    manifest_free(&in->running);
}

/* The package has that very file. */
static int same_as_packed(const struct install* in, const struct manifest_file* f)
{
    const struct manifest_file* p = manifest_find(&in->packed, f->name);
    return p && p->size == f->size && memcmp(p->sha, f->sha, SHA256_SIZE) == 0;
}

void install_path(const struct install* in, const char* name, char out[INSTALL_PATH])
{
    const struct manifest_file* f = manifest_find(&in->running, name);
    if(!f || same_as_packed(in, f))
        in_package(in, name, out);
    else
        in_version(in, in->build, name, out);
}

/* The version is whole. */
static int whole(const struct install* in, const struct entry* e)
{
    char path[INSTALL_PATH];
    struct manifest m;
    struct stat st;
    uint8_t sha[SHA256_SIZE];
    in_version(in, e->build, MANIFEST, path);
    if(load_manifest(&m, path, e->sha) != 0)
        return 0;
    int ok = m.build == e->build && m.package <= in->packed.build && manifest_find(&m, PROGRAM);
    for(int i = 0; i < m.nfiles && ok; i++)
    {
        const struct manifest_file* f = &m.files[i];
        if(same_as_packed(in, f))
            continue;
        in_version(in, e->build, f->name, path);
        ok = f->size > READ_AGAIN ? stat(path, &st) == 0 && (uint64_t)st.st_size == f->size
                                  : sha256_file(path, f->size, sha) == 0 && memcmp(sha, f->sha, sizeof(sha)) == 0;
        if(!ok)
            trace("update: %s of %s is damaged", f->name, m.version);
    }
    manifest_free(&m);
    return ok;
}

/* Its program where the console runs it from. */
static int put_program(const struct install* in, int build)
{
    char path[INSTALL_PATH], folder[INSTALL_PATH];
    size_t len;
    in_version(in, build, PROGRAM, path);
    if(!is_there(path))
        in_package(in, PROGRAM, path);
    snprintf(folder, sizeof(folder), "%s", in->program);
    char* slash = strrchr(folder, '/');
    if(slash)
        *slash = 0;
    mkdir(folder, 0777);
    char* program = file_load(path, READ_AGAIN, &len);
    int rc = program ? file_replace(in->program, program, len, 0777) : -1;
    free(program);
    return rc;
}

/* How many times that version crashed since it last ran for long. */
static int crashes_of(const struct install* in, int build)
{
    char path[INSTALL_PATH];
    int n = 0;
    in_versions(in, INSTALL_CRASHED, path);
    char* text = file_load(path, 1 << 16, NULL);
    for(const char* p = text; p && *p; p += strcspn(p, "\n"), p += *p == '\n')
        n += atoi(p) == build;
    free(text);
    return n;
}

int install_latest(const struct install* in)
{
    struct entry list[LIST_MOST];
    return read_list(in, list) && list[0].build > in->build ? list[0].build : 0;
}

/* It is not offered again by itself, and one is told. */
static void refuse(const struct install* in, const struct entry* e)
{
    char path[INSTALL_PATH], text[64];
    in_versions(in, "refused", path);
    if(file_replace(path, text, (size_t)snprintf(text, sizeof(text), "%d %s 1\n", e->build, e->version), 0644) != 0)
        trace("update: that %s is given up is not written", e->version);
    in_versions(in, INSTALL_CRASHED, path);
    unlink(path);
    forget(in, e->build);
}

void install_refuse(struct install* in, int build)
{
    struct entry list[LIST_MOST];
    pthread_mutex_lock(&g_lock);
    int n = read_list(in, list);
    for(int i = 0; i < n; i++)
        if(list[i].build == build)
            refuse(in, &list[i]);
    pthread_mutex_unlock(&g_lock);
}

/* The first of the list, when it can start: its build; 0 when it cannot
   now; -1 when it never will. */
static int try_first(const struct install* in, const struct entry* e)
{
    int tries = read_note(in, "tries", e->build), crashes = crashes_of(in, e->build);
    if(tries >= INSTALL_TRIES || crashes >= INSTALL_CRASHES)
    {
        trace("update: %s is given up: started %d times in vain, crashed %d times", e->version, tries, crashes);
        refuse(in, e);
        return -1;
    }
    if(!whole(in, e))
    {
        forget(in, e->build);
        return -1;
    }
    /* The disk may be full, or refuse: another day. */
    if(write_note(in, "tries", e->build, tries + 1) == 0 && put_program(in, e->build) == 0)
        return e->build;
    trace("update: %s cannot be started now", e->version);
    return 0;
}

int install_pick(struct install* in)
{
    struct entry list[LIST_MOST];
    int build = -1;
    pthread_mutex_lock(&g_lock);
    for(int i = 0; i < LIST_MOST && build < 0; i++) /* one less in the list each time, unless the disk refuses */
        build = read_list(in, list) && list[0].build > in->build ? try_first(in, &list[0]) : 0;
    pthread_mutex_unlock(&g_lock);
    return build > 0 ? build : 0;
}

/* "<build> <version> <1: not said yet>" */
static int read_refused(const struct install* in, int* build, char version[VERSION_BYTES], int* unsaid)
{
    char path[INSTALL_PATH];
    in_versions(in, "refused", path);
    char* text = file_load(path, 64, NULL);
    int ok = text && sscanf(text, "%d %15s %d", build, version, unsaid) == 3;
    free(text);
    return ok;
}

int install_gave_up(struct install* in, char version[VERSION_BYTES])
{
    char path[INSTALL_PATH], text[64];
    int build, unsaid;
    if(!read_refused(in, &build, version, &unsaid) || !unsaid)
        return 0;
    in_versions(in, "refused", path);
    file_replace(path, text, (size_t)snprintf(text, sizeof(text), "%d %s 0\n", build, version), 0644);
    return 1;
}

int install_refused(const struct install* in, int build)
{
    char version[VERSION_BYTES];
    int refused, unsaid;
    return read_refused(in, &refused, version, &unsaid) && refused == build;
}

int install_ready(const struct install* in, const struct manifest* m, const char* text, size_t len)
{
    struct entry list[LIST_MOST];
    uint8_t sha[SHA256_SIZE];
    int ready = 0, n = read_list(in, list);
    sha256_of(text, len, sha);
    for(int i = 0; i < n; i++)
        ready |= list[i].build == m->build && memcmp(list[i].sha, sha, sizeof(sha)) == 0 && whole(in, &list[i]);
    return ready;
}

void install_lasts(struct install* in)
{
    char path[INSTALL_PATH];
    in_versions(in, INSTALL_CRASHED, path);
    unlink(path);
}

static void tidy_up(struct install* in)
{
    struct entry list[LIST_MOST];
    char path[INSTALL_PATH + 256 + 2];
    int n = read_list(in, list), kept = 0;
    if(read_note(in, "tries", in->build))
    {
        char tries[INSTALL_PATH];
        in_versions(in, "tries", tries);
        unlink(tries);
    }
    /* Those the package has caught up with, and those too old to go back
       to; one that is ready but was not started yet stays. */
    int older = 0;
    for(int i = 0; i < n; i++)
    {
        older += list[i].build <= in->build;
        if(list[i].build > in->packed.build && older <= KEPT)
            list[kept++] = list[i];
    }
    if(kept < n && write_list(in, list, kept) != 0)
        return;
    DIR* d = opendir(in->versions);
    for(struct dirent* e; d && (e = readdir(d));)
    {
        char* end;
        long build = strtol(e->d_name, &end, 10);
        int needed = build <= 0 || *end || (build == in->build && build != in->packed.build);
        for(int i = 0; i < kept; i++)
            needed |= list[i].build == build;
        if(needed)
            continue;
        snprintf(path, sizeof(path), "%s/%s", in->versions, e->d_name);
        remove_folder(path);
    }
    if(d)
        closedir(d);
}

void install_works(struct install* in)
{
    pthread_mutex_lock(&g_lock);
    tidy_up(in);
    pthread_mutex_unlock(&g_lock);
}

/* ------------------------------------------------------------------ */
/* Putting a version together                                           */

/* A piece that is on the console: in which file, and where. */
struct source
{
    const struct piece* piece;
    int file; /* in the running manifest, or the package's after them */
};

static const struct manifest_file* source_file(const struct install* in, int file)
{
    return file < in->running.nfiles ? &in->running.files[file] : &in->packed.files[file - in->running.nfiles];
}

static void source_path(const struct install* in, int file, char out[INSTALL_PATH])
{
    if(file < in->running.nfiles)
        install_path(in, in->running.files[file].name, out);
    else
        in_package(in, in->packed.files[file - in->running.nfiles].name, out);
}

static int source_find(const struct install* in, const struct piece* wanted, struct source* out)
{
    const struct manifest* const both[] = {&in->running, &in->packed};
    for(int k = 0; k < 2; k++)
        for(int f = 0; f < both[k]->nfiles; f++)
            for(int i = 0; i < both[k]->files[f].count; i++)
            {
                const struct piece* p = &both[k]->pieces[both[k]->files[f].first + i];
                if(p->size != wanted->size || memcmp(p->sha, wanted->sha, SHA256_SIZE) != 0)
                    continue;
                *out = (struct source){p, k ? in->running.nfiles + f : f};
                return 1;
            }
    return 0;
}

/* The same piece came earlier in the manifest: it is downloaded once. */
static int comes_before(const struct install* in, const struct manifest* m, int file, int piece)
{
    for(int f = 0; f <= file; f++)
    {
        if(same_as_packed(in, &m->files[f]))
            continue;
        int last = f == file ? piece : m->files[f].first + m->files[f].count;
        for(int i = m->files[f].first; i < last; i++)
            if(m->pieces[i].at == m->pieces[piece].at && m->pieces[i].size == m->pieces[piece].size)
                return 1;
    }
    return 0;
}

uint64_t install_missing(const struct install* in, const struct manifest* m)
{
    uint64_t bytes = 0;
    struct source s;
    for(int f = 0; f < m->nfiles; f++)
        for(int i = 0; i < m->files[f].count && !same_as_packed(in, &m->files[f]); i++)
        {
            int piece = m->files[f].first + i;
            if(!source_find(in, &m->pieces[piece], &s) && !comes_before(in, m, f, piece))
                bytes += m->pieces[piece].size;
        }
    return bytes;
}

/* Reads a piece where it should be, and checks it: 0, or -1. */
static int read_piece(int fd, uint64_t place, const struct piece* p, uint8_t* buf)
{
    uint8_t sha[SHA256_SIZE];
    if(fd < 0 || file_pread(fd, buf, p->size, place) != p->size)
        return -1;
    sha256_of(buf, p->size, sha);
    return memcmp(sha, p->sha, sizeof(sha)) ? -1 : 0;
}

static int write_piece(int fd, uint64_t place, const uint8_t* buf, size_t n)
{
    size_t done = 0;
    while(done < n)
    {
        ssize_t put = pwrite(fd, buf + done, n - done, (off_t)(place + done));
        if(put < 0 && errno == EINTR)
            continue;
        if(put <= 0)
            return -1;
        done += (size_t)put;
    }
    return 0;
}

static int by_place_in_pack(const void* a, const void* b)
{
    const struct missing *x = a, *y = b;
    return x->piece->at < y->piece->at ? -1 : x->piece->at > y->piece->at;
}

/* The piece from what is on the console, into its file. The sources stay
   open from one piece to the next. */
static int from_here(struct assembly* a, const struct missing* to, int fds[2 * MANIFEST_FILES], uint8_t* buf)
{
    struct source s;
    char path[INSTALL_PATH];
    if(!source_find(a->in, to->piece, &s))
        return -1;
    if(fds[s.file] == -1)
    {
        source_path(a->in, s.file, path);
        fds[s.file] = open(path, O_RDONLY);
        if(fds[s.file] < 0)
        {
            trace("update: %s cannot be read", source_file(a->in, s.file)->name);
            fds[s.file] = -2;
        }
    }
    if(fds[s.file] < 0 || read_piece(fds[s.file], s.piece->place, to->piece, buf) != 0)
        return -1;
    return write_piece(a->fds[to->file], to->piece->place, buf, to->piece->size);
}

/* Every piece: there from an earlier try, or here in another file, or to
   be downloaded. */
static void sort_pieces(struct assembly* a, uint8_t* buf)
{
    int fds[2 * MANIFEST_FILES];
    memset(fds, -1, sizeof(fds));
    for(int f = 0; f < a->m->nfiles; f++)
        for(int i = 0; i < a->m->files[f].count && a->fds[f] >= 0; i++)
        {
            struct missing one = {&a->m->pieces[a->m->files[f].first + i], f};
            if(read_piece(a->fds[f], one.piece->place, one.piece, buf) == 0 || from_here(a, &one, fds, buf) == 0)
                continue;
            a->missing[a->nmissing++] = one;
        }
    for(int i = 0; i < 2 * MANIFEST_FILES; i++)
        if(fds[i] >= 0)
            close(fds[i]);
    qsort(a->missing, (size_t)a->nmissing, sizeof(*a->missing), by_place_in_pack);
    for(int i = 0; i < a->nmissing; i++)
        a->bytes += i && a->missing[i].piece->at == a->missing[i - 1].piece->at ? 0 : a->missing[i].piece->size;
}

/* What an earlier try left of another version is of no use. */
static void remove_other_tries(const struct assembly* a)
{
    char path[INSTALL_PATH + 256 + 2];
    DIR* d = opendir(a->in->versions);
    for(struct dirent* e; d && (e = readdir(d));)
    {
        const char* dot = strrchr(e->d_name, '.');
        snprintf(path, sizeof(path), "%s/%s", a->in->versions, e->d_name);
        if(dot && strcmp(dot, ".part") == 0 && strcmp(path, a->folder) != 0)
            remove_folder(path);
    }
    if(d)
        closedir(d);
}

int assembly_open(struct assembly* a, const struct install* in, const struct manifest* m, const char* text, size_t len)
{
    char path[INSTALL_PATH + MANIFEST_NAME + 1];
    memset(a, 0, sizeof(*a));
    memset(a->fds, -1, sizeof(a->fds));
    a->in = in;
    a->m = m;
    a->text = text;
    a->len = len;
    snprintf(a->folder, sizeof(a->folder), "%s/%d.part", in->versions, m->build);
    remove_other_tries(a);
    mkdir(in->versions, 0777);
    mkdir(a->folder, 0777);
    uint8_t* buf = malloc(PIECE_BYTES);
    a->missing = malloc((size_t)(m->npieces ? m->npieces : 1) * sizeof(*a->missing));
    int ok = buf && a->missing;
    for(int f = 0; f < m->nfiles && ok; f++)
    {
        snprintf(path, sizeof(path), "%s/%s", a->folder, m->files[f].name);
        if(same_as_packed(in, &m->files[f]))
        {
            unlink(path); /* an earlier try may have needed it: another package was there */
            continue;
        }
        a->fds[f] = open(path, O_RDWR | O_CREAT, 0666);
        ok = a->fds[f] >= 0;
        if(!ok)
            trace("update: %s cannot be written (errno %d)", path, errno);
    }
    if(ok)
        sort_pieces(a, buf);
    free(buf);
    if(!ok)
        assembly_close(a);
    return ok ? 0 : -1;
}

int assembly_put(struct assembly* a, const struct missing* to, const void* data)
{
    uint8_t sha[SHA256_SIZE];
    sha256_of(data, to->piece->size, sha);
    if(memcmp(sha, to->piece->sha, sizeof(sha)) != 0)
    {
        trace("update: a piece of %s came damaged", a->m->files[to->file].name);
        return -1;
    }
    if(write_piece(a->fds[to->file], to->piece->place, data, to->piece->size) == 0)
        return 0;
    trace("update: %s is not written (errno %d)", a->m->files[to->file].name, errno);
    return -1;
}

/* The file has the right size, is on the disk, and is what it should be. */
static int seal(struct assembly* a, int f)
{
    char path[INSTALL_PATH + MANIFEST_NAME + 1];
    uint8_t sha[SHA256_SIZE];
    const struct manifest_file* file = &a->m->files[f];
    int ok = ftruncate(a->fds[f], (off_t)file->size) == 0 && fsync(a->fds[f]) == 0;
    ok = close(a->fds[f]) == 0 && ok;
    a->fds[f] = -1;
    snprintf(path, sizeof(path), "%s/%s", a->folder, file->name);
    if(ok && sha256_file(path, file->size, sha) == 0 && memcmp(sha, file->sha, sizeof(sha)) == 0)
        return 0;
    trace("update: %s is not what it should be", file->name);
    return -1;
}

/* The version takes its place. */
static int publish(struct assembly* a)
{
    char folder[INSTALL_PATH];
    struct entry list[LIST_MOST + 1], e = {.build = a->m->build};
    /* It leaves the list first when it was there: its folder changes. */
    if(install_refused(a->in, e.build))
    {
        in_versions(a->in, "refused", folder);
        unlink(folder);
    }
    forget(a->in, e.build);
    snprintf(folder, sizeof(folder), "%s/%d", a->in->versions, e.build);
    if(rename(a->folder, folder) != 0)
        return -1;
    snprintf(e.version, sizeof(e.version), "%s", a->m->version);
    sha256_of(a->text, a->len, e.sha);
    int n = read_list(a->in, list + 1), at = 0;
    /* In its place, the latest first. */
    for(list[0] = e; at < n && list[at + 1].build > e.build; at++)
    {
        list[at] = list[at + 1];
        list[at + 1] = e;
    }
    n = n + 1 > LIST_MOST ? LIST_MOST : n + 1;
    if(write_note(a->in, "tries", 0, 0) != 0 || write_list(a->in, list, n) != 0)
        return -1;
    trace("update: %s is ready", e.version);
    return 0;
}

int assembly_finish(struct assembly* a)
{
    char path[INSTALL_PATH + MANIFEST_NAME + 1];
    for(int f = 0; f < a->m->nfiles; f++)
        if(a->fds[f] >= 0 && seal(a, f) != 0)
            return -1;
    snprintf(path, sizeof(path), "%s/%s", a->folder, MANIFEST);
    if(file_replace(path, a->text, a->len, 0644) != 0)
        return -1;
    pthread_mutex_lock(&g_lock);
    int rc = publish(a);
    pthread_mutex_unlock(&g_lock);
    return rc;
}

void assembly_close(struct assembly* a)
{
    for(int f = 0; f < MANIFEST_FILES; f++)
        if(a->fds[f] >= 0)
            close(a->fds[f]);
    free(a->missing);
    memset(a, 0, sizeof(*a));
    memset(a->fds, -1, sizeof(a->fds));
}
