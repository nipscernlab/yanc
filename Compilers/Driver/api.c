// ----------------------------------------------------------------------------
// The API of yanc (see api.h) -----------------------------------------------
// ----------------------------------------------------------------------------
// One message in, one message out, whatever the bytes are: handle() checks the
// request in the order of section 5.2 of the standard and answers with the
// first problem. The manifest, the check of the parameters and list_apis all
// come from one table, apis[]: an API is added there (docs/ADDING_AN_API.md).
//
// Everything a caller reads is in English, whatever --lang says: the standard
// asks for it, and a caller decides by `status` and `reason`, not by the text.
// ----------------------------------------------------------------------------

#ifdef _WIN32
#define _CRT_RAND_S
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#endif

#include "api.h"
#include "json.h"
#include "api_build.h"
#include "../yanc_version.h"
#include "../common/xstr.h"
#include "../common/yanc_lang.h"

#define PROGRAM "yanc"
#define PROTOCOL "nips-cern/1"

// The limits, section 11. Scripts/check_api.py builds yanc with other values to
// test the deadlines and the size of an output.
#ifndef API_TIMEOUT_MS
#define API_TIMEOUT_MS 5000
#endif
#ifndef API_MAX_OUTPUT_BYTES
#define API_MAX_OUTPUT_BYTES 1048576
#endif
#ifndef API_BUILD_TIMEOUT_MS
#define API_BUILD_TIMEOUT_MS 60000
#endif
#ifndef API_CIRCUIT_TIMEOUT_MS // Yosys may measure two circuits
#define API_CIRCUIT_TIMEOUT_MS 300000
#endif
#define MAX_REQUEST_BYTES 1048576
#define MAX_NESTING_DEPTH 64
#define MAX_ID_STRING_BYTES 256
#define MAX_SAFE_INTEGER 9007199254740991LL

#define MAX_DETAILS 16
#define MAX_RECEIVED_BYTES 256
#define MAX_NAME_BYTES 128
#define MAX_TEXT_CHARS 1024

// ---- the statuses and the reasons, section 7 -------------------------------

typedef enum {
    INVALID_ARGUMENT,
    NOT_FOUND,
    ALREADY_EXISTS,
    FAILED_PRECONDITION,
    UNAUTHENTICATED,
    PERMISSION_DENIED,
    RESOURCE_EXHAUSTED,
    DEADLINE_EXCEEDED,
    UNAVAILABLE,
    UNIMPLEMENTED,
    INTERNAL,
    UNKNOWN,
    CANCELLED,
    ABORTED,
    OUT_OF_RANGE,
    DATA_LOSS,
    NSTATUSES
} status_id;

// the exit code of a status is 10 and its place here
static const struct {
    const char *name;
    int code;
    const char *codes;
} statuses[NSTATUSES] = {
    {"INVALID_ARGUMENT", -32602, "[-32700, -32600, -32602]"},
    {"NOT_FOUND", -32001, "[-32601, -32001]"},
    {"ALREADY_EXISTS", -32002, NULL},
    {"FAILED_PRECONDITION", -32003, NULL},
    {"UNAUTHENTICATED", -32004, NULL},
    {"PERMISSION_DENIED", -32005, NULL},
    {"RESOURCE_EXHAUSTED", -32006, NULL},
    {"DEADLINE_EXCEEDED", -32007, NULL},
    {"UNAVAILABLE", -32008, NULL},
    {"UNIMPLEMENTED", -32009, NULL},
    {"INTERNAL", -32603, NULL},
    {"UNKNOWN", -32010, NULL},
    {"CANCELLED", -32011, NULL},
    {"ABORTED", -32012, NULL},
    {"OUT_OF_RANGE", -32013, NULL},
    {"DATA_LOSS", -32014, NULL},
};

// every reason yanc can answer with, sorted; `code` when it is not its status's.
// docs/ERRORS.md says each one, and Scripts/check_api.py compares the two.
static const struct {
    const char *name;
    status_id status;
    int code;
} reasons[] = {
    {"API_NOT_FOUND", NOT_FOUND, 0},
    {"BATCH_NOT_SUPPORTED", UNIMPLEMENTED, 0},
    {"DUPLICATE_MEMBER", INVALID_ARGUMENT, -32600},
    {"IDEMPOTENCY_NOT_SUPPORTED", UNIMPLEMENTED, 0},
    {"INVALID_ID", INVALID_ARGUMENT, -32600},
    {"INVALID_JSONRPC_VERSION", INVALID_ARGUMENT, -32600},
    {"INVALID_METHOD_TYPE", INVALID_ARGUMENT, -32600},
    {"INVALID_TYPE", INVALID_ARGUMENT, 0},
    {"INVALID_UTF8", INVALID_ARGUMENT, -32700},
    {"INVALID_VALUE", INVALID_ARGUMENT, 0},
    {"METHOD_NOT_FOUND", NOT_FOUND, -32601},
    {"MISSING_FIELD", INVALID_ARGUMENT, 0},
    {"MISSING_METHOD", INVALID_ARGUMENT, -32600},
    {"NESTING_TOO_DEEP", RESOURCE_EXHAUSTED, 0},
    {"NOTIFICATION_NOT_ACCEPTED", INVALID_ARGUMENT, -32600},
    {"NOT_AN_OBJECT", INVALID_ARGUMENT, -32600},
    {"PANIC", INTERNAL, 0},
    {"PARAMS_NOT_OBJECT", INVALID_ARGUMENT, -32600},
    {"PARSE_ERROR", INVALID_ARGUMENT, -32700},
    {"PATH_NOT_FOUND", NOT_FOUND, 0},
    {"PATH_NOT_USABLE", FAILED_PRECONDITION, 0},
    {"REQUEST_TOO_LARGE", RESOURCE_EXHAUSTED, 0},
    {"RESPONSE_TOO_LARGE", RESOURCE_EXHAUSTED, 0},
    {"TIMEOUT", DEADLINE_EXCEEDED, 0},
    {"UNKNOWN_FIELD", INVALID_ARGUMENT, 0},
    {"UNKNOWN_MEMBER", INVALID_ARGUMENT, -32600},
};
#define NREASONS (sizeof reasons / sizeof reasons[0])

static size_t reason_of(const char *name) {
    size_t k = 0;
    while (k < NREASONS && strcmp(reasons[k].name, name)) {
        k++;
    }
    if (k == NREASONS) {
        fprintf(stderr, "yanc: the reason %s is not in the catalogue\n", name);
        exit(EXIT_FAILURE);
    }
    return k;
}

// ---- one call --------------------------------------------------------------

typedef struct api api;

typedef struct {
    char started[32];  // the time it began, as meta says it
    long long clock;   // the same on the clock that only goes forward, in us
    jval *id, *method; // as received; J_NULL while not known
    const api *of;     // the API the method names, once found
    char trace_id[33], span_id[17];
    jval *parent, *client; // for the call record
    jval *warnings;
    jval *error;   // the `error` of the response, once refused
    size_t reason; // and which reason it is
} call;

static long long now_us(void) {
#ifdef _WIN32
    LARGE_INTEGER t, per_s;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&per_s);
    return t.QuadPart / per_s.QuadPart * 1000000 +
           t.QuadPart % per_s.QuadPart * 1000000 / per_s.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
#endif
}

