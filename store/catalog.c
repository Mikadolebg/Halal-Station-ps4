#include "catalog.h"

#include <stdlib.h>
#include <string.h>

#include "archive.h"
#include "package.h"
#include "paths.h"
#include "trace.h"

#define TOKENS_MOST 100000

struct reading
{
    struct catalog* c;
    struct json j;
    const char* lang;
};

int catalog_name_ok(const char* name)
{
    size_t n = 0;
    for(const char* p = name; *p; p++, n++)
        if(!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.'))
            return 0;
    return n && n < ARCHIVE_NAME && name[0] != '.';
}

/* The string at t, kept with the catalog: NULL when it is not one. The
   words take no more room than the text they come from. */
static const char* keep(struct reading* r, uint32_t t)
{
    struct catalog* c = r->c;
    if(t == JSON_NONE)
        return NULL;
    char* at = c->words + c->used;
    long n = json_string(&r->j, t, at, c->room - c->used);
    if(n <= 0)
        return NULL;
    c->used += (size_t)n + 1;
    return at;
}

static const char* text_of(struct reading* r, uint32_t obj, const char* key)
{
    return keep(r, json_get(&r->j, obj, key));
}

/* A text in the language wanted: a string is the same in all of them, an
   object has one for each. */
static uint32_t in_language(const struct reading* r, uint32_t t)
{
    if(t == JSON_NONE || r->j.tok[t].type != JSON_OBJECT)
        return t;
    uint32_t own = json_get(&r->j, t, r->lang);
    return own != JSON_NONE ? own : json_get(&r->j, t, "en");
}

static const char* said(struct reading* r, uint32_t obj, const char* key)
{
    const char* s = keep(r, in_language(r, json_get(&r->j, obj, key)));
    return s ? s : "";
}

static const char* image_of(struct reading* r, uint32_t obj, const char* key)
{
    const char* s = text_of(r, obj, key);
    return s && catalog_name_ok(s) ? s : NULL;
}

/* "#c9a24b" */
static uint32_t color_of(struct reading* r, uint32_t obj)
{
    const char* s = text_of(r, obj, "color");
    char* end;
    unsigned long v = s && s[0] == '#' && strlen(s) == 7 ? strtoul(s + 1, &end, 16) : 0;
    return 0xff000000u | (v ? (uint32_t)v : 0xc9a24bu);
}

/* The elements of an array: their count, 0 when it is not one. */
static uint32_t elements(const struct reading* r, uint32_t t)
{
    return t != JSON_NONE && r->j.tok[t].type == JSON_ARRAY ? r->j.tok[t].count : 0;
}

static void read_features(struct reading* r, uint32_t app, struct catalog_app* a)
{
    uint32_t t = in_language(r, json_get(&r->j, app, "features")), n = elements(r, t), at = t + 1;
    for(uint32_t i = 0; i < n && a->nfeatures < CATALOG_FEATURES; i++, at = r->j.tok[at].next)
        if((a->features[a->nfeatures] = keep(r, at)))
            a->nfeatures++;
}

static void read_screens(struct reading* r, uint32_t app, struct catalog_app* a)
{
    uint32_t t = json_get(&r->j, app, "screens"), n = elements(r, t), at = t + 1;
    for(uint32_t i = 0; i < n && a->nscreens < CATALOG_SCREENS; i++, at = r->j.tok[at].next)
    {
        struct screen s = {image_of(r, at, "image"), said(r, at, "says")};
        if(s.image)
            a->screens[a->nscreens++] = s;
    }
}

/* An address a phone can be sent to: it has to fit in its code (app/qr.h). */
#define ADDRESS_MOST 213

static int is_https(const char* url)
{
    return url && strncmp(url, "https://", 8) == 0 && strlen(url) <= ADDRESS_MOST;
}

static void read_companions(struct reading* r, uint32_t app, struct catalog_app* a)
{
    uint32_t t = json_get(&r->j, app, "companions"), n = elements(r, t), at = t + 1;
    for(uint32_t i = 0; i < n && a->ncompanions < CATALOG_COMPANIONS; i++, at = r->j.tok[at].next)
    {
        struct companion c = {said(r, at, "name"), text_of(r, at, "kind"), said(r, at, "says"), text_of(r, at, "url"), image_of(r, at, "image")};
        if(c.name[0] && c.kind && is_https(c.url))
            a->companions[a->ncompanions++] = c;
    }
}

/* "owner/name" */
static int repo_ok(const char* repo)
{
    const char* slash = repo ? strchr(repo, '/') : NULL;
    if(!slash || slash == repo || !slash[1] || strchr(slash + 1, '/') || strlen(repo) > 120)
        return 0;
    return strspn(repo, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_./") == strlen(repo) && !strstr(repo, "..");
}

/* A folder of the console, or nothing. */
static const char* folder_of(struct reading* r, uint32_t app)
{
    const char* s = text_of(r, app, "later");
    return s && strncmp(s, "/user/home/", 11) == 0 && !strstr(s, "..") && strlen(s) < 200 ? s : NULL;
}

static int read_app(struct reading* r, uint32_t t, struct catalog_app* a)
{
    memset(a, 0, sizeof(*a));
    if(r->j.tok[t].type != JSON_OBJECT)
        return -1;
    a->id = text_of(r, t, "id");
    a->title_id = text_of(r, t, "title_id");
    a->repo = text_of(r, t, "repo");
    a->name = said(r, t, "name");
    a->icon = image_of(r, t, "icon");
    if(!a->icon) /* the same, on a taller ground */
        a->icon = image_of(r, t, "door");
    if(!a->id || !catalog_name_ok(a->id) || catalog_find(r->c, a->id) || !a->title_id || !package_title_ok(a->title_id) ||
       strcmp(a->title_id, HALAL_APP_ID) == 0 || /* it does not replace itself that way */
       !repo_ok(a->repo) || !a->name[0])
        return -1;
    a->arabic = said(r, t, "arabic");
    a->line = said(r, t, "line");
    a->about = said(r, t, "about");
    a->later = folder_of(r, t);
    a->color = color_of(r, t);
    uint32_t coming = json_get(&r->j, t, "coming");
    a->coming = coming != JSON_NONE && r->j.tok[coming].type == JSON_TRUE;
    release_from(&a->known, &r->j, json_get(&r->j, t, "release"));
    read_features(r, t, a);
    read_screens(r, t, a);
    read_companions(r, t, a);
    return 0;
}

int catalog_read(struct catalog* c, const char* text, size_t len, const char* lang)
{
    struct reading r = {.c = c, .lang = lang};
    char format[32];
    memset(c, 0, sizeof(*c));
    if(len > CATALOG_BYTES || json_parse(&r.j, text, len, TOKENS_MOST) != 0)
        return -1;
    uint32_t f = json_get(&r.j, 0, "format"), apps = json_get(&r.j, 0, "apps"), n = elements(&r, apps), at = apps + 1;
    uint32_t date = json_get(&r.j, 0, "date");
    if(date != JSON_NONE)
        json_string(&r.j, date, c->date, sizeof(c->date));
    c->room = len + 1;
    c->words = malloc(c->room);
    if(c->words && f != JSON_NONE && json_string(&r.j, f, format, sizeof(format)) > 0 && strcmp(format, CATALOG_FORMAT) == 0)
        for(uint32_t i = 0; i < n && c->napps < CATALOG_APPS; i++, at = r.j.tok[at].next)
        {
            if(read_app(&r, at, &c->apps[c->napps]) == 0)
                c->napps++;
            else
                trace("catalog: the app %u cannot be read", (unsigned)i);
        }
    json_free(&r.j);
    if(c->napps)
        return 0;
    catalog_free(c);
    return -1;
}

void catalog_free(struct catalog* c)
{
    free(c->words);
    memset(c, 0, sizeof(*c));
}

const struct catalog_app* catalog_find(const struct catalog* c, const char* id)
{
    for(int i = 0; i < c->napps; i++)
        if(strcmp(c->apps[i].id, id) == 0)
            return &c->apps[i];
    return NULL;
}
