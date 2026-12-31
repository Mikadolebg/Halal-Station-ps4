/* The shelf from end to end: a server on this machine that cuts, damages
   and refuses, a console's installer made up. */
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
#include "clock.h"
#include "conn.h"
#include "file.h"
#include "make_package.h"
#include "paths.h"
#include "sha256.h"
#include "shelf.h"

/* ------------------------------------------------------------------ */
/* The server                                                          */

struct page
{
    char path[64];
    uint8_t* data;
    size_t len;
};

static struct
{
    pthread_mutex_t lock;
    int fd, port, end;
    pthread_t thread;
    struct page pages[16];
    int npages;
    int cut_after;  /* bytes of a body, then the line is cut; 0: never */
    int cuts;       /* that many times */
    int no_ranges;  /* always answers with all of it */
    int down;       /* accepts, and says nothing */
    int slow_us;    /* between two parts */
    int asked, asked_ranges;
} s = {.lock = PTHREAD_MUTEX_INITIALIZER};

static void set_page(const char* path, const void* data, size_t len)
{
    pthread_mutex_lock(&s.lock);
    int i = 0;
    while(i < s.npages && strcmp(s.pages[i].path, path) != 0)
        i++;
    if(i == s.npages)
        s.npages++;
    else
        free(s.pages[i].data);
    snprintf(s.pages[i].path, sizeof(s.pages[i].path), "%s", path);
    s.pages[i].data = malloc(len + 1);
    memcpy(s.pages[i].data, data, len);
    s.pages[i].len = len;
    pthread_mutex_unlock(&s.lock);
}