// RFC 3339 in UTC, six digits of a second
static void timestamp(char out[32]) {
    time_t s;
    int us;
    char day[24];
#ifdef _WIN32
    FILETIME f;
    GetSystemTimePreciseAsFileTime(&f); // 100 ns steps since 1601
    unsigned long long t =
        ((unsigned long long)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10 - 11644473600000000ULL;
    s = (time_t)(t / 1000000);
    us = (int)(t % 1000000);
#else
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    s = t.tv_sec;
    us = (int)(t.tv_nsec / 1000);
#endif
    strftime(day, sizeof day, "%Y-%m-%dT%H:%M:%S", gmtime(&s));
    snprintf(out, 32, "%s.%06dZ", day, us);
}

// n random bytes in hexadecimal, never all zeros
static void random_hex(char *out, int n) {
    unsigned char b[16];
    int any = 0;
    while (!any) {
#ifdef _WIN32
        for (int i = 0; i < n; i++) {
            unsigned r;
            if (rand_s(&r)) {
                r = (unsigned)now_us() * 2654435761u >> 24;
            }
            b[i] = (unsigned char)r;
        }
#else
        FILE *f = fopen("/dev/urandom", "rb");
        if (!f || fread(b, 1, (size_t)n, f) != (size_t)n) {
            for (int i = 0; i < n; i++) {
                b[i] = (unsigned char)((unsigned)now_us() * 2654435761u >> 24);
            }
        }
        if (f) {
            fclose(f);
        }
#endif
        for (int i = 0; i < n; i++) {
            any |= b[i];
            sprintf(out + 2 * i, "%02x", b[i]);
        }
    }
}

// ---- refusing a call -------------------------------------------------------

// one problem of a request: a detail of section 7.3 before it is written. They
// are kept this small because a request of 1 MiB has room for 100,000 of them,
// and an error reports 16.
typedef struct {
    jval *field;      // a JSON Pointer; NULL: not about one member
    jval *received;   // NULL: nothing was
    const char *type; // the received_type, when `received` does not say it
    const char *expected, *hint;
    jval *more; // an object: the members after the seven (NULL: none)
    size_t at;  // the order it was found in
} problem;

static problem *probs = NULL;
static size_t nprobs = 0, probs_cap = 0;

static problem *add_problem(jval *field, jval *received, const char *expected, const char *hint) {
    problem p = {field, received, NULL, expected, hint, NULL, nprobs};
    XGROW(probs, nprobs, probs_cap);
    probs[nprobs] = p;
    return &probs[nprobs++];
}

static int by_field(const void *x, const void *y) {
    const problem *a = x, *b = y;
    int c =
        a->field && b->field ? j_cmp(a->field, b->field) : (a->field != NULL) - (b->field != NULL);
    return c ? c : (a->at > b->at) - (a->at < b->at);
}

static void sort_problems(void) {
    if (nprobs > 1) {
        qsort(probs, nprobs, sizeof *probs, by_field);
    }
}

static const char *type_name(const jval *v) {
    static const char *const names[] = {"null",   "boolean", "boolean", "number",
                                        "string", "array",   "object"};
    return v ? names[v->type] : "absent";
}

// the first n bytes of a text, less those of a character that would be split
static jval *first_bytes(const jval *v, size_t n) {
    if (v->len <= n) {
        n = v->len;
    } else {
        while (n && ((unsigned char)v->s[n] & 0xC0) == 0x80) {
            n--;
        }
    }
    return j_strn(v->s, n);
}

// a name as a sentence quotes it
static const char *quoted(const jval *name) {
    jval *v = first_bytes(name, MAX_NAME_BYTES);
    for (size_t i = 0; i < v->len; i++) {
        if ((unsigned char)v->s[i] < 0x20) {
            v->s[i] = '?';
        }
    }
    return v->s;
}

static jval *cut(jval *v) {
    size_t i = 0, chars = 0;
    for (; i < v->len; i++) {
        if (((unsigned char)v->s[i] & 0xC0) != 0x80 && ++chars > MAX_TEXT_CHARS) {
            break;
        }
    }
    return i == v->len ? v : j_fmt("%.*s...(cut)", (int)i, v->s);
}

// 1e999 is JSON, but not a number most readers can hold
static int all_finite(const jval *v) {
    if (v->type == J_NUMBER) {
        return isfinite(strtod(v->s, NULL)) != 0;
    }
    for (size_t i = 0; i < v->n; i++) {
        if (!all_finite(v->item[i])) {
            return 0;
        }
    }
    return 1;
}

static jval *write_detail(const problem *p, const char *location, const char *docs) {
    jval *shown = j_null();
    if (p->received) {
        size_t n;
        free(json_text(p->received, &n));
        if (n <= MAX_RECEIVED_BYTES && all_finite(p->received)) {
            shown = p->received;
        }
    }
    jval *d = j_object();
    j_put(d, "field", p->field ? p->field : j_null());
    j_put(d, "location", j_str(location));
    j_put(d, "expected", cut(j_str(p->expected)));
    j_put(d, "received", shown);
    j_put(d, "received_type", j_str(p->type ? p->type : type_name(p->received)));
    j_put(d, "hint", cut(j_str(p->hint)));
    j_put(d, "docs", j_str(docs));
    for (size_t i = 0; p->more && i < p->more->n; i++) {
        j_put(d, p->more->name[i]->s, p->more->item[i]);
    }
    return d;
}

// ends the call with an error, whose details are the problems added so far.
// Returns 0, what every step below returns when it refuses.
static int refuse(call *c, const char *reason, const char *location, jval *message) {
    c->reason = reason_of(reason);
    status_id status = reasons[c->reason].status;
    char docs[64] = "docs/ERRORS.md#";
    size_t k = strlen(docs), shown = nprobs > MAX_DETAILS ? MAX_DETAILS - 1 : nprobs;
    for (const char *s = statuses[status].name; *s; s++) {
        docs[k++] = (char)(*s == '_' ? '_' : *s - 'A' + 'a');
    }
    docs[k] = 0;

    jval *details = j_array(), *data = j_object();
    sort_problems();
    for (size_t i = 0; i < shown; i++) {
        j_add(details, write_detail(&probs[i], location, docs));
    }
    if (shown < nprobs) {
        long long left = (long long)(nprobs - shown);
        problem last = {NULL,
                        NULL,
                        NULL,
                        "at most 15 problems in one error",
                        j_fmt("Correct these first: %lld more problems were left out.", left)->s,
                        j_put(j_object(), "omitted", j_int(left)),
                        0};
        j_add(details, write_detail(&last, location, docs));
    }
    j_put(data, "status", j_str(statuses[status].name));
    j_put(data, "reason", j_str(reason));
    j_put(data, "details", details); // `meta` comes last, when the response is written
    c->error = j_object();
    j_put(c->error, "code",
          j_int(reasons[c->reason].code ? reasons[c->reason].code : statuses[status].code));
    j_put(c->error, "message", cut(message));
    j_put(c->error, "data", data);
    return 0;
}

// the same for the usual case, one problem
static int refuse_one(call *c, const char *reason, const char *location, jval *field,
                      jval *received, const char *expected, const char *hint, jval *message) {
    add_problem(field, received, expected, hint);
    return refuse(c, reason, location, message);
}

// "/a/b", with ~ and / escaped (RFC 6901)
static jval *pointer(const char *under, const jval *name) {
    char *t = xmalloc(strlen(under) + 2 * name->len + 2), *o = t + sprintf(t, "%s/", under);
    for (size_t i = 0; i < name->len; i++) {
        if (name->s[i] == '~' || name->s[i] == '/') {
            *o++ = '~';
            *o++ = name->s[i] == '~' ? '0' : '1';
        } else {
            *o++ = name->s[i];
        }
    }
    jval *v = j_strn(t, (size_t)(o - t));
    free(t);
    return v;
}

// the first three problems by the last part of their fields: "`a`, `b`"
static const char *first_fields(void) {
    jval *t = j_str("");
    sort_problems();
    for (size_t i = 0; i < nprobs && i < 3; i++) {
        const jval *f = probs[i].field;
        size_t k = f->len;
        while (k && f->s[k - 1] != '/') {
            k--;
        }
        t = j_fmt("%s%s`%s`", t->s, i ? ", " : "", quoted(j_strn(f->s + k, f->len - k)));
    }
    return t->s;
}

// ---- the APIs --------------------------------------------------------------

// rules: what else its schema says, ' for ". check_rules knows the keywords
// used here, and Scripts/check_api.py holds the two together
typedef struct {
    const char *name, *type, *description;
    int required;
    const char *rules;
} param;

struct api {
    const char *name, *version, *summary, *description;
    const param *params;
    size_t nparams;
    const char *result;        // JSON Schema 2020-12, ' for "
    const char *const *errors; // the reasons its own code may give, NULL at the end
    const char *side_effects;  // a JSON array, ' for "
    int idempotent;
    const char *stability, *since;
    long timeout_ms, max_output_bytes;
    jval *(*run)(call *c, const jval *arguments); // the data, or NULL after refuse()
    jval *(*examples)(void);
};

static jval *run_build(call *c, const jval *arguments);
static jval *run_describe(call *c, const jval *arguments);
static jval *run_list_apis(call *c, const jval *arguments);
static jval *run_manifest(call *c, const jval *arguments);
static jval *examples_of_build(void), *examples_of_compile(void);
static jval *examples_of_describe(void), *examples_of_list_apis(void), *examples_of_manifest(void);

static const param describe_params[] = {{"api", "string", "the name of an API", 1, NULL}};
static const char *const describe_errors[] = {"API_NOT_FOUND", NULL}, *const no_errors[] = {NULL};

// the two patterns a path may have, and that check_rules knows
#define ABSOLUTE_PATH "^(/|[A-Za-z]:[/\\\\\\\\]|\\\\\\\\\\\\\\\\)[^\\\\u0000]*$"
#define ANY_PATH "^[^\\\\u0000]*$"

// (the five first are the ones of both)
static const param build_params[] = {
    {"source_dir", "string",
     "the absolute path of the folder a relative path in `file` and `include_dirs` starts from", 1,
     "{'maxLength': 4096, 'pattern': '" ABSOLUTE_PATH "'}"},
    {"file", "string",
     "the path of the source, .cmm (C\u00b1) or .cpp (C++), absolute or relative to `source_dir`",
     1, "{'minLength': 1, 'maxLength': 4096, 'pattern': '" ANY_PATH "'}"},
    {"output_dir", "string", "the absolute path of a folder that exists, for the files written", 1,
     "{'maxLength': 4096, 'pattern': '" ABSOLUTE_PATH "'}"},
    {"language", "string", "the language of the diagnostics, `en` or `pt`", 0,
     "{'enum': ['en', 'pt'], 'default': 'en'}"},
    {"include_dirs", "array",
     "for C++, the folders where #include also looks, each absolute or relative to `source_dir`", 0,
     "{'maxItems': 64, 'items': {'type': 'string', 'minLength': 1, 'maxLength': 4096, 'pattern': "
     "'" ANY_PATH "'}}"},
    {"clock_mhz", "integer", "the clock of the testbench, in MHz", 0,
     "{'minimum': 1, 'maximum': 100000, 'default': 100}"},
    {"cycles", "integer", "how many clocks the testbench simulates", 0,
     "{'minimum': 1, 'maximum': 2000000000, 'default': 10000}"},
    {"single_file", "boolean",
     "whether to write the processor in one Verilog file too, which needs no other", 0,
     "{'default': false}"},
    {"dedicated_circuit", "string",
     "the circuit that does the program with no processor: `none`, the fastest (`speed`) or the "
     "smallest (`size`)",
     0, "{'enum': ['none', 'speed', 'size'], 'default': 'none'}"},
    {"vhdl", "boolean",
     "whether to write in VHDL too the single file and the dedicated circuit, whichever the call "
     "asks for",
     0, "{'default': false}"},
    {"measure", "boolean",
     "whether to count with Yosys, when it is on the PATH, the logic of the processor and of the "
     "dedicated circuit, which may take minutes",
     0, "{'default': false}"},
};
static const char *const build_errors[] = {"INVALID_VALUE", "PATH_NOT_USABLE", "PATH_NOT_FOUND",
                                           NULL};
#define BUILD_RESULT(kinds, more, names)                                                           \
    "{'type': 'object', 'properties': {'succeeded': {'type': 'boolean'},"                          \
    " 'diagnostics': {'type': 'object', 'description': 'A SARIF 2.1.0 log with one run.', "        \
    "'required': ['version', 'runs']},"                                                            \
    " 'files': {'type': 'array', 'items': {'type': 'object', 'properties': {'path': {'type': "     \
    "'string'},"                                                                                   \
    " 'base': {'type': ['string', 'null']}, 'kind': {'enum': [" kinds "]}},"                       \
    " 'required': ['path', 'base', 'kind'], 'additionalProperties': false}}" more "},"             \
    " 'required': ['succeeded', 'diagnostics', 'files'" names "], 'additionalProperties': false}"
// what Yosys counts of one side, null when it did not
#define LOGIC_COUNTS(names, members)                                                               \
    "{'type': 'object', 'properties': {" members                                                   \
    " 'luts': {'type': ['integer', 'null']}, 'flip_flops': {'type': ['integer', 'null']},"         \
    " 'memory_blocks': {'type': ['integer', 'null']}, 'multipliers': {'type': ['integer', "        \
    "'null']}},"                                                                                   \
    " 'required': [" names                                                                         \
    ", 'luts', 'flip_flops', 'memory_blocks', 'multipliers'], 'additionalProperties': false}"
#define CIRCUIT_RESULT                                                                             \
    ", 'dedicated_circuit': {'type': ['object', 'null'], 'description': 'The dedicated circuit "   \
    "beside the processor; null when it was not asked for or not made.',"                          \
    " 'properties': {'verdict': {'enum': ['worth_it', 'little_to_gain', 'area_for_speed', "        \
    "'not_worth_it', 'likely_smaller', 'likely_larger'],"                                          \
    " 'description': 'The last two are guesses, when nothing was measured.'},"                     \
    " 'measured': {'type': 'boolean'}, 'speedup': {'type': 'number', 'description': 'How many "    \
    "times fewer clocks, an estimate: a loop counts as 10 turns.'},"                               \
    " 'waits_for_input': {'type': 'boolean', 'description': 'A loop waits for data, so the "       \
    "speedup may not be seen.'},"                                                                  \
    " 'clocks_per_step': {'type': 'integer'},"                                                     \
    " 'processor': " LOGIC_COUNTS("'instructions', 'data_words'",                                  \
                                  "'instructions': {'type': 'integer'}, 'data_words': {'type': "   \
                                  "'integer'},") ","                                               \
                                                 " 'circuit': " LOGIC_COUNTS(                      \
                                                     "'states', 'register_bits', 'memories', "     \
                                                     "'memory_bits', 'operations'",                \
                                                     "'states': {'type': 'integer'}, "             \
                                                     "'register_bits': {'type': 'integer'}, "      \
                                                     "'memories': {'type': 'integer'},"            \
                                                     " 'memory_bits': {'type': 'integer'}, "       \
                                                     "'operations': {'type': 'integer'},") "},"    \
                                                                                           " '"    \
                                                                                           "requi" \
                                                                                           "red':" \
                                                                                           " ['"   \
                                                                                           "verdi" \
                                                                                           "ct', " \
                                                                                           "'meas" \
                                                                                           "ured'" \
                                                                                           ", "    \
                                                                                           "'spee" \
                                                                                           "dup'," \
                                                                                           " '"    \
                                                                                           "waits" \
                                                                                           "_for_" \
                                                                                           "input" \
                                                                                           "', "   \
                                                                                           "'cloc" \
                                                                                           "ks_"   \
                                                                                           "per_"  \
                                                                                           "step'" \
                                                                                           ", "    \
                                                                                           "'proc" \
                                                                                           "essor" \
                                                                                           "', "   \
                                                                                           "'circ" \
                                                                                           "uit']" \
                                                                                           ", "    \
                                                                                           "'addi" \
                                                                                           "tiona" \
                                                                                           "lProp" \
                                                                                           "ertie" \
                                                                                           "s': "  \
                                                                                           "false" \
                                                                                           "}"
#define WHAT_IS_LEFT                                                                               \
    "A source with an error is a result, with `succeeded` false, the errors in `diagnostics` and " \
    "no file in `files`. "                                                                         \
    "The files of an earlier call in `output_dir` are written over, and after an error response "  \
    "or with `succeeded` "                                                                         \
    "false what is in the folder is not to be used. Two programs need two folders: some files do " \
    "not have the name of the program."

// sorted by name
static const api apis[] = {
    {"sapho.build_processor", "0.1.0", "Compiles a C\u00b1 or C++ source to a SAPHO processor",
     "Compiles the source, assembles it and writes in `output_dir` the assembly, the Verilog of "
     "the processor sized for the "
     "program, its two memories, a testbench and the tables a waveform viewer uses. It does not "
     "simulate, and the Verilog "
     "needs the files of SAPHO that come with yanc, unless `single_file` asks for it in one. With "
     "`dedicated_circuit` it "
     "also writes a circuit that gives the same outputs with no processor, and says how the two "
     "compare. A program that "
     "has no such circuit, as one with an interrupt, then ends with `succeeded` "
     "false. " WHAT_IS_LEFT,
     build_params, 11, BUILD_RESULT(PROCESSOR_KINDS, CIRCUIT_RESULT, ", 'dedicated_circuit'"),
     build_errors, "['reads_filesystem', 'writes_filesystem', 'spawns_process']", 1, "experimental",
     "10.1", API_CIRCUIT_TIMEOUT_MS, API_MAX_OUTPUT_BYTES, run_build, examples_of_build},
    {"sapho.compile_source", "0.1.0", "Compiles a C\u00b1 or C++ source to SAPHO assembly",
     "Compiles the source and writes in `output_dir` the assembly and the tables that tie each "
     "instruction to its line. It is "
     "the quick way to the errors and warnings of a program. For the processor, call "
     "sapho.build_processor, which does "
     "this step too. " WHAT_IS_LEFT,
     build_params, 5, BUILD_RESULT(ASSEMBLY_KINDS, "", ""), build_errors,
     "['reads_filesystem', 'writes_filesystem', 'spawns_process']", 1, "experimental", "10.1",
     API_BUILD_TIMEOUT_MS, API_MAX_OUTPUT_BYTES, run_build, examples_of_compile},
    {PROGRAM ".describe", "1.0.0", "Returns the manifest entry of one API",
     "Returns the entry of the API named `api` exactly as the manifest holds it: its schemas, "
     "errors, side effects, "
     "limits and examples. It does not call the API. An unknown name gives NOT_FOUND with the "
     "closest registered names.",
     describe_params, 1, "{'$ref': '#/$defs/ApiEntry'}", describe_errors, "['none']", 1, "stable",
     "10.1", API_TIMEOUT_MS, API_MAX_OUTPUT_BYTES, run_describe, examples_of_describe},
    {PROGRAM ".list_apis", "1.0.0", "Lists every API with its version, summary and stability",
     "Returns the short list a caller reads first to find the API it needs. It reads nothing but "
     "the program itself. "
     "For the parameters, the output and the errors of one API, call " PROGRAM
     ".describe with its name.",
     NULL, 0,
     "{'type': 'object', 'properties': {'apis': {'type': 'array', 'items': {'$ref': "
     "'#/$defs/ApiSummary'}}}, "
     "'required': ['apis'], 'additionalProperties': false}",
     no_errors, "['none']", 1, "stable", "10.1", API_TIMEOUT_MS, API_MAX_OUTPUT_BYTES,
     run_list_apis, examples_of_list_apis},
    {PROGRAM ".manifest", "1.0.0", "Returns the whole manifest of the program",
     "Returns everything a caller needs in one object: the protocol, the capabilities, the limits, "
     "the errors and every "
     "API with its schemas. It is large. To find one API, call " PROGRAM
     ".list_apis and then " PROGRAM ".describe.",
     NULL, 0, "{'type': 'object', 'description': 'The manifest, section 10 of the standard.'}",
     no_errors, "['none']", 1, "stable", "10.1", API_TIMEOUT_MS, API_MAX_OUTPUT_BYTES, run_manifest,
     examples_of_manifest},
};
#define NAPIS (sizeof apis / sizeof apis[0])

// the schemas more than one API uses
static const char DEFS[] =
    "{'ApiEntry': {'type': 'object', 'description': 'One API as the manifest holds it, section 10 "
    "of the standard.',"
    " 'properties': {'name': {'type': 'string'}, 'version': {'type': 'string'}, 'summary': "
    "{'type': 'string'},"
    " 'description': {'type': 'string'}, 'params': {'type': 'object'}, 'result': {'type': "
    "'object'},"
    " 'errors': {'type': 'array', 'items': {'type': 'object'}}, 'side_effects': {'type': 'array', "
    "'items': {'type': 'string'}},"
    " 'idempotent': {'type': 'boolean'}, 'stability': {'enum': ['experimental', 'stable', "
    "'deprecated']},"
    " 'deprecation': {'type': ['object', 'null']}, 'since': {'type': 'string'}, 'timeout_ms': "
    "{'type': 'integer'},"
    " 'max_output_bytes': {'type': 'integer'}, 'examples': {'type': 'array', 'items': {'type': "
    "'object'}}},"
    " 'required': ['name', 'version', 'summary', 'description', 'params', 'result', 'errors', "
    "'side_effects', 'idempotent',"
    " 'stability', 'deprecation', 'since', 'timeout_ms', 'max_output_bytes', 'examples']},"
    " 'ApiSummary': {'type': 'object', 'properties': {'name': {'type': 'string'}, 'version': "
    "{'type': 'string'},"
    " 'summary': {'type': 'string'}, 'stability': {'enum': ['experimental', 'stable', "
    "'deprecated']}},"
    " 'required': ['name', 'version', 'summary', 'stability'], 'additionalProperties': false}}";

static const api *api_named(const jval *name) {
    for (size_t i = 0; i < NAPIS; i++) {
        if (j_is(name, apis[i].name)) {
            return &apis[i];
        }
    }
    return NULL;
}

// the code points of a text of at most MAX_NAME_BYTES
static size_t code_points(const char *s, size_t n, unsigned *out) {
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char b = (unsigned char)s[i];
        if ((b & 0xC0) != 0x80) {
            out[k++] = b;
        } else if (k) {
            out[k - 1] = out[k - 1] << 8 | b; // told apart, which is all distance() needs
        }
    }
    return k;
}

