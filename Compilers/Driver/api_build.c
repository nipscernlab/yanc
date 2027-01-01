// ----------------------------------------------------------------------------
// Compiling for the API (see api_build.h) -------------------------------------
// ----------------------------------------------------------------------------
// The compilers run as they do for a person: yanc calls itself with --sarif,
// and the log it writes is read and written again in the form of the standard,
// where a path is relative to a folder the caller sent.
// ----------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "api_build.h"
#include "child.h"
#include "../yanc_version.h"
#include "../common/exe_dir.h"
#include "../common/xstr.h"

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#define EXE ".exe"
#else
#include <unistd.h>
#define EXE ""
#endif

// ---- paths -----------------------------------------------------------------

static char lower(char c) {
#ifdef _WIN32
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + 32);
    }
#endif
    return c;
}

// what follows the folder `dir` in `path`, NULL when it is not inside
static const char *inside(const char *path, const char *dir) {
    size_t n = strlen(dir), i = 0;
    while (n && dir[n - 1] == '/') {
        n--;
    }
    while (i < n && lower(path[i]) == lower(dir[i])) {
        i++;
    }
    return i == n && path[n] == '/' ? path + n + 1 : NULL;
}

static int absolute(const char *p) {
#ifdef _WIN32
    if (((p[0] | 32) >= 'a' && (p[0] | 32) <= 'z') && p[1] == ':' &&
        (p[2] == '/' || p[2] == '\\')) {
        return 1;
    }
    return (p[0] == '/' || p[0] == '\\') && (p[1] == '/' || p[1] == '\\');
#else
    return p[0] == '/';
#endif
}

static int is_folder(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}
static int is_file(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG;
}

static int hex(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    c |= 32;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// the path of a file: URI, as sarif.c writes it (malloc)
static char *path_of_uri(const char *uri) {
    const char *s = !strncmp(uri, "file:", 5) ? uri + 5 : uri;
    if (!strncmp(s, "///", 3)) {
        s += s[3] && s[4] == ':' ? 3 : 2;
    }
    char *r = xmalloc(strlen(s) + 1), *o = r;
    while (*s) {
        if (*s == '%' && hex(s[1]) >= 0 && hex(s[2]) >= 0) {
            *o++ = (char)(hex(s[1]) << 4 | hex(s[2]));
            s += 3;
        } else {
            *o++ = *s++;
        }
    }
    *o = 0;
    return r;
}

// a relative path percent-encoded (RFC 3986), with / as separator
static jval *encoded(const char *path) {
    char *t = xmalloc(3 * strlen(path) + 1), *o = t;
    for (const unsigned char *s = (const unsigned char *)path; *s; s++) {
        if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
            strchr("-._~/", *s)) {
            *o++ = (char)*s;
        } else {
            o += sprintf(o, "%%%02X", *s);
        }
    }
    *o = 0;
    jval *v = j_str(t);
    free(t);
    return v;
}

// ---- the diagnostics, section 6.2 of the standard ---------------------------

typedef struct {
    const build_request *r;
    char *source, *source_dir, *output_dir, *install; // absolute, with /
    jval *bases; // the uriBaseIds used, with their descriptions
} places;

static void use_base(places *p, const char *base) {
    const char *what = !strcmp(base, "PROGRAM") ? "Where yanc is installed."
                                                : j_fmt("The folder sent in `%s`.", base)->s;
    if (!j_get(p->bases, base)) {
        j_put(p->bases, base,
              j_put(j_object(), "description", j_put(j_object(), "text", j_str(what))));
    }
}

// where a file is for the caller: an artifactLocation, or NULL when it is in
// none of the folders of the call
static jval *location_of(places *p, const char *uri) {
    char *path = path_of_uri(uri);
    const char *rel = NULL, *base = NULL;
    char *sent = NULL;
    size_t n = strlen(path);
    if (n == strlen(p->source) && !inside(path, p->source)) {
        size_t i = 0;
        while (i < n && lower(path[i]) == lower(p->source[i])) {
            i++;
        }
        if (i == n) {
            if (absolute(p->r->file)) {
                free(path);
                return j_put(j_object(), "uri", j_str(uri));
            }
            sent = xstrdup(p->r->file);
#ifdef _WIN32
            for (char *c = sent; *c; c++) {
                if (*c == '\\') {
                    *c = '/';
                }
            }
#endif
            rel = sent;
            base = "source_dir";
        }
    }
    if (!rel) {
        // the innermost folder that has it: one may be inside another
        const struct {
            const char *dir, *base;
        } all[] = {
            {p->source_dir, "source_dir"}, {p->output_dir, "output_dir"}, {p->install, "PROGRAM"}};
        for (int i = 0; i < 3; i++) {
            const char *in = inside(path, all[i].dir);
            if (in && (!rel || strlen(in) < strlen(rel))) {
                rel = in;
                base = all[i].base;
            }
        }
    }
    jval *v = NULL;
    if (rel) {
        v = j_put(j_put(j_object(), "uri", encoded(rel)), "uriBaseId", j_str(base));
        use_base(p, base);
    }
    free(path);
    free(sent);
    return v;
}

