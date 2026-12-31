// ----------------------------------------------------------------------------
// JSON for the API of yanc (api.c): read, build and write -------------------
// ----------------------------------------------------------------------------
// RFC 8259 and no more: no comment, no trailing comma, no NaN. Every value of
// a call is in one pool, given back whole by json_free_all: nothing is freed
// one by one.
//
// A string is its bytes and their count, since "\u0000" is legal inside one. It
// is UTF-8, except that an unpaired surrogate ("\ud800" alone, legal in JSON)
// is kept as the three bytes it would have, and is written back as it came.
// ----------------------------------------------------------------------------

#ifndef JSON_H
#define JSON_H

#include <stddef.h>

typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUMBER, J_STRING, J_ARRAY, J_OBJECT } jtype;

typedef struct jval jval;
struct jval {
    jtype  type;
    char  *s;  size_t len;            // J_STRING: the text; J_NUMBER: as it was written
    jval **item, **name;              // J_ARRAY, J_OBJECT: the values; J_OBJECT: their names
    size_t n, cap;
};

// reading: NULL when the n bytes are not one JSON value. The nesting is the
// caller's to limit first (json_depth): the parser calls itself for each level.
jval  *json_parse (const char *text, size_t n);
size_t json_depth (const char *text, size_t n);          // the most [ and { open at once, outside strings
size_t json_utf8  (const char *text, size_t n);          // the offset of the first byte that is not UTF-8; n when all are

// building
jval *j_str   (const char *s);
jval *j_strn  (const char *s, size_t n);
jval *j_fmt   (const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
jval *j_int   (long long v);
jval *j_bool  (int v);
jval *j_null  (void);
jval *j_array (void);
jval *j_object(void);
jval *j_add   (jval *array, jval *v);                    // returns the array
jval *j_put   (jval *object, const char *name, jval *v); // returns the object
jval *j_lit   (const char *text);                        // a value written in this program's source, with ' for "

// looking
jval *j_get   (const jval *object, const char *name);    // NULL when it has no such member
int   j_is    (const jval *v, const char *s);            // is the string s
int   j_cmp   (const jval *a, const jval *b);            // two strings, by code point

// writing: ASCII, everything else as \uXXXX; on one line, or indented by two
// spaces a level. The text is the caller's (malloc), its size in *n.
char *json_text  (const jval *v, size_t *n);
char *json_pretty(const jval *v, size_t *n);

void  json_free_all(void);

#endif