// the Levenshtein distance
static size_t distance(const jval *a, const char *b) {
    unsigned x[MAX_NAME_BYTES], y[MAX_NAME_BYTES];
    size_t row[MAX_NAME_BYTES + 1], n = code_points(a->s, a->len, x),
                                    m = code_points(b, strlen(b), y);
    for (size_t j = 0; j <= m; j++) {
        row[j] = j;
    }
    for (size_t i = 1; i <= n; i++) {
        size_t diagonal = row[0];
        row[0] = i;
        for (size_t j = 1; j <= m; j++) {
            size_t best = diagonal + (x[i - 1] != y[j - 1]);
            if (row[j] + 1 < best) {
                best = row[j] + 1;
            }
            if (row[j - 1] + 1 < best) {
                best = row[j - 1] + 1;
            }
            diagonal = row[j];
            row[j] = best;
        }
    }
    return row[m];
}

// at most three names within a distance of 3, the nearest first
static jval *suggestions(const jval *name) {
    jval *closest = j_array();
    if (name->len > MAX_NAME_BYTES) {
        return closest;
    }
    for (size_t gap = 0; gap <= 3; gap++) {
        for (size_t i = 0; i < NAPIS && closest->n < 3; i++) {
            if (distance(name, apis[i].name) == gap) {
                j_add(closest, j_str(apis[i].name));
            }
        }
    }
    return closest;
}

