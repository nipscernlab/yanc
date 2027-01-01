// ----------------------------------------------------------------------------
// JSON for the API of yanc (see json.h) -------------------------------------
// ----------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "json.h"
#include "../common/xstr.h"

// ---- the pool --------------------------------------------------------------

typedef struct block {
    struct block *next;
    size_t used, size;
} block;
static block *pool = NULL;

static void *take(size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!pool || pool->size - pool->used < n) {
        size_t size = n > 65536 ? n : 65536;
        block *b = xmalloc(sizeof(block) + 16 + size);
        b->next = pool;
        b->used = 0;
        b->size = size;
        pool = b;
    }
    char *base = (char *)(((size_t)(pool + 1) + 15) & ~(size_t)15);
    void *p = base + pool->used;
    pool->used += n;
    return p;
}

void json_free_all(void) {
    while (pool) {
        block *b = pool->next;
        free(pool);
        pool = b;
    }
}

static jval *new_val(jtype type) {
    jval *v = take(sizeof *v);
    memset(v, 0, sizeof *v);
    v->type = type;
    return v;
}

// ---- building --------------------------------------------------------------

jval *j_strn(const char *s, size_t n) {
    jval *v = new_val(J_STRING);
    v->s = take(n + 1);
    memcpy(v->s, s, n);
    v->s[n] = 0;
    v->len = n;
    return v;
}

jval *j_str(const char *s) {
    return j_strn(s, strlen(s));
}

jval *j_fmt(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *t = xvasprintf(fmt, ap);
    va_end(ap);
    jval *v = j_str(t);
    free(t);
    return v;
}

jval *j_int(long long n) {
    jval *v = j_fmt("%lld", n);
    v->type = J_NUMBER;
    return v;
}

jval *j_bool(int b) {
    return new_val(b ? J_TRUE : J_FALSE);
}
jval *j_null(void) {
    return new_val(J_NULL);
}
jval *j_array(void) {
    return new_val(J_ARRAY);
}
jval *j_object(void) {
    return new_val(J_OBJECT);
}

static void push(jval *in, jval *name, jval *v) {
    if (in->n == in->cap) {
        size_t cap = in->cap ? 2 * in->cap : 8;
        jval **item = take(cap * sizeof *item), **names = name ? take(cap * sizeof *names) : NULL;
        if (in->n) {
            memcpy(item, in->item, in->n * sizeof *item);
        }
        if (in->n && name) {
            memcpy(names, in->name, in->n * sizeof *names);
        }
        in->item = item;
        in->name = names;
        in->cap = cap;
    }
    if (name) {
        in->name[in->n] = name;
    }
    in->item[in->n++] = v;
}

jval *j_add(jval *array, jval *v) {
    push(array, NULL, v);
    return array;
}
jval *j_put(jval *object, const char *name, jval *v) {
    push(object, j_str(name), v);
    return object;
}

// ---- looking ---------------------------------------------------------------

int j_is(const jval *v, const char *s) {
    return v && v->type == J_STRING && v->len == strlen(s) && !memcmp(v->s, s, v->len);
}

jval *j_get(const jval *o, const char *name) {
    if (!o || o->type != J_OBJECT) {
        return NULL;
    }
    for (size_t i = 0; i < o->n; i++) {
        if (j_is(o->name[i], name)) {
            return o->item[i];
        }
    }
    return NULL;
}

// the order of the bytes of UTF-8 is the order of the code points
int j_cmp(const jval *a, const jval *b) {
    size_t n = a->len < b->len ? a->len : b->len;
    int c = memcmp(a->s, b->s, n);
    return c ? c : (a->len > b->len) - (a->len < b->len);
}

// ---- reading ---------------------------------------------------------------

// the size of the UTF-8 character at s, of at most n bytes; 0 when it is not one
static size_t utf8_size(const unsigned char *s, size_t n) {
    static const unsigned least[5] = {0, 0, 0x80, 0x800, 0x10000};
    size_t k = s[0] < 0x80             ? 1
               : (s[0] & 0xE0) == 0xC0 ? 2
               : (s[0] & 0xF0) == 0xE0 ? 3
               : (s[0] & 0xF8) == 0xF0 ? 4
                                       : 0;
    if (k <= 1) {
        return k;
    }
    if (k > n) {
        return 0;
    }
    unsigned c = s[0] & (0x7F >> k);
    for (size_t i = 1; i < k; i++) {
        if ((s[i] & 0xC0) != 0x80) {
            return 0;
        }
        c = c << 6 | (s[i] & 0x3F);
    }
    return c < least[k] || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF) ? 0 : k;
}

size_t json_utf8(const char *text, size_t n) {
    size_t i = 0, k;
    while (i < n && (k = utf8_size((const unsigned char *)text + i, n - i))) {
        i += k;
    }
    return i;
}