static void answer(int fd)
{
    char rq[4096], path[256] = "", head[256];
    size_t n = 0;
    for(ssize_t got; n < sizeof(rq) - 1 && (got = recv(fd, rq + n, sizeof(rq) - 1 - n, 0)) > 0;)
    {
        n += (size_t)got;
        rq[n] = 0;
        if(strstr(rq, "\r\n\r\n"))
            break;
    }
    rq[n] = 0;
    sscanf(rq, "GET %255s", path);
    pthread_mutex_lock(&s.lock);
    s.asked++;
    int down = s.down, slow = s.slow_us;
    unsigned long long from = 0;
    const char* range = s.no_ranges ? NULL : strstr(rq, "Range: bytes=");
    if(range && sscanf(range, "Range: bytes=%llu", &from) == 1)
        s.asked_ranges++;
    uint8_t* data = NULL;
    size_t len = 0;
    for(int i = 0; i < s.npages; i++)
        if(strcmp(s.pages[i].path, path) == 0)
        {
            len = s.pages[i].len;
            data = malloc(len + 1);
            memcpy(data, s.pages[i].data, len);
        }
    size_t stop = len;
    if(s.cuts > 0 && len > (size_t)s.cut_after)
    {
        s.cuts--;
        stop = (size_t)from + (size_t)s.cut_after < len ? (size_t)from + (size_t)s.cut_after : len;
    }
    pthread_mutex_unlock(&s.lock);
    if(!down)
    {
        if(!data)
            snprintf(head, sizeof(head), "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
        else if(range)
            snprintf(head, sizeof(head), "HTTP/1.1 206 Partial Content\r\nContent-Length: %zu\r\nContent-Range: bytes %llu-%zu/%zu\r\n\r\n",
                     len - (size_t)from, from, len - 1, len);
        else
            snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n", len);
        send(fd, head, strlen(head), MSG_NOSIGNAL);
        for(size_t at = (size_t)from; data && at < stop;)
        {
            size_t part = stop - at < 65536 ? stop - at : 65536;
            ssize_t put = send(fd, data + at, part, MSG_NOSIGNAL);
            if(put <= 0)
                break;
            at += (size_t)put;
            if(slow)
                usleep((useconds_t)slow);
        }
    }
    free(data);
    close(fd);
}

static void* serve(void* unused)
{
    for(;;)
    {
        int fd = accept(s.fd, NULL, NULL);
        pthread_mutex_lock(&s.lock);
        int end = s.end;
        pthread_mutex_unlock(&s.lock);
        if(end || fd < 0)
        {
            if(fd >= 0)
                close(fd);
            return unused;
        }
        answer(fd);
    }
}

static void start_server(void)
{
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(at);
    s.fd = socket(AF_INET, SOCK_STREAM, 0);
    bind(s.fd, (struct sockaddr*)&at, sizeof(at));
    listen(s.fd, 16);
    getsockname(s.fd, (struct sockaddr*)&at, &len);
    s.port = ntohs(at.sin_port);
    pthread_create(&s.thread, NULL, serve, NULL);
}

/* What the server was asked, read under its lock. */
static int count(const int* of)
{
    pthread_mutex_lock(&s.lock);
    int n = *of;
    pthread_mutex_unlock(&s.lock);
    return n;
}

static void set_mood(int cut_after, int cuts, int no_ranges, int down, int slow_us)
{
    pthread_mutex_lock(&s.lock);
    s.cut_after = cut_after, s.cuts = cuts, s.no_ranges = no_ranges, s.down = down, s.slow_us = slow_us;
    s.asked = s.asked_ranges = 0;
    pthread_mutex_unlock(&s.lock);
}

/* ------------------------------------------------------------------ */
/* The console's installer                                             */

static struct
{
    char path[512], title_id[10];
    int looks, refuse_begin, fail_after, begun, removed, opened;
} c;

static int c_begin(const char* path, const char* title_id, const char* content_id, const char* name, int* task, unsigned* code)
{
    CHECK(strstr(content_id, title_id) != NULL && name[0]);
    snprintf(c.path, sizeof(c.path), "%s", path);
    snprintf(c.title_id, sizeof(c.title_id), "%s", title_id);
    c.looks = 0;
    c.begun++;
    *task = 42;
    *code = c.refuse_begin ? 0x80990001u : 0;
    return c.refuse_begin ? -1 : 0;
}

static int c_look(int task, uint64_t* done, uint64_t* total, unsigned* code)
{
    CHECK_EQ_INT(task, 42);
    size_t len;
    *done = (uint64_t)++c.looks * 100;
    *total = 300;
    if(c.fail_after && c.looks >= c.fail_after)
    {
        *code = 0x80990014u;
        return -1;
    }
    if(c.looks < 3)
        return 1;
    char folder[512], to[600];
    snprintf(folder, sizeof(folder), HALAL_APPS "/%s", c.title_id);
    mkdir(folder, 0777);
    snprintf(to, sizeof(to), "%s/app.pkg", folder);
    char* data = file_load(c.path, 64u << 20, &len);
    CHECK(data != NULL);
    if(data)
        file_replace(to, data, len, 0644);
    free(data);
    return 0;
}

static int c_remove(const char* title_id, unsigned* code)
{
    char path[512];
    *code = 0;
    c.removed++;
    snprintf(path, sizeof(path), HALAL_APPS "/%s/app.pkg", title_id);
    return unlink(path);
}

static int c_open(const char* title_id, unsigned* code)
{
    CHECK(strcmp(title_id, "TEST00001") == 0);
    *code = 0;
    c.opened++;
    return 0;
}

static const struct installer kInstaller = {c_begin, c_look, c_remove, c_open};

/* ------------------------------------------------------------------ */

static char g_source[64], g_releases[64];
static struct archive g_bundle;
static struct shelf_setup g_setup;

static char g_known[65]; /* the SHA-256 the catalog gives, "" for none */

static void know(const uint8_t* data, size_t len)
{
    uint8_t raw[SHA256_SIZE];
    sha256_of(data, len, raw);
    for(int i = 0; i < SHA256_SIZE; i++)
        snprintf(g_known + 2 * i, 3, "%02x", raw[i]);
}

/* A catalog whose one app has that release known, none when version is
   NULL. */
static void catalog_text(char* out, size_t cap, const char* date, const char* version, size_t size, const char* more)
{
    char known[400] = "";
    if(version)
        snprintf(known, sizeof(known), ",\"release\":{\"version\":\"%s\",\"url\":\"%s/%s.pkg\",\"size\":%zu,\"sha256\":\"%s\"}", version, g_source, version, size, g_known);
    snprintf(out, cap,
             "{\"format\":\"halal-station/1\",\"date\":\"%s\",\"apps\":[{\"id\":\"one\",\"title_id\":\"TEST00001\",\"repo\":\"o/one\","
             "\"name\":\"One\"%s}%s]}",
             date, known, more);
}

static void bundle(const char* text)
{
    size_t len = strlen(text), head = 8 + ARCHIVE_NAME + 8;
    uint8_t* data = calloc(1, head + len);
    memcpy(data, "HSTN", 4);
    put_le(data + 4, 1, 4);
    snprintf((char*)data + 8, ARCHIVE_NAME, "catalog.json");
    put_le(data + 8 + ARCHIVE_NAME, (uint32_t)head, 4);
    put_le(data + 12 + ARCHIVE_NAME, (uint32_t)len, 4);
    memcpy(data + head, text, len);
    file_replace(HALAL_ROOT "/catalog.bin", data, head + len, 0644);
    free(data);
    archive_close(&g_bundle);
    CHECK_EQ_INT(archive_open(&g_bundle, HALAL_ROOT "/catalog.bin"), 0);
}

static void put_release(const char* repo, const char* version, const uint8_t* data, size_t len, int right)
{
    char path[64], text[512], sha[65];
    uint8_t raw[SHA256_SIZE];
    sha256_of(data, right ? len : len - 1, raw);
    for(int i = 0; i < SHA256_SIZE; i++)
        snprintf(sha + 2 * i, 3, "%02x", raw[i]);
    snprintf(path, sizeof(path), "/%s.pkg", version);
    set_page(path, data, len);
    snprintf(text, sizeof(text),
             "{\"tag_name\":\"v%s\",\"body\":\"Notes\",\"assets\":[{\"name\":\"One.pkg\",\"size\":%zu,"
             "\"browser_download_url\":\"%s/%s.pkg\",\"digest\":\"sha256:%s\"}]}",
             version, len, g_source, version, sha);
    snprintf(path, sizeof(path), "/api/%s/releases/latest", repo);
    set_page(path, text, strlen(text));
}

static void clean(void)
{
    int unused = system("rm -rf " HALAL_ROOT "; mkdir -p " HALAL_HOME " " HALAL_APPS " " HALAL_ROOT "/user/data " HALAL_ROOT "/carried");
    (void)unused;
    memset(&c, 0, sizeof(c));
}

/* Lets the shelf work until cond, or for too long. */
#define UNTIL(cond)                                                                   \
    do                                                                                \
    {                                                                                 \
        long long until_end = clock_now_ms() + 20000;                                 \
        for(; shelf_look(0, &a), shelf_step(), !(cond) && clock_now_ms() < until_end;) \
            usleep(2000);                                                             \
        CHECK(cond);                                                                  \
    } while(0)

static int files_in(const char* folder)
{
    char cmd[600];
    snprintf(cmd, sizeof(cmd), "ls %s | wc -l", folder);
    FILE* p = popen(cmd, "r");
    int n = -1;
    if(!p || fscanf(p, "%d", &n) != 1)
        n = -1;
    if(p)
        pclose(p);
    return n;
}

static void test_all_goes_well(void)
{
    struct shelf_app a;
    unsigned code;
    char text[2048];
    size_t len, len2;
    clean();
    uint8_t *p1 = make_package("TEST00001", "01.00", 3000000, 1, &len), *p2 = make_package("TEST00001", "01.10", 2500000, 2, &len2);
    set_mood(0, 0, 0, 0, 0);
    catalog_text(text, sizeof(text), "2026-01-01", "1.0", len, "");
    bundle(text);
    put_release("o/one", "1.0", p1, len, 1);
    set_page("/catalog.json", text, strlen(text));
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_look(0, &a);
    CHECK(!a.here && a.offer.build == 100 && !a.offer.has_sha && a.task == TASK_NONE);
    /* What cannot be checked is not installed. */
    shelf_install(0);
    UNTIL(a.task == TASK_FAILED);
    CHECK(a.trouble == TROUBLE_DAMAGED && c.begun == 0 && count(&s.asked) == 0);
    shelf_seen(0);
    shelf_refresh(0);
    UNTIL(shelf_news() == NEWS_FRESH);
    CHECK(a.offer.has_sha && strcmp(a.offer.notes, "Notes") == 0);
    int asked = count(&s.asked);
    shelf_refresh(0); /* it has just been asked */
    CHECK_EQ_INT(shelf_news(), NEWS_FRESH);
    CHECK_EQ_INT(count(&s.asked), asked);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK(a.here && a.build == 100 && strcmp(a.version, "1.0") == 0 && !a.newer);
    CHECK_EQ_INT(files_in(HALAL_DOWNLOADS), 0);
    shelf_seen(0);
    CHECK_EQ_INT(shelf_start(0, &code), 0);
    CHECK_EQ_INT(c.opened, 1);
    /* A later one comes out, with another app in the catalog. */
    put_release("o/one", "1.1", p2, len2, 1);
    catalog_text(text, sizeof(text), "2026-02-01", "1.0", len,
                 ",{\"id\":\"two\",\"title_id\":\"TEST00002\",\"repo\":\"o/two\",\"name\":\"Two\",\"coming\":true}");
    set_page("/catalog.json", text, strlen(text));
    shelf_refresh(1);
    UNTIL(shelf_news() == NEWS_FRESH && a.newer);
    CHECK_EQ_INT(shelf_catalog()->napps, 2);
    CHECK(strcmp(a.offer.version, "1.1") == 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK(a.build == 110 && !a.newer);
    shelf_remove(0);
    UNTIL(!a.here && a.task == TASK_NONE);
    CHECK_EQ_INT(c.removed, 1);
    CHECK(!shelf_busy());
    CHECK_EQ_INT(shelf_start(0, &code), -1);
    shelf_install(1); /* nothing was released */
    shelf_look(1, &a);
    CHECK(a.task == TASK_FAILED && a.trouble == TROUBLE_NOTHING);
    shelf_close();
    /* The next launch, without a network, knows what this one learnt. */
    set_mood(0, 0, 0, 1, 0);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_look(0, &a);
    CHECK_EQ_INT(shelf_catalog()->napps, 2);
    CHECK_EQ_INT(a.offer.build, 110);
    shelf_close();
    free(p1);
    free(p2);
}

static void test_bad_network(void)
{
    struct shelf_app a;
    char text[2048];
    size_t len;
    clean();
    uint8_t* p1 = make_package("TEST00001", "01.00", 3000000, 3, &len);
    know(p1, len);
    catalog_text(text, sizeof(text), "2026-01-01", "1.0", len, "");
    bundle(text);
    put_release("o/one", "1.0", p1, len, 1);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    /* Cut six times: it goes on from there. The first cut may come before
       anything did: there is nothing to go on from then. */
    set_mood(400000, 6, 0, 0, 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK(a.here && count(&s.asked_ranges) >= 5 && count(&s.asked_ranges) <= 6);
    unlink(HALAL_APPS "/TEST00001/app.pkg");
    shelf_seen(0);
    /* A server without ranges begins again each time. */
    set_mood(2000000, 2, 1, 0, 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK(a.here);
    unlink(HALAL_APPS "/TEST00001/app.pkg");
    shelf_seen(0);
    /* The network goes away for good: what came is there for the next try. */
    set_mood(1000000, 1000, 0, 0, 0);
    shelf_install(0);
    UNTIL(a.done >= 1000000);
    pthread_mutex_lock(&s.lock);
    s.down = 1;
    pthread_mutex_unlock(&s.lock);
    UNTIL(a.task == TASK_FAILED);
    CHECK_EQ_INT(a.trouble, TROUBLE_NO_ANSWER);
    CHECK_EQ_INT(files_in(HALAL_DOWNLOADS), 1);
    shelf_close();
    set_mood(0, 0, 0, 0, 0);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK_EQ_INT(count(&s.asked_ranges), 1);
    shelf_refresh(1);
    UNTIL(shelf_news() != NEWS_ASKING);
    set_mood(0, 0, 0, 1, 0);
    shelf_refresh(1);
    UNTIL(shelf_news() == NEWS_LOST);
    CHECK_EQ_INT(a.offer.build, 100);
    shelf_close();
    free(p1);
}

static void test_refusals(void)
{
    struct shelf_app a;
    char text[2048];
    size_t len, wrong_len;
    clean();
    uint8_t *p1 = make_package("TEST00001", "01.00", 3000000, 4, &len), *wrong = make_package("TEST00009", "01.20", 100000, 5, &wrong_len);
    set_mood(0, 0, 0, 0, 0);
    catalog_text(text, sizeof(text), "2026-01-01", "1.0", len, "");
    bundle(text);
    set_page("/catalog.json", text, strlen(text));
    /* What comes is not what GitHub announced. */
    put_release("o/one", "1.0", p1, len, 0);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_refresh(1);
    UNTIL(shelf_news() == NEWS_FRESH);
    shelf_install(0);
    UNTIL(a.task == TASK_FAILED);
    CHECK_EQ_INT(a.trouble, TROUBLE_DAMAGED);
    CHECK_EQ_INT(files_in(HALAL_DOWNLOADS), 0);
    CHECK_EQ_INT(c.begun, 0);
    /* The package of another app. */
    put_release("o/one", "1.2", wrong, wrong_len, 1);
    shelf_refresh(1);
    UNTIL(shelf_news() == NEWS_FRESH);
    shelf_install(0);
    UNTIL(a.task == TASK_FAILED);
    CHECK_EQ_INT(a.trouble, TROUBLE_DAMAGED);
    CHECK_EQ_INT(c.begun, 0);
    /* The console says no: the package stays, a second try does not
       download it. */
    put_release("o/one", "1.3", p1, len, 1);
    shelf_refresh(1);
    UNTIL(shelf_news() == NEWS_FRESH);
    c.refuse_begin = 1;
    shelf_install(0);
    UNTIL(a.task == TASK_FAILED);
    CHECK(a.trouble == TROUBLE_REFUSED && a.code == 0x80990001u);
    CHECK_EQ_INT(files_in(HALAL_DOWNLOADS), 1);
    c.refuse_begin = 0;
    c.fail_after = 2;
    set_mood(0, 0, 0, 0, 0);
    shelf_install(0);
    UNTIL(a.task == TASK_FAILED && a.code == 0x80990014u);
    CHECK_EQ_INT(count(&s.asked), 0);
    /* Stopped on the way: nothing stays of it, and it can be asked for
       again. */
    c.fail_after = 0;
    shelf_remove(0);
    UNTIL(a.task != TASK_WAITING && a.task != TASK_REMOVING);
    int unused = system("rm -f " HALAL_DOWNLOADS "/*");
    (void)unused;
    set_mood(0, 0, 0, 0, 20000);
    shelf_install(0);
    UNTIL(a.done > 200000);
    CHECK_EQ_INT(a.task, TASK_BRINGING);
    CHECK(shelf_busy());
    shelf_cancel(0);
    UNTIL(a.task == TASK_NONE);
    CHECK_EQ_INT(files_in(HALAL_DOWNLOADS), 0);
    CHECK(!a.here);
    set_mood(0, 0, 0, 0, 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE && a.here);
    shelf_close();
    free(p1);
    free(wrong);
}

static void test_carried(void)
{
    struct shelf_app a;
    char text[2048], list[256], sha[65];
    uint8_t raw[SHA256_SIZE];
    size_t len, len2;
    clean();
    uint8_t *p1 = make_package("TEST00001", "01.00", 1500000, 6, &len), *p2 = make_package("TEST00001", "01.10", 1600000, 7, &len2);
    sha256_of(p1, len, raw);
    for(int i = 0; i < SHA256_SIZE; i++)
        snprintf(sha + 2 * i, 3, "%02x", raw[i]);
    file_replace(HALAL_ROOT "/carried/one.pkg", p1, len, 0644);
    snprintf(list, sizeof(list), "one 1.0 %zu %s one.pkg\n", len, sha);
    file_replace(HALAL_ROOT "/carried/list", list, strlen(list), 0644);
    catalog_text(text, sizeof(text), "2026-01-01", "1.0", len, "");
    bundle(text);
    g_setup.carried = HALAL_ROOT "/carried";
    /* Without a network at all. */
    set_mood(0, 0, 0, 1, 0);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_look(0, &a);
    CHECK(a.carried && a.offer.build == 100);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK(a.here && a.build == 100 && count(&s.asked) == 0);
    unlink(HALAL_APPS "/TEST00001/app.pkg");
    shelf_close();
    /* GitHub has a later one: that one, unless it cannot be had. */
    set_mood(0, 0, 0, 0, 0);
    put_release("o/one", "1.1", p2, len2, 1);
    set_page("/catalog.json", text, strlen(text));
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_refresh(1);
    UNTIL(shelf_news() == NEWS_FRESH);
    CHECK(!a.carried && a.offer.build == 110);
    set_mood(0, 0, 0, 1, 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE);
    CHECK_EQ_INT(a.build, 100);
    CHECK(a.newer);
    set_mood(0, 0, 0, 0, 0);
    shelf_install(0);
    UNTIL(a.task == TASK_DONE && a.build == 110);
    shelf_close();
    /* A copy in the package that is damaged. */
    p1[len - 5] ^= 1;
    file_replace(HALAL_ROOT "/carried/one.pkg", p1, len, 0644);
    int unused = system("rm -rf " HALAL_CACHE " " HALAL_APPS "/TEST00001");
    (void)unused;
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    shelf_install(0);
    UNTIL(a.task == TASK_FAILED);
    CHECK_EQ_INT(a.trouble, TROUBLE_DAMAGED);
    shelf_close();
    g_setup.carried = NULL;
    free(p1);
    free(p2);
}

/* Everyone wants TLS first. */
static void* want_tls(void* unused)
{
    extern const unsigned char ca_bundle[];
    extern const size_t ca_bundle_size;
    CHECK_EQ_INT(conn_global_init((const char*)ca_bundle, ca_bundle_size), 0);
    return unused;
}

static void test_tls_once(void)
{
    pthread_t t[4];
    for(int i = 0; i < 4; i++)
        pthread_create(&t[i], NULL, want_tls, NULL);
    for(int i = 0; i < 4; i++)
        pthread_join(t[i], NULL);
}

static void test_images(void)
{
    char text[2048];
    uint8_t* data;
    size_t len;
    struct shelf_app a;
    clean();
    set_mood(0, 0, 0, 0, 0);
    catalog_text(text, sizeof(text), "2026-01-01", "1.0", 10, "");
    bundle(text);
    set_page("/images/new-1.webp", "RIFF", 4);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    CHECK_EQ_INT(shelf_image("new-1.webp", &data, &len), 0);
    int rc = 0;
    UNTIL(rc == 1 || (rc = shelf_image("new-1.webp", &data, &len)) == 1);
    CHECK(rc == 1 && len == 4 && memcmp(data, "RIFF", 4) == 0);
    if(rc == 1)
        free(data);
    CHECK_EQ_INT(shelf_image("none.webp", &data, &len), 0);
    UNTIL((rc = shelf_image("none.webp", &data, &len)) == -1);
    CHECK_EQ_INT(shelf_image("../catalog.json", &data, &len), -1);
    shelf_close();
}

/* The screen looks while the threads work, the catalog changing under
   it. */
static void test_together(void)
{
    char text[4096], more[1024];
    struct shelf_app a;
    size_t len;
    clean();
    uint8_t* p1 = make_package("TEST00001", "01.00", 2000000, 8, &len);
    set_mood(0, 0, 0, 0, 300);
    catalog_text(text, sizeof(text), "2026-01-01", "1.0", len, "");
    bundle(text);
    put_release("o/one", "1.0", p1, len, 1);
    CHECK_EQ_INT(shelf_open(&g_setup), 0);
    static const char* const langs[] = {"fr", "ar", "en"};
    for(int i = 0; i < 12; i++)
    {
        snprintf(more, sizeof(more), ",{\"id\":\"n%d\",\"title_id\":\"TEST00002\",\"repo\":\"o/two\",\"name\":\"N\"}", i);
        catalog_text(text, sizeof(text), i % 2 ? "2026-03-01" : "2026-04-01", "1.0", len, more);
        set_page("/catalog.json", text, strlen(text));
        shelf_refresh(1);
        shelf_install(0);
        for(int k = 0; k < 40; k++)
        {
            shelf_step();
            for(int n = 0; n < shelf_catalog()->napps; n++)
            {
                shelf_look(n, &a);
                CHECK(shelf_catalog()->apps[n].name[0]);
            }
            if(k == 20)
                shelf_language(langs[i % 3]);
            if(k == 30 && i % 4 == 3)
                shelf_cancel(0);
            usleep(1000);
        }
        shelf_scan();
        shelf_seen(0);
    }
    shelf_close();
    free(p1);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    start_server();
    snprintf(g_source, sizeof(g_source), "http://127.0.0.1:%d", s.port);
    snprintf(g_releases, sizeof(g_releases), "%s/api", g_source);
    extern const unsigned char ca_bundle[];
    extern const size_t ca_bundle_size;
    g_setup = (struct shelf_setup){.bundle = &g_bundle, .source = g_source, .releases = g_releases, .roots = (const char*)ca_bundle,
                                   .roots_len = ca_bundle_size, .lang = "en", .installer = &kInstaller};
    test_tls_once();
    test_all_goes_well();
    test_bad_network();
    test_refusals();
    test_carried();
    test_images();
    test_together();
    pthread_mutex_lock(&s.lock);
    s.end = 1;
    pthread_mutex_unlock(&s.lock);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((uint16_t)s.port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    connect(fd, (struct sockaddr*)&at, sizeof(at));
    pthread_join(s.thread, NULL);
    close(fd);
    for(int i = 0; i < s.npages; i++)
        free(s.pages[i].data);
    archive_close(&g_bundle);
    clean();
    return check_report("test_shelf");
}
