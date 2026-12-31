#ifndef HALAL_JAILBREAK_H
#define HALAL_JAILBREAK_H

/* Leaves the app sandbox (jailbreak.c): uid 0, prison0, the real root. The
   app needs it to keep its files outside its package and to read the
   console's fonts. 0, or -1 when the kernel cannot be reached (no
   jailbroken firmware). Done once per process. */
int jailbreak(void);

#endif
