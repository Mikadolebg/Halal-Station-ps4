#ifndef HALAL_FILE_H
#define HALAL_FILE_H

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

/* Reads up to n bytes at offset at, through short reads and signals: what
   it read, less than n at the end of the file or on an error. */
static inline size_t file_pread(int fd, void* buf, size_t n, uint64_t at)
{
    size_t done = 0;
    while(done < n)
    {
        ssize_t got = pread(fd, (uint8_t*)buf + done, n - done, (off_t)(at + done));
        if(got < 0 && errno == EINTR)
            continue;
        if(got <= 0)
            break;
        done += (size_t)got;
    }
    return done;
}

static inline uint16_t le16(const uint8_t* p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static inline uint32_t le32(const uint8_t* p)
{
    return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
}

static inline uint32_t be32(const uint8_t* p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* The whole of a file, at most max bytes, with a NUL after it: allocated,
   or NULL. */
char* file_load(const char* path, size_t max, size_t* len);

/* Writes buf as path's content through path.tmp, flushed and renamed over
   it: a power cut leaves the old file or the new one. 0, or -1. */
int file_replace(const char* path, const void* buf, size_t len, int mode);

#endif