size_t json_depth(const char *t, size_t n) {
    size_t depth = 0, most = 0;
    int in_string = 0;
    for (size_t i = 0; i < n; i++) {
        if (in_string) {
            if (t[i] == '\\') {
                i++;
            } else if (t[i] == '"') {
                in_string = 0;
            }
        } else if (t[i] == '"') {
            in_string = 1;
        } else if (t[i] == '[' || t[i] == '{') {
            if (++depth > most) {
                most = depth;
            }
        } else if ((t[i] == ']' || t[i] == '}') && depth) {
            depth--;
        }
    }
    return most;
}

typedef struct {
    const char *p, *end;
} reader;

static void space(reader *r) {
    while (r->p < r->end && (*r->p == ' ' || *r->p == '\t' || *r->p == '\n' || *r->p == '\r')) {
        r->p++;
    }
}

static int next_is(reader *r, char c) {
    if (r->p >= r->end || *r->p != c) {
        return 0;
    }
    r->p++;
    return 1;
}

static int hex4(reader *r, unsigned *out) {
    *out = 0;
    if (r->end - r->p < 4) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        char c = *r->p++;
        int d = c >= '0' && c <= '9'   ? c - '0'
                : c >= 'a' && c <= 'f' ? c - 'a' + 10
                : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                       : -1;
        if (d < 0) {
            return 0;
        }
        *out = *out << 4 | (unsigned)d;
    }
    return 1;
}

static char *put_utf8(char *o, unsigned c) {
    if (c < 0x80) {
        *o++ = (char)c;
    } else if (c < 0x800) {
        *o++ = (char)(0xC0 | c >> 6);
        *o++ = (char)(0x80 | (c & 0x3F));
    } else {
        if (c < 0x10000) {
            *o++ = (char)(0xE0 | c >> 12);
        } else {
            *o++ = (char)(0xF0 | c >> 18);
            *o++ = (char)(0x80 | (c >> 12 & 0x3F));
        }
        *o++ = (char)(0x80 | (c >> 6 & 0x3F));
        *o++ = (char)(0x80 | (c & 0x3F));
    }
    return o;
}

static jval *read_string(reader *r) {
    const char *q = r->p;
    if (!next_is(r, '"')) {
        return NULL;
    }
    for (q = r->p; q < r->end && *q != '"'; q++) {
        if (*q == '\\') {
            q++;
        }
    }
    if (q >= r->end) {
        return NULL;
    }
    jval *v = new_val(J_STRING);
    char *o = v->s = take((size_t)(q - r->p) + 1); // an escape is never shorter than what it says
    while (r->p < q) {
        unsigned c = (unsigned char)*r->p++, low;
        if (c < 0x20) {
            return NULL;
        }
        if (c != '\\') {
            *o++ = (char)c;
            continue;
        }
        const char *from = "\"\\/bfnrt", *to = "\"\\/\b\f\n\r\t", *k;
        c = (unsigned char)*r->p++;
        if (c == 'u') {
            if (!hex4(r, &c)) {
                return NULL;
            }
            if (c >= 0xD800 && c < 0xDC00 && r->end - r->p >= 6 && r->p[0] == '\\' &&
                r->p[1] == 'u') {
                reader ahead = {r->p + 2, r->end};
                if (hex4(&ahead, &low) && low >= 0xDC00 && low < 0xE000) {
                    c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                    r->p = ahead.p;
                }
            }
            o = put_utf8(o, c);
        } else if (c && (k = strchr(from, (int)c))) {
            *o++ = to[k - from];
        } else {
            return NULL;
        }
    }
    *o = 0;
    v->len = (size_t)(o - v->s);
    r->p = q + 1;
    return v;
}

static int digits(reader *r) {
    const char *from = r->p;
    while (r->p < r->end && *r->p >= '0' && *r->p <= '9') {
        r->p++;
    }
    return r->p > from;
}

static jval *read_number(reader *r) {
    const char *from = r->p;
    next_is(r, '-');
    if (!next_is(r, '0') && !digits(r)) {
        return NULL; // 01 stops after the 0, and the 1 is out of place
    }
    if (next_is(r, '.') && !digits(r)) {
        return NULL;
    }
    if (next_is(r, 'e') || next_is(r, 'E')) {
        if (!next_is(r, '+')) {
            next_is(r, '-');
        }
        if (!digits(r)) {
            return NULL;
        }
    }
    jval *v = j_strn(from, (size_t)(r->p - from));
    v->type = J_NUMBER;
    return v;
}

static jval *read_value(reader *r) {
    static const struct {
        const char *word;
        jtype type;
    } words[] = {{"null", J_NULL}, {"true", J_TRUE}, {"false", J_FALSE}};
    jval *v = NULL;
    space(r);
    if (r->p >= r->end) {
        return NULL;
    }
    char c = *r->p;
    if (c == '"') {
        v = read_string(r);
    } else if (c == '-' || (c >= '0' && c <= '9')) {
        v = read_number(r);
    } else if (c == '[' || c == '{') {
        char close = c == '[' ? ']' : '}';
        v = new_val(c == '[' ? J_ARRAY : J_OBJECT);
        r->p++;
        space(r);
        if (!next_is(r, close)) {
            do {
                jval *name = NULL, *item;
                if (c == '{') {
                    space(r);
                    name = read_string(r);
                    space(r);
                    if (!name || !next_is(r, ':')) {
                        return NULL;
                    }
                }
                if (!(item = read_value(r))) {
                    return NULL;
                }
                push(v, name, item);
            } while (next_is(r, ','));
            if (!next_is(r, close)) {
                return NULL;
            }
        }
    } else {
        for (size_t k = 0; k < 3; k++) {
            size_t n = strlen(words[k].word);
            if ((size_t)(r->end - r->p) >= n && !memcmp(r->p, words[k].word, n)) {
                v = new_val(words[k].type);
                r->p += n;
                break;
            }
        }
    }
    space(r);
    return v;
}

