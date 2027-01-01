// ----------------------------------------------------------------------------
// the processor read: its parameters, its two memories ------------------------
// ----------------------------------------------------------------------------

#include "../Headers/processor.h"

#include "../Headers/util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int NU = 32, NBOPER = 9, MDATAS = 64, MINSTS = 64, SDEPTH = 8, DDEPTH = 8;
int FFTSIZ = 3, ITRADD = 0, PIPELN = 0, CKSTEP = 1, NLINK = 0, NBMANT = 23, NBEXPO = 8, FROUND = 0;
i64 NUGAIN = 128;
u64 TOMS = 0, CADS = 0, LSYNC = 0;
int PIN_TMB = 0, PIN_CDB = 0;
int NIN = 0, NOUT = 0;
u64 MASK;
u64 *imem, *dmem;
char *prname, *prdir;

// ".NAME(value)" in the generated top; 1 when found
int vparam(const char *text, const char *name, long *v) {
    char key[64];
    const char *p;
    snprintf(key, sizeof key, ".%s(", name);
    p = strstr(text, key);
    if (!p) {
        return 0;
    }
    *v = strtol(p + strlen(key), NULL, 10);
    return 1;
}

// ".NAME(<n>'b<bits>)" in the generated top: the bits as a mask, 0 when absent
u64 vbits(const char *text, const char *name) {
    char key[64];
    const char *p;
    u64 m = 0;
    snprintf(key, sizeof key, ".%s(", name);
    p = strstr(text, key);
    if (!p) {
        return 0;
    }
    p = strchr(p, '\'');
    if (!p || p[1] != 'b') {
        return 0;
    }
    for (p += 2; *p == '0' || *p == '1'; p++) {
        m = (m << 1) | (u64)(*p - '0');
    }
    return m;
}

// "output [N:0] <pin>" in the top's port list: N + 1, or 0 without the pin
int vport(const char *text, const char *pin) {
    const char *end = strstr(text, ");"), *p = text;
    size_t n = strlen(pin);
    while ((p = strstr(p, "output [")) != NULL && p < end) {
        const char *q = strchr(p, ']');
        long hi = strtol(p + 8, NULL, 10);
        if (!q) {
            break;
        }
        q++;
        while (*q == ' ') {
            q++;
        }
        if (strncmp(q, pin, n) == 0 &&
            (q[n] == ',' || q[n] == ')' || q[n] == '\n' || q[n] == '\r' || q[n] == ' ')) {
            return (int)hi + 1;
        }
        p = q;
    }
    return 0;
}

// a .mif: one binary word a line; *count gets how many
u64 *read_mif(const char *path, int *count) {
    char *t = slurp(path, 1), *p = t;
    int cap = 256, n = 0;
    u64 *m = zalloc((size_t)cap * sizeof *m);
    while (*p) {
        u64 w = 0;
        int any = 0;
        while (*p == '0' || *p == '1') {
            w = (w << 1) | (u64)(*p - '0');
            p++;
            any = 1;
        }
        if (any) {
            if (n == cap) {
                cap *= 2;
                m = xgrow(m, (size_t)cap * sizeof *m);
            }
            m[n++] = w;
        }
        while (*p && *p != '0' && *p != '1') {
            p++;
        }
    }
    free(t);
    *count = n;
    return m;
}

i64 sx(u64 w) {
    return (i64)(w << (64 - NU)) >> (64 - NU);
}

u64 wd(i128 v) {
    return (u64)v & MASK;
}
