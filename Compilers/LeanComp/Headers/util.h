// ----------------------------------------------------------------------------
// what every part uses: the fatal error, the memory, whole files --------------
// ----------------------------------------------------------------------------

#ifndef LEAN_UTIL_H
#define LEAN_UTIL_H

#include <stdint.h>
#include <stddef.h>

typedef int64_t i64;
typedef uint64_t u64;

_Noreturn void fatal(const char *fmt, ...);
void *zalloc(size_t n);
void *xgrow(void *p, size_t n);
int clog2(int n);
char *slurp(const char *path, int must);
int log2i(i64 v);

#endif // LEAN_UTIL_H
