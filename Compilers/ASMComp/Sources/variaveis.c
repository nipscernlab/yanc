// ----------------------------------------------------------------------------
// routines for handling variables found in the .asm file ---------------------
// ----------------------------------------------------------------------------

// global includes
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// local includes
#include "../Headers/t2t.h"
#include "../Headers/messages.h"
#include "../../common/xstr.h"

// ----------------------------------------------------------------------------
// local variables ------------------------------------------------------------
// ----------------------------------------------------------------------------

int v_count = 0;
static int v_cap = 0;
static char **v_name = NULL; // names of any length (NULL: an array's later words)
static long long *v_val = NULL;
static int *v_len = NULL; // words of the array that starts here (0: not an array)

// ----------------------------------------------------------------------------
// helpers --------------------------------------------------------------------
// ----------------------------------------------------------------------------

static void var_grow(int needed) {
    if (needed <= v_cap) {
        return;
    }
    int new_cap = v_cap ? v_cap : 256;
    while (new_cap < needed) {
        new_cap *= 2;
    }

    v_name = xrealloc(v_name, (size_t)new_cap * sizeof(*v_name));
    v_val = xrealloc(v_val, (size_t)new_cap * sizeof(*v_val));
    v_len = xrealloc(v_len, (size_t)new_cap * sizeof(*v_len));
    memset(v_name + v_cap, 0, (size_t)(new_cap - v_cap) * sizeof(*v_name));
    memset(v_val + v_cap, 0, (size_t)(new_cap - v_cap) * sizeof(*v_val));
    memset(v_len + v_cap, 0, (size_t)(new_cap - v_cap) * sizeof(*v_len));
    v_cap = new_cap;
}

// ----------------------------------------------------------------------------
// interface routines ---------------------------------------------------------
// ----------------------------------------------------------------------------

// adds a new variable to the table
// if the operand is a constant, converts its value to binary ...
void var_add(char *var, int is_const) {
    var_grow(v_count + 1);

    // turn char *var into val. val = 0 covers any is_const outside
    // the {0,1,2} domain so we never propagate uninitialized memory.
    long long val = 0;
    float delta;
    switch (is_const) {
    case 0:
        val = 0;
        break; // not a constant
    case 1:
        val = word_of(var);
        break; // int constant
    case 2:
        val = f2mf(var, &delta);
        break; // float constant
    }

    v_name[v_count] = xstrdup(var);
    v_val[v_count] = val;
    v_count++;
}

// checks whether a variable has already been used
// if so, returns its index in the table
// if not, returns -1
// #arrayo (eval.c): a name that starts inside another array's words; the
// first pass checked the base, the size and the name (pass1.c)
static int al_count = 0;
static char **al_name = NULL;
static int *al_addr = NULL;

void var_alias(char *var, int addr) {
    al_name = xrealloc(al_name, (size_t)(al_count + 1) * sizeof(*al_name));
    al_addr = xrealloc(al_addr, (size_t)(al_count + 1) * sizeof(*al_addr));
    al_name[al_count] = xstrdup(var);
    al_addr[al_count] = addr;
    al_count++;
}

int var_find(char *val) {
    int i, ind = -1;

    for (i = 0; i < al_count; i++) {
        if (strcmp(val, al_name[i]) == 0) {
            return al_addr[i];
        }
    }

    for (i = 0; i < v_count; i++) {
        if (v_name[i] && strcmp(val, v_name[i]) == 0) {
            ind = i;
            break;
        }
    }
    return ind;
}

// increments the memory size (for arrays): the name added last is an array
// of val + 1 words
void var_inc(int val) {
    var_grow(v_count + val);
    if (v_count > 0) {
        v_len[v_count - 1] = val + 1;
    }
    v_count += val;
}

// one line per array, "array <first word> <words> <name>": what the data memory
// does not say, where each array starts and ends (leancomp reads it, #266)
void var_map(FILE *f) {
    for (int i = 0; i < v_count; i++) {
        if (v_name[i] && v_len[i] > 0) {
            fprintf(f, "array %d %d %s\n", i, v_len[i], v_name[i]);
        }
    }
}
long long var_val(char *var) {
    return v_val[var_find(var)];
} // returns the variable's value
int var_cnt() {
    return v_count;
} // returns the number of variables

// #SHARE <name> <home>: <name> has no word of its own, it uses <home>'s
// (asm_share, in Compilers/common, decides which variables can). The code
// keeps using <name>; only the address it resolves to is shared.
static int sh_count = 0;
static char **sh_name = NULL;
static char **sh_home = NULL;

void var_share(char *var, char *home) {
    sh_name = xrealloc(sh_name, (size_t)(sh_count + 1) * sizeof(*sh_name));
    sh_home = xrealloc(sh_home, (size_t)(sh_count + 1) * sizeof(*sh_home));
    sh_name[sh_count] = xstrdup(var);
    sh_home[sh_count] = xstrdup(home);
    sh_count++;
}

char *var_home(char *var) {
    for (int i = 0; i < sh_count; i++) {
        if (strcmp(var, sh_name[i]) == 0) {
            return sh_home[i];
        }
    }
    return var;
}

int var_shared(char *var) {
    for (int i = 0; i < sh_count; i++) {
        if (strcmp(var, sh_name[i]) == 0 || strcmp(var, sh_home[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

// adds a variable whose initial value is provided explicitly (rather than
// derived from its name). used by LEA to materialise &target as a constant.
void var_add_with_val(char *var, int val) {
    var_grow(v_count + 1);
    v_name[v_count] = xstrdup(var);
    v_val[v_count] = val;
    v_count++;
}