// ---- the manifest, section 10 ----------------------------------------------

static jval *summary_of(const api *a) {
    jval *o = j_object();
    j_put(o, "name", j_str(a->name));
    j_put(o, "version", j_str(a->version));
    j_put(o, "summary", j_str(a->summary));
    return j_put(o, "stability", j_str(a->stability));
}

static jval *listed(void) {
    jval *list = j_array();
    for (size_t i = 0; i < NAPIS; i++) {
        j_add(list, summary_of(&apis[i]));
    }
    return j_put(j_object(), "apis", list);
}

static jval *schema_of_params(const api *a) {
    jval *schema = j_object(), *props = j_object(), *required = j_array();
    for (size_t i = 0; i < a->nparams; i++) {
        const param *p = &a->params[i];
        jval *one =
            j_put(j_put(j_object(), "type", j_str(p->type)), "description", j_str(p->description));
        const jval *rules = p->rules ? j_lit(p->rules) : NULL;
        for (size_t k = 0; rules && k < rules->n; k++) {
            j_put(one, rules->name[k]->s, rules->item[k]);
        }
        j_put(props, p->name, one);
        if (p->required) {
            j_add(required, j_str(p->name));
        }
    }
    j_put(schema, "type", j_str("object"));
    j_put(schema, "properties", props);
    if (required->n) {
        j_put(schema, "required", required);
    }
    return j_put(schema, "additionalProperties", j_bool(0));
}

static jval *reason_pair(size_t r, int status_first) {
    jval *o = j_object(), *reason = j_str(reasons[r].name),
         *status = j_str(statuses[reasons[r].status].name);
    if (status_first) {
        return j_put(j_put(o, "status", status), "reason", reason);
    }
    return j_put(j_put(o, "reason", reason), "status", status);
}

static jval *entry(const api *a, jval *examples) {
    jval *o = j_object(), *errors = j_array();
    for (const char *const *e = a->errors; *e; e++) {
        j_add(errors, reason_pair(reason_of(*e), 1));
    }
    j_put(o, "name", j_str(a->name));
    j_put(o, "version", j_str(a->version));
    j_put(o, "summary", j_str(a->summary));
    j_put(o, "description", j_str(a->description));
    j_put(o, "params", schema_of_params(a));
    j_put(o, "result", j_lit(a->result));
    j_put(o, "errors", errors);
    j_put(o, "side_effects", j_lit(a->side_effects));
    j_put(o, "idempotent", j_bool(a->idempotent));
    j_put(o, "stability", j_str(a->stability));
    j_put(o, "deprecation", j_null());
    j_put(o, "since", j_str(a->since));
    j_put(o, "timeout_ms", j_int(a->timeout_ms));
    j_put(o, "max_output_bytes", j_int(a->max_output_bytes));
    return j_put(o, "examples", examples);
}

// the manifest, with no schema and no API yet
static jval *top_of_manifest(void) {
    jval *m = j_object(), *can = j_object(), *limits = j_object(), *errors = j_object(),
         *list = j_array(), *whys = j_array();
    j_put(limits, "max_request_bytes", j_int(MAX_REQUEST_BYTES));
    j_put(limits, "max_nesting_depth", j_int(MAX_NESTING_DEPTH));
    j_put(limits, "max_id_string_bytes", j_int(MAX_ID_STRING_BYTES));
    j_put(limits, "default_max_output_bytes", j_int(API_MAX_OUTPUT_BYTES));
    j_put(limits, "default_timeout_ms", j_int(API_TIMEOUT_MS));
    j_put(can, "notifications", j_bool(0));
    j_put(can, "batch", j_bool(0));
    j_put(can, "cancellation", j_lit("{'accepted': false, 'method': null}"));
    j_put(can, "idempotency", j_lit("{'accepted': false, 'retention_s': null}"));
    j_put(can, "transports", j_lit("['stdio']"));
    j_put(can, "limits", limits);
    for (int i = 0; i < NSTATUSES; i++) {
        jval *o = j_put(j_object(), "status", j_str(statuses[i].name));
        j_put(o, "codes",
              statuses[i].codes ? j_lit(statuses[i].codes)
                                : j_add(j_array(), j_int(statuses[i].code)));
        j_add(list, j_put(o, "exit_code", j_int(10 + i)));
    }
    for (size_t i = 0; i < NREASONS; i++) {
        j_add(whys, reason_pair(i, 0));
    }
    j_put(errors, "statuses", list);
    j_put(errors, "reasons", whys);
    j_put(errors, "warnings",
          j_lit("['DIAGNOSTICS_OMITTED', 'TRACEPARENT_IGNORED', 'TRACESTATE_IGNORED']"));
    j_put(m, "$schema", j_str("https://json-schema.org/draft/2020-12/schema"));
    j_put(m, "schema_version", j_str("1.0.0"));
    j_put(m, "protocol", j_str(PROTOCOL));
    j_put(m, "program", j_str(PROGRAM));
    j_put(m, "program_version", j_str(YANC_VERSION));
    j_put(m, "capabilities", can);
    return j_put(m, "errors", errors);
}

static jval *manifest(void) {
    jval *m = top_of_manifest(), *list = j_array();
    for (size_t i = 0; i < NAPIS; i++) {
        j_add(list, entry(&apis[i], apis[i].examples()));
    }
    j_put(m, "$defs", j_lit(DEFS));
    return j_put(m, "apis", list);
}

// ---- what each API does, and its examples ----------------------------------

static jval *example(const char *description, const char *params, const char *what, jval *outcome,
                     const char *vary) {
    jval *o = j_put(j_object(), "description", j_str(description));
    j_put(o, "params", j_lit(params));
    j_put(o, what, outcome);
    return j_put(o, "vary", j_lit(vary));
}

static jval *run_list_apis(call *c, const jval *arguments) {
    (void)c;
    (void)arguments;
    return listed();
}

static jval *examples_of_list_apis(void) {
    return j_add(j_array(), example("Every API of the program.", "{}", "result", listed(), "[]"));
}

static jval *run_describe(call *c, const jval *arguments) {
    jval *name = j_get(arguments, "api"), *closest;
    const api *a = api_named(name);
    if (a) {
        return entry(a, a->examples());
    }
    closest = suggestions(name);
    const char *hint = closest->n ? j_fmt("Ask for `%s`.", closest->item[0]->s)->s
                                  : "Call `" PROGRAM ".list_apis` for the names.";
    add_problem(j_str("/api"), first_bytes(name, MAX_NAME_BYTES), "the name of a registered API",
                hint)
        ->more = j_put(j_object(), "suggestions", closest);
    refuse(c, "API_NOT_FOUND", "params", j_fmt("No API is named `%s`. %s", quoted(name), hint));
    return NULL;
}

static jval *examples_of_describe(void) {
    const api *a = api_named(j_str(PROGRAM ".list_apis"));
    jval *list = j_add(j_array(), example("The entry of " PROGRAM
                                          ".list_apis. Its examples are left out here.",
                                          "{'api': '" PROGRAM ".list_apis'}", "result",
                                          entry(a, j_array()), "['/examples']"));
    return j_add(list, example("A name that no API has.", "{'api': '" PROGRAM ".list_api'}",
                               "error", reason_pair(reason_of("API_NOT_FOUND"), 1), "[]"));
}

static jval *run_manifest(call *c, const jval *arguments) {
    (void)c;
    (void)arguments;
    return manifest();
}

static jval *examples_of_manifest(void) {
    jval *m = j_put(j_put(top_of_manifest(), "$defs", j_object()), "apis", j_array());
    return j_add(j_array(),
                 example("The manifest. The shared schemas and the APIs are left out here.", "{}",
                         "result", m, "['/$defs', '/apis']"));
}

// a member that is not there, or its text
static const char *text_or(const jval *v, const char *other) {
    return v ? v->s : other;
}

// a whole number, however it was written (100, 1e2), as the command line takes it
static const char *whole(const jval *v) {
    return v ? j_int((long long)strtod(v->s, NULL))->s : NULL;
}

static int yes(const jval *v) {
    return v && v->type == J_TRUE;
}

static void warn_call(call *c, const char *reason, const char *message);

