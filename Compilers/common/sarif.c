// ----------------------------------------------------------------------------
// The errors and warnings of a tool as data (see sarif.h) ----------------------
// ----------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sarif.h"
#include "xstr.h"
#include "exe_dir.h"
#include "yanc_lang.h"
#include "shared_messages.h"

typedef struct {
    const char *level;
    char *file, *text;
    int line;
    char *taken;
} problem; // taken: written already, by another tool

static char *log_path = NULL; // NULL: no log asked for, or it is written
static const char *tool_name, *tool_version;
static problem *probs = NULL;
static size_t nprobs = 0, probs_cap = 0;
static int done = 0;

static int same_path(const char *a, const char *b) {
#ifdef _WIN32
    return !_stricmp(a, b);
#else
    return !strcmp(a, b);
#endif
}

void sarif_open(const char *path, const char *source, const char *tool, const char *version) {
    char *p = abs_path(path), *s = abs_path(source);
    FILE *f;
    if (same_path(p, s)) {
        fprintf(stderr, MSG_ERR_SARIF_SOURCE, tool, path);
        exit(EXIT_FAILURE);
    }
    // tried now, so that a folder that is not there is said before the work,
    // and removed: a file that stays from an earlier run would pass for this one's
    if (!(f = fopen(path, "wb"))) {
        fprintf(stderr, MSG_ERR_SARIF_WRITE, tool, path);
        exit(EXIT_FAILURE);
    }
    fclose(f);
    remove(path);
    free(p);
    free(s);
    log_path = xstrdup(path);
    tool_name = tool;
    tool_version = version;
    atexit(sarif_flush);
}

void sarif_add(const char *level, const char *file, int line, const char *fmt, va_list ap) {
    va_list aq;
    char *t;
    if (!log_path) {
        return;
    }
    va_copy(aq, ap);
    t = xvasprintf(fmt, aq);
    va_end(aq);
    sarif_text(level, file, line, t);
    free(t);
}

void sarif_text(const char *level, const char *file, int line, const char *text) {
    problem p;
    char *t;
    size_t n;
    if (!log_path) {
        return;
    }
    t = xstrdup(text);
    n = strlen(tool_name);
    if (!strncmp(t, tool_name, n) && !strncmp(t + n, ": ", 2)) {
        memmove(t, t + n + 2, strlen(t + n + 2) + 1);
    }
    for (n = strlen(t); n && (t[n - 1] == '\n' || t[n - 1] == '\r');) {
        t[--n] = 0;
    }
    p.level = level;
    p.text = t;
    p.line = line;
    p.taken = NULL;
    p.file = file ? abs_path(file) : NULL;
    XGROW(probs, nprobs, probs_cap);
    probs[nprobs++] = p;
}

// takes " on line 12" out of the start of a sentence, up to its first ':',
// and returns the 12; 0 when it is not there
static int take_line(char *s, const char *const marks[2]) {
    for (int k = 0; k < 2; k++) {
        char *at = strstr(s, marks[k]), *end;
        if (!at || at > s + strcspn(s, ":")) {
            continue;
        }
        int line = (int)strtol(at + strlen(marks[k]), &end, 10);
        if (at > s && at[-1] == ',') {
            at--; // "Internal error (...), on line 3."
        }
        memmove(at, end, strlen(end) + 1);
        return line;
    }
    return 0;
}

void sarif_sentence(const char *level, const char *source, const char *fmt, va_list ap) {
    static const char *const on_line[2] = {" on line ", " na linha "}, *const at_line[2] = {
                                                                           ", line ", ", linha "};
    static const char *const heads[] = {
        "Error: ", "Erro: ", "Heads up: ", "Warning: ", "Atenção: "};
    static const char *const of_file[2] = {" of file '", " do arquivo '"};
    va_list aq;
    char *text, *t;
    int line;
    if (!log_path) {
        return;
    }
    va_copy(aq, ap);
    t = text = xvasprintf(fmt, aq);
    va_end(aq);
    line = take_line(t, on_line);
    for (size_t k = 0; k < sizeof heads / sizeof heads[0]; k++) {
        if (!strncmp(text, heads[k], strlen(heads[k]))) {
            t = text + strlen(heads[k]);
        }
    }
    if (t != text && !line) {
        line = take_line(t, at_line);
    }
    for (int k = 0; k < 2 && !line; k++) { // "... line 5 of file 'gain.txt' ..."
        char *n = strstr(t, of_file[k]);
        if (!n) {
            continue;
        }
        while (n > t && n[-1] >= '0' && n[-1] <= '9') {
            n--;
        }
        line = atoi(n);
    }
    sarif_text(level, source, line, t);
    free(text);
}

