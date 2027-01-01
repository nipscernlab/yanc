/* sapho_iss: an instruction-set simulator of SAPHO (GitHub issue #32).

   It runs the program asmcomp built, from the two memory images
   (<proc>_inst.mif, <proc>_data.mif) and the parameters of the generated
   top (<proc>.sv), and prints what a testbench can see of the processor,
   cycle by cycle:

       <cycle> F <addr>          the instruction address fetched
       <cycle> W <addr> <word>   a data-memory write
       <cycle> I <port>          an input read
       <cycle> O <port> <word>   an output
       <cycle> D <words>         the data stack's depth, when it changes
       <cycle> R <words>         the instruction stack's depth, when it changes
       <cycle> T <link> <word>   the partner of a TOM link takes the word offered

   Scripts/iss/tb_iss.v prints the same lines from the RTL, and
   Scripts/iss/iss_diff.sh compares the two. Cycle 0 is the first cycle out
   of reset; words are hexadecimal, NUBITS wide.

   What each instruction does is written here from Compilers/common/isa.tsv
   (its acc, stack, opnd, flow and io columns), not from instr_dec.sv or
   core.sv, so a decoder or a core that does something else shows up as a
   difference. What the ALU computes is the meaning Scripts/hw/tb_ula.v checks
   the ALU against (its ref_* functions), ported to C. The timing is the
   processor's own, as core.sv documents it, because the trace is compared
   cycle by cycle: one instruction a cycle; a jump decided in decode, with no
   slot after it; the word at address 0 fetched on the reset edges and
   executed in cycle 0, the PC register then 1; OUT seen a cycle after its
   decode (io_ctrl registers it); the write of INC a cycle after its decode
   (#203); QUO, REM and F_QUO reading the division started STG-1 cycles
   before (#113); TOM and CAD jumping to themselves until the partner's bit,
   through two flip-flops unless the link is #LKSYNC, lets them go on (#222).
   With #PIPELN option 2 (#237) an MLT keeps the acc in its own cycle and
   the cycle after it gives the product, whatever the instruction there
   did; with option 4 (#240) an instruction whose result goes through the
   float normaliser does the same (option 1 changes no instruction's
   meaning: asmcomp's NOPs keep it).

   TOM k and CAD k talk to a partner modelled here and in tb_iss.v alike (the
   links section below): on a TOM link it takes each word offered after a
   number of cycles, on a CAD link it offers word after word, each a number
   of cycles after the one before was taken; the numbers and the words are a
   function of the transfer's count, the link and the salt (-l). With -p the
   partner comes from a file instead, for a program that talks to a circuit
   (#222, F43).

   Not modelled: a stack that overflows or underflows, a data address past
   the memory, a float at #FROUND 1 or 2 that is not normalized or the
   canonical zero, an F_DIV at #FROUND 0 with a divisor that is not
   normalized (tb_ula.v leaves these undefined). The ISS stops with an error
   on the first two; the others are the generator's to avoid
   (Scripts/iss/rand_asm.py). An interrupt leaves the links as they are, as
   core.sv does (#188), but the generator never writes both, so that is not
   checked.

   Usage: sapho_iss <proc.sv> <inst.mif> <data.mif> [-n cycles] [-i c1,c2,...] [-l salt]
                    [-p partner] [-d dir] [-o dir] [-q] [-h]
     -n  cycles to run (default: until the halt loop, a JMP to itself, has
         run 4 cycles; the count is printed on stderr as "cycles N")
     -i  cycles in which the interrupt pin is high (#ITRAD programs)
     -l  the salt of the links' partner (tb_iss.v's +LS), default 0
     -p  the links' partner read from a file (tb_iss.v's +P), in place of
         the seeded one (the partner file section below)
     -d  run the program on its files, as the testbench asmcomp writes runs
         it (the files section below): the input ports read dir/input_N.txt,
         the CAD links dir/cade_k.txt
     -o  the folder output_N.txt and toma_k.txt go to with -d (default: .)
     -q  no trace on stdout
     -h  print on stderr the cycles where an interrupt shows the most: "inc C"
         where INC or P_INC is in decode (the pulse drops its write), "stk C"
         where the data stack holds words (the pulse empties it)

   A depth is the stack's before the cycle's instruction: the words left by
   the cycles before it, as the stack's counter holds them.

   The input ports read in(k, port) for the k-th read of the run, the same
   function tb_iss.v uses (iss_in below), or with -d the program's files.

   Files (-d, #226). The run is the generated <prname>_tb.sv's (hdl.c), so
   that a program gives here the output_N.txt the simulation gives:
     - INN on port N, and each word BIN asks of it, reads the next
       integer of input_N.txt, in decimal; when the file ends, or there is
       none, the port keeps the last word (0 before the first), as the
       testbench's in_N does;
     - each word an OUT or a BOT puts out on port N is a line of output_N.txt,
       in signed decimal; a port the program writes has its file, empty if
       the run never gets there;
     - the partner of CAD link k offers the next integer of cade_k.txt as
       soon as the last word was taken; when the file ends, a CAD k that
       waits stops the run (the testbench would wait for ever), and so
       does a CDB (#262), which takes a word per handshake;
     - the partner of TOM link k takes each word as soon as it sees it, and
       writes it to toma_k.txt in signed decimal, and each word of a TMB's
       stream on a #LKSYNC link. TMB and CDB run only this way.
   Not modelled: the peripherals of SAPHO/ (the text screens, the keyboard,
   the FIFOs) and the interrupt pin, which the testbench holds low. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>

typedef uint32_t u32;
typedef int64_t i64;
typedef uint64_t u64;
typedef uint64_t word; /* a word of the processor, up to 64 bits, the bits above NUBITS at zero */
typedef __int128 i128;
typedef unsigned __int128 u128;

static int quiet; /* -q: no trace */