static jval *run_build(call *c, const jval *arguments) {
    build_request r = {text_or(j_get(arguments, "source_dir"), ""),
                       text_or(j_get(arguments, "file"), ""),
                       text_or(j_get(arguments, "output_dir"), ""),
                       text_or(j_get(arguments, "language"), "en"),
                       j_get(arguments, "include_dirs"),
                       !strcmp(c->of->name, "sapho.build_processor"),
                       whole(j_get(arguments, "clock_mhz")),
                       whole(j_get(arguments, "cycles")),
                       text_or(j_get(arguments, "dedicated_circuit"), "none"),
                       yes(j_get(arguments, "single_file")),
                       yes(j_get(arguments, "vhdl")),
                       yes(j_get(arguments, "measure")),
                       c->of->timeout_ms};
    build_refusal no;
    long long omitted;
    jval *data = build(&r, &no, &omitted);
    if (no.reason) {
        refuse_one(c, no.reason, "params", pointer("", j_str(no.param)), no.received, no.expected,
                   j_fmt("Send in `%s` %s.", no.param, no.expected)->s, no.message);
        return NULL;
    }
    if (data && omitted) {
        warn_call(c, "DIAGNOSTICS_OMITTED",
                  j_fmt("%lld diagnostics were left out: a result holds at most %d.", omitted,
                        MAX_DIAGNOSTICS)
                      ->s);
    }
    return data;
}

// an example that needs a file of the caller: only its form is checked
static jval *elsewhere(jval *one) {
    return j_put(one, "runs_in_ci", j_bool(0));
}

static jval *log_example(const char *results, int based) {
    jval *run = j_put(
        j_object(), "tool",
        j_put(j_object(), "driver",
              j_put(j_put(j_object(), "name", j_str(PROGRAM)), "version", j_str(YANC_VERSION))));
    j_put(run, "language", j_str("en"));
    if (based) {
        j_put(
            run, "originalUriBaseIds",
            j_lit("{'source_dir': {'description': {'text': 'The folder sent in `source_dir`.'}}}"));
    }
    j_put(run, "results", j_lit(results));
    return j_put(j_put(j_object(), "version", j_str("2.1.0")), "runs", j_add(j_array(), run));
}

static jval *built(int succeeded, jval *log, const char *files) {
    return j_put(j_put(j_put(j_object(), "succeeded", j_bool(succeeded)), "diagnostics", log),
                 "files", j_lit(files));
}

#define ASSEMBLY_FILES                                                                             \
    "{'path': 'gain.asm', 'base': 'output_dir', 'kind': 'assembly'}, {'path': 'prog_log.txt', "    \
    "'base': 'output_dir', 'kind': 'variable_table'}, "                                            \
    "{'path': 'pc_gain_mem.txt', 'base': 'output_dir', 'kind': 'line_table'}, {'path': "           \
    "'src_lines.txt', 'base': 'output_dir', 'kind': 'source_text'}"
#define NOT_A_SOURCE                                                                               \
    example(                                                                                       \
        "A file that is neither C\u00b1 nor C++.",                                                 \
        "{'source_dir': '/home/ana/gain', 'file': 'gain.txt', 'output_dir': '/home/ana/build'}",   \
        "error", reason_pair(reason_of("INVALID_VALUE"), 1), "[]")

static jval *examples_of_compile(void) {
    jval *list = j_add(
        j_array(),
        elsewhere(example(
            "A program that compiles.",
            "{'source_dir': '/home/ana/gain', 'file': 'gain.cmm', 'output_dir': '/home/ana/build'}",
            "result", built(1, log_example("[]", 0), "[" ASSEMBLY_FILES "]"), "[]")));
    j_add(list, elsewhere(example(
                    "A program with an error: the call succeeds, and `succeeded` is false.",
                    "{'source_dir': '/home/ana/gain', 'file': 'broken.cpp', 'output_dir': "
                    "'/home/ana/build'}",
                    "result",
                    built(0,
                          log_example("[{'level': 'error', 'message': {'text': 'undefined `foo`'}, "
                                      "'locations': [{'physicalLocation': "
                                      "{'artifactLocation': {'uri': 'broken.cpp', 'uriBaseId': "
                                      "'source_dir'}, 'region': {'startLine': 3}}}]}]",
                                      1),
                          "[]"),
                    "[]")));
    return j_add(list, NOT_A_SOURCE);
}

// what every processor has
#define PROCESSOR_FILES                                                                            \
    ASSEMBLY_FILES                                                                                 \
    ", {'path': 'app_log.txt', 'base': 'output_dir', 'kind': 'label_table'}, "                     \
    "{'path': 'gain_data.mif', 'base': 'output_dir', 'kind': 'data_memory'}, {'path': "            \
    "'gain_inst.mif', 'base': 'output_dir', 'kind': 'instruction_memory'}, "                       \
    "{'path': 'data_map.txt', 'base': 'output_dir', 'kind': 'array_table'}, {'path': "             \
    "'gain.sv', 'base': 'output_dir', 'kind': 'processor'}, "                                      \
    "{'path': 'gain_tb.sv', 'base': 'output_dir', 'kind': 'testbench'}, {'path': "                 \
    "'trad_opcode.txt', 'base': 'output_dir', 'kind': 'instruction_table'}"

static jval *examples_of_build(void) {
    jval *list = j_add(
        j_array(), elsewhere(example("A program and its processor.",
                                     "{'source_dir': '/home/ana/gain', 'file': 'gain.cmm', "
                                     "'output_dir': '/home/ana/build', 'clock_mhz': 50}",
                                     "result",
                                     j_put(built(1, log_example("[]", 0), "[" PROCESSOR_FILES "]"),
                                           "dedicated_circuit", j_null()),
                                     "[]")));
    j_add(
        list,
        elsewhere(example(
            "The processor and the smallest dedicated circuit, measured with Yosys.",
            "{'source_dir': '/home/ana/gain', 'file': 'gain.cmm', 'output_dir': '/home/ana/build', "
            "'dedicated_circuit': 'size', 'measure': true}",
            "result",
            j_put(
                built(1, log_example("[]", 0),
                      "[" PROCESSOR_FILES ", {'path': 'gain_lean.sv', 'base': 'output_dir', "
                                          "'kind': 'dedicated_circuit'}, "
                      "{'path': 'gain_lean_tb.sv', 'base': 'output_dir', 'kind': "
                      "'dedicated_circuit_testbench'}]"),
                "dedicated_circuit",
                j_lit("{'verdict': 'worth_it', 'measured': true, 'speedup': 2.0, "
                      "'waits_for_input': true, 'clocks_per_step': 1, "
                      "'processor': {'instructions': 6, 'data_words': 2, 'luts': 142, "
                      "'flip_flops': 70, 'memory_blocks': 2, 'multipliers': 3}, "
                      "'circuit': {'states': 3, 'register_bits': 32, 'memories': 0, 'memory_bits': "
                      "0, 'operations': 1, 'luts': 36, 'flip_flops': 67, "
                      "'memory_blocks': 0, 'multipliers': 2}}")),
            "[]")));
    return j_add(list, NOT_A_SOURCE);
}

// ---- reading the message, steps 2 to 7 of section 5.2 ----------------------

static int name_order(const void *x, const void *y) {
    return j_cmp(*(jval *const *)x, *(jval *const *)y);
}

// the names repeated in an object of v, at any depth, in `into`
static void repeated(const jval *v, jval *into) {
    if (v->type != J_ARRAY && v->type != J_OBJECT) {
        return;
    }
    if (v->type == J_OBJECT && v->n > 1) {
        jval **names = xmalloc(v->n * sizeof *names);
        memcpy(names, v->name, v->n * sizeof *names);
        qsort(names, v->n, sizeof *names, name_order);
        for (size_t i = 1; i < v->n; i++) {
            if (!j_cmp(names[i], names[i - 1]) && (i == 1 || j_cmp(names[i], names[i - 2]))) {
                j_add(into, names[i]);
            }
        }
        free(names);
    }
    for (size_t i = 0; i < v->n; i++) {
        repeated(v->item[i], into);
    }
}

// a problem of the raw bytes
static int refuse_bytes(call *c, const char *reason, const char *expected, const char *hint,
                        long long limit, jval *message) {
    problem *p = add_problem(NULL, NULL, expected, hint);
    p->type = "bytes";
    if (limit) {
        p->more = j_put(j_object(), "limit", j_int(limit));
    }
    return refuse(c, reason, "message", message);
}

static int read_message(call *c, const char *raw, size_t n, int overflow, jval **out) {
    size_t bad;
    if (overflow || n > MAX_REQUEST_BYTES) {
        return refuse_bytes(
            c, "REQUEST_TOO_LARGE", j_fmt("at most %d bytes", MAX_REQUEST_BYTES)->s,
            "Send less in one request: pass large data by reference, as a path.", MAX_REQUEST_BYTES,
            j_fmt("The request is larger than %d bytes, the limit `max_request_bytes`.",
                  MAX_REQUEST_BYTES));
    }
    if ((bad = json_utf8(raw, n)) < n) {
        return refuse_bytes(
            c, "INVALID_UTF8", "UTF-8 encoded JSON text", "Encode the request as UTF-8.", 0,
            j_fmt("The request is not UTF-8: the byte at offset %lu cannot be decoded.",
                  (unsigned long)bad));
    }
    if (json_depth(raw, n) > MAX_NESTING_DEPTH) {
        return refuse_bytes(c, "NESTING_TOO_DEEP",
                            j_fmt("at most %d levels of nesting", MAX_NESTING_DEPTH)->s,
                            "Flatten the parameters.", MAX_NESTING_DEPTH,
                            j_fmt("The request nests arrays and objects deeper than %d levels, the "
                                  "limit `max_nesting_depth`.",
                                  MAX_NESTING_DEPTH));
    }
    jval *m = *out = json_parse(raw, n), *names = j_array();
    if (!m) {
        return refuse_bytes(
            c, "PARSE_ERROR", "one JSON object",
            "Send one object, as in {\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"" PROGRAM
            ".list_apis\"}.",
            0,
            j_str("The request is not one JSON value. A request is one JSON object on one line."));
    }
    if (m->type == J_ARRAY) {
        add_problem(NULL, NULL, "one JSON object",
                    "Send each request of the array as its own line.")
            ->type = "array";
        return refuse(
            c, "BATCH_NOT_SUPPORTED", "message",
            j_str("The request is an array. Batches are not accepted: send one request per line."));
    }
    if (m->type != J_OBJECT) {
        return refuse_one(
            c, "NOT_AN_OBJECT", "message", NULL, m, "one JSON object",
            "Send an object with \"jsonrpc\", \"id\" and \"method\".",
            j_fmt("The request is a JSON %s. A request is a JSON object.", type_name(m)));
    }
    repeated(m, names);
    if (names->n) {
        jval *t = j_str("");
        size_t told = 0;
        qsort(names->item, names->n, sizeof *names->item,
              name_order); // the same name in two objects is told once
        for (size_t i = 0; i < names->n; i++) {
            if (i && !j_cmp(names->item[i], names->item[i - 1])) {
                continue;
            }
            add_problem(NULL, names->item[i], "each member name once in an object",
                        "Send each member once.");
            if (told < 3) {
                t = j_fmt("%s%s`%s`", t->s, told ? ", " : "", quoted(names->item[i]));
            }
            told++;
        }
        return refuse(c, "DUPLICATE_MEMBER", "message",
                      j_fmt("A member name is repeated in an object of the request: %s.", t->s));
    }
    return 1;
}