// one result of the log yanc wrote, in the form of the standard
static jval *result_of(places *p, const jval *one) {
    const jval *found = j_get(one, "locations"), *text = j_get(j_get(one, "message"), "text");
    jval *o = j_object(), *where = j_array(), *said = j_strn(text->s, text->len);
    if (found && found->n) {
        const jval *physical = j_get(found->item[0], "physicalLocation"),
                   *region = j_get(physical, "region");
        const char *uri = j_get(j_get(physical, "artifactLocation"), "uri")->s;
        jval *at = location_of(p, uri);
        if (at) {
            jval *place = j_put(j_object(), "artifactLocation", at);
            if (region) {
                j_put(place, "region", j_put(j_object(), "startLine", j_get(region, "startLine")));
            }
            j_add(where, j_put(j_object(), "physicalLocation", place));
        } else { // the text says the file, by its name alone
            char *path = path_of_uri(uri);
            const char *name = strrchr(path, '/');
            name = name ? name + 1 : path;
            said = region ? j_fmt("%s:%s: %s", name, j_get(region, "startLine")->s, text->s)
                          : j_fmt("%s: %s", name, text->s);
            free(path);
        }
    }
    j_put(o, "level", j_get(one, "level"));
    j_put(o, "message", j_put(j_object(), "text", said));
    return j_put(o, "locations", where);
}

static int is_error(const jval *result) {
    return j_is(j_get(result, "level"), "error");
}

// the log for the caller: at most MAX_DIAGNOSTICS, the errors before the
// others when not all fit, in the order they were found
static jval *diagnostics(places *p, const jval *found, const char *language, long long *omitted) {
    jval *kept = j_array(), *run = j_object(), *driver = j_object();
    size_t errors = 0, others;
    for (size_t i = 0; i < found->n; i++) {
        errors += is_error(found->item[i]) != 0;
    }
    if (errors > MAX_DIAGNOSTICS) {
        errors = MAX_DIAGNOSTICS;
    }
    others = MAX_DIAGNOSTICS - errors;
    for (size_t i = 0; i < found->n; i++) {
        size_t *left = is_error(found->item[i]) ? &errors : &others;
        if (*left) {
            (*left)--;
            j_add(kept, result_of(p, found->item[i]));
        }
    }
    *omitted = (long long)(found->n - kept->n);
    j_put(j_put(driver, "name", j_str("yanc")), "version", j_str(YANC_VERSION));
    j_put(run, "tool", j_put(j_object(), "driver", driver));
    j_put(run, "language", j_str(language));
    if (p->bases->n) {
        j_put(run, "originalUriBaseIds", p->bases);
    }
    j_put(run, "results", kept);
    return j_put(j_put(j_object(), "version", j_str("2.1.0")), "runs", j_add(j_array(), run));
}

// ---- the files, section 6.3 -------------------------------------------------

// in the order they are written; %s is the program's name, and need what the
// call has to ask for: a file of an earlier call may be there
enum { PROCESSOR = 1, SINGLE = 2, LEAN = 4, VHDL = 8 };
static const struct {
    const char *name, *kind;
    int need;
} written[] = {
    {"%s.asm", "assembly", 0},
    {"prog_log.txt", "variable_table", 0},
    {"pc_%s_mem.txt", "line_table", 0},
    {"src_lines.txt", "source_text", 0},
    {"app_log.txt", "label_table", 1},
    {"%s_data.mif", "data_memory", 1},
    {"%s_inst.mif", "instruction_memory", 1},
    {"data_map.txt", "array_table", 1},
    {"%s.sv", "processor", 1},
    {"%s_tb.sv", "testbench", 1},
    {"trad_opcode.txt", "instruction_table", 1},
    {"%s_single.sv", "single_file", SINGLE},
    {"%s_single_tb.sv", "single_file_testbench", SINGLE},
    {"%s_single.vhd", "single_file_vhdl", SINGLE | VHDL},
    {"%s_lean.sv", "dedicated_circuit", LEAN},
    {"%s_lean_tb.sv", "dedicated_circuit_testbench", LEAN},
    {"%s_lean.vhd", "dedicated_circuit_vhdl", LEAN | VHDL},
};

