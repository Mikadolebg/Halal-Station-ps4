#include "tell.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>

#include "trace.h"

/* The console draws its own picture beside the words. */
#define ICON "cxml://psnotification/tex_icon_system"

void tell_console(const char* fmt, ...)
{
    static OrbisNotificationRequest what; /* 3 KB: not on the stack of a thread */
    memset(&what, 0, sizeof(what));
    what.type = NotificationRequest;
    what.targetId = -1;
    what.useIconImageUri = 1;
    snprintf(what.iconUri, sizeof(what.iconUri), "%s", ICON);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(what.message, sizeof(what.message), fmt, ap);
    va_end(ap);
    int rc = sceKernelSendNotificationRequest(0, &what, sizeof(what), 0);
    trace("told: %s (0x%x)", what.message, (unsigned)rc);
}