// ---- the envelope, steps 8 to 13 -------------------------------------------

static int valid_id(const jval *v) {
    if (v->type == J_STRING) {
        return v->len >= 1 && v->len <= MAX_ID_STRING_BYTES;
    }
    if (v->type != J_NUMBER || v->len > 17 || strpbrk(v->s, ".eE")) {
        return 0;
    }
    long long n = strtoll(v->s, NULL, 10);
    return n >= -MAX_SAFE_INTEGER && n <= MAX_SAFE_INTEGER;
}

// n lowercase hexadecimal digits, not all zeros
static int identifier(const char *s, int n) {
    int any = 0;
    for (int i = 0; i < n; i++) {
        if (!s[i] || !strchr("0123456789abcdef", s[i])) {
            return 0;
        }
        any |= s[i] != '0';
    }
    return any;
}

static void warn_call(call *c, const char *reason, const char *message) {
    j_add(c->warnings,
          j_put(j_put(j_object(), "reason", j_str(reason)), "message", j_str(message)));
}

// Section 14: joins the trace of the caller. It never refuses a call.
static void read_trace(call *c, const jval *params) {
    const jval *meta = j_get(params, "_meta"), *parent = j_get(meta, "traceparent"),
               *state = j_get(meta, "tracestate");
    int joined = 0;
    if (parent) {
        const char *s = parent->s;
        joined = parent->type == J_STRING && parent->len == 55 && !strncmp(s, "00-", 3) &&
                 s[35] == '-' && s[52] == '-' && identifier(s + 3, 32) && identifier(s + 36, 16) &&
                 (identifier(s + 53, 2) || !strcmp(s + 53, "00"));
        if (joined) {
            memcpy(c->trace_id, s + 3, 32);
            c->parent = j_strn(s + 36, 16);
        } else {
            warn_call(c, "TRACEPARENT_IGNORED",
                      "`_meta.traceparent` was not a version 00 trace context, so the call started "
                      "a new trace.");
        }
    }
    if (state && (joined || !parent) && !(joined && state->type == J_STRING && state->len <= 512)) {
        warn_call(c, "TRACESTATE_IGNORED",
                  "`_meta.tracestate` was not a string of at most 512 bytes beside a valid "
                  "`traceparent`, so it was not kept.");
    }
}

static int read_envelope(call *c, const jval *m, jval **out) {
    jval *id = j_get(m, "id"), *version = j_get(m, "jsonrpc"), *method = j_get(m, "method"),
         *params = j_get(m, "params");
    if (method && method->type == J_STRING) {
        c->method = first_bytes(method, MAX_NAME_BYTES);
    }
    if (!id) {
        return refuse_one(c, "NOTIFICATION_NOT_ACCEPTED", "envelope", j_str("/id"), NULL,
                          "a string or an integer", "Add an `id`, as in \"id\": 1.",
                          j_str("The request has no `id`. Notifications are not accepted: every "
                                "call gets a response, so every request needs an `id`."));
    }
    if (!valid_id(id)) {
        return refuse_one(c, "INVALID_ID", "envelope", j_str("/id"), id,
                          j_fmt("a string of 1 to %d bytes, or an integer within the safe range",
                                MAX_ID_STRING_BYTES)
                              ->s,
                          "Use an integer or a short string, as in \"id\": 1.",
                          j_fmt("`id` must be a string of 1 to %d bytes or an integer from -%lld "
                                "to %lld written without fraction or exponent.",
                                MAX_ID_STRING_BYTES, MAX_SAFE_INTEGER, MAX_SAFE_INTEGER));
    }
    c->id = id;
    if (!j_is(version, "2.0")) {
        return refuse_one(c, "INVALID_JSONRPC_VERSION", "envelope", j_str("/jsonrpc"), version,
                          "the string \"2.0\"", "Add \"jsonrpc\": \"2.0\".",
                          j_str("`jsonrpc` must be exactly the string \"2.0\"."));
    }
    if (!method) {
        return refuse_one(c, "MISSING_METHOD", "envelope", j_str("/method"), NULL, "a string",
                          "Add a `method`, as in \"method\": \"" PROGRAM ".list_apis\".",
                          j_str("The request has no `method`."));
    }
    if (method->type != J_STRING) {
        return refuse_one(
            c, "INVALID_METHOD_TYPE", "envelope", j_str("/method"), method, "a string",
            "Name the method as a string, as in \"method\": \"" PROGRAM ".list_apis\".",
            j_fmt("`method` must be a string, and a JSON %s arrived.", type_name(method)));
    }
    if (params && params->type != J_OBJECT) {
        return refuse_one(
            c, "PARAMS_NOT_OBJECT", "envelope", j_str("/params"), params,
            "an object, or no `params` at all",
            "Send the parameters by name in an object, or leave `params` out.",
            j_fmt("`params` must be an object, and a JSON %s arrived. Parameters are named.",
                  type_name(params)));
    }
    *out = params ? params : j_object();
    read_trace(c, *out);
    for (size_t i = 0; i < m->n; i++) {
        if (m->item[i] != id && m->item[i] != version && m->item[i] != method &&
            m->item[i] != params) {
            add_problem(pointer("", m->name[i]), m->item[i],
                        "only `jsonrpc`, `id`, `method` and `params`",
                        "Remove the member. Parameters of the API go inside `params`.");
        }
    }
    if (nprobs) {
        return refuse(c, "UNKNOWN_MEMBER", "envelope",
                      j_fmt("The request has a member the envelope does not define: %s. Only "
                            "`jsonrpc`, `id`, `method` and `params` are accepted.",
                            first_fields()));
    }
    if (!(c->of = api_named(method))) {
        jval *closest = suggestions(method);
        const char *hint = closest->n ? j_fmt("Call `%s`.", closest->item[0]->s)->s
                                      : "Call `" PROGRAM ".list_apis` to see every method.";
        add_problem(j_str("/method"), c->method, "a registered method name", hint)->more =
            j_put(j_object(), "suggestions", closest);
        return refuse(c, "METHOD_NOT_FOUND", "envelope",
                      j_fmt("No method is named `%s`. %s", quoted(method), hint));
    }
    return 1;
}

// ---- the request metadata, step 15 -----------------------------------------

static int uuid(const jval *v) {
    if (v->len != 36) {
        return 0;
    }
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23
                ? v->s[i] != '-'
                : !v->s[i] || !strchr("0123456789abcdef", v->s[i])) {
            return 0;
        }
    }
    return 1;
}

static int short_text(const jval *v) {
    return v && v->type == J_STRING && v->len >= 1 && v->len <= 64;
}

static int read_meta(call *c, const jval *params) {
    jval *meta = j_get(params, "_meta"), *client = j_get(meta, "client"),
         *key = j_get(meta, "idempotency_key");
    if (!meta) {
        return 1;
    }
    if (meta->type != J_OBJECT) {
        return refuse_one(
            c, "INVALID_TYPE", "params", j_str("/_meta"), meta, "an object",
            "Send `_meta` as an object.",
            j_fmt("`_meta` must be an object, and a JSON %s arrived.", type_name(meta)));
    }
    for (size_t i = 0; i < meta->n; i++) {
        if (meta->item[i] != client && meta->item[i] != key &&
            !j_is(meta->name[i], "traceparent") && !j_is(meta->name[i], "tracestate")) {
            add_problem(pointer("/_meta", meta->name[i]), meta->item[i],
                        "one of: client, idempotency_key, traceparent, tracestate",
                        "Remove the key. A parameter of the API goes beside `_meta`, not in it.");
        }
    }
    if (nprobs) {
        return refuse(c, "UNKNOWN_FIELD", "params",
                      j_fmt("`_meta` has a key the standard does not define: %s.", first_fields()));
    }

    static const char as_in[] = "Send it as in {\"name\": \"notebook\", \"version\": \"2.3.0\"}.";
    if (client && client->type != J_OBJECT) {
        return refuse_one(
            c, "INVALID_TYPE", "params", j_str("/_meta/client"), client,
            "an object with `name` and `version`", as_in,
            j_fmt("`_meta.client` must be an object, and a JSON %s arrived.", type_name(client)));
    }
    if (client && !(client->n == 2 && short_text(j_get(client, "name")) &&
                    short_text(j_get(client, "version")))) {
        return refuse_one(c, "INVALID_VALUE", "params", j_str("/_meta/client"), client,
                          "exactly `name` and `version`, two strings of 1 to 64 bytes", as_in,
                          j_str("`_meta.client` must have exactly `name` and `version`, two "
                                "strings of 1 to 64 bytes."));
    }
    if (client) {
        c->client = j_put(j_put(j_object(), "name", j_get(client, "name")), "version",
                          j_get(client, "version"));
    }

    static const char send_uuid[] =
        "Send a new random UUID, as in \"8e03978e-40d5-43e8-bc93-6894a57f9324\".";
    if (!key) {
        return 1;
    }
    jval *where = j_str("/_meta/idempotency_key");
    if (key->type != J_STRING) {
        return refuse_one(c, "INVALID_TYPE", "params", where, key, "a UUID as a string", send_uuid,
                          j_fmt("`_meta.idempotency_key` must be a string, and a JSON %s arrived.",
                                type_name(key)));
    }
    if (!uuid(key)) {
        return refuse_one(c, "INVALID_VALUE", "params", where, key,
                          "a UUID, RFC 9562, as 36 characters with lowercase letters", send_uuid,
                          j_str("`_meta.idempotency_key` must be a UUID written as 36 characters "
                                "with lowercase letters."));
    }
    return refuse_one(
        c, "IDEMPOTENCY_NOT_SUPPORTED", "params", where, key, "no idempotency key",
        "Remove `idempotency_key`, and check the state before you repeat a call.",
        j_str("This program does not offer idempotency keys, so a request that carries one is "
              "refused instead of being run without that protection."));
}

