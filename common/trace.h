#ifndef HALAL_TRACE_H
#define HALAL_TRACE_H

/* One line per call in HALAL_LOG (readable over FTP), prefixed with the name
   given to trace_init(). With to_console, the line also goes to stderr,
   which the app redirects to /dev/console (the kernel log). */
void trace_init(const char* who, int to_console);

/* stdout and stderr to /dev/console, the kernel log (readable on port
   3232 with GoldHEN). */
void trace_console(void);
void trace(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