static jval *files(const char *output_dir, const char *name, int asked) {
    jval *list = j_array();
    for (size_t i = 0; i < sizeof written / sizeof written[0]; i++) {
        const char *s = strstr(written[i].name, "%s");
        if (written[i].need & ~asked) {
            continue;
        }
        jval *file = s ? j_fmt("%.*s%s%s", (int)(s - written[i].name), written[i].name, name, s + 2)
                       : j_str(written[i].name);
        if (!is_file(j_fmt("%s/%s", output_dir, file->s)->s)) {
            continue;
        }
        j_add(list, j_put(j_put(j_put(j_object(), "path", file), "base", j_str("output_dir")),
                          "kind", j_str(written[i].kind)));
    }
    return list;
}

// ---- the call --------------------------------------------------------------

static jval *refused(build_refusal *no, const char *reason, const char *param, const char *sent,
                     const char *expected, jval *message) {
    no->reason = reason;
    no->param = param;
    no->expected = expected;
    no->received = j_str(sent);
    no->message = message;
    return NULL;
}

// all of a file, as JSON; NULL when it is not there or is not JSON
static jval *read_json(const char *path) {
    char *text = NULL;
    size_t n = 0, cap = 0;
    int ch;
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    while ((ch = getc(f)) != EOF) {
        XGROW(text, n, cap);
        text[n++] = (char)ch;
    }
    fclose(f);
    jval *v = n && json_utf8(text, n) == n && json_depth(text, n) < 32 ? json_parse(text, n) : NULL;
    free(text);
    return v;
}

