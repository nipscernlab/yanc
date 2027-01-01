// ----------------------------------------------------------------------------
// SAPHO's Verilog copied into a file, and the processor in one file -----------
// ----------------------------------------------------------------------------
// A file that stands alone carries its own copy of what it uses of SAPHO/,
// with every module renamed <name>_<suffix>_<module>, so that it can sit in a
// project beside a SAPHO processor or beside another such file. What only the
// waveform needs (the blocks under YANC_SIM_VIS, which read files of the
// simulation) is left out.
// <name>_single.sv is the processor asmcomp generated, the same circuit, in a
// file that needs no other: the top, the five files of SAPHO/ with their
// modules renamed, and the two memories with their contents written in them
// in place of the $readmemb of a .mif.
// ----------------------------------------------------------------------------

#include "../Headers/single.h"

#include "../Headers/processor.h"
#include "../Headers/util.h"
#include "../Headers/verilog.h"
#include "../Headers/messages.h"
#include "../../yanc_version.h"
#include "../../common/exe_dir.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *SUF = "lean";
static char **mods; // the modules to rename
static int nmods;

static int id_char(int c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// the modules t declares ("module <name>" at the start of a line)
static void mod_names(const char *t) {
    const char *p;
    for (p = t; (p = strstr(p, "module ")) != NULL; p += 7) {
        const char *q = p + 7, *e;
        if (p != t && p[-1] != '\n') {
            continue;
        }
        for (e = q; id_char(*e); e++)
            ;
        mods = xgrow(mods, ((size_t)nmods + 1) * sizeof *mods);
        mods[nmods] = zalloc((size_t)(e - q) + 1);
        memcpy(mods[nmods], q, (size_t)(e - q));
        nmods++;
    }
}

// t without what the simulation's waveform needs: the conditionals on
// __ICARUS__, YANC_TRACE and YANC_SIM_VIS are taken as not defined, and the
// others are left as they are. The caller frees the result.
static char *strip_sim(const char *t) {
    static const char *const off[] = {"__ICARUS__", "YANC_TRACE", "YANC_SIM_VIS", NULL};
    char *o = zalloc(strlen(t) + 2), *w = o;
    int known[64], keep[64], depth = 0, k;
    const char *p = t;
    while (*p) {
        const char *e = strchr(p, '\n'), *q = p;
        size_t n = e ? (size_t)(e - p) + 1 : strlen(p);
        int active = 1, isdir = 0, out = 1;
        for (k = 0; k < depth; k++) {
            if (!keep[k]) {
                active = 0;
            }
        }
        while (*q == ' ' || *q == '\t') {
            q++;
        }
        if (*q == '`') {
            char dir[32] = "", mac[128] = "";
            int kn = 0;
            sscanf(q + 1, "%31[a-z] %127[A-Za-z0-9_]", dir, mac);
            for (k = 0; off[k]; k++) {
                if (!strcmp(mac, off[k])) {
                    kn = 1;
                }
            }
            if (!strcmp(dir, "ifdef") || !strcmp(dir, "ifndef")) {
                isdir = 1;
                if (depth < 64) {
                    known[depth] = kn;
                    keep[depth] = kn ? !strcmp(dir, "ifndef") : 1;
                    depth++;
                }
                out = active && !kn;
            } else if (!strcmp(dir, "else") && depth > 0) {
                isdir = 1;
                active = 1;
                for (k = 0; k < depth - 1; k++) {
                    if (!keep[k]) {
                        active = 0;
                    }
                }
                if (known[depth - 1]) {
                    keep[depth - 1] = !keep[depth - 1];
                    out = 0;
                } else {
                    out = active;
                }
            } else if (!strcmp(dir, "endif") && depth > 0) {
                isdir = 1;
                depth--;
                active = 1;
                for (k = 0; k < depth; k++) {
                    if (!keep[k]) {
                        active = 0;
                    }
                }
                out = active && !known[depth];
            } else if (!strcmp(dir, "define") && kn) {
                isdir = 1;
                out = 0;
            }
        }
        if (!isdir) {
            out = active;
        }
        if (out) {
            memcpy(w, p, n);
            w += n;
        }
        p += n;
    }
    *w = 0;
    return o;
}

// t with its modules renamed, and no carriage return
static void put_renamed(const char *t) {
    const char *p;
    int i;
    for (p = t; *p;) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_') {
            const char *e = p;
            int hit = 0;
            while (id_char(*e) || *e == '$') {
                e++;
            }
            for (i = 0; i < nmods; i++) {
                if ((size_t)(e - p) == strlen(mods[i]) &&
                    strncmp(p, mods[i], (size_t)(e - p)) == 0) {
                    hit = 1;
                }
            }
            if (hit && (p == t || p[-1] != '`')) {
                P("%s_%s_", prname, SUF);
            }
            P("%.*s", (int)(e - p), p);
            p = e;
        } else if (*p == '\r') {
            p++;
        } else {
            P("%c", *p);
            p++;
        }
    }
}

static char *sapho_file(const char *name) {
    static const char *const cand[] = EXE_HDL_DIRS;
    char *dir = exe_find_dir(cand), path[4096], *t;
    if (!dir) {
        fatal(MSG_LEAN_ERR_OPEN, name);
    }
    snprintf(path, sizeof path, "%s/%s", dir, name);
    t = slurp(path, 1);
    free(dir);
    return t;
}

