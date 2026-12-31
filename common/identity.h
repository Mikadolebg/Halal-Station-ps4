#ifndef HALAL_IDENTITY_H
#define HALAL_IDENTITY_H

/* The rights of a program of the system, which its installer wants from
   those that call it. Plain values: nothing counts them, so taking them and
   giving them back costs the kernel nothing (common/jailbreak.c says why
   the rest of the credentials is handled with more care). */

/* After jailbreak(). 0, or -1. */
int identity_raise(void);
void identity_restore(void);

#endif
