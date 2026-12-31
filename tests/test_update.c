/* The updates, from end to end: a server on this machine that cuts, damages
   and refuses what it sends, a program killed at any moment, versions that
   do not start. Whatever happens, there is a version that is whole. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "check.h"
#include "file.h"
#include "update.h"

extern const unsigned char ca_bundle[];
extern const size_t ca_bundle_size;

static char g_root[64], g_package[96], g_versions[96], g_program[96];

/* ------------------------------------------------------------------ */
/* Versions made up for the tests                                      */

#define FILES 3
static const char* const kNames[FILES] = {"eboot.bin", "translation.txt", "book.bin"};

struct blob
{
    uint8_t* data;
    size_t len;
};

struct made
{
    struct blob files[FILES];
    char* text; /* its manifest */
    struct blob pack;
};

static struct blob noise(size_t len, unsigned seed)
{
    struct blob b = {malloc(len), len};
    for(size_t i = 0; i < len; i++)
        b.data[i] = (uint8_t)(rand_r(&seed) >> 7);
    return b;
}

/* The same with more bytes in it at that place. */
static struct blob with(struct blob from, size_t at, const char* more)
{
    size_t n = strlen(more);
    struct blob b = {malloc(from.len + n), from.len + n};
    memcpy(b.data, from.data, at);
    memcpy(b.data + at, more, n);
    memcpy(b.data + at + n, from.data + at, from.len - at);
    return b;
}

/* The end of the piece that starts there: after a byte 0x5a, as the tool
   does with two. */
static size_t piece_end(struct blob b, size_t start)
{
    size_t at = start + 200;
    while(at < b.len && at < start + 3000 && b.data[at - 1] != 0x5a)
        at++;
    return at < b.len ? at : b.len;
}

static struct made make_version(struct blob eboot, struct blob translation, struct blob book, int build, int package)
{
    struct made v = {.files = {eboot, translation, book}};
    char sha_text[65], *body = malloc(1 << 20);
    uint8_t sha[32];
    int len = 0;
    v.pack.data = malloc(eboot.len + translation.len + book.len);
    for(int f = 0; f < FILES; f++)
    {
        sha256_of(v.files[f].data, v.files[f].len, sha);
        sha256_text(sha, sha_text);
        len += sprintf(body + len, "file %s %zu %s\n", kNames[f], v.files[f].len, sha_text);
        for(size_t at = 0; at < v.files[f].len;)
        {
            size_t end = piece_end(v.files[f], at);
            sha256_of(v.files[f].data + at, end - at, sha);
            sha256_text(sha, sha_text);
            len += sprintf(body + len, "%zu %zu %s\n", end - at, v.pack.len, sha_text);
            memcpy(v.pack.data + v.pack.len, v.files[f].data + at, end - at);
            v.pack.len += end - at;
            at = end;
        }
    }
    v.text = malloc((size_t)len + 200);
    sprintf(v.text, "halal-station-update 1\nversion 0.%d.%d\nbuild %d\npackage %d\npack %zu\n%send\n", build / 10, build % 10, build, package,
            v.pack.len, body);
    free(body);
    return v;
}

/* 93 is in the package; 94 has another program and a word more in a text;
   95 has a longer book, 96 only another program. */
static struct made g_made[4];
#define MADE(build) (&g_made[(build) - 93])

static void make_versions(void)
{
    struct blob eboot = noise(90000, 1), text = noise(60000, 2), book = noise(800000, 3);
    g_made[0] = make_version(eboot, text, book, 93, 93);
    g_made[1] = make_version(noise(91000, 4), with(text, 30000, "a word more"), book, 94, 93);
    g_made[2] = make_version(noise(92000, 5), with(text, 30000, "a word more"), with(book, 400000, "a page is longer"), 95, 93);
    g_made[3] = make_version(noise(70000, 6), text, book, 96, 95);
}

static void put_file(const char* folder, const char* name, const void* data, size_t len)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    CHECK_EQ_INT(file_replace(path, data, len, 0644), 0);
}

static void put_package(const struct made* v)
{
    for(int f = 0; f < FILES; f++)
        put_file(g_package, kNames[f], v->files[f].data, v->files[f].len);
    put_file(g_package, "manifest", v->text, strlen(v->text));
}

