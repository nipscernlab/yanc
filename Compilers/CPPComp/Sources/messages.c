// ----------------------------------------------------------------------------
// CPPComp — diagnostics --------------------------------------------------------
// ----------------------------------------------------------------------------

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

#include "../Headers/messages.h"
#include "../Headers/cpppp.h"
#include "../../common/sarif.h"

static const char *g_file = "<input>";

void msg_set_file(const char *name) {
    g_file = name;
}

void msg_say(int is_error, const char *file, int line, const char *fmt, va_list ap) {
    sarif_add(is_error ? "error" : "warning", file, line, fmt, ap); // (works on a copy of ap)
    if (line > 0) {
        fprintf(stderr, "%s:%d: ", file, line);
    } else {
        fprintf(stderr, "%s: ", file ? file : "cppcomp"); // the whole program (#132: no main)
    }
    fputs(is_error ? MSG_PREFIX_ERROR : MSG_PREFIX_WARNING, stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void msg_error(int line, const char *fmt, ...) {
    va_list ap;
    const char *file = g_file;
    line = pp_where(line, &file); // back to the file and line written
    va_start(ap, fmt);
    msg_say(1, file, line, fmt, ap);
    va_end(ap);
    exit(1);
}

// whether the line is of the file being compiled, not of an #include
int msg_in_source(int line) {
    const char *file = g_file;
    pp_where(line, &file);
    return strcmp(file, g_file) == 0;
}

// an error of the run (the command line, a file that cannot be written):
// the message as it is, then the exit code, 1 or 2 (a bad file name, #94)
void msg_fatal(int code, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    sarif_add("error", NULL, 0, fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    exit(code);
}

void msg_warning(int line, const char *fmt, ...) {
    va_list ap;
    const char *file = g_file;
    line = pp_where(line, &file);
    va_start(ap, fmt);
    msg_say(0, file, line, fmt, ap);
    va_end(ap);
}

// what runs before an internal error aborts: abort skips the atexit
// handlers, and main's removes the outputs of a failed run (#94 N)
static void (*on_internal)(void);
void msg_on_internal(void (*fn)(void)) {
    on_internal = fn;
}

// English only: a defect of cppcomp, for whoever maintains it (messages.h)
void msg_internal(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    sarif_add("error", NULL, 0, fmt, ap);
    va_end(ap);
    fprintf(stderr, "cppcomp: internal error: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    void (*fn)(void) = on_internal;
    on_internal = NULL; // the hook may fail too: once
    if (fn) {
        fn();
    }
    sarif_flush();
    abort(); // still an abort: the regression tells it from an error
}