jval *build(const build_request *r, build_refusal *no, long long *omitted) {
    static const char a_folder[] = "the absolute path of a folder that exists";
    static int count = 0;
    const char *ext = strrchr(r->file, '.');
    int is_cpp = ext && !strcmp(ext, ".cpp"),
        lean = r->processor && strcmp(r->circuit, "none") != 0;
    no->reason = NULL;
    *omitted = 0;

    if (!absolute(r->source_dir)) {
        return refused(no, "INVALID_VALUE", "source_dir", r->source_dir, a_folder,
                       j_str("`source_dir` is not an absolute path."));
    }
    if (!absolute(r->output_dir)) {
        return refused(no, "INVALID_VALUE", "output_dir", r->output_dir, a_folder,
                       j_str("`output_dir` is not an absolute path."));
    }
    if (!is_cpp && !(ext && !strcmp(ext, ".cmm"))) {
        return refused(no, "INVALID_VALUE", "file", r->file, "a file that ends in .cmm or .cpp",
                       j_str("`file` is not a C\u00b1 (.cmm) or C++ (.cpp) source."));
    }
    if (r->include_dirs && r->include_dirs->n && !is_cpp) {
        refused(no, "INVALID_VALUE", "include_dirs", "", "an empty list for a .cmm file",
                j_str("`include_dirs` is for C++ only."));
        no->received = (jval *)r->include_dirs;
        return NULL;
    }
    if (r->vhdl && !lean && !r->single_file) {
        refused(no, "INVALID_VALUE", "vhdl", "",
                "true only with `single_file` or a `dedicated_circuit`",
                j_str("`vhdl` has nothing to write in VHDL."));
    } else if (r->measure && !lean) {
        refused(no, "INVALID_VALUE", "measure", "", "true only with a `dedicated_circuit`",
                j_str("`measure` has no dedicated circuit to measure."));
    }
    if (no->reason) {
        no->received = j_bool(1);
        return NULL;
    }
    if (!is_folder(r->source_dir)) {
        return refused(no, "PATH_NOT_FOUND", "source_dir", r->source_dir, a_folder,
                       j_str("The folder named in `source_dir` does not exist."));
    }
    if (!is_folder(r->output_dir)) {
        return refused(no, "PATH_NOT_FOUND", "output_dir", r->output_dir, a_folder,
                       j_str("The folder named in `output_dir` does not exist."));
    }

    const char *file = absolute(r->file) ? r->file : j_fmt("%s/%s", r->source_dir, r->file)->s;
    if (!is_file(file)) {
        return refused(no, "PATH_NOT_FOUND", "file", r->file,
                       "a file that exists, absolute or relative to `source_dir`",
                       j_str("The file named in `file` does not exist."));
    }
    FILE *f = fopen(file, "rb");
    if (!f) {
        return refused(no, "PATH_NOT_USABLE", "file", r->file, "a file the program can read",
                       j_str("The file named in `file` cannot be read."));
    }
    fclose(f);
    // beside what is written, under a name of this call alone
    const char *log = j_fmt("%s/.yanc-%ld-%d.sarif", r->output_dir, (long)getpid(), ++count)->s;
    const char *numbers = j_fmt("%s/.yanc-%ld-%d.json", r->output_dir, (long)getpid(), count)->s;
    if (!(f = fopen(log, "wb"))) {
        return refused(no, "PATH_NOT_USABLE", "output_dir", r->output_dir,
                       "a folder the program can write in",
                       j_str("Nothing can be written in the folder named in `output_dir`."));
    }
    fclose(f);
    remove(log);

    size_t n = 0, ninc = r->include_dirs ? r->include_dirs->n : 0;
    const char **argv = xmalloc((24 + 2 * ninc) * sizeof *argv);
    argv[n++] = j_fmt("%s/yanc%s", exe_dir(), EXE)->s;
    if (!r->processor) {
        argv[n++] = "-S";
    }
    argv[n++] = "-o";
    argv[n++] = r->output_dir;
    argv[n++] = "--sarif";
    argv[n++] = log;
    argv[n++] = j_fmt("--lang=%s", r->language)->s;
    if (r->clock_mhz) {
        argv[n++] = "-f";
        argv[n++] = r->clock_mhz;
    }
    if (r->cycles) {
        argv[n++] = "-c";
        argv[n++] = r->cycles;
    }
    if (r->single_file) {
        argv[n++] = "--single";
    }
    if (lean) {
        argv[n++] = j_fmt("--lean=%s", r->circuit)->s;
        argv[n++] = "--lean-report";
        argv[n++] = numbers;
        if (!r->measure) {
            argv[n++] = "--no-measure";
        }
    }
    if (r->vhdl) {
        argv[n++] = "--vhdl";
    }
    for (size_t i = 0; i < ninc; i++) {
        const char *dir = r->include_dirs->item[i]->s;
        argv[n++] = "-I";
        argv[n++] = absolute(dir) ? dir : j_fmt("%s/%s", r->source_dir, dir)->s;
    }
    argv[n++] = file;
    argv[n] = NULL;
    int rc = child_run(argv, r->timeout_ms);
    free(argv);

    const jval *results = NULL, *runs = NULL;
    jval *found = rc >= 0 ? read_json(log) : NULL,
         *circuit = rc >= 0 && lean ? read_json(numbers) : NULL;
    remove(log);
    remove(numbers);
    remove(j_fmt("%s.part", log)->s); // a step that was stopped leaves its own
    if (found && (runs = j_get(found, "runs")) && runs->n) {
        results = j_get(runs->item[0], "results");
    }
    if (!results) {
        return NULL;
    }

    places p = {r,
                abs_path(file),
                abs_path(r->source_dir),
                abs_path(r->output_dir),
                dir_of(exe_dir()),
                j_object()};
    int failed = 0;
    for (size_t i = 0; i < results->n; i++) {
        failed |= is_error(results->item[i]) != 0;
    }
    jval *data = NULL;
    if ((rc != 0) == failed) {
        char *name = path_stem(file);
        data = j_put(j_object(), "succeeded", j_bool(!failed));
        j_put(data, "diagnostics", diagnostics(&p, results, r->language, omitted));
        int asked =
            r->processor * PROCESSOR | r->single_file * SINGLE | lean * LEAN | r->vhdl * VHDL;
        j_put(data, "files", failed ? j_array() : files(r->output_dir, name, asked));
        // a measure that failed leaves the log of Yosys, for who runs it by hand
        remove(j_fmt("%s/%s_area_sapho.log", r->output_dir, name)->s);
        remove(j_fmt("%s/%s_area_lean.log", r->output_dir, name)->s);
        if (r->processor) {
            j_put(data, "dedicated_circuit", failed || !circuit ? j_null() : circuit);
        }
        free(name);
    }
    free(p.source);
    free(p.source_dir);
    free(p.output_dir);
    free(p.install);
    return data;
}
