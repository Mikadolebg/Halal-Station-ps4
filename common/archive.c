#include "archive.h"

#include <stdlib.h>
#include <string.h>

#include "file.h"

#define MAGIC        "HSTN"
#define HEAD         8
#define ENTRY        (ARCHIVE_NAME + 8)
#define LARGEST      (64u << 20)
#define ENTRIES_MOST 1024

static const uint8_t* entry(const struct archive* a, uint32_t i)
{
    return a->data + HEAD + (size_t)i * ENTRY;
}

static int sound(const struct archive* a)
{
    if(a->size < HEAD || memcmp(a->data, MAGIC, 4) != 0 || a->count > ENTRIES_MOST || HEAD + (size_t)a->count * ENTRY > a->size)
        return 0;
    for(uint32_t i = 0; i < a->count; i++)
    {
        const uint8_t* e = entry(a, i);
        uint64_t at = le32(e + ARCHIVE_NAME), size = le32(e + ARCHIVE_NAME + 4);
        if(e[ARCHIVE_NAME - 1] || at + size > a->size)
            return 0;
    }
    return 1;
}

int archive_open(struct archive* a, const char* path)
{
    memset(a, 0, sizeof(*a));
    a->data = (uint8_t*)file_load(path, LARGEST, &a->size);
    if(!a->data)
        return -1;
    a->count = a->size >= HEAD ? le32(a->data + 4) : 0;
    if(sound(a))
        return 0;
    archive_close(a);
    return -1;
}

void archive_close(struct archive* a)
{
    free(a->data);
    memset(a, 0, sizeof(*a));
}

const uint8_t* archive_find(const struct archive* a, const char* name, size_t* size)
{
    for(uint32_t i = 0; i < a->count; i++)
    {
        const uint8_t* e = entry(a, i);
        if(strcmp((const char*)e, name) != 0)
            continue;
        *size = le32(e + ARCHIVE_NAME + 4);
        return a->data + le32(e + ARCHIVE_NAME);
    }
    return NULL;
}
