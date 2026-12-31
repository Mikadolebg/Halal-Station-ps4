#include "installer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include "identity.h"
#include "trace.h"

/* The console's installer is its background downloader (BGFT), given a file
   in the place of an address: what LightningMods' Homebrew Store and
   cy33hc's ezRemote Client do, and flatz's Remote Package Installer before
   them. Its structures are theirs: the toolchain's have 32 bits where the
   library writes 64.

   Its two libraries are looked for the first time an app is installed or
   removed, never while Halal Station starts: a program that names a
   library the console will not give it does not start at all, and says
   nothing. What they need themselves (libSceIpmi, libSceRegMgr) is there
   already, for libSceSystemService. */

#define LIBRARIES "/system/common/lib/"
#define MODULE_BGFT        0x8000002Au
#define MODULE_APPINSTUTIL 0x80000014u

#define HEAP_BYTES (1u << 20)

#define ENTITLEMENT     5
#define OPTION_HIDDEN   0x2 /* no notification: the progress is shown here */
#define FIRST_SCENARIO  "0"
/* The app is there already. */
#define ALREADY_THERE   0x80990088u
#define ALREADY_THERE_2 0x80990015u

struct bgft_heap
{
    void* memory;
    size_t size;
};

struct bgft_download
{
    int32_t user;
    int32_t entitlement;
    const char* id;
    const char* content;
    const char* content_ex;
    const char* name;
    const char* icon;
    const char* sku;
    int32_t option;
    const char* scenario;
    const char* release_date;
    const char* package_type;
    const char* package_sub_type;
    uint64_t package_size;
    uint32_t slot;
};

struct bgft_progress
{
    uint32_t bits;
    int32_t error;
    uint64_t length, done;
    uint64_t length_all, done_all;
    uint32_t index, count;
    uint32_t seconds, seconds_all;
    int32_t preparing, copying;
    uint8_t reserved[24];
};
_Static_assert(sizeof(struct bgft_progress) == 88, "what the library writes");

/* What starts an app: its size, who for, nothing special, no check for an
   update of the system. */
struct lnc_param
{
    uint32_t size;
    int32_t user;
    uint32_t option;
    uint64_t crash_report;
    uint64_t check;
};
#define SKIP_SYSTEM_UPDATE_CHECK 2

/* An address of the console's own menu, and who opens it. */
struct uri_param
{
    uint32_t size;
    int32_t user;
};
#define MENU_ADDRESS "psgm:play?id=%s"

int sceSysmoduleLoadModuleInternal(uint32_t id);
int sceSystemServiceLaunchApp(const char* title_id, const char* const* argv, struct lnc_param* param);

/* What is used of the two libraries. */
static struct
{
    int (*init)(struct bgft_heap* heap);
    int (*add)(struct bgft_download* what, int* task);
    int (*start)(int task);
    int (*progress)(int task, struct bgft_progress* progress);
    int (*util_init)(void);
    int (*uninstall)(const char* title_id);
} g_lib;

static struct bgft_heap g_heap = {NULL, HEAP_BYTES};
static int g_ready;

/* Loads a library by its path; by its number (0: it has none) when the
   console wants it so: what the call says, negative for a refusal. */
static int library(const char* path, uint32_t number)
{
    int module = sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
    if(module >= 0 || !number)
        return module;
    int rc = sceSysmoduleLoadModuleInternal(number);
    trace("installer: %s: 0x%08x, by its number 0x%08x", path, (unsigned)module, (unsigned)rc);
    return rc < 0 ? module : sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
}

static int symbol(int module, const char* name, void* to)
{
    void* at = NULL;
    int rc = sceKernelDlsym(module, name, &at);
    if(rc != 0 || !at)
    {
        trace("installer: no %s: 0x%08x", name, (unsigned)rc);
        return rc ? rc : -1;
    }
    memcpy(to, &at, sizeof(at));
    return 0;
}

/* All of them, or what the first refusal was. */
static int find_library(void)
{
    int bgft = library(LIBRARIES "libSceBgft.sprx", MODULE_BGFT);
    int util = library(LIBRARIES "libSceAppInstUtil.sprx", MODULE_APPINSTUTIL);
    if(bgft < 0 || util < 0)
        return bgft < 0 ? bgft : util;
    int rc = symbol(bgft, "sceBgftServiceIntInit", &g_lib.init);
    rc = rc ? rc : symbol(bgft, "sceBgftServiceIntDownloadRegisterTaskByStorageEx", &g_lib.add);
    rc = rc ? rc : symbol(bgft, "sceBgftServiceDownloadStartTask", &g_lib.start);
    rc = rc ? rc : symbol(bgft, "sceBgftServiceDownloadGetProgress", &g_lib.progress);
    rc = rc ? rc : symbol(util, "sceAppInstUtilInitialize", &g_lib.util_init);
    return rc ? rc : symbol(util, "sceAppInstUtilAppUnInstall", &g_lib.uninstall);
}