// a log of this same file: a problem a line, between "results" and the end
void sarif_take(const char *path) {
    FILE *f = fopen(path, "rb");
    char *s;
    if (!f) {
        return;
    }
    while ((s = xgetline(f))) {
        size_t n = strlen(s);
        if (!strncmp(s, "      {", 7)) {
            problem p = {strstr(s, "{\"level\": \"error\"") ? "error" : "warning", NULL, NULL, 0,
                         s};
            if (s[n - 1] == ',') {
                s[n - 1] = 0;
            }
            XGROW(probs, nprobs, probs_cap);
            probs[nprobs++] = p;
        } else {
            free(s);
        }
    }
    fclose(f);
    remove(path);
}

void sarif_done(void) {
    done = 1;
}

// the bytes of the UTF-8 character at s, 0 when they are not one
static int utf8_len(const unsigned char *s) {
    int n = s[0] < 0x80                   ? 1
            : s[0] >= 0xC2 && s[0] < 0xE0 ? 2
            : (s[0] & 0xF0) == 0xE0       ? 3
            : s[0] >= 0xF0 && s[0] < 0xF5 ? 4
                                          : 0;
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) {
            return 0;
        }
    }
    if ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F)) {
        return 0; // too long a form, a surrogate
    }
    if ((s[0] == 0xF0 && s[1] < 0x90) || (s[0] == 0xF4 && s[1] > 0x8F)) {
        return 0;
    }
    return n;
}

// a JSON string; a byte that is not UTF-8 (a name in a Latin-1 source) is U+FFFD
static void put_text(FILE *f, const char *text) {
    const unsigned char *s = (const unsigned char *)text;
    fputc('"', f);
    while (*s) {
        int n = utf8_len(s);
        if (n == 0) {
            fputs("\\ufffd", f);
            n = 1;
        } else if (*s == '"' || *s == '\\') {
            fprintf(f, "\\%c", *s);
        } else if (*s < 0x20) {
            fprintf(f, "\\u%04x", *s);
        } else {
            fwrite(s, 1, (size_t)n, f);
        }
        s += n;
    }
    fputc('"', f);
}

// an absolute path as a file: URI (RFC 8089), percent-encoded
static void put_uri(FILE *f, const char *path) {
    fputs(path[0] == '/' && path[1] == '/' ? "\"file:"
          : path[0] == '/'                 ? "\"file://"
                                           : "\"file:///",
          f);
    for (const unsigned char *s = (const unsigned char *)path; *s; s++) {
        int plain = (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') ||
                    (*s >= '0' && *s <= '9') || strchr("-._~/", *s) ||
                    (*s == ':' && s == (const unsigned char *)path + 1); // the drive's
        if (plain) {
            fputc(*s, f);
        } else {
            fprintf(f, "%%%02X", *s);
        }
    }
    fputc('"', f);
}

static void put_problem(FILE *f, const problem *p) {
    if (p->taken) {
        fputs(p->taken, f);
        return;
    }
    fprintf(f, "      {\"level\": \"%s\", \"message\": {\"text\": ", p->level);
    put_text(f, p->text);
    fputs("}, \"locations\": [", f);
    if (p->file) {
        fputs("{\"physicalLocation\": {\"artifactLocation\": {\"uri\": ", f);
        put_uri(f, p->file);
        fputc('}', f);
        if (p->line > 0) {
            fprintf(f, ", \"region\": {\"startLine\": %d}", p->line);
        }
        fputs("}}", f);
    }
    fputs("]}", f);
}

// (no memory is asked for here: the tool may be ending for the lack of it)
void sarif_flush(void) {
    size_t i;
    int errors = 0, bad;
    FILE *f;
    if (!log_path) {
        return;
    }
    if (!(f = fopen(log_path, "wb"))) {
        fprintf(stderr, MSG_ERR_SARIF_WRITE, tool_name, log_path);
        log_path = NULL;
        return;
    }
    fprintf(f,
            "{\"version\": \"2.1.0\", \"runs\": [{\n"
            "    \"tool\": {\"driver\": {\"name\": \"%s\", \"version\": \"%s\"}},\n"
            "    \"language\": \"%s\",\n    \"results\": [",
            tool_name, tool_version, yanc_lang_en ? "en" : "pt");
    for (i = 0; i < nprobs; i++) {
        fputs(i ? ",\n" : "\n", f);
        put_problem(f, &probs[i]);
        errors += !strcmp(probs[i].level, "error");
    }
    if (!done && !errors) {
        problem p = {"error", NULL, NULL, 0, NULL};
        p.text = (char *)MSG_ERR_SARIF_STOPPED;
        fputs(nprobs ? ",\n" : "\n", f);
        put_problem(f, &p);
    }
    fputs("\n    ]\n}]}\n", f);
    bad = ferror(f);
    if (fclose(f) || bad) {
        fprintf(stderr, MSG_ERR_SARIF_WRITE, tool_name, log_path);
    }
    log_path = NULL;
}
