#include "manifest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIECES_MOST (MANIFEST_BYTES / 64) /* a line has more than that */
#define FILE_BYTES  ((uint64_t)4 << 30)
#define BUILD_MOST  1000000

/* The text being read, a word at a time: bad once something was not as it
   should. */
struct reading
{
    const char *p, *end;
    int bad;
};

static void literal(struct reading* r, const char* what)
{
    size_t n = strlen(what);
    if(r->bad || (size_t)(r->end - r->p) < n || memcmp(r->p, what, n) != 0)
        r->bad = 1;
    else
        r->p += n;
}

static int comes(const struct reading* r, const char* what)
{
    size_t n = strlen(what);
    return !r->bad && (size_t)(r->end - r->p) >= n && memcmp(r->p, what, n) == 0;
}

/* Digits up to that character, which is passed. */
static uint64_t number(struct reading* r, uint64_t most, char then)
{
    uint64_t v = 0;
    const char* from = r->p;
    while(!r->bad && r->p < r->end && *r->p >= '0' && *r->p <= '9')
    {
        v = v * 10 + (uint64_t)(*r->p++ - '0');
        r->bad |= v > most;
    }
    if(r->bad || r->p == from || r->p == r->end || *r->p != then)
    {
        r->bad = 1;
        return 0;
    }
    r->p++;
    return v;
}

static int plain(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
}

/* A name without any folder, up to that character, which is passed. */
static void name(struct reading* r, char* out, size_t cap, char then)
{
    size_t n = 0;
    while(!r->bad && r->p < r->end && plain(*r->p) && n + 1 < cap)
        out[n++] = *r->p++;
    out[n] = 0;
    if(r->bad || !n || out[0] == '.' || r->p == r->end || *r->p != then)
        r->bad = 1;
    else
        r->p++;
}

static int digit(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

int sha256_read(const char* text, uint8_t sha[SHA256_SIZE])
{
    for(int i = 0; i < SHA256_SIZE; i++)
    {
        int high = digit(text[2 * i]), low = high < 0 ? -1 : digit(text[2 * i + 1]);
        if(low < 0)
            return -1;
        sha[i] = (uint8_t)(high << 4 | low);
    }
    return 0;
}

void sha256_text(const uint8_t sha[SHA256_SIZE], char out[2 * SHA256_SIZE + 1])
{
    for(int i = 0; i < SHA256_SIZE; i++)
        snprintf(out + 2 * i, 3, "%02x", sha[i]);
}

static void sha_line(struct reading* r, uint8_t sha[SHA256_SIZE])
{
    if(r->bad || r->end - r->p <= 2 * SHA256_SIZE || r->p[2 * SHA256_SIZE] != '\n' || sha256_read(r->p, sha) != 0)
        r->bad = 1;
    else
        r->p += 2 * SHA256_SIZE + 1;
}

/* A file and its pieces, that make it whole. */
static void file(struct reading* r, struct manifest* m)
{
    struct manifest_file f = {.first = m->npieces};
    literal(r, "file ");
    name(r, f.name, sizeof(f.name), ' ');
    f.size = number(r, FILE_BYTES, ' ');
    sha_line(r, f.sha);
    uint64_t place = 0;
    while(!r->bad && place < f.size)
    {
        struct piece p = {.place = place};
        p.size = (uint32_t)number(r, PIECE_BYTES, ' ');
        p.at = number(r, FILE_BYTES, ' ');
        sha_line(r, p.sha);
        place += p.size;
        if(!p.size || place > f.size || p.at + p.size > m->pack || m->npieces == (int)PIECES_MOST)
            r->bad = 1;
        if(!r->bad)
            m->pieces[m->npieces++] = p;
    }
    f.count = m->npieces - f.first;
    if(r->bad || m->nfiles == MANIFEST_FILES || manifest_find(m, f.name))
        r->bad = 1;
    else
        m->files[m->nfiles++] = f;
}

int manifest_parse(struct manifest* m, const char* text, size_t len)
{
    struct reading r = {text, text + len, len > MANIFEST_BYTES};
    memset(m, 0, sizeof(*m));
    m->pieces = malloc(PIECES_MOST * sizeof(*m->pieces));
    if(!m->pieces)
        return -1;
    literal(&r, "halal-station-update 1\nversion ");
    name(&r, m->version, sizeof(m->version), '\n');
    literal(&r, "build ");
    m->build = (int)number(&r, BUILD_MOST, '\n');
    literal(&r, "package ");
    m->package = (int)number(&r, BUILD_MOST, '\n');
    literal(&r, "pack ");
    m->pack = number(&r, FILE_BYTES, '\n');
    while(comes(&r, "file "))
        file(&r, m);
    literal(&r, "end\n");
    if(r.bad || r.p != r.end || !m->build || !m->nfiles)
    {
        manifest_free(m);
        return -1;
    }
    return 0;
}

void manifest_free(struct manifest* m)
{
    free(m->pieces);
    memset(m, 0, sizeof(*m));
}

const struct manifest_file* manifest_find(const struct manifest* m, const char* wanted)
{
    for(int i = 0; i < m->nfiles; i++)
        if(strcmp(m->files[i].name, wanted) == 0)
            return &m->files[i];
    return NULL;
}