/* The installer, made ready the first time: 0, or what the console said.
   The next try begins again from there. Only the thread that installs
   calls this. */
static int ready(void)
{
    int raised = identity_raise();
    if(g_ready)
        return 0;
    int rc = g_lib.uninstall ? 0 : find_library();
    trace("installer: rights %d, libraries 0x%08x", raised, (unsigned)rc);
    if(rc != 0)
        return rc;
    if(!g_heap.memory && !(g_heap.memory = calloc(1, HEAP_BYTES)))
        return -1;
    rc = g_lib.util_init();
    int bgft = rc == 0 ? g_lib.init(&g_heap) : 0;
    trace("installer: ready 0x%08x 0x%08x", (unsigned)rc, (unsigned)bgft);
    rc = rc ? rc : bgft;
    g_ready = rc == 0;
    return rc;
}

static int begin(const char* path, const char* title_id, const char* content_id, const char* name, int* task, unsigned* code)
{
    struct bgft_download what = {.entitlement = ENTITLEMENT, .id = content_id, .content = path, .name = name, .icon = "",
                                 .option = OPTION_HIDDEN, .scenario = FIRST_SCENARIO};
    int rc = ready();
    if(rc != 0)
    {
        *code = (unsigned)rc;
        return -1;
    }
    rc = g_lib.add(&what, task);
    trace("installer: %s for %s: 0x%08x", path, title_id, (unsigned)rc);
    if((unsigned)rc == ALREADY_THERE || (unsigned)rc == ALREADY_THERE_2)
    {
        rc = g_lib.uninstall(title_id);
        trace("installer: the version there is removed: 0x%08x", (unsigned)rc);
        if(rc == 0)
            rc = g_lib.add(&what, task);
    }
    if(rc == 0)
        rc = g_lib.start(*task);
    *code = (unsigned)rc;
    return rc ? -1 : 0;
}

static int look(int task, uint64_t* done, uint64_t* total, unsigned* code)
{
    struct bgft_progress p;
    memset(&p, 0, sizeof(p));
    int rc = g_lib.progress(task, &p);
    if(rc || p.error)
    {
        *code = (unsigned)(rc ? rc : p.error);
        return -1;
    }
    *done = p.done;
    *total = p.length;
    return p.length && p.done >= p.length ? 0 : 1;
}

static int remove_app(const char* title_id, unsigned* code)
{
    int rc = ready();
    rc = rc ? rc : g_lib.uninstall(title_id);
    trace("installer: %s removed: 0x%08x", title_id, (unsigned)rc);
    *code = (unsigned)rc;
    return rc ? -1 : 0;
}

/* Asks the console's menu, as if one pressed the tile of the app there. It
   closes what has to be, and asks before a game is. */
static int open_from_menu(const char* title_id, int user)
{
    static int (*begin_menu)(void);
    static int (*open_address)(const char* address, struct uri_param* param);
    char address[64];
    struct uri_param param = {sizeof(param), user};
    if(!open_address)
    {
        int module = library(LIBRARIES "libSceShellUIUtil.sprx", 0);
        int rc = module < 0 ? module : symbol(module, "sceShellUIUtilInitialize", &begin_menu);
        rc = rc < 0 ? rc : symbol(module, "sceShellUIUtilLaunchByUri", &open_address);
        if(rc < 0 || !open_address)
            return rc < 0 ? rc : -1;
        trace("installer: the menu is there: 0x%08x", (unsigned)begin_menu());
    }
    snprintf(address, sizeof(address), MENU_ADDRESS, title_id);
    return open_address(address, &param);
}

/* The console refuses to start an app that takes the place of another one:
   a second small one, or a game when one waits. Its menu knows how. */
static int open_app(const char* title_id, unsigned* code)
{
    struct lnc_param param = {.size = sizeof(param), .check = SKIP_SYSTEM_UPDATE_CHECK};
    identity_raise();
    sceUserServiceGetForegroundUser(&param.user);
    int rc = sceSystemServiceLaunchApp(title_id, NULL, &param);
    trace("installer: %s started: 0x%08x", title_id, (unsigned)rc);
    *code = (unsigned)rc;
    if(rc >= 0)
        return 0;
    rc = open_from_menu(title_id, param.user);
    trace("installer: and from the menu: 0x%08x", (unsigned)rc);
    return rc < 0 ? -1 : 0;
}

const struct installer* installer_ps4(void)
{
    static const struct installer ps4 = {begin, look, remove_app, open_app};
    return &ps4;
}

void installer_ps4_leave(void)
{
    identity_restore();
}
