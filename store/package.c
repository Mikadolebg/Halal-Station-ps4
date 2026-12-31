#include "package.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "file.h"
#include "paths.h"
#include "release.h"

/* The header of a package: big-endian (flatz's ps4_remote_pkg_installer,
   pkg.h). */
#define PKG_MAGIC    0x7f434e54u
#define PKG_HEAD     0x1000
#define AT_ENTRIES   0x10
#define AT_TABLE     0x18
#define AT_CONTENT   0x40
#define AT_SIZE      0x430 /* of the whole package, 64 bits */
#define ENTRY_BYTES  32
#define ENTRIES_MOST 512
#define PARAM_SFO    0x1000u

#define SFO_MOST  (64u << 10)
#define SFO_HEAD  20
#define SFO_ENTRY 16

int package_title_ok(const char* title_id)
{
    for(int i = 0; i < 9; i++)
        if(i < 4 ? title_id[i] < 'A' || title_id[i] > 'Z' : title_id[i] < '0' || title_id[i] > '9')
            return 0;
    return title_id[9] == 0;
}

/* The text of that key, "" when it is not there. */
static void sfo_text(const uint8_t* sfo, size_t len, const char* key, char* out, size_t cap)
{
    out[0] = 0;
    if(len < SFO_HEAD || memcmp(sfo, "\0PSF", 4) != 0)
        return;
    uint64_t keys = le32(sfo + 8), data = le32(sfo + 12), n = le32(sfo + 16);
    for(uint64_t i = 0; i < n && SFO_HEAD + (i + 1) * SFO_ENTRY <= len; i++)
    {
        const uint8_t* e = sfo + SFO_HEAD + i * SFO_ENTRY;
        uint64_t name = keys + le16(e), size = le32(e + 4), at = data + le32(e + 12);
        size_t key_len = strlen(key) + 1;
        if(name + key_len > len || memcmp(sfo + name, key, key_len) != 0)
            continue;
        if(at + size > len || !size)
            return;
        size = size > cap - 1 ? cap - 1 : size;
        memcpy(out, sfo + at, size);
        out[size] = 0;
        return;
    }
}

/* The param.sfo of the package: allocated, or NULL. */
static uint8_t* read_sfo(int fd, uint32_t entries, uint32_t table, size_t* len)
{
    uint8_t e[ENTRY_BYTES];
    for(uint32_t i = 0; i < entries && i < ENTRIES_MOST; i++)
    {
        if(file_pread(fd, e, sizeof(e), (uint64_t)table + (uint64_t)i * ENTRY_BYTES) != sizeof(e))
            return NULL;
        if(be32(e) != PARAM_SFO)
            continue;
        uint32_t at = be32(e + 16);
        *len = be32(e + 20);
        uint8_t* sfo = *len && *len <= SFO_MOST ? malloc(*len) : NULL;
        if(sfo && file_pread(fd, sfo, *len, at) != *len)
        {
            free(sfo);
            sfo = NULL;
        }
        return sfo;
    }
    return NULL;
}

int package_read(struct package* p, const char* path)
{
    uint8_t head[PKG_HEAD];
    struct stat st;
    memset(p, 0, sizeof(*p));
    int fd = open(path, O_RDONLY);
    if(fd < 0)
        return -1;
    uint8_t* sfo = NULL;
    size_t len = 0;
    if(fstat(fd, &st) == 0 && file_pread(fd, head, sizeof(head), 0) == sizeof(head) && be32(head) == PKG_MAGIC)
        sfo = read_sfo(fd, be32(head + AT_ENTRIES), be32(head + AT_TABLE), &len);
    close(fd);
    if(!sfo)
        return -1;
    char version[16];
    memcpy(p->content_id, head + AT_CONTENT, sizeof(p->content_id) - 1);
    sfo_text(sfo, len, "TITLE_ID", p->title_id, sizeof(p->title_id));
    sfo_text(sfo, len, "TITLE", p->title, sizeof(p->title));
    sfo_text(sfo, len, "APP_VER", version, sizeof(version));
    free(sfo);
    p->build = release_build_of_package(version);
    p->size = (uint64_t)st.st_size;
    /* A download cut short has a header all the same. */
    uint64_t whole = (uint64_t)be32(head + AT_SIZE) << 32 | be32(head + AT_SIZE + 4);
    return package_title_ok(p->title_id) && whole <= p->size ? 0 : -1;
}

/* The latest version there: the first number of versions/list. */
static int latest_beside(const char* folder)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/list", folder);
    char* text = file_load(path, 4096, NULL);
    int build = text ? atoi(text) : 0;
    free(text);
    return build > 0 ? build : 0;
}

int package_installed(struct package* p, const char* title_id, const char* later)
{
    static const char* const places[] = {HALAL_APPS, HALAL_APPS_EXT};
    memset(p, 0, sizeof(*p));
    if(!package_title_ok(title_id))
        return 0;
    for(size_t i = 0; i < sizeof(places) / sizeof(places[0]); i++)
    {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s/app.pkg", places[i], title_id);
        struct stat st;
        if(stat(path, &st) != 0)
            continue;
        package_read(p, path); /* one that cannot be read is there all the same */
        int beside = later ? latest_beside(later) : 0;
        p->build = beside > p->build ? beside : p->build;
        return 1;
    }
    return 0;
}
