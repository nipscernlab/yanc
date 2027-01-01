// ----------------------------------------------------------------------------
// yanc -- the driver: one command from the source to the SAPHO processor -------
// ----------------------------------------------------------------------------
// As gcc runs cpp, cc1 and as, yanc runs the YANC tools found next to it:
//
//   yanc prog.cmm        cmmcomp, then asmcomp  -> prog/prog.sv (+ testbench)
//   yanc prog.cpp        cppcomp, then asmcomp
//   yanc -S prog.cmm     the compiler only      -> prog/prog.asm
//   yanc prog/prog.asm   asmcomp only           -> prog/prog.sv
//   yanc --lean prog.cmm the same, then leancomp -> prog/prog_lean.sv (#266)
//   yanc --single prog.cmm the same, then the processor in one file -> prog/prog_single.sv
//   yanc --single --vhdl prog.cmm   and that file in VHDL too -> prog/prog_single.vhd (#275)
//
//   yanc call|serve|manifest   the API, for another program (api.c, #269)
//
// It stops at the Verilog (no simulation) and at the first tool that fails,
// returning that tool's exit code. -v shows each command before it runs.
// ----------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>

#ifdef _WIN32
#include <io.h>
#include <process.h>
#define EXE ".exe"
#define NULL_DEV "NUL"
#else
#include <unistd.h>
#include <sys/wait.h>
#define EXE ""
#define NULL_DEV "/dev/null"
#endif

#include "../yanc_version.h"
#include "../common/exe_dir.h"
#include "../common/yanc_lang.h"
#include "../common/console_utf8.h"
#include "../common/sarif.h"
#include "../common/xstr.h"
#include "api.h"
#include "child.h"

static int lang_en = 1;
#define M(pt, en) (lang_en ? (en) : (pt))

static void usage(FILE *f) {
    fprintf(f,
            M("yanc %s - do fonte ao processador SAPHO\n"
              "\n"
              "Uso:\n"
              "  yanc [opções] <arq.cmm | arq.cpp | arq.asm>\n"
              "  yanc call <método> [parâmetros | -]    uma chamada da API, para outro programa\n"
              "  yanc serve --stdio                     uma sessão da API: um pedido por linha\n"
              "  yanc manifest                          o que a API oferece, em JSON\n"
              "\n"
              "Compila o programa (cmmcomp ou cppcomp) e gera o processador (asmcomp):\n"
              "o Verilog, as memórias e o testbench, na pasta do fonte.\n"
              "Um .asm só é montado, na pasta dele.\n"
              "\n"
              "Opções:\n"
              "  -o <dir>         pasta de saída (padrão: a pasta do fonte)\n"
              "  -S               só compila, para no <nome>.asm\n"
              "  -I <dir>         pasta extra de #include (C++; repetível)\n"
              "  --sarif <arq>    escreve também os erros e avisos de todas as etapas\n"
              "                   em <arq>, como dados (SARIF 2.1.0), para outro programa ler\n"
              "  -f <MHz>         clock do testbench (padrão: 100)\n"
              "  -c <n>           clocks que o testbench simula (padrão: 10000)\n"
              "  --wave-arrays    cada elemento de vetor vira um sinal na forma de onda (C±)\n"
              "  --lean           gera também <nome>_lean.sv, o circuito dedicado do programa,\n"
              "                   sem processador (leancomp), e compara os dois\n"
              "  --lean=size      o mesmo, com o menor circuito; --lean=speed, o padrão, com o\n"
              "                   mais rápido\n"
              "  --no-measure     com --lean: não sintetiza os dois com o Yosys para comparar\n"
              "  --lean-report <arq>  com --lean: escreve também a comparação em <arq>, em JSON\n"
              "  --vhdl           com --single ou --lean: escreve também em VHDL (.vhd) o arquivo\n"
              "                   único que cada um gera\n"
              "  --single         gera também <nome>_single.sv: o processador num arquivo só,\n"
              "                   que não precisa de SAPHO/ nem dos .mif\n"
              "  -v               mostra cada comando antes de rodar\n"
              "  --lang=en|pt     idioma das mensagens (padrão: en, ou YANC_LANG)\n"
              "  -h, --help       mostra esta ajuda e sai\n"
              "  -V, --version    mostra a versão e sai\n",
              "yanc %s - from the source to the SAPHO processor\n"
              "\n"
              "Usage:\n"
              "  yanc [options] <file.cmm | file.cpp | file.asm>\n"
              "  yanc call <method> [params | -]    one call of the API, for another program\n"
              "  yanc serve --stdio                 a session of the API: a request a line\n"
              "  yanc manifest                      what the API offers, in JSON\n"
              "\n"
              "Compiles the program (cmmcomp or cppcomp) and builds the processor\n"
              "(asmcomp): the Verilog, the memories and the testbench, in the source's\n"
              "folder. A .asm is only assembled, in its own folder.\n"
              "\n"
              "Options:\n"
              "  -o <dir>         output folder (default: the source's folder)\n"
              "  -S               compile only, stop at <name>.asm\n"
              "  -I <dir>         extra #include folder (C++; repeatable)\n"
              "  --sarif <file>   also write the errors and warnings of every step to\n"
              "                   <file>, as data (SARIF 2.1.0), for another program to read\n"
              "  -f <MHz>         testbench clock (default: 100)\n"
              "  -c <n>           clocks the testbench simulates (default: 10000)\n"
              "  --wave-arrays    each array element as its own waveform signal (C±)\n"
              "  --lean           also write <name>_lean.sv, the program's dedicated circuit,\n"
              "                   with no processor (leancomp), and compare the two\n"
              "  --lean=size      the same, with the smallest circuit; --lean=speed, the default,\n"
              "                   with the fastest\n"
              "  --no-measure     with --lean: do not synthesize the two with Yosys to compare\n"
              "  --lean-report <file>  with --lean: also write the comparison to <file>, as JSON\n"
              "  --vhdl           with --single or --lean: also write in VHDL (.vhd) the one\n"
              "                   file each of them makes\n"
              "  --single         also write <name>_single.sv: the processor in one file,\n"
              "                   which needs neither SAPHO/ nor the .mif\n"
              "  -v               show each command before it runs\n"
              "  --lang=en|pt     message language (default: en, or YANC_LANG)\n"
              "  -h, --help       show this help and exit\n"
              "  -V, --version    show version and exit\n"),
            YANC_VERSION);
}

