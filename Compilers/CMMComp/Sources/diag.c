// ----------------------------------------------------------------------------
// diagnostics: errors that stop cmmcomp, warnings and notes ------------------
// ----------------------------------------------------------------------------

// global includes
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// local includes
#include "../Headers/diag.h"
#include "../Headers/messages.h"
#include "../../common/sarif.h"

static void (*on_fatal)(void) = NULL;

void fatal_hook(void (*fn)(void))
{
    on_fatal = fn;
}

static const char *source = NULL;

void diag_source(const char *path)
{
    source = path;
}

// puts a message in the log of --sarif
static void record(const char *level, const char *fmt, va_list ap)
{
    // a file that does not open, or a scanner that stops, is not about the program's text
    int in_source = strcmp(fmt, MSG_ERR_CANT_OPEN_FILE) && strcmp(fmt, MSG_ERR_SCANNER);
    sarif_sentence(level, in_source ? source : NULL, fmt, ap);
}

void fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    record("error", fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    void (*fn)(void) = on_fatal;
    on_fatal = NULL;                  // an error inside the hook ends here
    if (fn) fn();
    exit(EXIT_FAILURE);
}

void warn(const char *fmt, ...)
{
    va_list ap;
    if (!strncmp(fmt, "Heads up", 8) || !strncmp(fmt, "Warning", 7) || !strncmp(fmt, "Atenção", strlen("Atenção")))
    {
        va_start(ap, fmt);
        record("warning", fmt, ap);                  // the Info lines are not problems
        va_end(ap);
    }
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
}