// ---- the parameters, step 16 -----------------------------------------------

// "an array", "a string", "an integer"
static const char *a_type(const char *t) {
    return j_fmt("%s %s", strchr("aeio", *t) ? "an" : "a", t)->s;
}

static int is_type(const jval *v, const char *type) {
    if (strcmp(type, "integer")) {
        return !strcmp(type_name(v), type);
    }
    if (v->type != J_NUMBER) {
        return 0;
    }
    double x = strtod(v->s, NULL); // 100, 100.0 and 1e2 are one integer
    return fabs(x) <= (double)MAX_SAFE_INTEGER && x == floor(x);
}

// what the rules of a parameter ask of v, of the right type; NULL when it does
static const char *broken_rule(const jval *v, const jval *rules) {
    const jval *any = j_get(rules, "enum"), *low = j_get(rules, "minimum"),
               *high = j_get(rules, "maximum"), *pattern = j_get(rules, "pattern");
    const jval *shortest = j_get(rules, "minLength"), *longest = j_get(rules, "maxLength"),
               *most = j_get(rules, "maxItems");
    if (any) {
        const char *t = "";
        for (size_t i = 0; i < any->n; i++) {
            if (!j_cmp(v, any->item[i])) {
                return NULL;
            }
            t = j_fmt("%s%s\"%s\"", t, i ? ", " : "one of: ", any->item[i]->s)->s;
        }
        return t;
    }
    if (low && (strtod(v->s, NULL) < atof(low->s) || strtod(v->s, NULL) > atof(high->s))) {
        return j_fmt("an integer from %s to %s", low->s, high->s)->s;
    }
    if (most && v->n > (size_t)atoi(most->s)) {
        return j_fmt("at most %s items", most->s)->s;
    }
    if (shortest && v->len < (size_t)atoi(shortest->s)) {
        return "a text that is not empty";
    }
    if (longest) {
        size_t chars = 0;
        for (size_t i = 0; i < v->len; i++) {
            chars += ((unsigned char)v->s[i] & 0xC0) != 0x80;
        }
        if (chars > (size_t)atoi(longest->s)) {
            return j_fmt("at most %s characters", longest->s)->s;
        }
    }
    if (pattern) {
        const char *s = v->s;
        int drive = ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z')) && s[1] == ':' &&
                    (s[2] == '/' || s[2] == '\\');
        if (memchr(s, 0, v->len)) {
            return "a path with no null character";
        }
        if (pattern->s[1] == '(' && s[0] != '/' && !drive && !(s[0] == '\\' && s[1] == '\\')) {
            return "an absolute path";
        }
    }
    return NULL;
}

// one reason at a time, in the order of the standard, with every problem of it
static int check_params(call *c, const jval *params) {
    const api *a = c->of;
    jval *accepted = j_str(a->nparams ? "" : "no parameter");
    for (size_t k = 0; k < a->nparams; k++) {
        accepted = j_fmt("%s%s`%s`", accepted->s, k ? ", " : "", a->params[k].name);
    }
    const char *only = j_fmt("only %s", accepted->s)->s,
               *leave = j_fmt("Remove it: %s takes %s.", a->name, accepted->s)->s;

    for (size_t i = 0; i < params->n; i++) {
        size_t k = 0;
        while (k < a->nparams && !j_is(params->name[i], a->params[k].name)) {
            k++;
        }
        if (k == a->nparams && !j_is(params->name[i], "_meta")) {
            add_problem(pointer("", params->name[i]), params->item[i], only, leave);
        }
    }
    if (nprobs) {
        return refuse(c, "UNKNOWN_FIELD", "params",
                      j_fmt("Invalid params for %s: unknown field %s.", a->name, first_fields()));
    }

    for (size_t k = 0; k < a->nparams; k++) {
        if (a->params[k].required && !j_get(params, a->params[k].name)) {
            add_problem(pointer("", j_str(a->params[k].name)), NULL, a->params[k].type,
                        j_fmt("Add `%s`, %s.", a->params[k].name, a->params[k].description)->s);
        }
    }
    if (nprobs) {
        return refuse(c, "MISSING_FIELD", "params",
                      j_fmt("Invalid params for %s: missing field %s.", a->name, first_fields()));
    }

    for (size_t k = 0; k < a->nparams; k++) {
        const param *p = &a->params[k];
        const jval *items = p->rules ? j_get(j_lit(p->rules), "items") : NULL;
        jval *v = j_get(params, p->name);
        if (!v) {
            continue;
        }
        if (!is_type(v, p->type)) {
            add_problem(pointer("", j_str(p->name)), v, p->type,
                        j_fmt("Send `%s` as %s.", p->name, a_type(p->type))->s);
        } else {
            for (size_t i = 0; items && i < v->n; i++) {
                if (!is_type(v->item[i], j_get(items, "type")->s)) {
                    add_problem(j_fmt("/%s/%lu", p->name, (unsigned long)i), v->item[i],
                                j_get(items, "type")->s,
                                j_fmt("Send each item of `%s` as a string.", p->name)->s);
                }
            }
        }
    }
    if (nprobs) {
        return refuse(c, "INVALID_TYPE", "params",
                      j_fmt("Invalid params for %s: wrong type for %s.", a->name, first_fields()));
    }

    for (size_t k = 0; k < a->nparams; k++) {
        const param *p = &a->params[k];
        const jval *rules = p->rules ? j_lit(p->rules) : NULL, *items = j_get(rules, "items");
        jval *v = j_get(params, p->name);
        const char *asks;
        if (!v || !rules) {
            continue;
        }
        if ((asks = broken_rule(v, rules))) {
            add_problem(pointer("", j_str(p->name)), v, asks,
                        j_fmt("Send in `%s` %s.", p->name, p->description)->s);
        } else {
            for (size_t i = 0; items && i < v->n; i++) {
                if ((asks = broken_rule(v->item[i], items))) {
                    add_problem(j_fmt("/%s/%lu", p->name, (unsigned long)i), v->item[i], asks,
                                j_fmt("Send in `%s` %s.", p->name, p->description)->s);
                }
            }
        }
    }
    if (nprobs) {
        return refuse(c, "INVALID_VALUE", "params",
                      j_fmt("Invalid params for %s: a value it does not take in %s.", a->name,
                            first_fields()));
    }
    return 1;
}

// ---- running it, steps 18 and 19 -------------------------------------------

// The deadline is checked when the API ends: none here waits for anything but
// the program it runs, and child_run stops that one at the deadline.
static jval *execute(call *c, const jval *params) {
    const api *a = c->of;
    long long begin = now_us();
    jval *data = a->run(c, params);
    long long ms = (now_us() - begin) / 1000;
    size_t n;
    if (ms >= a->timeout_ms) {
        problem *p;
        nprobs = 0;
        p = add_problem(NULL, NULL, j_fmt("the call to end within %ld ms", a->timeout_ms)->s,
                        "Ask for less, or call again when the computer is less busy.");
        p->more = j_put(j_put(j_object(), "limit", j_int(a->timeout_ms)), "actual", j_int(ms));
        refuse(c, "TIMEOUT", "execution",
               j_fmt("%s did not end within its deadline of %ld ms.", a->name, a->timeout_ms));
        return NULL;
    }
    if (c->error) {
        return NULL;
    }
    if (!data) {
        refuse_one(c, "PANIC", "execution", NULL, NULL,
                   "the call to end with a result or a declared error",
                   "Report this to the maintainers with the `trace_id` of `meta`.",
                   j_fmt("%s failed in a way its code does not handle.", a->name));
        return NULL;
    }
    free(json_text(data, &n));
    if (n > (size_t)a->max_output_bytes) {
        problem *p = add_problem(NULL, NULL, j_fmt("at most %ld bytes", a->max_output_bytes)->s,
                                 "Ask for less: a narrower request.");
        p->type = "object";
        p->more = j_put(j_put(j_object(), "limit", j_int(a->max_output_bytes)), "actual",
                        j_int((long long)n));
        refuse(c, "RESPONSE_TOO_LARGE", "result",
               j_fmt("The output of %s has %lu bytes, more than its `max_output_bytes`, %ld.",
                     a->name, (unsigned long)n, a->max_output_bytes));
        return NULL;
    }
    return data;
}

