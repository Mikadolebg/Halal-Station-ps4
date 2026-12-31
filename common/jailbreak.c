#include "libjbc/jailbreak.h"
#include "libjbc/kernelrw.h"

#include "jailbreak.h"
#include "trace.h"

/* Sandbox escape: uid 0, prison0, the real root as root and current
   directory. The process has the Sony credentials of a system process for
   the time of it, since the kernel refuses fchdir() out of the sandbox to
   any other (EPERM, firmware 10.50), then its own again. Only libjbc's
   declarations are visible here: its defs.h and the system headers define
   the same types differently.

   jbc_set_cred() writes these pointers straight into the kernel structures
   without taking references, but the kernel releases them when the process
   exits (vrele of fd_cdir and fd_rdir, prison_free of cr_prison). Every
   process jailbroken that way drops, when it exits, references it never
   took on the root vnode and on prison0. After a few such exits the counts
   go negative, and the kernel panics (at power-off at the latest).

   Here the pointers change through system calls that take and drop the
   references themselves:
   - prison: the new values are written into the current ucred, then
     setuid(0) copies them into a new ucred (crcopy holds prison0). The old
     ucred gets its own prison back before it is freed; a socket pair opened
     beforehand keeps it alive until then.
   - directories: fd_rdir points at the real root only while "/" is opened.
     fchdir() to that descriptor makes the root the current directory and
     releases the old one. fd_cdir and fd_rdir are then exchanged, which
     moves no reference: each pointer keeps the one it holds. A second
     fchdir() releases the sandbox directory, now in fd_cdir. chroot() is
     not used: it refuses (EPERM) while the process has a directory open
     and its root is not the system root.
   fd_jdir keeps the sandbox directory: it only stops ".." there. */

/* Raw system calls (FreeBSD numbers): -errno on failure. The functions are
   naked: the arguments stay in the registers the caller loaded, so the
   compiler sees them unused. */