/* one line of the trace on stdout */
static void tr(const char *fmt, ...) {
    va_list ap;
    if (quiet) {
        return;
    }
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

/* ------------------------------------------------------------ parameters --- */

static int NU = 32, MAN = 23, EXP = 8, NBOPER = 9, MDATAS = 64, MINSTS = 64;
static int SDEPTH = 8, DDEPTH = 8, FFTSIZ = 3, FROUND = 0, ITRADD = 0;
static int PIPELN = 0; /* #PIPELN options (#237, #240): 2 the product of an MLT comes a cycle later,
                          4 a normalised result */
static int CKSTEP =
    1; /* clocks a step (#CKSTEP, #270): the result is the same, the run counts steps */
static i64 NUGAIN = 128;
static int HAS_DIV = 0; /* DIV, S_DIV, MOD or S_MOD: F_DIV shares their array */
static int NLINK = 0;
static u64 TOMS = 0, CADS = 0, LSYNC = 0; /* the links (bit k: link k) */
#define BIT(m, k) ((int)(((m) >> (k)) & 1))
static int MDATAW, MINSTW;
static word MASK;

static int clog2(int n) {
    int b = 0;
    while ((1 << b) < n) {
        b++;
    }
    return b;
}

static void die(const char *m, long c) {
    fprintf(stderr, "sapho_iss: %s (cycle %ld)\n", m, c);
    exit(2);
}

/* ".NAME(value)" in the generated top; returns 1 when found */
static int vparam(const char *text, const char *name, long *v) {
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

/* ".NAME(<n>'b<bits>)" in the generated top: the bits as a mask, 0 when absent */
static u64 vbits(const char *text, const char *name) {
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
        m = (m << 1) | (*p - '0');
    }
    return m;
}

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    long n;
    char *b;
    if (!f) {
        fprintf(stderr, "sapho_iss: cannot open %s\n", path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc(n + 1);
    if (fread(b, 1, n, f) != (size_t)n) {
        fprintf(stderr, "sapho_iss: cannot read %s\n", path);
        exit(2);
    }
    b[n] = 0;
    fclose(f);
    return b;
}

static void read_params(const char *vfile) {
    char *t = slurp(vfile);
    long v;
    if (vparam(t, "NUBITS", &v)) {
        NU = v;
    }
    if (vparam(t, "NBMANT", &v)) {
        MAN = v;
    }
    if (vparam(t, "NBEXPO", &v)) {
        EXP = v;
    }
    if (vparam(t, "NBOPER", &v)) {
        NBOPER = v;
    }
    if (vparam(t, "NUGAIN", &v)) {
        NUGAIN = v;
    }
    if (vparam(t, "MDATAS", &v)) {
        MDATAS = v;
    }
    if (vparam(t, "MINSTS", &v)) {
        MINSTS = v;
    }
    if (vparam(t, "SDEPTH", &v)) {
        SDEPTH = v;
    }
    if (vparam(t, "DDEPTH", &v)) {
        DDEPTH = v;
    }
    if (vparam(t, "FFTSIZ", &v)) {
        FFTSIZ = v;
    }
    if (vparam(t, "FROUND", &v)) {
        FROUND = v;
    }
    if (vparam(t, "PIPELN", &v)) {
        PIPELN = v;
    }
    if (vparam(t, "CKSTEP", &v)) {
        CKSTEP = v;
    }
    if (vparam(t, "ITRADD", &v)) {
        ITRADD = v;
    }
    HAS_DIV = (vparam(t, "DIV", &v) && v) || (vparam(t, "S_DIV", &v) && v) ||
              (vparam(t, "MOD", &v) && v) || (vparam(t, "S_MOD", &v) && v);
    if (vparam(t, "NLINK", &v)) {
        NLINK = v;
    }
    TOMS = vbits(t, "TOMS");
    CADS = vbits(t, "CADS");
    LSYNC = vbits(t, "LSYNC");
    if (NLINK > 64) {
        die("more than 64 links", -1);
    }
    free(t);
    MDATAW = clog2(MDATAS);
    MINSTW = clog2(MINSTS);
    MASK = (NU >= 64) ? ~(word)0 : ((word)1 << NU) - 1;
}

/* a .mif: one binary word a line */
static word *read_mif(const char *path, int n) {
    char *t = slurp(path), *p = t;
    word *m = calloc(n, sizeof *m);
    int i = 0;
    while (*p && i < n) {
        word w = 0;
        int any = 0;
        while (*p == '0' || *p == '1') {
            w = (w << 1) | (word)(*p - '0');
            p++;
            any = 1;
        }
        if (any) {
            m[i++] = w;
        }
        while (*p && *p != '0' && *p != '1') {
            p++;
        }
    }
    free(t);
    return m;
}

/* --------------------------------------------------------------- words --- */

static i64 sx(word w) {
    return (i64)(w << (64 - NU)) >> (64 - NU);
}
static word wd(i128 v) {
    return (word)v & MASK;
}

/* the input ports: the k-th read of the run, at port p; small numbers a
   quarter of the time, any word otherwise (tb_iss.v computes the same) */
static word iss_in(u32 k, u32 p) {
    u32 h = k * 2654435761u ^ (p * 40503u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    if ((h & 3) == 0) {
        return wd((i64)((h >> 8) % 33) - 16);
    }
    return wd(h);
}

/* ---------------------------------------------------------------- links --- */
/* The partner of every link (#222), the same as tb_iss.v's. On a TOM link it
   is a reader: once it sees my T differ from its C it waits lk_delay cycles,
   then reads toma_dado and flips its C. On a CAD link it is a writer: once it
   sees my C equal to its T it waits lk_delay cycles, then puts the next word
   on cade_dado and flips its T. It sees my bits as they are (it runs on my
   clock); I see its bits through two flip-flops unless the link is #LKSYNC. */

static u32 lk_hash(u32 a, u32 b) {
    u32 h = a * 2654435761u ^ (b * 40503u) ^ 0x9e3779b9u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

static u32 lk_salt;

/* the cycles the partner waits before the j-th transfer on link k (dir 0:
   it takes, 1: it offers): none a quarter of the time, 1 to 6 otherwise */
static int lk_delay(u32 j, int k, int dir) {
    u32 h = lk_hash(j ^ (lk_salt * 7919u), 64u + 4u * (u32)k + (u32)dir);
    return ((h & 3) == 0) ? 0 : (int)(((h >> 8) % 6) + 1);
}

/* the j-th word the partner offers on link k */
static word lk_word(u32 j, int k) {
    return iss_in(j ^ (lk_salt * 7919u), 16u + (u32)k);
}

/* ---------------------------------------------------------------- float --- */
/* value = mantissa * 2^(exponent - MAN), no hidden bit (docs/floating-point.md);
   everything below is Scripts/hw/tb_ula.v's reference, in C */

static int EMIN, EMAX;
static u32 ZERO, MMASK, EMASK;

static int f_sgn(u32 w) {
    return (w >> (MAN + EXP)) & 1;
}
static int f_exp(u32 w) {
    int e = (w >> MAN) & EMASK;
    return (e & (1 << (EXP - 1))) ? e - (1 << EXP) : e;
}
static u32 f_man(u32 w) {
    return w & MMASK;
}
static u32 f_word(int s, int e, u32 m) {
    return ((u32)s << (MAN + EXP)) | (((u32)e & EMASK) << MAN) | (m & MMASK);
}

static u32 fword(int s, int e, u32 m) {
    return (FROUND != 0 && (m & MMASK) == 0) ? f_word(0, e, m) : f_word(s, e, m);
}

static int msb128(u128 x) {
    int p = -1;
    while (x) {
        p++;
        x >>= 1;
    }
    return p;
}

/* M * 2^(E - MAN), encoded; mode 2 rounds to the nearest, ties to even, 1
   truncates, both saturating and flushing to the canonical zero; mode 0
   truncates and wraps the exponent */
static u32 pack(int mode, int s, u128 M, i64 E) {
    u128 q, rem, half, one = 1;
    i64 ee;
    int p, k;
    if (M == 0) {
        return ZERO;
    }
    p = msb128(M);
    k = p - (MAN - 1);
    if (k > 0) {
        q = M >> k;
        rem = M & ((one << k) - 1);
        half = one << (k - 1);
        if (mode == 2 && (rem > half || (rem == half && (q & 1)))) {
            q = q + 1;
        }
        ee = E + k;
        if ((q >> MAN) & 1) {
            q >>= 1;
            ee++;
        }
    } else {
        q = M << (-k);
        ee = E + k;
    }
    if (mode == 0) {
        return f_word(s, (int)ee, (u32)q);
    }
    if (ee > EMAX) {
        return f_word(s, EMAX, MMASK);
    }
    if (ee < EMIN) {
        return ZERO;
    }
    return f_word(s, (int)ee, (u32)q);
}

static u32 neg_f(u32 x) {
    return x ^ (1u << (MAN + EXP));
}

/* x + y; level 2 the exact sum, rounded (computed on the normalized operands
   with guard bits and a sticky bit, which rounds as the exact sum does);
   levels 0 and 1 as ula_denorm aligns them */
static u32 ref_fadd(u32 x, u32 y) {
    int ex = f_exp(x), ey = f_exp(y), sx_ = f_sgn(x), sy = f_sgn(y), sr;
    if (FROUND == 2) {
        u64 mx = f_man(x), my = f_man(y);
        i64 nx = ex, ny = ey, d;
        u128 A, B, S;
        const int G = 2 * MAN + 6;
        if (mx == 0 && my == 0) {
            return ZERO;
        }
        if (mx == 0) {
            return pack(2, sy, my, ey);
        }
        if (my == 0) {
            return pack(2, sx_, mx, ex);
        }
        while (!((mx >> (MAN - 1)) & 1)) {
            mx <<= 1;
            nx--;
        }
        while (!((my >> (MAN - 1)) & 1)) {
            my <<= 1;
            ny--;
        }
        if (nx < ny) {
            u64 t = mx;
            mx = my;
            my = t;
            i64 te = nx;
            nx = ny;
            ny = te;
            int ts = sx_;
            sx_ = sy;
            sy = ts;
        }
        d = nx - ny;
        A = (u128)mx << G;
        if (d <= G) {
            B = ((u128)my << G) >> d;
        } else {
            B = 1; /* below every bit kept: a sticky */
        }
        if (sx_ == sy) {
            S = A + B;
            sr = sx_;
        } else if (A >= B) {
            S = A - B;
            sr = sx_;
        } else {
            S = B - A;
            sr = sy;
        }
        return pack(2, sr, S, nx - G);
    } else {
        int eb, sh, sb, ss;
        u32 mb, ms, al, T;
        if (ex < ey) {
            eb = ey;
            sh = ey - ex;
            sb = sy;
            ss = sx_;
            mb = f_man(y);
            ms = f_man(x);
        } else {
            eb = ex;
            sh = ex - ey;
            sb = sx_;
            ss = sy;
            mb = f_man(x);
            ms = f_man(y);
        }
        al = (sh >= MAN) ? 0 : (ms >> sh);
        if (sb == ss) {
            T = mb + al;
            sr = sb;
        } else if (mb >= al) {
            T = mb - al;
            sr = sb;
        } else {
            T = al - mb;
            sr = ss;
        }
        if (FROUND == 1) {
            return pack(1, sr, T, eb);
        }
        if (T == 1) {
            return f_word(sr, EMIN, 0); /* the legacy -0.0 */
        }
        return pack(0, sr, T >> 1, (i64)eb + 1);
    }
}

static u32 ref_fmlt(u32 x, u32 y) {
    u128 P = (u128)f_man(x) * f_man(y);
    int s = f_sgn(x) ^ f_sgn(y);
    if (FROUND == 0) {
        return pack(0, s, P >> MAN, (i64)f_exp(x) + f_exp(y) + MAN);
    }
    return pack(FROUND, s, P, (i64)f_exp(x) + f_exp(y));
}

static u32 ref_i2f(u32 x) {
    if (FROUND == 0) {
        i64 lo = (i64)((u64)x << (64 - MAN)) >> (64 - MAN);
        u64 lm = (lo < 0) ? (u64)(-lo) : (u64)lo;
        return pack(0, lo < 0, lm & MMASK, 0);
    } else {
        i64 v = sx(x);
        u64 mg = (v < 0) ? (u64)(-v) : (u64)v;
        return pack(FROUND, v < 0, mg, 0);
    }
}

static u32 ref_frot(u32 x) {
    int h = (f_exp(x) + (MAN - 1)) / 2;
    return pack(FROUND, f_sgn(x), 1, h);
}

static u32 ref_fdiv(u32 x, u32 y) {
    int sq = f_sgn(x) ^ f_sgn(y);
    u128 A, Q, R;
    if (FROUND != 0 && f_man(y) == 0) {
        return f_word(sq, EMAX, MMASK);
    }
    if (FROUND == 0) {
        if (f_man(y) == 0) {
            die("F_DIV by a zero mantissa at #FROUND 0 is not defined", -1);
        }
        A = (u128)f_man(x) << (MAN - 1);
        Q = A / f_man(y);
        if (Q == 0) {
            return f_word(sq, EMIN, 0);
        }
        return pack(0, sq, Q, (i64)f_exp(x) - f_exp(y) - MAN + 1);
    }
    A = (u128)f_man(x) << (2 * MAN + 8);
    Q = A / f_man(y);
    R = A % f_man(y);
    Q = (Q << 1) | (R != 0);
    return pack(FROUND, sq, Q, (i64)f_exp(x) - f_exp(y) - (2 * MAN + 8) - 1);
}

static u32 ref_xpo(u32 w) {
    if ((w & ((1u << (MAN + EXP)) - 1)) == 0) {
        return 0;
    }
    return wd(f_exp(w) + (MAN - 1));
}

static u32 ref_f2i(u32 w) {
    int e = f_exp(w), s = f_sgn(w);
    u64 m = f_man(w), mag;
    int big = 0;
    if (e >= 0) {
        if (m && msb128(m) + e >= NU - 1) {
            big = 1;
        }
        mag = (e >= 64 - MAN) ? 0 : (m << e);
    } else {
        mag = (-e >= 64) ? 0 : (m >> (-e));
        if (mag >> (NU - 1)) {
            big = 1;
        }
    }
    if (FROUND != 0 && big) {
        return s ? (1u << (NU - 1)) : (MASK >> 1);
    }
    if (FROUND != 0) {
        return s ? wd(-(i64)mag) : wd((i64)mag);
    }
    /* level 0 wraps: the low NUBITS bits of the integer */
    mag &= MASK;
    if (e >= 0 && e >= NU) {
        mag = 0;
    }
    return s ? wd(-(i64)mag) : wd((i64)mag);
}

static u32 ref_scl(u32 kw, u32 w) {
    i64 e = (i64)f_exp(w) + sx(kw);
    if (f_man(w) == 0) {
        return (FROUND != 0) ? ZERO : f_word(f_sgn(w), EMIN, 0);
    }
    if (FROUND != 0 && e < EMIN) {
        return ZERO;
    }
    if (FROUND != 0 && e > EMAX) {
        return f_word(f_sgn(w), EMAX, MMASK);
    }
    if (e > EMAX) {
        e = EMAX;
    }
    if (e < EMIN) {
        e = EMIN;
    }
    return f_word(f_sgn(w), (int)e, f_man(w));
}

static double fval(u32 w) {
    double v = ldexp((double)f_man(w), f_exp(w) - MAN);
    return f_sgn(w) ? -v : v;
}

/* --------------------------------------------------------- integer ALU --- */

static word shl(word a, word b) {
    return (b >= (u32)NU) ? 0 : wd((i128)(a << b));
}
static word shr(word a, word b) {
    return (b >= (u32)NU) ? 0 : (a & MASK) >> b;
}
static word srs(word a, word b) {
    return (b >= (u32)NU) ? wd(sx(a) < 0 ? -1 : 0) : wd(sx(a) >> b);
}
static word iabs(word a) {
    return sx(a) < 0 ? wd(-(i128)sx(a)) : a;
}
static word b2w(int b) {
    return b ? 1 : 0;
}

static word idiv(word a, word b) {
    i64 x = sx(a), y = sx(b);
    if (y == 0) {
        return wd(x < 0 ? 1 : -1); /* #34 */
    }
    return wd((i128)x / y); /* i128: INT_MIN / -1 wraps in wd */
}

static word imod(word a, word b) {
    i64 x = sx(a), y = sx(b);
    if (y == 0) {
        return a;
    }
    return wd((i128)x % y);
}

/* ----------------------------------------------------------- the opcodes --- */

enum {
    NOP = 0,
    LOD,
    P_LOD,
    LDI,
    ILI,
    SET,
    SET_P,
    STI,
    ISI,
    PSH,
    POP,
    INN,
    F_INN,
    P_INN,
    PF_INN,
    OUT,
    JMP,
    JIZ,
    JNZ,
    CAL,
    RET,
    TOM,
    CAD,
    ADD,
    S_ADD,
    MLT,
    S_MLT,
    DIV,
    S_DIV,
    MOD,
    S_MOD,
    SGN,
    S_SGN,
    F_ADD,
    SF_ADD,
    F_SU1,
    F_SU2,
    SF_SU1,
    SF_SU2,
    F_MLT,
    SF_MLT,
    F_DIV,
    SF_DIV,
    F_SGN,
    SF_SGN,
    F_SCL,
    SF_SCL,
    NEG,
    NEG_M,
    P_NEG_M,
    ABS,
    ABS_M,
    P_ABS_M,
    PST,
    PST_M,
    P_PST_M,
    NRM,
    NRM_M,
    P_NRM_M,
    INV,
    INV_M,
    P_INV_M,
    LIN,
    LIN_M,
    P_LIN_M,
    F_NEG,
    F_NEG_M,
    PF_NEG_M,
    F_ABS,
    F_ABS_M,
    PF_ABS_M,
    F_PST,
    F_PST_M,
    PF_PST_M,
    F_ROT,
    XPO,
    XPO_M,
    I2F,
    I2F_M,
    P_I2F_M,
    F2I,
    F2I_M,
    P_F2I_M,
    AND,
    S_AND,
    ORR,
    S_ORR,
    XOR,
    S_XOR,
    LAN,
    S_LAN,
    LOR,
    S_LOR,
    LES,
    S_LES,
    GRE,
    S_GRE,
    EQU,
    S_EQU,
    F_LES,
    SF_LES,
    F_GRE,
    SF_GRE,
    SHL,
    S_SHL,
    SHR,
    S_SHR,
    SRS,
    S_SRS,
    INC,
    P_INC,
    QUO,
    REM,
    F_QUO,
    MLH,
    S_MLH,
    BOT,
    BIN,
    TMB,
    CDB,
    NOPCODES
};

/* an instruction that reads or writes the float format */
static int is_float_op(int op) {
    switch (op) {
    case F_INN:
    case PF_INN:
    case F_ADD:
    case SF_ADD:
    case F_SU1:
    case F_SU2:
    case SF_SU1:
    case SF_SU2:
    case F_MLT:
    case SF_MLT:
    case F_DIV:
    case SF_DIV:
    case F_SGN:
    case SF_SGN:
    case F_SCL:
    case SF_SCL:
    case F_NEG:
    case F_NEG_M:
    case PF_NEG_M:
    case F_ABS:
    case F_ABS_M:
    case PF_ABS_M:
    case F_PST:
    case F_PST_M:
    case PF_PST_M:
    case F_ROT:
    case XPO:
    case XPO_M:
    case I2F:
    case I2F_M:
    case P_I2F_M:
    case F2I:
    case F2I_M:
    case P_F2I_M:
    case F_LES:
    case SF_LES:
    case F_GRE:
    case SF_GRE:
    case F_QUO:
        return 1;
    }
    return 0;
}

/* a two-operand operation: a is the memory word or the stack's top (in1),
   b the accumulator (in2); the result goes to the accumulator */
static word binop(int op, word a, word b) {
    switch (op) {
    case ADD:
    case S_ADD:
        return wd((i128)sx(a) + sx(b));
    case MLT:
    case S_MLT:
        return wd((i128)sx(a) * sx(b));
    case MLH:
    case S_MLH:
        return wd(((i128)sx(a) * sx(b)) >>
                  NU); /* the high word of the 2*NUBITS-bit product (#241) */
    case SGN:
    case S_SGN:
        return (sx(a) < 0) ? wd(-(i128)sx(iabs(b))) : iabs(b);
    case F_ADD:
    case SF_ADD:
        return ref_fadd(a, b);
    case F_SU1:
    case SF_SU1:
        return ref_fadd(neg_f(a), b); /* acc - in1 */
    case F_SU2:
    case SF_SU2:
        return ref_fadd(a, neg_f(b)); /* in1 - acc */
    case F_MLT:
    case SF_MLT:
        return ref_fmlt(a, b);
    case F_SGN:
    case SF_SGN:
        return fword(f_sgn(a), f_exp(b), f_man(b));
    case F_SCL:
    case SF_SCL:
        return ref_scl(a, b); /* acc * 2^in1 */
    case AND:
    case S_AND:
        return a & b;
    case ORR:
    case S_ORR:
        return a | b;
    case XOR:
    case S_XOR:
        return a ^ b;
    case LAN:
    case S_LAN:
        return b2w(a != 0 && b != 0);
    case LOR:
    case S_LOR:
        return b2w(a != 0 || b != 0);
    case LES:
    case S_LES:
        return b2w(sx(a) < sx(b)); /* in1 < acc */
    case GRE:
    case S_GRE:
        return b2w(sx(a) > sx(b));
    case EQU:
    case S_EQU:
        return b2w(a == b);
    case F_LES:
    case SF_LES:
        return b2w(fval(a) < fval(b));
    case F_GRE:
    case SF_GRE:
        return b2w(fval(a) > fval(b));
    case SHL:
    case S_SHL:
        return shl(a, b); /* in1 shifted by acc */
    case SHR:
    case S_SHR:
        return shr(a, b);
    case SRS:
    case S_SRS:
        return srs(a, b);
    }
    die("binop: not a two-operand opcode", -1);
    return 0;
}

/* a one-operand operation on x (the accumulator, or the memory word for _M) */
static word unop(int op, word x) {
    switch (op) {
    case NEG:
    case NEG_M:
    case P_NEG_M:
        return wd(-(i128)sx(x));
    case ABS:
    case ABS_M:
    case P_ABS_M:
        return iabs(x);
    case PST:
    case PST_M:
    case P_PST_M:
        return sx(x) < 0 ? 0 : x;
    case NRM:
    case NRM_M:
    case P_NRM_M:
        return wd(sx(x) / NUGAIN);
    case INV:
    case INV_M:
    case P_INV_M:
        return wd(~(i64)x);
    case LIN:
    case LIN_M:
    case P_LIN_M:
        return b2w(x == 0);
    case F_NEG:
    case F_NEG_M:
    case PF_NEG_M:
        return fword(!f_sgn(x), f_exp(x), f_man(x));
    case F_ABS:
    case F_ABS_M:
    case PF_ABS_M:
        return x & ((1u << (MAN + EXP)) - 1);
    case F_PST:
    case F_PST_M:
    case PF_PST_M:
        return f_sgn(x) ? ZERO : x;
    case F_ROT:
        return ref_frot(x);
    case XPO:
    case XPO_M:
        return ref_xpo(x);
    case I2F:
    case I2F_M:
    case P_I2F_M:
        return ref_i2f(x);
    case F2I:
    case F2I_M:
    case P_F2I_M:
        return ref_f2i(x);
    }
    die("unop: not a one-operand opcode", -1);
    return 0;
}

/* --------------------------------------------------------------- state --- */

static word *imem, *dmem;
static word acc;
static word *dstk;
static u32 *istk;
static int dsp, isp;
static long cyc;
static u32 nin; /* input reads so far */

/* per link: my side (core.sv) and the partner's; ts/cs are my two flip-flops
   on the partner's C (a TOM link) and T (a CAD link) */
#define MAXLK 64
static struct {
    int T, W, C, ts1, ts2, cs1, cs2; /* mine */
    word off;                        /* the word my last TOM offered */
    int pC, pT, pdt, pdc;            /* the partner's bits, and its waits so far */
    u32 pjt, pjc;
    word pD; /* its transfers so far, and the word it offers */
} lk[MAXLK];

/* The partner read from a file (-p, tb_iss.v's +P), in place of the seeded
   one: what F43 needs to stand in for a circuit. Tokens separated by blanks
   or new lines, numbers in decimal, words in hexadecimal (NUBITS wide):

       tom K LAT        it takes each word offered on TOM link K LAT cycles
                        after it sees it (0: in the cycle it sees it)
       cad K            it offers on CAD link K always (its T is the inverse
                        of my C), the word of the last record or answer, 0
                        before the first
       trig K           each word taken on TOM link K loads the next record
       ask K            each word taken on TOM link K looks up the answers
       rec              starts a record (the first rec is record 0)
       set J W          in the record: CAD link J offers W
       ans K I J W      a word I taken on link K: CAD link J offers W

   A record or an answer changes the words at the end of the cycle in which
   the word is taken. A TOM or CAD on a link the file does not serve stops
   the ISS with a message. */

static int pf_on, pf_tom[MAXLK], pf_lat[MAXLK], pf_cad[MAXLK], pf_trig[MAXLK], pf_ask[MAXLK];
static struct {
    int r, j;
    word w;
} *pf_rec;
static struct {
    int k, j;
    word i, w;
} *pf_ans;
static int pf_nrec, pf_nri, pf_nans, pf_next, pf_warned;

static void pf_bad(const char *path, const char *what) {
    fprintf(stderr, "sapho_iss: %s: %s\n", path, what);
    exit(2);
}

static int pf_link(const char *path, FILE *f) {
    int k;
    if (fscanf(f, "%d", &k) != 1 || k < 0 || k >= MAXLK) {
        pf_bad(path, "a link number from 0 to 63 expected");
    }
    return k;
}

static word pf_word(const char *path, FILE *f) {
    unsigned long long w;
    if (fscanf(f, "%llx", &w) != 1) {
        pf_bad(path, "a hexadecimal word expected");
    }
    return wd(w);
}

static void pf_read(const char *path) {
    FILE *f = fopen(path, "r");
    char tok[64];
    int k, j, cap = 0, acap = 0;
    if (!f) {
        pf_bad(path, "cannot open it");
    }
    pf_on = 1;
    while (fscanf(f, "%63s", tok) == 1) {
        if (!strcmp(tok, "tom")) {
            k = pf_link(path, f);
            if (fscanf(f, "%d", &pf_lat[k]) != 1 || pf_lat[k] < 0) {
                pf_bad(path, "tom K LAT: LAT, 0 or more cycles, expected");
            }
            if (!BIT(TOMS, k)) {
                fprintf(stderr, "sapho_iss: %s: tom %d, and the program has no TOM %d\n", path, k,
                        k);
                exit(2);
            }
            pf_tom[k] = 1;
        } else if (!strcmp(tok, "cad")) {
            k = pf_link(path, f);
            if (!BIT(CADS, k)) {
                fprintf(stderr, "sapho_iss: %s: cad %d, and the program has no CAD %d\n", path, k,
                        k);
                exit(2);
            }
            pf_cad[k] = 1;
        } else if (!strcmp(tok, "trig") || !strcmp(tok, "ask")) {
            k = pf_link(path, f);
            (tok[0] == 't' ? pf_trig : pf_ask)[k] = 1;
        } else if (!strcmp(tok, "rec")) {
            pf_nrec++;
        } else if (!strcmp(tok, "set")) {
            if (pf_nrec == 0) {
                pf_bad(path, "set before the first rec");
            }
            j = pf_link(path, f);
            if (pf_nri == cap) {
                cap = cap ? 2 * cap : 256;
                pf_rec = realloc(pf_rec, cap * sizeof *pf_rec);
            }
            pf_rec[pf_nri].r = pf_nrec - 1;
            pf_rec[pf_nri].j = j;
            pf_rec[pf_nri].w = pf_word(path, f);
            pf_nri++;
        } else if (!strcmp(tok, "ans")) {
            if (pf_nans == acap) {
                acap = acap ? 2 * acap : 256;
                pf_ans = realloc(pf_ans, acap * sizeof *pf_ans);
            }
            pf_ans[pf_nans].k = pf_link(path, f);
            pf_ans[pf_nans].i = pf_word(path, f);
            pf_ans[pf_nans].j = pf_link(path, f);
            pf_ans[pf_nans].w = pf_word(path, f);
            pf_nans++;
        } else {
            fprintf(stderr, "sapho_iss: %s: '%s' is not tom, cad, trig, ask, rec, set or ans\n",
                    path, tok);
            exit(2);
        }
    }
    fclose(f);
    for (k = 0; k < MAXLK; k++) {
        if ((pf_trig[k] || pf_ask[k]) && !pf_tom[k]) {
            fprintf(stderr, "sapho_iss: %s: trig or ask %d without tom %d\n", path, k, k);
            exit(2);
        }
    }
    for (j = 0; j < pf_nri; j++) {
        if (!pf_cad[pf_rec[j].j]) {
            fprintf(stderr, "sapho_iss: %s: set %d without cad %d\n", path, pf_rec[j].j,
                    pf_rec[j].j);
            exit(2);
        }
    }
    for (j = 0; j < pf_nans; j++) {
        if (!pf_cad[pf_ans[j].j]) {
            fprintf(stderr, "sapho_iss: %s: ans to link %d without cad %d\n", path, pf_ans[j].j,
                    pf_ans[j].j);
            exit(2);
        }
    }
}

/* the partner took word w on link k: the next record, then the answers */
static void pf_take(int k, word w) {
    int q;
    if (pf_trig[k]) {
        if (pf_next < pf_nrec) {
            for (q = 0; q < pf_nri; q++) {
                if (pf_rec[q].r == pf_next) {
                    lk[pf_rec[q].j].pD = pf_rec[q].w;
                }
            }
            pf_next++;
        } else if (!pf_warned) {
            fprintf(
                stderr,
                "sapho_iss: warning: trigger %d at cycle %ld and no record left: the words stay\n",
                k, cyc);
            pf_warned = 1;
        }
    }
    if (pf_ask[k]) {
        for (q = 0; q < pf_nans; q++) {
            if (pf_ans[q].k == k && pf_ans[q].i == w) {
                lk[pf_ans[q].j].pD = pf_ans[q].w;
            }
        }
    }
}

/* ---------------------------------------------------------------- files --- */
/* -d (#226): the program's own files, as its testbench reads and writes them
   (the files section of the header comment). */

static int dmode; /* -d given */
static const char *din = ".", *dout = ".";
static FILE **f_in, **f_out; /* by port; NULL: none */
static word *in_last;        /* the word port N gives now */
static int *in_tried;
static FILE *f_cad[MAXLK], *f_tom[MAXLK];
static int cad_end[MAXLK];

static FILE *f_open(const char *dir, const char *name, int n, const char *mode) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s_%d.txt", dir, name, n);
    return fopen(path, mode);
}

/* a decimal integer of a data file into a word; 0 when the file ends */
static int f_int(FILE *f, word *w) {
    long long v;
    if (!f || fscanf(f, "%lld", &v) != 1) {
        return 0;
    }
    *w = wd((i64)v);
    return 1;
}

static void f_line(FILE *f, word w) {
    fprintf(f, "%lld\n", (long long)sx(w));
    fflush(f);
}

/* the output files of the ports the program writes, and of its TOM links */
static void files_open(void) {
    int n = 1 << NBOPER, a, k;
    f_in = calloc(n, sizeof *f_in);
    f_out = calloc(n, sizeof *f_out);
    in_last = calloc(n, sizeof *in_last);
    in_tried = calloc(n, sizeof *in_tried);
    for (a = 0; a < MINSTS; a++) {
        int op = (int)(imem[a] >> NBOPER), x = (int)(imem[a] & ((1u << NBOPER) - 1));
        if ((op == OUT || op == BOT) && !f_out[x]) {
            f_out[x] = f_open(dout, "output", x, "wb");
            if (!f_out[x]) {
                fprintf(stderr, "sapho_iss: cannot write %s/output_%d.txt\n", dout, x);
                exit(2);
            }
        }
    }
    for (k = 0; k < NLINK; k++) {
        if (BIT(TOMS, k)) {
            f_tom[k] = f_open(dout, "toma", k, "wb");
            if (!f_tom[k]) {
                fprintf(stderr, "sapho_iss: cannot write %s/toma_%d.txt\n", dout, k);
                exit(2);
            }
        }
        if (BIT(CADS, k)) {
            f_cad[k] = f_open(din, "cade", k, "r");
            if (!f_cad[k]) {
                fprintf(stderr, "sapho_iss: warning: no %s/cade_%d.txt: CAD %d gets no word\n", din,
                        k, k);
            }
        }
    }
}

static void files_close(void) {
    int n, k;
    if (!dmode) {
        return;
    }
    for (n = 0; n < (1 << NBOPER); n++) {
        if (f_in[n]) {
            fclose(f_in[n]);
        }
        if (f_out[n]) {
            fclose(f_out[n]);
        }
    }
    for (k = 0; k < MAXLK; k++) {
        if (f_cad[k]) {
            fclose(f_cad[k]);
        }
        if (f_tom[k]) {
            fclose(f_tom[k]);
        }
    }
}

/* the cycles the testbench beside <prname>.sv runs, <prname>_tb.sv (hdl.c):
   its clock count N is ten slices of N/10 periods. A word an OUT puts out
   in cycle N-3 or before reaches output_N.txt, one of cycle N-2 does not
   (measured against the simulation of the 31 C± tests that never halt,
   2026-12-20), so the run is N-2 cycles; -1 (until the halt) without the
   testbench. The testbench also stops at the halt, and so does the run. */
static long tb_cycles(const char *vfile) {
    char path[4096], *t, *p;
    size_t n = strlen(vfile);
    double half, slice;
    FILE *f;
    if (n < 3 || strcmp(vfile + n - 3, ".sv")) {
        return -1;
    }
    snprintf(path, sizeof path, "%.*s_tb.sv", (int)(n - 3), vfile);
    if (!(f = fopen(path, "rb"))) {
        fprintf(stderr, "sapho_iss: warning: no %s: the run goes until the halt\n", path);
        return -1;
    }
    fclose(f);
    t = slurp(path);
    p = strstr(t, "always #");
    half = p ? strtod(p + 8, NULL) : 0;
    p = strstr(t, "// wall-clock slice");
    while (p && p > t && *p != '#') {
        p--;
    }
    slice = (p && *p == '#') ? strtod(p + 1, NULL) : 0;
    free(t);
    if (half <= 0 || slice <= 0) {
        fprintf(stderr,
                "sapho_iss: warning: %s gives no clock count: the run goes until the halt\n", path);
        return -1;
    }
    return (long)(10.0 * slice / (2.0 * half) + 0.5) - 2;
}

/* INN on port p: the next word of input_p.txt, or the last one */
static word in_file(u32 p) {
    word w;
    if (!in_tried[p]) {
        in_tried[p] = 1;
        f_in[p] = f_open(din, "input", (int)p, "r");
        if (!f_in[p]) {
            fprintf(stderr, "sapho_iss: warning: no %s/input_%u.txt: port %u reads 0\n", din, p, p);
        }
    }
    if (f_int(f_in[p], &w)) {
        in_last[p] = w;
    }
    return in_last[p];
}

static void dpush(word v) {
    if (dsp >= DDEPTH) {
        die("data stack overflow", cyc);
    }
    dstk[dsp++] = v;
}
static word dpop(void) {
    if (dsp <= 0) {
        die("data stack underflow", cyc);
    }
    return dstk[--dsp];
}
static void ipush(u32 v) {
    if (isp >= SDEPTH) {
        die("instruction stack overflow", cyc);
    }
    istk[isp++] = v;
}
static u32 ipop(void) {
    if (isp <= 0) {
        die("instruction stack underflow", cyc);
    }
    return istk[--isp];
}

static u32 daddr(u32 a) {
    a &= (1u << MDATAW) - 1;
    if ((int)a >= MDATAS) {
        die("data address past the memory", cyc);
    }
    return a;
}

static word rd(u32 a) {
    return dmem[daddr(a)];
}
static void wr(u32 a, word v) {
    a = daddr(a);
    dmem[a] = v;
    tr("%ld W %x %llx\n", cyc, a, (unsigned long long)v);
}

/* the low FFTSIZ bits of an index reversed, the bits above kept (rel_addr) */
static u32 fft_rev(u32 x) {
    u32 lo = 0;
    int i;
    for (i = 0; i < FFTSIZ; i++) {
        if ((x >> i) & 1) {
            lo |= 1u << (FFTSIZ - 1 - i);
        }
    }
    return (x & ~((1u << FFTSIZ) - 1)) | lo;
}

static u32 ix(u32 x) {
    return x & ((1u << MDATAW) - 1);
}

/* the divisions started, by cycle: QUO reads the one STG-1 cycles back */
#define DHIST 16
static struct {
    long c;
    int fl;
    word a, b;
} dh[DHIST];

static void div_start(int fl, word a, word b) {
    int s = cyc % DHIST;
    dh[s].c = cyc;
    dh[s].fl = fl;
    dh[s].a = a;
    dh[s].b = b;
}

static int div_back(int fl, word *a, word *b) {
    int stg = fl ? (HAS_DIV ? 5 : 4) : 5; /* ASM_DIV_WORDS_FLT / _INT */
    long c = cyc - (stg - 1);
    int s = (int)(((c % DHIST) + DHIST) % DHIST);
    if (c < 0 || dh[s].c != c || dh[s].fl != fl) {
        return 0;
    }
    *a = dh[s].a;
    *b = dh[s].b;
    return 1;
}

/* ---------------------------------------------------------------- main --- */

int main(int argc, char **argv) {
    long ncyc = -1, itr[64];
    const char *pfile = NULL;
    int nitr = 0, i, halt_run = 0, hot = 0, last_d = -1, last_r = -1, stuck = 0;
    u32 pc_reg = 1, ir; /* the PC register, and the word in decode */
    long inc_c = -1;
    u32 inc_a = 0;
    word inc_v = 0;
    long out_c = -1;
    u32 out_p = 0;
    word out_v = 0;

    if (argc < 4) {
        fprintf(stderr, "usage: sapho_iss <proc.sv> <inst.mif> <data.mif> [-n cycles] [-i "
                        "c1,c2,...] [-l salt] [-p partner] [-d dir] [-o dir] [-q] [-h]\n");
        return 2;
    }
    for (i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-n") && i + 1 < argc) {
            ncyc = atol(argv[++i]);
        } else if (!strcmp(argv[i], "-l") && i + 1 < argc) {
            lk_salt = (u32)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            pfile = argv[++i];
        } else if (!strcmp(argv[i], "-d") && i + 1 < argc) {
            dmode = 1;
            din = argv[++i];
        } else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            dout = argv[++i];
        } else if (!strcmp(argv[i], "-q")) {
            quiet = 1;
        } else if (!strcmp(argv[i], "-h")) {
            hot = 1;
        } else if (!strcmp(argv[i], "-i") && i + 1 < argc) {
            char *p = argv[++i];
            while (*p && nitr < 64) {
                itr[nitr++] = strtol(p, &p, 10);
                if (*p == ',') {
                    p++;
                }
            }
        } else {
            fprintf(stderr, "sapho_iss: unknown option %s\n", argv[i]);
            return 2;
        }
    }

    if (dmode && pfile) {
        fprintf(stderr, "sapho_iss: -d and -p both give the links' partner: one of them\n");
        return 2;
    }

    read_params(argv[1]);
    EMIN = -(1 << (EXP - 1));
    EMAX = (1 << (EXP - 1)) - 1;
    MMASK = (1u << MAN) - 1;
    EMASK = (1u << EXP) - 1;
    ZERO = 1u << (MAN + EXP - 1);

    if (pfile) {
        pf_read(pfile);
    }
    imem = read_mif(argv[2], MINSTS);
    dmem = read_mif(argv[3], MDATAS);
    /* a program with no float instruction keeps the default NBMANT and
       NBEXPO whatever its NUBITS (cmm_nofloat, sapho_min): the format only
       has to fit the word when a float instruction is there to use it */
    if (1 + EXP + MAN != NU) {
        for (i = 0; i < MINSTS; i++) {
            if (is_float_op((int)(imem[i] >> NBOPER))) {
                die("NUBITS is not 1 + NBEXPO + NBMANT", -1);
            }
        }
    }
    if (dmode) {
        files_open();
        if (ncyc < 0 && (ncyc = tb_cycles(argv[1])) > 0) {
            ncyc /= CKSTEP; /* the testbench counts clocks, this loop steps (#CKSTEP, #270) */
        }
    }
    dstk = calloc(DDEPTH + 1, sizeof *dstk);
    istk = calloc(SDEPTH + 1, sizeof *istk);
    for (i = 0; i < DHIST; i++) {
        dh[i].c = -1;
    }

    ir = imem[0]; /* fetched on the reset edge */
    acc = 0;
    for (cyc = 0; ncyc < 0 || cyc < ncyc; cyc++) {
        int op = (int)(ir >> NBOPER), j, it = 0;
        u32 x = ir & ((1u << NBOPER) - 1);
        u32 fetch = pc_reg;
        word a, b;
        int jump = 0, k;
        word acc0 = acc;         /* the accumulator this cycle */
        static int mlt_pend = 0; /* #PIPELN options 2 and 4: an MLT's product or a normalised result
                                    waits for the next cycle */
        static int
            b_run = 0,
            b_last = 0,
            b_zero = 0; /* the burst out (#242): past its first cycle; the last word now; N was 0 */
        static int b_snd = 0; /* the burst in (#260): a word asked for this cycle */
        static u32 b_ptr;
        static i64 b_cnt;
        static struct {
            int first, wt, rdy, hs, stop, snd, last, out, olast, vld, fim;
            word rd, w;
        } lb; /* the link bursts (#262), core.sv's registers */
        static word mlt_val;
        int nT[MAXLK], nW[MAXLK], nC[MAXLK], pC0[MAXLK], pT0[MAXLK];

        for (j = 0; j < nitr; j++) {
            if (itr[j] == cyc) {
                it = ITRADD > 0;
            }
        }

        if (dsp != last_d) {
            tr("%ld D %x\n", cyc, dsp);
            last_d = dsp;
        }
        if (isp != last_r) {
            tr("%ld R %x\n", cyc, isp);
            last_r = isp;
        }
        if (hot && (op == INC || op == P_INC)) {
            fprintf(stderr, "inc %ld\n", cyc);
        }
        if (hot && dsp > 0) {
            fprintf(stderr, "stk %ld\n", cyc);
        }

        /* what a cycle before left to show now */
        if (inc_c == cyc) {
            dmem[daddr(inc_a)] = inc_v;
            tr("%ld W %x %llx\n", cyc, daddr(inc_a), (unsigned long long)inc_v);
        }
        if (out_c == cyc) {
            tr("%ld O %x %llx\n", cyc, out_p, (unsigned long long)out_v);
            if (dmode && f_out[out_p]) {
                f_line(f_out[out_p], out_v);
            }
        }

        switch (op) {
        case NOP:
            break;
        case LOD:
            acc = rd(x);
            break;
        case P_LOD:
            dpush(acc);
            acc = rd(x);
            break;
        case LDI:
            acc = rd(x + ix(acc));
            break;
        case ILI:
            acc = rd(x + fft_rev(ix(acc)));
            break;
        case SET:
            wr(x, acc);
            break;
        case SET_P:
            wr(x, acc);
            acc = dpop();
            break;
        case STI:
            a = dpop();
            wr(x + ix(a), acc);
            break;
        case ISI:
            a = dpop();
            wr(x + fft_rev(ix(a)), acc);
            break;
        case PSH:
            dpush(acc);
            break;
        case POP:
            acc = dpop();
            break;
        case INN:
        case F_INN:
        case P_INN:
        case PF_INN:
            tr("%ld I %x\n", cyc, x);
            a = dmode ? in_file(x) : iss_in(nin++, x);
            if (op == P_INN || op == PF_INN) {
                dpush(acc);
            }
            acc = (op == F_INN || op == PF_INN) ? ref_i2f(a) : a;
            break;
        case OUT:
            out_c = cyc + 1;
            out_p = x;
            out_v = acc;
            break;
        case BOT:
            /* the burst out (#242, core.sv): the first cycle takes the pointer
               (the acc) and N (the stack top) and waits; each cycle after
               reads a word, which goes out a cycle later as an OUT of it would,
               straight from the memory: the acc is not touched; the last goes
               on and pops N */
            if (!b_run) {
                if (dsp <= 0) {
                    die("BOT with the data stack empty", cyc);
                }
                b_run = 1;
                b_ptr = acc;
                b_cnt = sx(dstk[dsp - 1]);
                b_last = b_cnt <= 1;
                b_zero = b_cnt <= 0;
                b_cnt &= ((i64)1 << (MDATAW + 1 < NU ? MDATAW + 1 : NU)) -
                         1; /* core.sv's counter: MDATAW+1 bits, NUBITS at most */
                fetch = pc_reg - 1;
                jump = 1;
            } else {
                int last = b_last;
                if (!b_zero) {
                    out_c = cyc + 1;
                    out_p = x;
                    out_v = rd(b_ptr);
                }
                b_last = b_cnt <= 2;
                b_ptr++;
                b_cnt--;
                if (last) {
                    b_run = 0;
                    (void)dpop();
                } else {
                    fetch = pc_reg - 1;
                    jump = 1;
                }
            }
            break;
        case BIN:
            /* the burst in (#260, core.sv): the first cycle takes the pointer
               (the acc) and N (the stack top) and waits; each of the next N
               cycles reads a word from the port, as an INN, and the word is
               written a cycle later, as INC's word is (inc_c: the two never
               meet, the memory has one write port); the burst ends the cycle
               after its last word, when that word is written, and pops N. A
               #PRACA pulse drops the write of the word read in its cycle */
            if (!b_run) {
                if (dsp <= 0) {
                    die("BIN with the data stack empty", cyc);
                }
                b_run = 1;
                b_ptr = acc;
                b_cnt = sx(dstk[dsp - 1]);
                b_last = b_cnt <= 1;
                b_snd = b_cnt >= 1;
                b_cnt &= ((i64)1 << (MDATAW + 1 < NU ? MDATAW + 1 : NU)) -
                         1; /* core.sv's counter: MDATAW+1 bits, NUBITS at most */
                fetch = pc_reg - 1;
                jump = 1;
            } else {
                int go = b_last && !b_snd, snd = b_snd;
                if (snd) {
                    tr("%ld I %x\n", cyc, x);
                    acc = dmode ? in_file(x) : iss_in(nin++, x);
                    if (!it) {
                        inc_c = cyc + 1;
                        inc_a = b_ptr;
                        inc_v = acc;
                    }
                    b_ptr++;
                }
                b_snd = !b_last;
                b_last = b_cnt <= 2;
                b_cnt--;
                if (go) {
                    b_run = 0;
                    (void)dpop();
                } else {
                    fetch = pc_reg - 1;
                    jump = 1;
                }
            }
            break;
        case TMB:
        case CDB:
            /* the link bursts (#262, core.sv): the first cycle takes the pointer
               and N; the rest is with the links, below. Only with -d: the
               seeded partner and tb_iss.v do not know the stream */
            if (!dmode) {
                die("TMB and CDB run only with -d", cyc);
            }
            k = (int)x;
            if (!BIT(op == TMB ? TOMS : CADS, k)) {
                die("TMB or CDB on a link the top does not have", cyc);
            }
            lb.first = !b_run;
            if (!b_run) {
                if (dsp <= 0) {
                    die("a link burst with the data stack empty", cyc);
                }
                memset(&lb, 0, sizeof lb);
                lb.first = 1;
                b_run = 1;
                b_ptr = acc;
                b_cnt = sx(dstk[dsp - 1]);
                lb.stop = b_cnt < 1;
                b_cnt &= ((i64)1 << (MDATAW + 1 < NU ? MDATAW + 1 : NU)) - 1; /* as BOT's */
                fetch = pc_reg - 1;
                jump = 1;
            }
            break;
        case JMP:
            fetch = x;
            jump = 1;
            break;
        case JIZ:
            if (acc == 0) {
                fetch = x;
                jump = 1;
            }
            break;
        case JNZ:
            if (acc != 0) {
                fetch = x;
                jump = 1;
            }
            break;
        case CAL:
            ipush(pc_reg);
            fetch = x;
            jump = 1;
            break;
        case RET:
            fetch = ipop();
            jump = 1;
            break;
        case TOM:
        case CAD:
            /* with one link of the kind the operand is not compared (core.sv):
               the link is the one there is */
            k = (int)x;
            if (!BIT(op == TOM ? TOMS : CADS, k)) {
                die("TOM or CAD on a link the top does not have", cyc);
            }
            if (pf_on && !(op == TOM ? pf_tom : pf_cad)[k]) {
                fprintf(stderr,
                        "sapho_iss: %s %d waits for ever: the partner file does not %s link %d "
                        "(cycle %ld)\n",
                        op == TOM ? "TOM" : "CAD", k, op == TOM ? "take on" : "offer on", k, cyc);
                exit(2);
            }
            break;
        case DIV:
        case MOD:
            div_start(0, rd(x), acc);
            break;
        case S_DIV:
        case S_MOD:
            div_start(0, dpop(), acc);
            break;
        case F_DIV:
            div_start(1, rd(x), acc);
            break;
        case SF_DIV:
            div_start(1, dpop(), acc);
            break;
        case QUO:
            if (!div_back(0, &a, &b)) {
                die("QUO with no DIV STG-1 cycles before", cyc);
            }
            acc = idiv(a, b);
            break;
        case REM:
            if (!div_back(0, &a, &b)) {
                die("REM with no MOD STG-1 cycles before", cyc);
            }
            acc = imod(a, b);
            break;
        case F_QUO:
            if (!div_back(1, &a, &b)) {
                die("F_QUO with no F_DIV STG-1 cycles before", cyc);
            }
            acc = ref_fdiv(a, b);
            break;
        case INC:
        case P_INC:
            if (op == P_INC) {
                dpush(acc);
            }
            acc = wd(sx(rd(x)) + 1);
            if (!it) {
                inc_c = cyc + 1;
                inc_a = x;
                inc_v = acc;
            }
            break;
        case ADD:
        case MLT:
        case SGN:
        case F_ADD:
        case F_SU1:
        case F_SU2:
        case F_MLT:
        case F_SGN:
        case F_SCL:
        case AND:
        case ORR:
        case XOR:
        case LAN:
        case LOR:
        case LES:
        case GRE:
        case EQU:
        case F_LES:
        case F_GRE:
        case SHL:
        case SHR:
        case SRS:
        case MLH:
            acc = binop(op, rd(x), acc);
            break;
        case S_ADD:
        case S_MLT:
        case S_SGN:
        case SF_ADD:
        case SF_SU1:
        case SF_SU2:
        case SF_MLT:
        case SF_SGN:
        case SF_SCL:
        case S_AND:
        case S_ORR:
        case S_XOR:
        case S_LAN:
        case S_LOR:
        case S_LES:
        case S_GRE:
        case S_EQU:
        case SF_LES:
        case SF_GRE:
        case S_SHL:
        case S_SHR:
        case S_SRS:
        case S_MLH:
            a = dpop();
            acc = binop(op, a, acc);
            break;
        case NEG:
        case ABS:
        case PST:
        case NRM:
        case INV:
        case LIN:
        case F_NEG:
        case F_ABS:
        case F_PST:
        case F_ROT:
        case XPO:
        case I2F:
        case F2I:
            acc = unop(op, acc);
            break;
        case NEG_M:
        case ABS_M:
        case PST_M:
        case NRM_M:
        case INV_M:
        case LIN_M:
        case F_NEG_M:
        case F_ABS_M:
        case F_PST_M:
        case XPO_M:
        case I2F_M:
        case F2I_M:
            acc = unop(op, rd(x));
            break;
        case P_NEG_M:
        case P_ABS_M:
        case P_PST_M:
        case P_NRM_M:
        case P_INV_M:
        case P_LIN_M:
        case PF_NEG_M:
        case PF_ABS_M:
        case PF_PST_M:
        case P_I2F_M:
        case P_F2I_M:
            dpush(acc);
            acc = unop(op, rd(x));
            break;
        default:
            die("an opcode the instruction set does not have", cyc);
        }

        /* #PIPELN option 2 (#237): an MLT keeps the acc in its own cycle, and
           the cycle after it (the slot, asm_mltslot) gives its product,
           whatever the instruction there did with the acc it found; option 4
           (#240): likewise an instruction whose ALU operation goes through
           the normaliser (ula.sv's is_norm; F_ROT does not) */
        {
            int nslot =
                (PIPELN & 4) &&
                (op == F_ADD || op == SF_ADD || op == F_SU1 || op == F_SU2 || op == SF_SU1 ||
                 op == SF_SU2 || op == F_MLT || op == SF_MLT || op == F_QUO || op == I2F ||
                 op == I2F_M || op == P_I2F_M || op == F_INN || op == PF_INN);
            if (mlt_pend) {
                acc = mlt_val;
                mlt_pend = 0;
            }
            if (((PIPELN & 2) && (op == MLT || op == S_MLT || op == MLH || op == S_MLH)) || nslot) {
                mlt_val = acc;
                acc = acc0;
                mlt_pend = 1;
            }
        }

        /* the links: my side, as core.sv builds it, then the partner, both
           from this cycle's bits; the flip-flops all load at the cycle's end.
           A partner file offers on its CAD links always: its T is not my C */
        if (pf_on) {
            for (k = 0; k < NLINK; k++) {
                if (pf_cad[k]) {
                    lk[k].pT = !lk[k].C;
                }
            }
        }
        for (k = 0; k < NLINK; k++) {
            int cin = BIT(LSYNC, k) ? lk[k].pC : lk[k].ts2; /* the partner's C, as I see it */
            int tin = BIT(LSYNC, k) ? lk[k].pT : lk[k].cs2; /* the partner's T, as I see it */
            nT[k] = lk[k].T;
            nW[k] = lk[k].W;
            nC[k] = lk[k].C;
            if (op == TOM && (int)x == k) {
                if (!(lk[k].W && cin == lk[k].T)) {
                    fetch = pc_reg - 1;
                    jump = 1;
                } /* wait: fetch myself */
                if (!lk[k].W) {
                    nT[k] = !lk[k].T;
                    nW[k] = 1;
                    lk[k].off = acc0;
                } else if (cin == lk[k].T) {
                    nW[k] = 0;
                }
            }
            if (op == TMB && (int)x == k && !lb.first) {
                int ack = cin == lk[k].T, flip = !lb.hs && !lb.wt && lb.rdy && !lb.stop;
                int go = lb.stop || (lb.wt && ack && b_cnt == 1) || (lb.hs && lb.vld && lb.fim);
                int str = lb.out && lb.hs, snd = lb.snd;
                if (lb.vld) {
                    f_line(f_tom[k], lb.w); /* a word of the stream */
                }
                lb.vld = str;
                if (str) {
                    lb.fim = lb.olast;
                    lb.w = lb.rd;
                }
                lb.out = snd;
                lb.olast = snd && lb.last;
                if (snd) {
                    lb.rd = rd(b_ptr);
                }
                if (!lb.hs) { /* a word offered and taken, as TOM's */
                    if (lb.wt) {
                        if (ack) {
                            lb.wt = 0;
                            lb.rdy = 0;
                            if (BIT(LSYNC, k) && b_cnt != 1) {
                                lb.hs = 1;
                                lb.snd = 1;
                                lb.last = b_cnt == 2;
                            }
                            b_cnt--;
                            b_ptr++;
                        }
                    } else if (flip) {
                        lb.wt = 1;
                        nT[k] = !lk[k].T;
                        lk[k].off = rd(b_ptr);
                    } else {
                        lb.rdy = 1;
                    }
                } else if (snd) {
                    lb.snd = !lb.last;
                    lb.last = b_cnt <= 2;
                    b_ptr++;
                    b_cnt--;
                }
                if (go) {
                    b_run = 0;
                    (void)dpop();
                } else {
                    fetch = pc_reg - 1;
                    jump = 1;
                }
            }
            if (op == CDB && (int)x == k && !lb.first) {
                /* this partner, as the testbench's, never streams: a word each
                   time its T differs from my C, written a cycle later as BIN's */
                int go = lb.stop, take = !lb.stop && tin != lk[k].C;
                if (take) {
                    acc = lk[k].pD;
                    nC[k] = !lk[k].C;
                    inc_c = cyc + 1;
                    inc_a = b_ptr++;
                    inc_v = acc;
                    if (b_cnt == 1) {
                        lb.stop = 1;
                    }
                    b_cnt--;
                }
                if (go) {
                    b_run = 0;
                    (void)dpop();
                } else {
                    fetch = pc_reg - 1;
                    jump = 1;
                    if (!take && cad_end[k] && lk[k].pT == lk[k].C) {
                        fprintf(stderr,
                                "sapho_iss: CDB %d waits for ever: %s/cade_%d.txt has no more "
                                "words (cycle %ld)\n",
                                k, din, k, cyc);
                        stuck = 1;
                        cyc++;
                        goto done;
                    }
                }
            }
            if (op == CAD && (int)x == k) {
                acc = lk[k].pD; /* every CAD cycle loads the word on the link */
                if (tin != lk[k].C) {
                    nC[k] = !lk[k].C;
                } else {
                    fetch = pc_reg - 1;
                    jump = 1;
                    if (dmode && cad_end[k] && lk[k].pT == lk[k].C) {
                        fprintf(stderr,
                                "sapho_iss: CAD %d waits for ever: %s/cade_%d.txt has no more "
                                "words (cycle %ld)\n",
                                k, din, k, cyc);
                        stuck = 1;
                        cyc++;
                        goto done;
                    }
                }
            }
        }
        for (k = 0; k < NLINK; k++) {
            pC0[k] = lk[k].pC;
            pT0[k] = lk[k].pT;
        }
        for (k = 0; k < NLINK; k++) {
            if (BIT(TOMS, k) && (!pf_on || pf_tom[k]) &&
                lk[k].T != lk[k].pC) { /* a word waits to be taken */
                if (lk[k].pdt == (pf_on ? pf_lat[k] : dmode ? 0 : lk_delay(lk[k].pjt, k, 0))) {
                    tr("%ld T %x %llx\n", cyc, k, (unsigned long long)lk[k].off);
                    if (dmode) {
                        f_line(f_tom[k], lk[k].off);
                    }
                    lk[k].pC = !lk[k].pC;
                    lk[k].pjt++;
                    lk[k].pdt = 0;
                    if (pf_on) {
                        pf_take(k, lk[k].off);
                    }
                } else {
                    lk[k].pdt++;
                }
            }
            if (dmode && BIT(CADS, k) && lk[k].C == lk[k].pT &&
                !cad_end[k]) { /* cade_k.txt's next word */
                word w;
                if (f_int(f_cad[k], &w)) {
                    lk[k].pD = w;
                    lk[k].pT = !lk[k].pT;
                    lk[k].pjc++;
                } else {
                    cad_end[k] = 1;
                }
            }
            if (!pf_on && !dmode && BIT(CADS, k) &&
                lk[k].C == lk[k].pT) { /* the last word was taken */
                if (lk[k].pdc == lk_delay(lk[k].pjc, k, 1)) {
                    lk[k].pD = lk_word(lk[k].pjc, k);
                    lk[k].pT = !lk[k].pT;
                    lk[k].pjc++;
                    lk[k].pdc = 0;
                } else {
                    lk[k].pdc++;
                }
            }
        }
        for (k = 0; k < NLINK; k++) {
            /* the synchronizers take the partner's bits as they were this cycle */
            lk[k].ts2 = lk[k].ts1;
            lk[k].ts1 = pC0[k];
            lk[k].cs2 = lk[k].cs1;
            lk[k].cs1 = pT0[k];
            lk[k].T = nT[k];
            lk[k].W = nW[k];
            lk[k].C = nC[k];
        }

        /* the interrupt: the fetch goes to ITRADD and both stacks empty, the
           push or pop of the instruction in decode with them (#188) */
        if (it) {
            fetch = ITRADD;
            jump = 1;
            dsp = 0;
            isp = 0;
            b_run = 0;
        }

        fetch &= (1u << MINSTW) - 1;
        if ((int)fetch >= MINSTS) {
            die("instruction address past the memory", cyc);
        }
        tr("%ld F %x\n", cyc, fetch);

        /* the halt loop: a JMP to itself */
        if (ncyc < 0 || dmode) {
            if (ncyc < 0 && cyc > 5000000) {
                die("no halt loop reached in 5,000,000 cycles", cyc);
            }
            if (op == JMP && jump && fetch == (pc_reg - 1)) {
                if (++halt_run >= 4) {
                    cyc++;
                    break;
                }
            } else {
                halt_run = 0;
            }
        }

        pc_reg = fetch + 1;
        ir = imem[fetch];
    }
done:
    fprintf(stderr, "cycles %ld\n", cyc);
    files_close();
    return stuck ? 3 : 0;
}