// SAPHO's arithmetic unit, for a dedicated circuit with float or a division
void copy_ula(void) {
    char *raw = sapho_file("ula.sv"), *t = strip_sim(raw);
    mod_names(t);
    P("\n// ----------------------------------------------------------------------------\n");
    P("// SAPHO's arithmetic unit (SAPHO/ula.sv of YANC %s), its modules renamed -------\n",
      YANC_VERSION);
    P("// ----------------------------------------------------------------------------\n\n");
    put_renamed(t);
    free(raw);
    free(t);
}

// In module `module` of t, the block that reads the memory's file becomes an
// initial block with the n words, `bits` wide. The caller frees the result.
static char *inline_mem(char *t, const char *module, const u64 *words, int n, int bits) {
    char key[128], *m, *a, *b, *o, *w;
    int i, k;
    snprintf(key, sizeof key, "\nmodule %s", module);
    m = strstr(t, key);
    while (m && id_char(m[strlen(key)])) { // a longer name that starts the same
        m = strstr(m + 1, key);
    }
    a = m ? strstr(m, "`ifdef YOSYS") : NULL;
    b = a ? strstr(a, "`endif") : NULL;
    if (!b || strstr(m + 1, "\nendmodule") < a) {
        fatal(MSG_LEAN_ERR_SAPHO, module);
    }
    o = zalloc(strlen(t) + (size_t)n * ((size_t)bits + 40) + 64);
    memcpy(o, t, (size_t)(a - t));
    w = o + (a - t);
    w += sprintf(w, "initial begin\n");
    for (i = 0; i < n; i++) {
        w += sprintf(w, "\tmem[%d] = %d'b", i, bits);
        for (k = bits - 1; k >= 0; k--) {
            *w++ = ((words[i] >> k) & 1) ? '1' : '0';
        }
        *w++ = ';';
        *w++ = '\n';
    }
    w += sprintf(w, "end");
    strcpy(w, b + 6);
    free(t);
    return o;
}

void emit_single(void) {
    static const char *const files[] = {"processor.sv", "core.sv",     "ula.sv",
                                        "instr_dec.sv", "addr_dec.sv", NULL};
    char path[4096], key[1100], *top, *t[8], *p;
    int i;

    for (i = 0; files[i]; i++) {
        char *raw = sapho_file(files[i]);
        t[i] = strip_sim(raw);
        free(raw);
        mod_names(t[i]);
    }
    t[0] = inline_mem(t[0], "mem_instr", imem, MINSTS, 7 + NBOPER); // processor.sv: NBOPCO is 7
    t[0] = inline_mem(t[0], "mem_data", dmem, MDATAS, NU);

    snprintf(path, sizeof path, "%s/%s.sv", prdir, prname);
    {
        char *raw = slurp(path, 1);
        top = strip_sim(raw);
        free(raw);
    }
    // no file is named: the memories' names are parameters nothing reads now
    for (i = 0; i < 2; i++) {
        p = strstr(top, i ? ".IFILE(\"" : ".DFILE(\"");
        if (p) {
            char *q = strchr(p + 8, '"');
            if (q) {
                memmove(p + 8, q, strlen(q) + 1);
            }
        }
    }

    P("// %s_single.sv -- the SAPHO processor of %s in one file, written by leancomp %s.\n", prname,
      prname, YANC_VERSION);
    P("// It is the processor of %s.sv, the same circuit, and needs no other file:\n", prname);
    P("// the modules of SAPHO/ are here, renamed %s_single_<module>, and the two\n", prname);
    P("// memories have their contents written in them. What the waveform shows of a\n");
    P("// simulation (the source line, the variables) is not here: for that,\n");
    P("// simulate %s.sv. Not to be edited: run yanc again.\n\n", prname);
    // the top: its module is <name>_single
    snprintf(key, sizeof key, "module %s (", prname);
    p = strstr(top, key);
    if (!p) {
        fatal(MSG_LEAN_ERR_SAPHO, prname);
    }
    *p = 0;
    put_renamed(top);
    P("module %s_single (", prname);
    put_renamed(p + strlen(key));
    for (i = 0; files[i]; i++) {
        P("\n// ----------------------------------------------------------------------------\n");
        P("// SAPHO/%s of YANC %s, its modules renamed\n", files[i], YANC_VERSION);
        P("// ----------------------------------------------------------------------------\n\n");
        put_renamed(t[i]);
        free(t[i]);
    }
    free(top);
}

// the modules of the counted step, from SAPHO/processor.sv
void copy_step(void) {
    char *raw = sapho_file("processor.sv"), *t = strip_sim(raw), *a, *b;
    a = strstr(t, "\nmodule step_fast");
    b = a ? strstr(a, "\nmodule processor") : NULL;
    if (!b) {
        fatal(MSG_LEAN_ERR_SAPHO, "step_fast");
    }
    *b = 0;
    b = strstr(a, "\n// ****"); // the title of what follows them
    if (b) {
        *b = 0;
    }
    mod_names(a + 1);
    P("\n// ----------------------------------------------------------------------------\n");
    P("// the counted step's modules (SAPHO/processor.sv of YANC %s), renamed --------\n",
      YANC_VERSION);
    P("// ----------------------------------------------------------------------------\n");
    put_renamed(a);
    free(raw);
    free(t);
}
