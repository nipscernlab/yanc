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
#include "../../common/xstr.h"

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

// puts a message in the log of --sarif. The line is inside the sentence, at
// its start ("Error on line 12: ..."): it goes to the log as a number, and the
// sentence without it, nor the "Error: " or "Heads up: " the level says.
static void record(const char *level, const char *fmt, va_list ap)
{
    va_list aq;
    va_copy(aq, ap);
    char *text = xvasprintf(fmt, aq);
    va_end(aq);

    const char *mark = lang_en ? " on line " : " na linha ";
    char *at = strstr(text, mark);
    int   line = 0;
    if (at && at < text + strcspn(text, ":"))        // not a line named later in the sentence
    {
        char *end;
        line = (int)strtol(at + strlen(mark), &end, 10);
        if (at > text && at[-1] == ',') at--;        // "Internal error (...), on line 3."
        memmove(at, end, strlen(end) + 1);
    }

    static const char *const heads[] = {"Error: ", "Erro: ", "Heads up: ", "Warning: ", "Atenção: "};
    char *t = text;
    for (size_t k = 0; k < sizeof heads / sizeof heads[0]; k++)
        if (!strncmp(text, heads[k], strlen(heads[k]))) t += strlen(heads[k]);

    // a file that does not open, or a scanner that stops, is not about the program's text
    int in_source = strcmp(fmt, MSG_ERR_CANT_OPEN_FILE) && strcmp(fmt, MSG_ERR_SCANNER);
    sarif_text(level, in_source ? source : NULL, line, t);
    free(text);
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
