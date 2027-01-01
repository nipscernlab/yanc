// ----------------------------------------------------------------------------
// the data memory: arrays, variables, constants -------------------------------
// ----------------------------------------------------------------------------

#include "../Headers/memory.h"

#include "../Headers/processor.h"
#include "../Headers/util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Arr *arrs;
int narr;
int *arr_of;
char *v_written;
char *v_read;
int *ptr_ins, n_ptr;
int *base_of;
static char *taken; // by data address: the program takes its address (LEA)

void read_map(const char *path) {
    char *t = slurp(path, 0), *p;
    int i, cap = 0;
    arr_of = zalloc((size_t)MDATAS * sizeof *arr_of);
    for (i = 0; i < MDATAS; i++) {
        arr_of[i] = -1;
    }
    taken = zalloc((size_t)MDATAS + 1);
    base_of = zalloc(((size_t)MINSTS + 1) * sizeof *base_of);
    for (i = 0; i <= MINSTS; i++) {
        base_of[i] = -1;
    }
    if (!t) {
        return; // no map: no array
    }
    p = t;
    while (*p) {
        int base, size, n = 0;
        char name[1024];
        if (sscanf(p, "base %d %d", &base, &size) == 2) {
            if (base >= 0 && base < MINSTS && size >= 0 && size < MDATAS) {
                base_of[base] = size;
            }
        } else if (sscanf(p, "taken %d", &base) == 1) {
            if (base >= 0 && base < MDATAS) {
                taken[base] = 1;
            }
        } else if (sscanf(p, "pointer %d", &base) == 1) {
            ptr_ins = xgrow(ptr_ins, ((size_t)n_ptr + 1) * sizeof *ptr_ins);
            ptr_ins[n_ptr++] = base;
        } else if (sscanf(p, "array %d %d %1023s%n", &base, &size, name, &n) == 3 && base >= 0 &&
                   size > 0 && base + size <= MDATAS) {
            char *q;
            if (narr == cap) {
                cap = cap ? 2 * cap : 16;
                arrs = xgrow(arrs, (size_t)cap * sizeof *arrs);
            }
            memset(&arrs[narr], 0, sizeof arrs[narr]);
            arrs[narr].base = base;
            arrs[narr].size = size;
            arrs[narr].name = zalloc(strlen(name) + 8);
            // a Verilog identifier: what is not a letter, a digit or _ becomes _
            snprintf(arrs[narr].name, strlen(name) + 8, "a_%s", name);
            for (q = arrs[narr].name; *q; q++) {
                if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') ||
                      (*q >= '0' && *q <= '9') || *q == '_')) {
                    *q = '_';
                }
            }
            for (i = 0; i < size; i++) {
                arr_of[base + i] = narr;
            }
            narr++;
        }
        while (*p && *p != '\n') {
            p++;
        }
        if (*p) {
            p++;
        }
    }
    free(t);
    // A program with pointers: every word a pointer may reach -- a word whose
    // address is taken, and the whole array around it -- stays in one memory
    // with the processor's addresses, where a pointer is an index. The other
    // arrays and variables are what they are without pointers. ASSUMED, as
    // for an index: a pointer stays inside the object whose address was taken.
    if (n_ptr > 0) {
        int big = narr;
        if (narr == cap) {
            cap = cap ? 2 * cap : 16;
            arrs = xgrow(arrs, (size_t)cap * sizeof *arrs);
        }
        memset(&arrs[big], 0, sizeof arrs[big]);
        arrs[big].base = 0;
        arrs[big].size = MDATAS;
        arrs[big].name = zalloc(16);
        strcpy(arrs[big].name, "p_mem");
        narr++;
        for (i = 0; i < MDATAS; i++) {
            int a = arr_of[i], j;
            if (!taken[i]) {
                continue;
            }
            if (a < 0 || a == big) {
                arr_of[i] = big;
                continue;
            }
            for (j = arrs[a].base; j < arrs[a].base + arrs[a].size; j++) {
                arr_of[j] = big;
            }
        }
    }
    // two arrays whose names become the same identifier: the address tells them apart
    for (i = 0; i < narr; i++) {
        int j;
        for (j = 0; j < i; j++) {
            if (strcmp(arrs[i].name, arrs[j].name) == 0) {
                char *nn = zalloc(strlen(arrs[i].name) + 16);
                sprintf(nn, "%s_%d", arrs[i].name, arrs[i].base);
                free(arrs[i].name);
                arrs[i].name = nn;
            }
        }
    }
}
