// ----------------------------------------------------------------------------
// what every part uses: the fatal error, the memory, whole files --------------
// ----------------------------------------------------------------------------

#include "../Headers/util.h"

#include "../Headers/messages.h"
#include "../../common/sarif.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

int lang_en = 1;

_Noreturn void fatal(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    sarif_sentence("error", NULL, fmt,
                   ap); // no file: it is about the processor, not a line of a text
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    exit(EXIT_FAILURE);
}

void *zalloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) {
        fprintf(stderr, "leancomp: out of memory\n");
        exit(EXIT_FAILURE);
    }
    return p;
}

void *xgrow(void *p, size_t n) {
    p = realloc(p, n ? n : 1);
    if (!p) {
        fprintf(stderr, "leancomp: out of memory\n");
        exit(EXIT_FAILURE);
    }
    return p;
}

int clog2(int n) {
    int b = 0;
    while ((1 << b) < n) {
        b++;
    }
    return b;
}

char *slurp(const char *path, int must) {
    FILE *f = fopen(path, "rb");
    long n;
    char *b;
    if (!f) {
        if (must) {
            fatal(MSG_LEAN_ERR_OPEN, path);
        }
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = zalloc((size_t)n + 1);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) {
        fatal(MSG_LEAN_ERR_OPEN, path);
    }
    b[n] = 0;
    fclose(f);
    return b;
}

int log2i(i64 v) {
    int k = 0;
    while (((i64)1 << k) < v) {
        k++;
    }
    return k;
}
