#ifndef HALAL_ARCHIVE_H
#define HALAL_ARCHIVE_H

#include <stddef.h>
#include <stdint.h>

/* Many small files in one, as tools/archive.py writes them:

     "HSTN", the number of files,
     for each: its name (56 bytes, NUL included), its place, its size,
     then the files.

   Numbers are 32 bits, little-endian; places are from the beginning. */

#define ARCHIVE_NAME 56

struct archive
{
    uint8_t* data;
    size_t size;
    uint32_t count;
};

/* Reads all of it: 0, or -1 when it is missing or damaged. */
int archive_open(struct archive* a, const char* path);
void archive_close(struct archive* a);

/* A file in it, NULL when there is none of that name. */
const uint8_t* archive_find(const struct archive* a, const char* name, size_t* size);

#endif