jval *json_parse(const char *text, size_t n) {
    reader r = {text, text + n};
    jval *v = read_value(&r);
    return r.p == r.end ? v : NULL;
}

jval *j_lit(const char *text) {
    char *t = j_str(text)->s;
    for (char *c = t; *c; c++) {
        if (*c == '\'') {
            *c = '"';
        }
    }
    jval *v = json_parse(t, strlen(t));
    if (!v) {
        fprintf(stderr, "yanc: not JSON, in its own source: %s\n", text);
        exit(EXIT_FAILURE);
    }
    return v;
}

// ---- writing ---------------------------------------------------------------

typedef struct {
    char *s;
    size_t n, cap;
    int pretty;
} writer;

static void put(writer *w, const char *s, size_t n) {
    if (w->n + n + 1 > w->cap) {
        w->cap = 2 * (w->n + n) + 256;
        w->s = xrealloc(w->s, w->cap);
    }
    memcpy(w->s + w->n, s, n);
    w->n += n;
    w->s[w->n] = 0;
}

static void put_string(writer *w, const jval *v) {
    const unsigned char *s = (const unsigned char *)v->s;
    char t[16];
    put(w, "\"", 1);
    for (size_t i = 0; i < v->len;) {
        size_t k = utf8_size(s + i, v->len - i);
        unsigned c = s[i];
        if (k > 1) {
            c &= 0x7F >> k;
            for (size_t j = 1; j < k; j++) {
                c = c << 6 | (s[i + j] & 0x3F);
            }
        } else if (!k) {
            // half of a surrogate pair goes back as it came; any other byte is
            // not a character (the log of a request that was refused for it)
            int half = v->len - i >= 3 && s[i] == 0xED && (s[i + 1] & 0xE0) == 0xA0 &&
                       (s[i + 2] & 0xC0) == 0x80;
            c = half ? 0xD000u | (s[i + 1] & 0x3Fu) << 6 | (s[i + 2] & 0x3Fu) : 0xFFFD;
            k = half ? 3 : 1;
        }
        i += k;
        if (c == '"' || c == '\\') {
            t[0] = '\\';
            t[1] = (char)c;
            put(w, t, 2);
        } else if (c == '\n') {
            put(w, "\\n", 2);
        } else if (c >= 0x20 && c < 0x7F) {
            t[0] = (char)c;
            put(w, t, 1);
        } else if (c < 0x10000) {
            put(w, t, (size_t)snprintf(t, sizeof t, "\\u%04x", c));
        } else {
            put(w, t,
                (size_t)snprintf(t, sizeof t, "\\u%04x\\u%04x", 0xD800 + ((c - 0x10000) >> 10),
                                 0xDC00 + ((c - 0x10000) & 0x3FF)));
        }
    }
    put(w, "\"", 1);
}

static void new_line(writer *w, int level) {
    if (!w->pretty) {
        return;
    }
    put(w, "\n", 1);
    while (level--) {
        put(w, "  ", 2);
    }
}

static void put_value(writer *w, const jval *v, int level) {
    switch (v->type) {
    case J_NULL:
        put(w, "null", 4);
        break;
    case J_FALSE:
        put(w, "false", 5);
        break;
    case J_TRUE:
        put(w, "true", 4);
        break;
    case J_NUMBER:
        put(w, v->s, v->len);
        break;
    case J_STRING:
        put_string(w, v);
        break;
    default:
        put(w, v->type == J_ARRAY ? "[" : "{", 1);
        for (size_t i = 0; i < v->n; i++) {
            if (i) {
                put(w, ",", 1);
            }
            new_line(w, level + 1);
            if (v->type == J_OBJECT) {
                put_string(w, v->name[i]);
                put(w, ": ", w->pretty ? 2 : 1);
            }
            put_value(w, v->item[i], level + 1);
        }
        if (v->n) {
            new_line(w, level);
        }
        put(w, v->type == J_ARRAY ? "]" : "}", 1);
    }
}

static char *text_of(const jval *v, size_t *n, int pretty) {
    writer w = {NULL, 0, 0, pretty};
    put_value(&w, v, 0);
    if (n) {
        *n = w.n;
    }
    return w.s;
}

char *json_text(const jval *v, size_t *n) {
    return text_of(v, n, 0);
}
char *json_pretty(const jval *v, size_t *n) {
    return text_of(v, n, 1);
}
