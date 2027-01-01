// ----------------------------------------------------------------------------
// Strings and tables of any length, for every YANC tool ----------------------
// ----------------------------------------------------------------------------
// A name, a line or a path comes from the user's program or command line and
// has no length the tool can know in advance: it lives in a block of its own
// exact size, never in a char[N]. Each function here either succeeds or ends
// the tool with a message (out of memory); none returns NULL on failure, so a
// caller has nothing to check.
// ----------------------------------------------------------------------------

#ifndef XSTR_H
#define XSTR_H

#include <stdio.h>
#include <stddef.h>
#include <stdarg.h>

void *xmalloc(size_t n);                 // malloc, or the tool ends
void *xcalloc(size_t n, size_t size);    // calloc (zeroed), or the tool ends
void *xrealloc(void *p, size_t n);       // realloc, or the tool ends
char *xstrdup(const char *s);            // a copy of s
char *xstrndup(const char *s, size_t n); // a copy of the n characters at s
void xstr_oom_hook(void (*fn)(void));    // runs before the tool ends out of
                                         // memory (cmmcomp: removes its outputs)
char *xasprintf(const char *fmt, ...)    // the formatted text
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
char *xvasprintf(const char *fmt, va_list ap); // the same, from a va_list

// XGROW(v, n, cap): makes the vector v, which holds cap elements, hold at
// least n + 1, doubling cap. For a table filled one element at a time:
//     XGROW(tab, tab_n, tab_cap); tab[tab_n++] = x;
#define XGROW(v, n, cap)                                                                           \
    do {                                                                                           \
        if ((size_t)(n) >= (size_t)(cap)) {                                                        \
            (cap) = (cap) ? 2 * (cap) : 16;                                                        \
            (v) = xrealloc((v), (size_t)(cap) * sizeof *(v));                                      \
        }                                                                                          \
    } while (0)
char *xgetline(FILE *f); // the next line, any length,
                         // without its \r\n; NULL at
                         // the end of the file; the
                         // block is the caller's
#endif