static void clean(void)
{
    char command[400];
    snprintf(command, sizeof(command), "chmod -R u+w %s; rm -rf %s; mkdir -p %s", g_root, g_root, g_package);
    CHECK_EQ_INT(system(command), 0);
    put_package(MADE(93));
}

static struct install installed(int build)
{
    struct install in = {.package = g_package, .versions = g_versions, .program = g_program, .build = build};
    CHECK_EQ_INT(install_open(&in), 0);
    return in;
}

static int same_file(const char* path, const struct blob* b)
{
    size_t len = 0;
    char* got = file_load(path, 1 << 24, &len);
    int same = got && len == b->len && memcmp(got, b->data, len) == 0;
    free(got);
    return same;
}

/* ------------------------------------------------------------------ */
/* The server                                                          */

enum fault
{
    FINE,
    CUTS,    /* closes the connection after so many bytes of an answer */
    DAMAGES, /* one byte is another one, always */
    DAMAGES_ONCE,
    GONE,    /* 404 */
    WHOLE,   /* gives all of the file when a part is asked for */
    ELSEWHERE, /* another part than the one asked for */
    SLOW     /* a little at a time */
};

static struct
{
    int fd, port;
    pthread_t thread;
    pthread_mutex_t lock;
    int fault, after;
    int latest;    /* the build released last */
    size_t served; /* bytes of the packs */
    int requests;
} srv = {.lock = PTHREAD_MUTEX_INITIALIZER, .latest = 93};

static void send_all(int fd, const void* data, size_t len)
{
    for(size_t done = 0; done < len;)
    {
        ssize_t put = send(fd, (const char*)data + done, len - done, MSG_NOSIGNAL);
        if(put <= 0)
            return;
        done += (size_t)put;
    }
}

static void serve_pack(int fd, const struct made* v, size_t from, size_t to, int fault, int after)
{
    char head[256];
    if(fault == WHOLE)
        from = 0, to = v->pack.len - 1;
    size_t len = to - from + 1, sent = fault == CUTS && len > (size_t)after ? (size_t)after : len;
    uint8_t* data = malloc(len);
    size_t start = fault == ELSEWHERE && from + len < v->pack.len ? from + 1 : from;
    memcpy(data, v->pack.data + start, len);
    if(fault == DAMAGES || fault == DAMAGES_ONCE)
        data[fault == DAMAGES ? 0 : len / 2] ^= 1;
    if(fault == WHOLE)
        snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n", len);
    else
        snprintf(head, sizeof(head), "HTTP/1.1 206 Partial Content\r\nContent-Length: %zu\r\nContent-Range: bytes %zu-%zu/%zu\r\n\r\n", len, start,
                 start + len - 1, v->pack.len);
    send_all(fd, head, strlen(head));
    size_t step = fault == SLOW ? 2000 : sent;
    for(size_t at = 0; at < sent; at += step)
    {
        send_all(fd, data + at, sent - at < step ? sent - at : step);
        if(fault == SLOW)
            usleep(1000);
    }
    free(data);
    pthread_mutex_lock(&srv.lock);
    srv.served += sent;
    pthread_mutex_unlock(&srv.lock);
}

