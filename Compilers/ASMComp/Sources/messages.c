// ----------------------------------------------------------------------------
// PT/EN bilingual support for asmcomp messages -------------------------------
// ----------------------------------------------------------------------------

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../Headers/messages.h"
#include "../../common/yanc_lang.h"
#include "../../common/sarif.h"

int lang_en = 1; // English unless YANC_LANG or --lang says pt

// --lang=en|pt (and YANC_LANG): sets lang_en and takes the option out of
// argv, the other arguments keeping their order (common/yanc_lang.c)
void parse_lang_flag(int *argc, char **argv) {
    lang_en = yanc_lang(argc, argv, "asmcomp");
}

static const char *source = NULL;

const char *msg_source(const char *path) {
    const char *before = source;
    source = path;
    return before;
}

void warn(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    sarif_sentence("warning", source, fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
}

void fatal(const char *fmt, ...) {
    va_list ap;
    // a file that does not open is not about the program's text
    int in_source = strcmp(fmt, MSG_ERR_CANT_OPEN_FILE) && strcmp(fmt, MSG_ERR_FILE_WHERE) &&
                    strcmp(fmt, MSG_ERR_CANT_CREATE_LOG) && strcmp(fmt, MSG_ERR_CANT_WRITE_FILE);
    va_start(ap, fmt);
    sarif_sentence("error", in_source ? source : NULL, fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    exit(EXIT_FAILURE);
}