static jval *meta_of(const call *c) {
    jval *m = j_object();
    j_put(m, "request_id", c->id);
    j_put(m, "method", c->method);
    j_put(m, "api_version", c->of ? j_str(c->of->version) : j_null());
    j_put(m, "program", j_str(PROGRAM));
    j_put(m, "program_version", j_str(YANC_VERSION));
    j_put(m, "protocol", j_str(PROTOCOL));
    j_put(m, "started_at", j_str(c->started));
    j_put(m, "duration_us", j_int(now_us() - c->clock));
#if defined(_WIN32)
    j_put(m, "os", j_str("windows"));
#elif defined(__APPLE__)
    j_put(m, "os", j_str("macos"));
#else
    j_put(m, "os", j_str("linux"));
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
    j_put(m, "arch", j_str("aarch64"));
#else
    j_put(m, "arch", j_str("x86_64"));
#endif
    j_put(m, "trace_id", j_str(c->trace_id));
    j_put(m, "span_id", j_str(c->span_id));
    return j_put(m, "replayed", j_bool(0));
}

// ---- the call record, section 16 -------------------------------------------

static int log_json = 0, log_trace = 0;

static void log_line(const jval *record) {
    char *t;
    if (log_json) {
        t = json_text(record, NULL);
        fprintf(stderr, "%s\n", t);
        free(t);
    } else {
        for (size_t i = 0; i < record->n; i++) {
            const jval *v = record->item[i];
            if (v->type == J_OBJECT) {
                v = j_fmt("%s/%s", j_get(v, "name")->s, j_get(v, "version")->s); // the client
            }
            t = json_text(v, NULL);
            fprintf(stderr, "%s%s=%s", i ? " " : "", record->name[i]->s, t);
            free(t);
        }
        fputc('\n', stderr);
    }
    fflush(stderr);
}

static void log_call(const call *c) {
    jval *r = j_object();
    char now[32];
    timestamp(now);
    j_put(r, "time", j_str(now));
    j_put(r, "level", j_str("info"));
    j_put(r, "id", c->id);
    j_put(r, "method", c->method);
    j_put(r, "outcome", j_str(c->error ? "error" : "ok"));
    j_put(r, "status", c->error ? j_str(statuses[reasons[c->reason].status].name) : j_null());
    j_put(r, "reason", c->error ? j_str(reasons[c->reason].name) : j_null());
    j_put(r, "duration_us", j_int(now_us() - c->clock));
    j_put(r, "trace_id", j_str(c->trace_id));
    j_put(r, "span_id", j_str(c->span_id));
    j_put(r, "parent_span_id", c->parent);
    j_put(r, "client", c->client);
    j_put(r, "replayed", j_bool(0));
    j_put(r, "message", j_str(c->error ? "call refused" : "call served"));
    log_line(r);
}

// YANC_LOG=trace: the messages themselves, which the record never holds
static void log_message(const call *c, const char *which, const char *text, size_t n) {
    jval *r = j_object();
    char now[32];
    timestamp(now);
    j_put(r, "time", j_str(now));
    j_put(r, "level", j_str("trace"));
    j_put(r, "span_id", j_str(c->span_id));
    j_put(r, "message", j_str(which));
    j_put(r, "text", j_strn(text, n));
    log_line(r);
}

// 0 when a variable has a value it does not take
static int log_settings(void) {
    static const struct {
        const char *name, *values[3];
    } vars[2] = {{"YANC_LOG", {"info", "debug", "trace"}},
                 {"YANC_LOG_FORMAT", {"text", "json", "text"}}};
    int chosen[2] = {0, 0};
    for (int i = 0; i < 2; i++) {
        const char *v = getenv(vars[i].name);
        if (!v || !*v) {
            continue;
        }
        while (chosen[i] < 3 && strcmp(v, vars[i].values[chosen[i]])) {
            chosen[i]++;
        }
        if (chosen[i] == 3) {
            fprintf(stderr,
                    yanc_lang_en ? "yanc: %s does not take '%s'\n" : "yanc: %s não aceita '%s'\n",
                    vars[i].name, v);
            return 0;
        }
    }
    log_trace = chosen[0] == 2;
    log_json = chosen[1] == 1;
    return 1;
}

// ---- one message in, one message out ---------------------------------------

// writes the response on stdout and the call record after it; returns the exit
// code of the call, or -1 when stdout does not take the response
static int handle(const char *raw, size_t n, int overflow) {
    call c;
    jval *message = NULL, *params = NULL, *data = NULL, *response = j_object();
    size_t size;
    memset(&c, 0, sizeof c);
    timestamp(c.started);
    c.clock = now_us();
    c.id = c.method = c.parent = c.client = j_null();
    c.warnings = j_array();
    random_hex(c.trace_id, 16);
    random_hex(c.span_id, 8);
    nprobs = 0;

    if (read_message(&c, raw, n, overflow, &message) && read_envelope(&c, message, &params) &&
        read_meta(&c, params) && check_params(&c, params)) {
        data = execute(&c, params);
    }

    j_put(response, "jsonrpc", j_str("2.0"));
    j_put(response, "id", c.id);
    if (c.error) {
        j_put(j_get(c.error, "data"), "meta", meta_of(&c));
        j_put(response, "error", c.error);
    } else {
        jval *result = j_put(j_object(), "data", data);
        j_put(result, "meta", meta_of(&c));
        j_put(response, "result", j_put(result, "warnings", c.warnings));
    }
    char *text = json_text(response, &size);
    int sent =
        fwrite(text, 1, size, stdout) == size && fputc('\n', stdout) != EOF && !fflush(stdout);
    if (log_trace) {
        log_message(&c, "request", overflow ? "" : raw, overflow ? 0 : n);
        log_message(&c, "response", text, size);
    }
    log_call(&c);
    free(text);
    int negative = !c.error && j_get(data, "succeeded") &&
                   j_get(data, "succeeded")->type == J_FALSE; // section 6.1
    json_free_all();
    if (!sent) {
        return -1;
    }
    return c.error ? 10 + (int)reasons[c.reason].status : negative ? 3 : 0;
}

// ---- the stdio transport and the command line, sections 4.1 and 17 ---------

typedef struct {
    char *s;
    size_t n, cap;
    int overflow;
} text_in;

static int skip_bom(text_in *t) {
    if (t->n < 3 || memcmp(t->s, "\xEF\xBB\xBF", 3)) {
        return 0;
    }
    memmove(t->s, t->s + 3, t->n -= 3);
    return 1;
}

// standard input up to `end` (a line feed) or, with end EOF, all of it. No more
// than the limit is stored, and a \r and a byte order mark, which may be taken
// out. Returns 0 at the end of the input, with nothing read.
static int read_input(text_in *t, int end) {
    int ch, any = 0;
    t->n = 0;
    t->overflow = 0;
    while ((ch = getchar()) != EOF) {
        any = 1;
        if (ch == end) {
            if (t->n && t->s[t->n - 1] == '\r') {
                t->n--;
            }
            break;
        }
        if (t->n >= MAX_REQUEST_BYTES + 4) {
            t->overflow = 1;
            continue;
        }
        XGROW(t->s, t->n, t->cap);
        t->s[t->n++] = (char)ch;
    }
    if (!t->s) {
        XGROW(t->s, t->n, t->cap); // an empty line is a text too
    }
    return any;
}

static int serve(void) {
    text_in line = {NULL, 0, 0, 0};
    int first = 1, rc = 0;
    while (rc >= 0 && read_input(&line, '\n')) {
        if (first) {
            skip_bom(&line);
        }
        first = 0;
        rc = handle(line.s, line.n, line.overflow);
    }
    free(line.s);
    return rc < 0 ? EXIT_FAILURE : 0;
}

static int one_call(const char *method, const char *params) {
    text_in in = {NULL, 0, 0, 0};
    size_t n, used;
    char *t;
    int rc;
    if (!strcmp(params, "-")) {
        read_input(&in, EOF);
        skip_bom(&in);
    } else {
        in.s = xstrdup(params);
        in.n = strlen(params);
    }

    // the bytes of the method go as they came, so that what is wrong with them
    // is found where it is in a session
    n = 64 + 6 * strlen(method) + in.n;
    t = xmalloc(n);
    used = (size_t)sprintf(t, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"");
    for (const char *m = method; *m; m++) {
        if (*m == '"' || *m == '\\') {
            t[used++] = '\\';
            t[used++] = *m;
        } else if ((unsigned char)*m < 0x20) {
            used += (size_t)sprintf(t + used, "\\u%04x", *m);
        } else {
            t[used++] = *m;
        }
    }
    used += (size_t)sprintf(t + used, "\",\"params\":");
    memcpy(t + used, in.s, in.n);
    used += in.n;
    t[used++] = '}';
    rc = handle(t, used, in.overflow);
    free(t);
    free(in.s);
    return rc < 0 ? EXIT_FAILURE : rc;
}

int api_main(int argc, char **argv) {
    const char *what = argc > 1 ? argv[1] : "";
    int is_call = !strcmp(what, "call"), is_serve = !strcmp(what, "serve"),
        is_manifest = !strcmp(what, "manifest");
    if (!is_call && !is_serve && !is_manifest) {
        return -1;
    }
    if (is_call    ? argc < 3 || argc > 4
        : is_serve ? argc != 3 || strcmp(argv[2], "--stdio")
                   : argc != 2) {
        fprintf(stderr, yanc_lang_en ? "usage: yanc call <method> [params-json | -]\n       yanc "
                                       "serve --stdio\n       yanc manifest\n"
                                     : "uso: yanc call <método> [parâmetros-json | -]\n     yanc "
                                       "serve --stdio\n     yanc manifest\n");
        return 2;
    }
    if (!log_settings()) {
        return 2;
    }
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY); // a line ends in \n alone on every system
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (is_serve) {
        return serve();
    }
    if (is_call) {
        return one_call(argv[2], argc > 3 ? argv[3] : "{}");
    }

    size_t n;
    char *t = json_pretty(manifest(), &n);
    int sent = fwrite(t, 1, n, stdout) == n && fputc('\n', stdout) != EOF && !fflush(stdout);
    free(t);
    json_free_all();
    return sent ? 0 : EXIT_FAILURE;
}
