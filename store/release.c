#include "release.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manifest.h" /* sha256_read */

#define TOKENS_MOST 60000
#define PARTS       3

int release_build(const char* version)
{
    int part[PARTS] = {0}, n = 0;
    const char* p = version;
    if(*p == 'v' || *p == 'V')
        p++;
    while(n < PARTS && *p >= '0' && *p <= '9')
    {
        for(; *p >= '0' && *p <= '9' && part[n] < 1000; p++)
            part[n] = part[n] * 10 + (*p - '0');
        n++;
        if(*p != '.')
            break;
        p++;
    }
    if(!n || (*p >= '0' && *p <= '9'))
        return 0;
    /* 1.12 and 1.1.2 are the same number for the system. */
    int rest = n == 2 && part[1] > 9 ? part[1] : part[1] * 10 + part[2];
    return part[0] * 100 + (rest > 99 ? 99 : rest);
}

int release_build_of_package(const char* app_ver)
{
    int a = 0, b = 0;
    if(sscanf(app_ver, "%3d.%2d", &a, &b) != 2 || a < 0 || b < 0)
        return 0;
    return a * 100 + b;
}

/* The notes are Markdown: on a television, its signs are only noise. A
   link keeps its words. */
static void plain(char* s)
{
    char* to = s;
    int start = 1, word = 0; /* at the beginning of a line; inside [ ] */
    for(const char* p = s; *p; p++)
    {
        if(start && (*p == '#' || *p == ' ' || *p == '>'))
            continue;
        if(start && (*p == '-' || *p == '*') && p[1] == ' ')
        {
            *to++ = '-';
            start = 0;
            continue;
        }
        start = 0;
        if(*p == '\r' || *p == '`' || *p == '*')
            continue;
        if(*p == '[')
        {
            word = 1;
            continue;
        }
        if(*p == ']' && word)
        {
            word = 0;
            if(p[1] == '(' && strchr(p, ')'))
                p = strchr(p, ')');
            continue;
        }
        *to++ = *p;
        start = *p == '\n';
    }
    while(to > s && (to[-1] == '\n' || to[-1] == ' '))
        to--;
    *to = 0;
}

/* A string that may be longer than there is room for: cut between two
   characters. */
static void take_notes(const struct json* j, uint32_t t, char out[RELEASE_NOTES])
{
    out[0] = 0;
    char* all = t == JSON_NONE ? NULL : malloc((size_t)j->tok[t].len + 1);
    if(!all || json_string(j, t, all, (size_t)j->tok[t].len + 1) < 0)
    {
        free(all);
        return;
    }
    plain(all);
    size_t n = strlen(all);
    if(n >= RELEASE_NOTES)
        for(n = RELEASE_NOTES - 1; n && ((unsigned char)all[n] & 0xc0) == 0x80;)
            n--;
    memcpy(out, all, n);
    out[n] = 0;
    free(all);
}

static int ends_with(const char* s, const char* end)
{
    size_t n = strlen(s), m = strlen(end);
    return n > m && strcmp(s + n - m, end) == 0;
}

static int size_of(const struct json* j, uint32_t t, uint64_t* size)
{
    int64_t v;
    if(t == JSON_NONE || json_int(j, t, &v) != 0 || v <= 0)
        return -1;
    *size = (uint64_t)v;
    return 0;
}

/* The file of the release to install. */
static int read_asset(struct release* r, const struct json* j, uint32_t assets)
{
    uint32_t t = assets + 1;
    for(uint32_t i = 0; assets != JSON_NONE && j->tok[assets].type == JSON_ARRAY && i < j->tok[assets].count; i++, t = j->tok[t].next)
    {
        char name[256], digest[96];
        uint32_t at = json_get(j, t, "name");
        if(at == JSON_NONE || json_string(j, at, name, sizeof(name)) < 0 || !ends_with(name, ".pkg"))
            continue;
        at = json_get(j, t, "browser_download_url");
        if(at == JSON_NONE || json_string(j, at, r->url, sizeof(r->url)) < 0 || size_of(j, json_get(j, t, "size"), &r->size) != 0)
            continue;
        at = json_get(j, t, "digest");
        r->has_sha = at != JSON_NONE && json_string(j, at, digest, sizeof(digest)) == 7 + 2 * SHA256_SIZE &&
                     strncmp(digest, "sha256:", 7) == 0 && sha256_read(digest + 7, r->sha) == 0;
        return 0;
    }
    return -1;
}

int release_read(struct release* r, const char* text, size_t len)
{
    struct json j;
    memset(r, 0, sizeof(*r));
    if(json_parse(&j, text, len, TOKENS_MOST) != 0)
        return -1;
    char tag[64];
    uint32_t t = json_get(&j, 0, "tag_name");
    int ok = t != JSON_NONE && json_string(&j, t, tag, sizeof(tag)) > 0 && (r->build = release_build(tag)) > 0 &&
             read_asset(r, &j, json_get(&j, 0, "assets")) == 0;
    if(ok)
    {
        snprintf(r->version, sizeof(r->version), "%s", tag[0] == 'v' || tag[0] == 'V' ? tag + 1 : tag);
        take_notes(&j, json_get(&j, 0, "body"), r->notes);
    }
    else
        memset(r, 0, sizeof(*r));
    json_free(&j);
    return ok ? 0 : -1;
}

int release_from(struct release* r, const struct json* j, uint32_t t)
{
    char sha[2 * SHA256_SIZE + 1];
    memset(r, 0, sizeof(*r));
    if(t == JSON_NONE || j->tok[t].type != JSON_OBJECT)
        return -1;
    uint32_t v = json_get(j, t, "version"), u = json_get(j, t, "url"), s = json_get(j, t, "sha256");
    if(v == JSON_NONE || json_string(j, v, r->version, sizeof(r->version)) <= 0 || (r->build = release_build(r->version)) <= 0 ||
       u == JSON_NONE || json_string(j, u, r->url, sizeof(r->url)) <= 0 || size_of(j, json_get(j, t, "size"), &r->size) != 0)
    {
        memset(r, 0, sizeof(*r));
        return -1;
    }
    r->has_sha = s != JSON_NONE && json_string(j, s, sha, sizeof(sha)) == 2 * SHA256_SIZE && sha256_read(sha, r->sha) == 0;
    take_notes(j, json_get(j, t, "notes"), r->notes);
    return 0;
}
