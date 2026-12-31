#ifndef HALAL_TELL_H
#define HALAL_TELL_H

/* A few words in a notification of the console, which shows them whatever
   state the app is in: for what stops it before it has a screen. They are
   traced too. */
void tell_console(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
