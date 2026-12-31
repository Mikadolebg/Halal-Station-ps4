#include "file.h"

#include <stdlib.h>
#include <sys/stat.h>

char* file_load(const char* path, size_t max, size_t* len)
{
    int fd = open(path, O_RDONLY);
    if(fd < 0)
        return NULL;
    struct stat st;
    char* buf = NULL;
    if(fstat(fd, &st) == 0 && st.st_size >= 0 && (uint64_t)st.st_size <= max && (buf = malloc((size_t)st.st_size + 1)))
    {
        size_t n = file_pread(fd, buf, (size_t)st.st_size, 0);
        buf[n] = 0;
        if(len)
            *len = n;
    }
    close(fd);
    return buf;
}

static int write_all(int fd, const void* buf, size_t n)
{
    size_t done = 0;
    while(done < n)
    {
        ssize_t put = write(fd, (const uint8_t*)buf + done, n - done);
        if(put < 0 && errno == EINTR)
            continue;
        if(put <= 0)
            return -1;
        done += (size_t)put;
    }
    return 0;
}

int file_replace(const char* path, const void* buf, size_t len, int mode)
{
    char tmp[1024];
    if((size_t)snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= sizeof(tmp))
        return -1;
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if(fd < 0)
        return -1;
    int ok = write_all(fd, buf, len) == 0 && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if(!ok || rename(tmp, path) != 0)
    {
        unlink(tmp);
        return -1;
    }
    return 0;
}