static void fail(const char *pt, const char *en, const char *arg) {
    char *text = xasprintf(M(pt, en), arg);
    sarif_text("error", NULL, 0, text);
    fprintf(stderr, "yanc: %s\n", text);
    exit(EXIT_FAILURE);
}

// ---- running a tool --------------------------------------------------------

#define MAX_ARGS 64
static const char *cmd[MAX_ARGS];
static int ncmd;
static int verbose = 0;

static void arg(const char *a) {
    if (ncmd >= MAX_ARGS - 1) {
        fail("argumentos demais", "too many arguments", "");
    }
    cmd[ncmd++] = a;
    cmd[ncmd] = NULL;
}

static void tool(const char *name) {
    static char path[4][4096];
    static int k = 0;
    char *p = path[k++ & 3];
    snprintf(p, sizeof(path[0]), "%s/%s%s", exe_dir(), name, EXE);
    ncmd = 0;
    arg(p);
}

// runs the tool and returns its exit code
static int run_rc(void) {
    if (verbose) {
        for (int i = 0; i < ncmd; i++) {
            printf(strchr(cmd[i], ' ') ? "%s\"%s\"" : "%s%s", i ? " " : "", cmd[i]);
        }
        printf("\n");
        fflush(stdout);
    }
    fflush(stdout);
    fflush(stderr);
    int rc;
#ifdef _WIN32
    const char *q[MAX_ARGS];
    for (int i = 0; i <= ncmd; i++) {
        q[i] = cmd[i] ? child_quote(cmd[i]) : NULL;
    }
    rc = (int)_spawnv(_P_WAIT, cmd[0], q);
    if (rc == -1) {
        fail("não achei %s", "can't run %s", cmd[0]);
    }
#else
    pid_t pid = fork();
    if (pid < 0) {
        fail("não deu pra rodar %s", "can't run %s", cmd[0]);
    }
    if (pid == 0) {
        execv(cmd[0], (char *const *)cmd);
        perror(cmd[0]);
        _exit(127);
    }
    int st;
    if (waitpid(pid, &st, 0) < 0) {
        fail("não deu pra esperar %s", "can't wait for %s", cmd[0]);
    }
    rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
#endif
    return rc;
}

