#include "bulk.h"

#include <stdlib.h>
#include <string.h>

#ifdef HALAL_PS4
#include <orbis/libkernel.h>

#define MEMORY_WB_ONION 0    /* cached, for the processor */
#define PROT_CPU_RW     0x03
#define PAGE            0x200000u

/* The toolchain declares numbers where the console writes through
   pointers. */
typedef int (*left_of_heap)(size_t* left);
typedef int (*left_of_direct)(off_t from, off_t until, size_t align, off_t* at, size_t* left);

struct bulk_left bulk_left(void)
{
    struct bulk_left out = {0, 0};
    off_t at = 0;
    if(((left_of_heap)(void*)sceKernelAvailableFlexibleMemorySize)(&out.heap) != 0)
        out.heap = 0;
    if(((left_of_direct)(void*)sceKernelAvailableDirectMemorySize)(0, (off_t)sceKernelGetDirectMemorySize(), PAGE, &at, &out.direct) != 0)
        out.direct = 0;
    return out;
}

static void* direct(size_t bytes)
{
    off_t at;
    void* p = NULL;
    size_t size = (bytes + PAGE - 1) / PAGE * PAGE;
    if(sceKernelAllocateDirectMemory(0, (off_t)sceKernelGetDirectMemorySize(), size, PAGE, MEMORY_WB_ONION, &at) < 0)
        return NULL;
    if(sceKernelMapDirectMemory(&p, size, PROT_CPU_RW, 0, at, PAGE) < 0)
    {
        sceKernelReleaseDirectMemory(at, size);
        return NULL;
    }
    memset(p, 0, bytes);
    return p;
}

void* bulk_get(size_t bytes)
{
    void* p = direct(bytes);
    return p ? p : calloc(1, bytes);
}

void bulk_free(void* p)
{
    (void)p; /* the app ends, and all of it goes */
}
#else
void* bulk_get(size_t bytes)
{
    return calloc(1, bytes);
}

void bulk_free(void* p)
{
    free(p);
}

struct bulk_left bulk_left(void)
{
    return (struct bulk_left){0, 0};
}
#endif
