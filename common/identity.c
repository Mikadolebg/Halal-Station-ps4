#include "libjbc/jailbreak.h"

#include "identity.h"

static struct jbc_cred g_own;
static int g_raised;
/* The thread of the screen starts an app while another installs one. No
   mutex: the system's headers and libjbc's define the same types
   differently. */
static int g_busy;

static void lock(void)
{
    while(__atomic_exchange_n(&g_busy, 1, __ATOMIC_ACQUIRE))
        ;
}

static void unlock(void)
{
    __atomic_store_n(&g_busy, 0, __ATOMIC_RELEASE);
}

static int take(void)
{
    struct jbc_cred now, system;
    if(jbc_get_cred(&now))
        return -1;
    g_own = system = now;
    if(jbc_jailbreak_cred(&system))
        return -1;
    now.sceProcType = system.sceProcType;
    now.sonyCred = system.sonyCred;
    now.sceProcCap = system.sceProcCap;
    return jbc_set_cred(&now) ? -1 : 0;
}

static int give_back(void)
{
    struct jbc_cred now;
    if(jbc_get_cred(&now))
        return -1;
    now.sceProcType = g_own.sceProcType;
    now.sonyCred = g_own.sonyCred;
    now.sceProcCap = g_own.sceProcCap;
    return jbc_set_cred(&now) ? -1 : 0;
}

int identity_raise(void)
{
    lock();
    int rc = g_raised ? 0 : take();
    g_raised = rc == 0;
    unlock();
    return rc;
}

void identity_restore(void)
{
    lock();
    if(g_raised && give_back() == 0)
        g_raised = 0;
    unlock();
}