// the same, and what the tool found goes to the log of --sarif: the tool
// writes its own to a file beside it, which is read and removed
static char *log_part = NULL;

static int run_logged(void) {
    if (log_part) {
        arg("--sarif");
        arg(log_part);
    }
    int rc = run_rc();
    if (log_part) {
        sarif_take(log_part);
    }
    return rc;
}

static void run(void) {
    int rc = run_logged();
    if (rc != 0) {
        exit(rc);
    }
}

// the same with nothing printed: a step the user has already seen the messages of
static int run_quiet(void) {
    fflush(stdout);
    fflush(stderr);
    int o = dup(1), e = dup(2), n = open(NULL_DEV, O_WRONLY), rc;
    if (o < 0 || e < 0 || n < 0) {
        fail("não abri %s", "can't open %s", NULL_DEV);
    }
    dup2(n, 1);
    dup2(n, 2);
    close(n);
    rc = run_rc();
    dup2(o, 1);
    dup2(e, 2);
    close(o);
    close(e);
    return rc;
}

// ---- main ------------------------------------------------------------------

static const char *ext_of(const char *path) {
    const char *b = path;
    for (const char *c = path; *c; c++) {
        if (*c == '/' || *c == '\\') {
            b = c + 1;
        }
    }
    const char *d = strrchr(b, '.');
    return d ? d : "";
}

// the command line of the front end, and of asmcomp
static void front_cmd(int is_cmm, const char *dir, int wave, int ninc, const char *const *inc,
                      const char *lang, const char *in, int no_pipeln) {
    tool(is_cmm ? "cmmcomp" : "cppcomp");
    arg("-o");
    arg(dir);
    if (wave) {
        arg("--wave-arrays");
    }
    for (int i = 0; i < ninc; i++) {
        arg("-I");
        arg(inc[i]);
    }
    if (no_pipeln) {
        arg("--no-pipeln");
    }
    arg(lang);
    arg(in);
}

static void asm_cmd(const char *freq, const char *clocks, const char *lang, const char *asm_file) {
    tool("asmcomp");
    if (freq) {
        arg("-f");
        arg(freq);
    }
    if (clocks) {
        arg("-c");
        arg(clocks);
    }
    arg(lang);
    arg(asm_file);
}

// 1 when the processor in the file has pipeline options (asmcomp writes the
// parameter only then)
static int has_pipeln(const char *v) {
    char line[4096];
    int hit = 0;
    FILE *f = fopen(v, "r");
    if (!f) {
        fail("não abri %s", "can't open %s", v);
    }
    while (!hit && fgets(line, sizeof line, f)) {
        hit = !strncmp(line, ".PIPELN(", 8) && line[8] != '0';
    }
    fclose(f);
    return hit;
}

// the single file <name>_<what>.sv in VHDL (#275)
static void vhdl_cmd(const char *dir, const char *name, const char *what, const char *lang) {
    static char v[2 * 4096 + 16];
    snprintf(v, sizeof(v), "%s/%s_%s.sv", dir, name, what);
    tool("vhdlcomp");
    arg(lang);
    arg(v);
    run();
}