static void answer(int fd)
{
    char rq[2048] = "", path[300] = "", *range;
    size_t n = 0;
    ssize_t got;
    while(n + 1 < sizeof(rq) && !strstr(rq, "\r\n\r\n") && (got = recv(fd, rq + n, sizeof(rq) - 1 - n, 0)) > 0)
        rq[n += (size_t)got] = 0;
    pthread_mutex_lock(&srv.lock);
    int fault = srv.fault, after = srv.after, latest = srv.latest, major, minor, build = 0;
    srv.requests++;
    sscanf(rq, "GET %299s", path);
    int pack = sscanf(path, "/r/download/v0.%d.%d/Halal-Station.update", &major, &minor) == 2;
    srv.fault = pack && fault == DAMAGES_ONCE ? FINE : fault;
    pthread_mutex_unlock(&srv.lock);
    char head[200];
    if(pack)
        build = major * 10 + minor;
    if(fault == GONE || (!pack && strcmp(path, "/r/latest/download/Halal-Station.manifest") != 0) || (pack && (build < 93 || build > 96)))
        send_all(fd, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n", 45);
    else if(!pack)
    {
        const char* text = MADE(latest)->text;
        snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n", strlen(text));
        send_all(fd, head, strlen(head));
        send_all(fd, text, strlen(text));
    }
    else
    {
        size_t from = 0, to = MADE(build)->pack.len - 1;
        if((range = strstr(rq, "Range: bytes=")))
            CHECK_EQ_INT(sscanf(range, "Range: bytes=%zu-%zu", &from, &to), 2);
        CHECK(from <= to && to < MADE(build)->pack.len);
        serve_pack(fd, MADE(build), from, to, fault, after);
    }
    close(fd);
}

static void* serve(void* arg)
{
    (void)arg;
    int fd;
    while((fd = accept(srv.fd, NULL, NULL)) >= 0)
        answer(fd);
    return NULL;
}

static void start_server(void)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(a);
    srv.fd = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(bind(srv.fd, (struct sockaddr*)&a, len) == 0 && listen(srv.fd, 16) == 0 && getsockname(srv.fd, (struct sockaddr*)&a, &len) == 0);
    srv.port = ntohs(a.sin_port);
    pthread_create(&srv.thread, NULL, serve, NULL);
}

static void server_does(int latest, int fault, int after)
{
    pthread_mutex_lock(&srv.lock);
    srv.latest = latest;
    srv.fault = fault;
    srv.after = after;
    srv.served = 0;
    srv.requests = 0;
    pthread_mutex_unlock(&srv.lock);
}

static size_t served(void)
{
    pthread_mutex_lock(&srv.lock);
    size_t n = srv.served;
    pthread_mutex_unlock(&srv.lock);
    return n;
}

/* ------------------------------------------------------------------ */

static void setup(const struct install* in)
{
    char releases[64];
    snprintf(releases, sizeof(releases), "http://127.0.0.1:%d/r", srv.port);
    update_setup(in, releases, (const char*)ca_bundle, ca_bundle_size);
}

/* Until it is over: the state. */
static int settled(void)
{
    struct update_status s = update_status();
    for(int i = 0; i < 6000 && (s.state == UPDATE_CHECKING || s.state == UPDATE_LOADING); i++, s = update_status())
        usleep(5000);
    return s.state;
}

static int check_now(int asked)
{
    update_check(asked);
    return settled();
}

static int fetch_now(void)
{
    update_fetch();
    return settled();
}

/* That version is the one that would start, whole. */
static void expect_version(int from, int build)
{
    struct install in = installed(from);
    CHECK_EQ_INT(install_pick(&in), build);
    if(build)
    {
        CHECK(same_file(g_program, &MADE(build)->files[0]));
        struct install then = installed(build);
        char path[INSTALL_PATH];
        for(int f = 0; f < FILES; f++)
        {
            install_path(&then, kNames[f], path);
            CHECK(same_file(path, &MADE(build)->files[f]));
        }
        install_works(&then);
        install_close(&then);
    }
    install_close(&in);
}

static int names_in(const char* folder)
{
    DIR* d = opendir(folder);
    int n = 0;
    for(struct dirent* e; d && (e = readdir(d));)
        n += e->d_name[0] != '.';
    if(d)
        closedir(d);
    return n;
}

/* ------------------------------------------------------------------ */