#define SYSCALL(nr, decl) __attribute__((naked)) decl \
{ \
    asm volatile("mov $" #nr ", %rax\nmov %rcx, %r10\nsyscall\njnc 1f\nneg %rax\n1:\nret"); \
}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
SYSCALL(5, static int sys_open(const char* path, int flags, int mode))
SYSCALL(13, static int sys_fchdir(int fd))
SYSCALL(23, static int sys_setuid(uid_t uid))
#pragma GCC diagnostic pop

/* The Sony credentials of a system process. */
#define SYSTEM_PROC_TYPE 0x3800000000000010
#define SYSTEM_SONY_CRED 0x40001c0000000000
#define SYSTEM_PROC_CAP  0x900000000000ff00

/* struct proc and struct ucred offsets, as in libjbc/jailbreak.c */
#define PROC_UCRED   0x40
#define UCRED_PRISON 0x30

static uintptr_t current_ucred(void)
{
    uintptr_t proc = jbc_krw_read64(jbc_krw_get_td() + 8, KERNEL_HEAP);
    return jbc_krw_read64(proc + PROC_UCRED, KERNEL_HEAP);
}

/* Moves the process from the sandbox prison to prison0 (see above). root
   holds the credentials to set, with the directories left unchanged.
   Returns the call that failed, or 0; *err is its errno when known. */
static const char* escape_prison(const struct jbc_cred* sandbox, const struct jbc_cred* root, int* err)
{
    *err = 0;
    if(sandbox->prison == root->prison)
        return jbc_set_cred(root) ? "kernel write" : 0;
    int hold[2];
    if(socketpair(AF_UNIX, SOCK_STREAM, 0, hold))
        return "socketpair";
    uintptr_t old = current_ucred();
    const char* failed = 0;
    int rc;
    if(jbc_set_cred(root))
        failed = "kernel write";
    else if((rc = sys_setuid(0)))
    {
        failed = "setuid";
        *err = -rc;
    }
    else if(current_ucred() == old)
        failed = "setuid";
    jbc_krw_write64(old + UCRED_PRISON, KERNEL_HEAP, sandbox->prison);
    close(hold[0]);
    close(hold[1]);
    return failed;
}

/* Exchanges fd_cdir and fd_rdir. Each pointer keeps the reference it holds. */
static int swap_dirs(void)
{
    struct jbc_cred c;
    if(jbc_get_cred(&c))
        return -1;
    uintptr_t cdir = c.cdir;
    c.cdir = c.rdir;
    c.rdir = cdir;
    return jbc_set_cred(&c);
}

/* Makes the real root the process root and current directory (see above).
   cur holds the current credentials. Returns the call that failed, or 0;
   *err is its errno when known. */
static const char* escape_root(const struct jbc_cred* cur, uintptr_t rootvnode, int* err)
{
    *err = 0;
    if(cur->rdir == rootvnode && cur->cdir == rootvnode)
        return 0;
    struct jbc_cred tmp = *cur;
    tmp.rdir = rootvnode;
    if(jbc_set_cred(&tmp))
        return "kernel write";
    int fd = sys_open("/", 0 /* O_RDONLY */, 0);
    tmp.rdir = cur->rdir;
    if(jbc_set_cred(&tmp))
    {
        if(fd >= 0)
            close(fd);
        return "kernel write";
    }
    if(fd < 0)
    {
        *err = -fd;
        return "open(\"/\")";
    }
    const char* failed = 0;
    int rc;
    if((rc = sys_fchdir(fd)))
        failed = "fchdir";
    else if(swap_dirs())
        failed = "kernel write";
    else if((rc = sys_fchdir(fd)))
        failed = "fchdir";
    close(fd);
    if(failed)
    {
        *err = -rc;
        return failed;
    }
    struct jbc_cred now;
    if(jbc_get_cred(&now) || now.rdir != rootvnode || now.cdir != rootvnode)
        return "directory check";
    return 0;
}

/* Its own Sony credentials again: plain values, nothing counts them. */
static const char* own_identity(const struct jbc_cred* sandbox)
{
    struct jbc_cred now;
    if(jbc_get_cred(&now))
        return "kernel read";
    now.sceProcType = sandbox->sceProcType;
    now.sonyCred = sandbox->sonyCred;
    now.sceProcCap = sandbox->sceProcCap;
    return jbc_set_cred(&now) ? "kernel write" : 0;
}

int jailbreak(void)
{
    static int done;
    if(done)
        return 0;
    struct jbc_cred sandbox, root;
    if(jbc_get_cred(&sandbox))
        return -1;
    root = sandbox;
    if(jbc_jailbreak_cred(&root))
        return -1;
    uintptr_t rootvnode = root.rdir;
    root.cdir = sandbox.cdir;
    root.rdir = sandbox.rdir;
    root.jdir = sandbox.jdir;
    root.sceProcType = SYSTEM_PROC_TYPE;
    root.sonyCred = SYSTEM_SONY_CRED;
    root.sceProcCap = SYSTEM_PROC_CAP;
    struct jbc_cred cur;
    int err;
    const char* failed = escape_prison(&sandbox, &root, &err);
    if(!failed && jbc_get_cred(&cur))
        failed = "kernel read";
    if(!failed)
        failed = escape_root(&cur, rootvnode, &err);
    root.sceProcType = sandbox.sceProcType;
    root.sonyCred = sandbox.sonyCred;
    root.sceProcCap = sandbox.sceProcCap;
    if(!failed)
    {
        const char* kept = own_identity(&sandbox);
        if(kept)
            trace("jailbreak: %s failed, the system's identity stays", kept);
    }
    else
    {
        /* Fallback: the pointers written directly. The process works, but
           the references it drops at exit were never taken (see above). */
        root.cdir = root.rdir = rootvnode;
        root.jdir = 0;
        if(jbc_set_cred(&root))
            return -1;
    }
    done = 1;
    if(failed && err)
        trace("jailbreak: %s failed (errno %d), pointers written directly (references unbalanced)", failed, err);
    else if(failed)
        trace("jailbreak: %s failed, pointers written directly (references unbalanced)", failed);
    else
        trace("jailbreak: done through setuid/fchdir (references balanced)");
    trace("jailbreak: identity %016llx, credentials %016llx %016llx", (unsigned long long)root.sceProcType,
          (unsigned long long)root.sonyCred, (unsigned long long)root.sceProcCap);
    return 0;
}