int main(int argc, char **argv) {
    console_utf8();
    lang_en = yanc_lang(&argc, argv, "yanc");
    const char *lang = lang_en ? "--lang=en" : "--lang=pt";
    int api_rc = api_main(argc, argv);
    if (api_rc >= 0) {
        return api_rc;
    }

    const char *in = NULL, *out = NULL, *freq = NULL, *clocks = NULL, *sarif = NULL, *report = NULL;
    const char *inc[MAX_ARGS / 4];
    int ninc = 0;
    int only_asm = 0, wave = 0, lean = 0, lean_size = 0, single = 0, no_measure = 0, vhdl = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        int has = i + 1 < argc;
        if (!strcmp(a, "-o") && has) {
            out = argv[++i];
        } else if (!strcmp(a, "-I") && has) {
            if (ninc >= MAX_ARGS / 4) {
                fail("-I demais", "too many -I", "");
            }
            inc[ninc++] = argv[++i];
        } else if (!strcmp(a, "-f") && has) {
            freq = argv[++i];
        } else if (!strcmp(a, "-c") && has) {
            clocks = argv[++i];
        } else if (!strcmp(a, "--sarif") && has) {
            sarif = argv[++i];
        } else if (!strcmp(a, "-S")) {
            only_asm = 1;
        } else if (!strcmp(a, "--wave-arrays")) {
            wave = 1;
        } else if (!strcmp(a, "--lean") || !strcmp(a, "--lean=speed")) {
            lean = 1;
            lean_size = 0;
        } else if (!strcmp(a, "--lean=size")) {
            lean = lean_size = 1;
        } else if (!strncmp(a, "--lean=", 7)) {
            fail("--lean=%s não existe: é --lean=speed ou --lean=size",
                 "there is no --lean=%s: it is --lean=speed or --lean=size", a + 7);
        } else if (!strcmp(a, "--single")) {
            single = 1;
        } else if (!strcmp(a, "--no-measure")) {
            no_measure = 1;
        } else if (!strcmp(a, "--lean-report") && has) {
            report = argv[++i];
        } else if (!strcmp(a, "--vhdl")) {
            vhdl = 1;
        } else if (!strcmp(a, "-v")) {
            verbose = 1;
        } else if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
            usage(stdout);
            return 0;
        } else if (!strcmp(a, "-V") || !strcmp(a, "--version")) {
            printf("yanc %s\n", YANC_VERSION);
            return 0;
        } else if (a[0] != '-' && !in) {
            in = a;
        } else {
            fprintf(stderr, M("yanc: opção desconhecida '%s'\n", "yanc: unknown option '%s'\n"), a);
            usage(stderr);
            return 1;
        }
    }
    if (!in) {
        usage(stderr);
        return 1;
    }
    if (sarif) {
        sarif_open(sarif, in, "yanc", YANC_VERSION);
        log_part = xasprintf("%s.part", sarif);
    }

    const char *ext = ext_of(in);
    int is_cmm = !strcmp(ext, ".cmm"), is_cpp = !strcmp(ext, ".cpp"), is_asm = !strcmp(ext, ".asm");
    if (!is_cmm && !is_cpp && !is_asm) {
        fail("não sei o que fazer com '%s' (um .cmm, .cpp ou .asm)",
             "don't know what to do with '%s' (a .cmm, .cpp or .asm)", in);
    }
    if (ninc && !is_cpp) {
        fail("-I é só para C++ (%s)", "-I is for C++ only (%s)", in);
    }
    if (wave && !is_cmm) {
        fail("--wave-arrays é só para C± (%s)", "--wave-arrays is for C± only (%s)", in);
    }
    if (is_asm && out) {
        fail("um .asm é montado na pasta dele, sem -o (%s)",
             "a .asm is assembled in its own folder, no -o (%s)", in);
    }
    if (is_asm && only_asm) {
        fail("-S num .asm não tem o que fazer (%s)", "-S on a .asm has nothing to do (%s)", in);
    }
    if (lean && only_asm) {
        fail("--lean precisa do processador, e -S para no assembly (%s)",
             "--lean needs the processor, and -S stops at the assembly (%s)", in);
    }
    if (single && only_asm) {
        fail("--single precisa do processador, e -S para no assembly (%s)",
             "--single needs the processor, and -S stops at the assembly (%s)", in);
    }
    if (vhdl && !lean && !single) {
        fail("--vhdl é do --single ou do --lean (%s)", "--vhdl goes with --single or --lean (%s)",
             in);
    }
    if (no_measure && !lean) {
        fail("--no-measure é do --lean (%s)", "--no-measure goes with --lean (%s)", in);
    }

    char *name = path_stem(in);
    char dir[4096], asm_file[2 * 4096 + 8];
    if (is_asm) {
        snprintf(asm_file, sizeof(asm_file), "%s", in);
        const char *b = in;
        for (const char *c = in; *c; c++) {
            if (*c == '/' || *c == '\\') {
                b = c;
            }
        }
        if (b == in) {
            snprintf(dir, sizeof(dir), ".");
        } else {
            snprintf(dir, sizeof(dir), "%.*s", (int)(b - in), in);
        }
    } else {
        // the default is the source's own folder (#199): the processor beside
        // its program, wherever the command runs
        char *src_dir = path_dir(in);
        snprintf(dir, sizeof(dir), "%s", out ? out : src_dir);
        free(src_dir);
        snprintf(asm_file, sizeof(asm_file), "%s/%s.asm", dir, name);

        front_cmd(is_cmm, dir, wave, ninc, inc, lang, in, 0);
        run();
        if (only_asm) {
            printf(M("Assembly pronto: %s\n", "Assembly ready: %s\n"), asm_file);
            sarif_done();
            return 0;
        }
    }

    asm_cmd(freq, clocks, lang, asm_file);
    run();

    if (!strcmp(dir, ".")) {
        printf(M("Processador SAPHO pronto: %s.sv\n", "SAPHO processor ready: %s.sv\n"), name);
    } else {
        printf(M("Processador SAPHO pronto: %s/%s.sv\n", "SAPHO processor ready: %s/%s.sv\n"), dir,
               name);
    }

    // the dedicated circuit, from the processor just built (#266)
    static char top[2 * 4096 + 8];
    snprintf(top, sizeof(top), "%s/%s.sv", dir, name);
    // the processor in one file
    if (single) {
        tool("leancomp");
        arg("--single");
        arg(lang);
        arg(top);
        run();
        if (!strcmp(dir, ".")) {
            printf(M("Processador num arquivo só: %s_single.sv\n",
                     "Processor in one file: %s_single.sv\n"),
                   name);
        } else {
            printf(M("Processador num arquivo só: %s/%s_single.sv\n",
                     "Processor in one file: %s/%s_single.sv\n"),
                   dir, name);
        }
        if (vhdl) {
            vhdl_cmd(dir, name, "single", lang);
        }
    }
    if (lean) {
        // #PIPELN cuts the processor's paths and fills the program with slots,
        // and the circuit has neither: it is made from the program compiled
        // without the directive, in the same folder, and then the processor
        // is written again as it was asked for. An .asm has its slots already:
        // leancomp says so.
        int again = !is_asm && has_pipeln(top), rc;
        if (again) {
            printf(M("O circuito dedicado não usa o #PIPELN: ele sai do programa sem a diretiva, e "
                     "a comparação é com o processador sem ela.\n",
                     "The dedicated circuit does not use #PIPELN: it is made from the program "
                     "without the directive, and compared with the processor without it.\n"));
            front_cmd(is_cmm, dir, wave, ninc, inc, lang, in, 1);
            rc = run_quiet();
            if (rc == 0) {
                asm_cmd(freq, clocks, lang, asm_file);
                rc = run_quiet();
            }
            if (rc != 0) {
                fail("não compilei %s sem o #PIPELN", "can't compile %s without #PIPELN", in);
            }
        }
        tool("leancomp");
        if (lean_size) {
            arg("--size");
        }
        if (report) {
            arg("--report");
            arg(report);
        }
        if (no_measure) {
            arg("--no-measure");
        }
        arg(lang);
        arg(top);
        rc = run_logged();
        if (again) {
            front_cmd(is_cmm, dir, wave, ninc, inc, lang, in, 0);
            int back = run_quiet();
            if (back == 0) {
                asm_cmd(freq, clocks, lang, asm_file);
                back = run_quiet();
            }
            if (back != 0) {
                fail("não escrevi de novo o processador de %s",
                     "can't write the processor of %s again", in);
            }
        }
        if (rc != 0) {
            exit(rc);
        }
        if (!strcmp(dir, ".")) {
            printf(M("Circuito dedicado pronto: %s_lean.sv\n",
                     "Dedicated circuit ready: %s_lean.sv\n"),
                   name);
        } else {
            printf(M("Circuito dedicado pronto: %s/%s_lean.sv\n",
                     "Dedicated circuit ready: %s/%s_lean.sv\n"),
                   dir, name);
        }
        if (vhdl) {
            vhdl_cmd(dir, name, "lean", lang);
        }
    }
    sarif_done();
    return 0;
}