static void test_sha256(void)
{
    static const struct
    {
        const char *text, *sha;
    } known[] = {{"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
                 {"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
                 {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"}};
    uint8_t sha[32];
    char text[65];
    for(size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++)
    {
        sha256_of(known[i].text, strlen(known[i].text), sha);
        sha256_text(sha, text);
        CHECK(strcmp(text, known[i].sha) == 0);
    }
    struct sha256 s;
    sha256_begin(&s);
    char many[997];
    memset(many, 'a', sizeof(many));
    for(size_t left = 1000000; left;) /* in uneven parts */
    {
        size_t n = left < sizeof(many) ? left : sizeof(many);
        sha256_add(&s, many, n);
        left -= n;
    }
    sha256_end(&s, sha);
    sha256_text(sha, text);
    CHECK(strcmp(text, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);
}

static int parses(const char* text)
{
    struct manifest m;
    int rc = manifest_parse(&m, text, strlen(text));
    CHECK(rc == 0 || (!m.pieces && !m.nfiles));
    if(rc == 0)
        manifest_free(&m);
    return rc == 0;
}

static void test_manifest(void)
{
    const char* good = MADE(94)->text;
    CHECK(parses(good));
    size_t len = strlen(good);
    char* text = malloc(len + 200);
    for(size_t cut = 0; cut < len; cut += cut < 400 || cut > len - 200 ? 1 : 97) /* cut short anywhere */
    {
        memcpy(text, good, cut);
        text[cut] = 0;
        CHECK(!parses(text));
    }
    unsigned seed = 9;
    for(int i = 0; i < 3000; i++) /* one byte is another one: refused, or at least read without harm */
    {
        memcpy(text, good, len + 1);
        text[rand_r(&seed) % len] = (char)(1 + rand_r(&seed) % 255);
        parses(text);
    }
    free(text);
#define SHA "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
#define HEAD "halal-station-update 1\nversion 1.0\nbuild 100\npackage 93\npack 10\n"
    CHECK(parses(HEAD "file a 3 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(parses(HEAD "file a 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "end\n"));
    CHECK(!parses(HEAD "file ../a 3 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file .. 3 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a/b 3 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a 3 " SHA "\n2 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a 3 " SHA "\n4 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a 3 " SHA "\n3 8 " SHA "\nend\n")); /* past the pack */
    CHECK(!parses(HEAD "file a 3 " SHA "\n0 0 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a 3 " SHA "\n3 0 " SHA "\nfile a 3 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a 99999999999999999999999 " SHA "\n3 0 " SHA "\nend\n"));
    CHECK(!parses(HEAD "file a 3 " SHA "\n3 0 " SHA "\nend\nmore"));
    CHECK(!parses("halal-station-update 2\nversion 1.0\nbuild 100\npackage 93\npack 10\nfile a 0 " SHA "\nend\n"));
}

/* What is found, and what is said when nothing is. */
static void test_check(void)
{
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(93, FINE, 0);
    CHECK_EQ_INT(check_now(0), UPDATE_NONE);
    server_does(94, GONE, 0);
    CHECK_EQ_INT(check_now(1), UPDATE_NONE);
    server_does(94, FINE, 0);
    CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
    struct update_status s = update_status();
    CHECK(strcmp(s.version, "0.9.4") == 0 && !s.asked);
    /* The program is another one; of the text, one piece or two. */
    CHECK(s.bytes >= 91000 && s.bytes < 91000 + 6100);
    CHECK_EQ_INT(names_in(g_versions), 0); /* nothing was written */
    server_does(96, FINE, 0);
    CHECK_EQ_INT(check_now(1), UPDATE_FAILED); /* needs the package 95 */
    CHECK_EQ_INT(update_status().why, UPDATE_PACKAGE);
    static char other[] = "halal-station-update 1\nnot that\n"; /* the server may still be reading it */
    char* text = MADE(94)->text;
    MADE(94)->text = other;
    server_does(94, FINE, 0);
    CHECK_EQ_INT(check_now(1), UPDATE_FAILED);
    CHECK_EQ_INT(update_status().why, UPDATE_DAMAGED);
    MADE(94)->text = text;
    update_end();
    update_setup(&in, "http://127.0.0.1:1/r", (const char*)ca_bundle, ca_bundle_size); /* nobody there */
    CHECK_EQ_INT(check_now(1), UPDATE_FAILED);
    CHECK_EQ_INT(update_status().why, UPDATE_NO_ANSWER);
    CHECK_EQ_INT(fetch_now(), UPDATE_FAILED);
    update_end();
    install_close(&in);
}

static void test_update(void)
{
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(94, FINE, 0);
    CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
    size_t bytes = update_status().bytes;
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    CHECK(served() >= bytes && served() < 200000); /* and not the book */
    CHECK(update_status().done == bytes);
    char path[600];
    snprintf(path, sizeof(path), "%s/94/book.bin", g_versions);
    CHECK(access(path, F_OK) != 0); /* the package's is the same */
    expect_version(93, 94);
    expect_version(94, 0); /* it runs: nothing later */
    update_end();
    install_close(&in);
    /* From there to the next one: the text did not change any more, the
       book did a little. */
    in = installed(94);
    setup(&in);
    server_does(95, FINE, 0);
    CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
    CHECK(update_status().bytes < 92000 + 6100);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    CHECK(served() < 92000 + 6100 + 1);
    update_end();
    install_close(&in);
    expect_version(93, 95);
    /* A package installed by hand catches up: the versions beside it go. */
    put_package(MADE(95));
    in = installed(95);
    CHECK_EQ_INT(install_pick(&in), 0);
    install_works(&in);
    snprintf(path, sizeof(path), "%s/95", g_versions);
    CHECK(access(path, F_OK) != 0);
    snprintf(path, sizeof(path), "%s/94", g_versions);
    CHECK(access(path, F_OK) != 0);
    install_close(&in);
}

static void test_faults(void)
{
    static const int cuts[] = {0, 1, 500, 5000, 40000};
    for(size_t i = 1; i < sizeof(cuts) / sizeof(cuts[0]); i++)
    {
        clean();
        struct install in = installed(93);
        setup(&in);
        server_does(95, CUTS, cuts[i]);
        CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
        int state = cuts[i] >= 5000 ? UPDATE_READY : UPDATE_FAILED; /* less than a piece: it never ends */
        CHECK_EQ_INT(fetch_now(), state);
        if(state == UPDATE_READY)
            expect_version(93, 95);
        else
            expect_version(93, 0);
        update_end();
        install_close(&in);
    }
    static const struct
    {
        int fault, state, why;
    } others[] = {{DAMAGES, UPDATE_FAILED, UPDATE_DAMAGED},
                  {DAMAGES_ONCE, UPDATE_READY, 0},
                  {WHOLE, UPDATE_FAILED, UPDATE_NO_ANSWER},
                  {ELSEWHERE, UPDATE_FAILED, UPDATE_NO_ANSWER}};
    for(size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++)
    {
        clean();
        struct install in = installed(93);
        setup(&in);
        server_does(94, others[i].fault, 0);
        CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
        CHECK_EQ_INT(fetch_now(), others[i].state);
        CHECK_EQ_INT(update_status().why, others[i].why);
        expect_version(93, others[i].state == UPDATE_READY ? 94 : 0);
        /* The server is well again: it goes on from there. */
        server_does(94, FINE, 0);
        if(others[i].state == UPDATE_FAILED)
        {
            CHECK_EQ_INT(check_now(1), UPDATE_FOUND);
            CHECK_EQ_INT(fetch_now(), UPDATE_READY);
            expect_version(93, 94);
        }
        update_end();
        install_close(&in);
    }
    /* Nowhere to write. */
    clean();
    put_file(g_root, "versions", "", 0);
    struct install in = installed(93);
    setup(&in);
    CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
    CHECK_EQ_INT(fetch_now(), UPDATE_FAILED);
    CHECK_EQ_INT(update_status().why, UPDATE_DISK);
    update_end();
    install_close(&in);
}

static void test_cancel(void)
{
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(95, SLOW, 0);
    CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
    uint64_t all = update_status().bytes;
    update_fetch();
    while(update_status().state == UPDATE_LOADING && update_status().done < all / 3)
        usleep(500);
    update_cancel();
    CHECK_EQ_INT(settled(), UPDATE_FOUND);
    expect_version(93, 0);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    CHECK(update_status().bytes <= all * 2 / 3 + 3000); /* what had come is not asked for again */
    expect_version(93, 95);
    update_end();
    install_close(&in);
}

/* A version that never says it works. */
static void test_gives_up(void)
{
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(94, FINE, 0);
    check_now(0);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    char version[VERSION_BYTES];
    for(int i = 0; i < INSTALL_TRIES; i++)
    {
        CHECK_EQ_INT(install_pick(&in), 94);
        CHECK_EQ_INT(install_gave_up(&in, version), 0);
    }
    CHECK_EQ_INT(install_pick(&in), 0); /* that is enough */
    CHECK(install_gave_up(&in, version) == 1 && strcmp(version, "0.9.4") == 0);
    CHECK_EQ_INT(install_gave_up(&in, version), 0); /* said once */
    CHECK_EQ_INT(install_refused(&in, 94), 1);
    CHECK_EQ_INT(check_now(0), UPDATE_NONE); /* not offered again, */
    CHECK_EQ_INT(check_now(1), UPDATE_FOUND); /* unless one asks */
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    CHECK_EQ_INT(install_refused(&in, 94), 0);
    expect_version(93, 94);
    update_end();
    install_close(&in);
    /* The one after it does not start: 94 is back. */
    in = installed(94);
    setup(&in);
    server_does(95, FINE, 0);
    check_now(0);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    update_end();
    install_close(&in);
    in = installed(93);
    for(int i = 0; i < INSTALL_TRIES; i++)
        CHECK_EQ_INT(install_pick(&in), 95);
    CHECK_EQ_INT(install_pick(&in), 94);
    CHECK(install_gave_up(&in, version) == 1 && strcmp(version, "0.9.5") == 0);
    install_close(&in);
    expect_version(93, 94);
}

/* It starts, works, and crashes later on; or cannot be used at all. */
static void test_crashes(void)
{
    static const char* const crashed[] = {"94\n94\n", "94\n94\n95\n94\n"};
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(94, FINE, 0);
    check_now(0);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    CHECK_EQ_INT(install_latest(&in), 94);
    put_file(g_versions, INSTALL_CRASHED, crashed[0], strlen(crashed[0]));
    expect_version(93, 94);
    struct install then = installed(94);
    install_lasts(&then);
    install_close(&then);
    char path[600], version[VERSION_BYTES];
    snprintf(path, sizeof(path), "%s/%s", g_versions, INSTALL_CRASHED);
    CHECK(access(path, F_OK) != 0);
    put_file(g_versions, INSTALL_CRASHED, crashed[1], strlen(crashed[1]));
    CHECK_EQ_INT(install_pick(&in), 0);
    CHECK(install_gave_up(&in, version) == 1 && access(path, F_OK) != 0);
    /* Given up by hand. */
    CHECK_EQ_INT(check_now(1), UPDATE_FOUND);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    install_refuse(&in, 94);
    CHECK(install_latest(&in) == 0 && install_pick(&in) == 0 && install_refused(&in, 94));
    update_end();
    install_close(&in);
}

/* What was downloaded is not thrown away because the disk is full today,
   nor downloaded again when one looks again. */
static void test_kept(void)
{
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(94, FINE, 0);
    check_now(0);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    server_does(94, FINE, 0);
    CHECK_EQ_INT(check_now(1), UPDATE_FOUND);
    CHECK_EQ_INT(update_status().bytes, 0);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    CHECK_EQ_INT(served(), 0);
    char folder[600];
    snprintf(folder, sizeof(folder), "%s/self", g_root);
    put_file(g_root, "self", "", 0); /* a file where the folder should be */
    CHECK_EQ_INT(install_pick(&in), 0);
    CHECK_EQ_INT(install_latest(&in), 94);
    unlink(folder);
    expect_version(93, 94);
    update_end();
    install_close(&in);
}

/* A download stops half way through the book; a package installed by hand
   has that same book; the version is asked for again. */
static void test_leftovers(void)
{
    char path[600];
    clean();
    struct install in = installed(93);
    setup(&in);
    server_does(95, CUTS, 95000); /* the program, and some of what follows */
    check_now(0);
    update_fetch();
    while(update_status().state == UPDATE_LOADING && served() < 95000)
        usleep(500);
    update_cancel();
    settled();
    update_end();
    install_close(&in);
    snprintf(path, sizeof(path), "%s/95.part/book.bin", g_versions);
    CHECK(access(path, F_OK) == 0);
    struct made hand = make_version(MADE(94)->files[0], MADE(94)->files[1], MADE(95)->files[2], 94, 93);
    put_package(&hand);
    in = installed(94);
    setup(&in);
    server_does(95, FINE, 0);
    CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    update_end();
    install_close(&in);
    snprintf(path, sizeof(path), "%s/95/book.bin", g_versions);
    CHECK(access(path, F_OK) != 0);
    expect_version(94, 95);
    free(hand.text);
    free(hand.pack.data);
}

/* The app says it works while the new version takes its place. */
static void test_at_once(void)
{
    for(int i = 0; i < 12; i++)
    {
        clean();
        struct install in = installed(93);
        setup(&in);
        server_does(94, FINE, 0);
        check_now(0);
        update_fetch();
        while(update_status().state == UPDATE_LOADING)
            install_works(&in);
        CHECK_EQ_INT(settled(), UPDATE_READY);
        expect_version(93, 94);
        update_end();
        install_close(&in);
    }
}

/* A file that changed on the disk since. */
static void test_damaged_later(void)
{
    static const char* const files[] = {"94/eboot.bin", "94/translation.txt", "94/manifest", "list"};
    for(size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
        for(int how = 0; how < 3; how++)
        {
            clean();
            struct install in = installed(93);
            setup(&in);
            server_does(94, FINE, 0);
            check_now(0);
            CHECK_EQ_INT(fetch_now(), UPDATE_READY);
            char path[600];
            size_t len;
            snprintf(path, sizeof(path), "%s/%s", g_versions, files[i]);
            char* data = file_load(path, 1 << 24, &len);
            data[len / 2] ^= 1;
            if(how == 2)
                unlink(path);
            else
                CHECK_EQ_INT(file_replace(path, data, how ? len / 2 : len, 0644), 0);
            free(data);
            CHECK_EQ_INT(install_pick(&in), 0);
            install_works(&in);
            /* And it can be brought again. */
            CHECK_EQ_INT(check_now(0), UPDATE_FOUND);
            CHECK_EQ_INT(fetch_now(), UPDATE_READY);
            expect_version(93, 94);
            update_end();
            install_close(&in);
        }
}

/* Killed at any moment, as when the power goes: there is always a whole
   version, and the next try ends it. */
static void test_killed(void)
{
#ifndef __SANITIZE_THREAD__
    int ready = 0, before = 0;
    unsigned seed = 12;
    clean();
    fflush(stdout);
    for(int i = 0; i < 60; i++)
    {
        server_does(95, SLOW, 0);
        pid_t pid = fork();
        if(!pid)
        {
            struct install in = {.package = g_package, .versions = g_versions, .program = g_program, .build = 93};
            install_open(&in);
            install_pick(&in);
            setup(&in);
            check_now(1);
            fetch_now();
            _exit(0);
        }
        usleep(1000 * (rand_r(&seed) % 260));
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        struct install in = installed(93);
        int build = install_pick(&in);
        CHECK(build == 0 || build == 95);
        if(build)
            CHECK(same_file(g_program, &MADE(95)->files[0]));
        ready += build != 0;
        before += !build;
        install_close(&in);
        if(build)
            clean();
    }
    printf("killed 60 times: %d with the later version, %d with the one before\n", ready, before);
    CHECK(before > 10);
    server_does(95, FINE, 0);
    struct install in = installed(93);
    setup(&in);
    check_now(1);
    CHECK_EQ_INT(fetch_now(), UPDATE_READY);
    expect_version(93, 95);
    update_end();
    install_close(&in);
#endif
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    snprintf(g_root, sizeof(g_root), "/tmp/halal_update_%d", (int)getpid());
    snprintf(g_package, sizeof(g_package), "%s/package", g_root);
    snprintf(g_versions, sizeof(g_versions), "%s/versions", g_root);
    snprintf(g_program, sizeof(g_program), "%s/self/Halal-Station.self", g_root);
    mkdir(g_root, 0755);
    make_versions();
    start_server();
    test_sha256();
    test_manifest();
    test_check();
    test_update();
    test_faults();
    test_cancel();
    test_gives_up();
    test_crashes();
    test_kept();
    test_leftovers();
    test_at_once();
    test_damaged_later();
    test_killed();
    char command[128];
    snprintf(command, sizeof(command), "rm -rf %s", g_root);
    CHECK_EQ_INT(system(command), 0);
    return check_report("test_update");
}
