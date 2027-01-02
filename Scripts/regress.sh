#!/usr/bin/env bash
# Scripts/regress.sh - single regression suite for the whole repo.
#
# Runs both compiler pipelines off a shared set of binaries:
#
#   1. CMM phase: for every Compilers/CMMComp/Tests/<prname>/<prname>.cmm
#      run cmmcomp and compare the produced .asm against
#      Compilers/CMMComp/Tests/<prname>/golden.asm, then asmcomp. The
#      waveform's tables must put each instruction on a line that can have
#      produced it (Scripts/wave_map.py, whose rules must also notice the
#      broken maps of its --selftest on sapho_all), and what the waveform
#      shows (the messages, the variables, each source line with its
#      instructions) is compared against golden_map.txt; also under --no-sim.
#      For the sim-enabled subset also run iverilog + vvp, check that the
#      waveform agrees with the program (wave_map.py --vcd: the source-line
#      and instruction tracks show the same address, a variable changes only
#      at a SET of it, and shows the value an out of it puts out), and
#      compare output_*.txt
#      against Compilers/CMMComp/Tests/<prname>/golden_sim/. Plus a project pass for
#      the multi-proc DTW example (Compilers/CMMComp/Tests/DTW/TopLevel/).
#
#   2. CPP phase: for every Compilers/CPPComp/Tests/testN/testN.cpp run
#      cppcomp -> asmcomp -> iverilog (or Verilator
#      if testN/testN.in is present) and compare the resulting
#      output_0.txt against Compilers/CPPComp/Tests/testN/golden.txt (and
#      toma_k.txt, what the program wrote on link k, against a
#      testN/golden_toma_k.txt when there is one).
#      Every test is a folder holding the source and its own files (array
#      inits, input_N.txt); the tools write everything they generate to one
#      output folder, <work>/<test>/<prname>/ (with -o, as AURORA lays a
#      processor out). An optional testN/warnings.txt lists
#      the cppcomp warnings the test expects, one substring per line: each
#      must appear, and no other warning may. An optional hardware.txt (in
#      both phases) holds the generated processor's parameters: see hw_check.
#      Every Icarus run, in both phases, also fails when a stack reached its
#      depth (fl_overflow in the waveform): see stack_check. The waveform's
#      tables of every test, and the waveform of every Icarus run (its FST,
#      as text through gen_gtkw --vcd: see fst_text), go through
#      Scripts/wave_map.py as in the CMM phase, without its rules of the
#      source line, which are written for C± (GitHub issue #87).
#
#   3. ISA table: hold the hand-written copies of the instruction set
#      (ASMComp.l, core.sv) to Compilers/common/isa.tsv, so the four places
#      that spell the ISA out cannot drift apart silently. See
#      Scripts/check_isa.py. In the same step, Scripts/check_changelog.py
#      holds CHANGELOG.md's link lines to its version headings, and
#      Scripts/dirac_cases.py runs every combination of the Dirac notation
#      in Compilers/CMMComp/DiracCases/cases.tsv through cmmcomp, and
#      Scripts/dirac_ref.py and Scripts/rls_ref.py hold the sim goldens of
#      dirac_shapes and proc_rls to values computed apart from YANC.
#      Scripts/cmm_cov.sh: no more of cmmcomp's sites that emit assembly
#      (its calls that write it, and the cells of its operator tables) may
#      go unreached by the tests, or unchecked against an independent
#      reference, than Compilers/CMMComp/Tests/cov_baseline.txt allows.
#      Then Compilers/CMMComp/UnitTest/cmm_unit_test.c calls cmmcomp's
#      helpers one by one.
#      Scripts/cov_tests.py --check: the generated tests are what it computes.
#      Scripts/stack_balance.py: no statement of a test leaves a word on the
#      data stack.
#
#   3b. Float and complex conditions: Scripts/fcond runs the same cases on
#      the host C/C++ compiler and on both compilers (three float formats,
#      three #FROUND levels) and compares C's answers.
#
#   3c. HDL lint: Scripts/hw/lint.sh runs Verilator -Wall on SAPHO, built
#      for sapho_all; the warnings meant are waived, with their reasons, in
#      Scripts/hw/lint.vlt (skipped by --cpp-only, and without Verilator).
#
#   3d. The whole processor against the instruction-set simulator: 40
#      random programs (Scripts/iss/rand_asm.py) on Scripts/iss/sapho_iss.c
#      and on the RTL under Icarus, the first 8 under Verilator as well,
#      traces compared cycle by cycle (#32, #223; skipped by --no-sim and
#      --cpp-only).
#
#   3e. Every test program on the instruction-set simulator with its own
#      files (Scripts/iss/iss_files.sh, #226): the outputs must be the
#      simulation's goldens; under --no-sim too.
#
#   3f. The dedicated circuit (leancomp, #266): for the programs listed in
#      Scripts/lean/regress_list.txt, the circuit with no processor and the
#      instruction-set simulator must write the same outputs
#      (Scripts/lean/lean_all.sh), and the LINKB project gives the same
#      outputs with any of its processors replaced by its circuit
#      (Scripts/lean/lean_linkb.sh), and an FIR whose delay line becomes a
#      circular buffer gives what a Python reference computes
#      (Scripts/lean/lean_fir.sh); and the processor in one file
#      (yanc --single) writes its processor's outputs, for the same programs
#      (lean_all.sh -s); skipped by --no-sim. The same programs with
#      --lean=size (lean_all.sh -z), and the size of the circuit of
#      Scripts/lean/weights, which only goes down (Scripts/lean/lean_area.sh).
#
#   3g. The VHDL (vhdlcomp, #275): for the same programs and sapho_all, the
#      processor and the circuit in VHDL give at every clock what their
#      Verilog gives (Scripts/vhdl/vhdl_all.sh); skipped by --no-sim, and
#      without GHDL. Four of them with --lean=size too.
#
#   4. CMM negative phase: for every fixture in Compilers/CMMComp/NegTests/
#      (listed in NegTests/manifest.txt) run cmmcomp and assert it REJECTS the
#      malformed program with a clean non-zero exit and the expected diagnostic
#      -- never a crash, never a silent accept, and no output left behind.
#      Error-path coverage the golden phases don't give. NegTests/nowarn.txt
#      lists valid programs that must compile without (or with) a warning,
#      and the float-format phase gives three to asmcomp; a file of
#      NegTests/ in none of these lists fails, since it would never run.
#      (Runs with the CMM phase; skipped by --cpp-only.)
#      The CPP negative phase does the same for cppcomp with
#      Compilers/CPPComp/NegTests/manifest.txt (skipped by --cmm-only).
#
# Build phase builds the binaries once (cmmcomp, cppcomp, asmcomp, yanc and
# cmmcomp's unit test), all phases reuse them.
#
# Usage (from the repo root; on Windows, in msys2/git-bash):
#   Scripts/regress.sh                check against goldens (exit 0 = pass)
#   Scripts/regress.sh --update       regenerate goldens (review diff!)
#   Scripts/regress.sh --update-map   rewrite only the golden_map.txt (review diff!)
#   Scripts/regress.sh --update-size  rewrite Compilers/CMMComp/Tests/size_baseline.txt with
#                                     today's counts; a count that grew is written
#                                     too, so the PR must say which and why
#   Scripts/regress.sh --skip-build   reuse binaries already in .smoke/bin
#   Scripts/regress.sh --no-sim       skip every simulation step
#   Scripts/regress.sh --cmm-only     skip the CPP phase
#   Scripts/regress.sh --cpp-only     skip the CMM phase
#   Scripts/regress.sh --only=a,b     only these tests and checks, by the names of the
#                                     queue (cmm_exp, test46, lean, tb_ula, ...); one that
#                                     reads what a test built needs that test in the list
#
# The tests and the checks run side by side, JOBS at once (half the processors,
# 8 at most; JOBS=1 runs them one by one), and the lines of each come out when
# it ends. .smoke/jobs/seconds.txt has the time of each.

# shellcheck disable=SC2329 # job runs the checks by their names

set -uo pipefail

# Force TMP/TEMP to a writable Windows path. mingw g++ -- invoked deep
# inside Verilator's makefile (verilator -> make -> g++) -- needs a
# Windows-style temp dir for its intermediate .s files; otherwise it
# silently falls back to C:\WINDOWS\ where unprivileged users can't write
# ("Cannot create temporary file in C:\WINDOWS\: Permission denied").
# Setting all three unconditionally is the only thing that survives the
# PowerShell -> bash -> make -> g++ env-inheritance chain. The dir is MSYS2's
# own /tmp in its Windows form (cygpath -m), wherever MSYS2 is installed;
# off Windows (no cygpath) TMP is left alone. The dir is made through /tmp:
# MSYS mkdir reads the bare drive prefix "C:" as a *relative* directory name
# and would leave a junk "./C:" folder in the repo root.
if command -v cygpath >/dev/null 2>&1; then
    mkdir -p /tmp
    TMP="$(cygpath -m /tmp)"
    export TMP
    export TEMP="${TMP}"
    export TMPDIR="${TMP}"
fi

UPDATE=0
UPDATE_MAP=0
UPDATE_SIZE=0
SKIP_BUILD=0
NO_SIM=0
CMM_ONLY=0
CPP_ONLY=0
ONLY=""
for arg in "$@"; do
    case "${arg}" in
        --update)
            UPDATE=1
            UPDATE_MAP=1
            ;;
        --update-map) UPDATE_MAP=1 ;;
        --update-size) UPDATE_SIZE=1 ;;
        --skip-build) SKIP_BUILD=1 ;;
        --no-sim) NO_SIM=1 ;;
        --cmm-only) CMM_ONLY=1 ;;
        --cpp-only) CPP_ONLY=1 ;;
        --only=*) ONLY="${arg#--only=}" ;;
        -h | --help)
            sed -n '1,/^$/p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            echo "regress: unknown option: ${arg}" >&2
            exit 2
            ;;
    esac
done

# Resolve repo root from the script's own location so it works no matter
# where you invoke it from.
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
export YANC_LANG=en # the expected messages are the English ones
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

SCRATCH="${ROOT}/.smoke"
BIN_DIR="${SCRATCH}/bin"
WORK_DIR="${SCRATCH}/work"     # CMM phase scratch
WORK_CPP="${SCRATCH}/work_cpp" # CPP phase scratch
TMP_DIR="${SCRATCH}/tmp"       # CMM phase tmps

# the suffix the Makefile gives the tools: .exe on Windows, none elsewhere.
# The driver runs the tools next to it by that name, so the yanc checks need
# the binaries named as an install names them
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
CMMCOMP="${BIN_DIR}/cmmcomp${EXE}"
CPPC="${BIN_DIR}/cppcomp${EXE}"
ASMCOMP="${BIN_DIR}/asmcomp${EXE}"
YANC="${BIN_DIR}/yanc${EXE}"
CMM_UNIT="${BIN_DIR}/cmm_unit_test${EXE}"
GEN_GTKW="${BIN_DIR}/gen_gtkw${EXE}"
ISS="${BIN_DIR}/sapho_iss${EXE}"
HDL="${ROOT}/SAPHO"
CMM_ROOT="${ROOT}/Compilers/CMMComp"
SIZE_BASELINE_FILE="${CMM_ROOT}/Tests/size_baseline.txt"

CPP_ROOT="${ROOT}/Compilers/CPPComp"
SIMMAIN="${CPP_ROOT}/Tests/Verilator/sim_main.cpp"

# CPPComp build flags (target params burned into cppcomp.exe). Override
# via env when building a non-default-target binary.
# The float format follows from CFG_NUBITS and asmcomp sizes the stacks.
: "${CFG_NUBITS:=32}"
: "${CFG_NUGAIN:=128}"
: "${CFG_NUIOIN:=1}"
: "${CFG_NUIOOU:=1}"
: "${CFG_HEAPSZ:=2048}"
CPP_DEFS="-DCFG_NUBITS=${CFG_NUBITS} -DCFG_NUGAIN=${CFG_NUGAIN} \
          -DCFG_NUIOIN=${CFG_NUIOIN} -DCFG_NUIOOU=${CFG_NUIOOU} \
          -DCFG_HEAPSZ=${CFG_HEAPSZ}"

# Resolve iverilog / vvp / verilator the same way the runners do: Scripts/env.sh
# loads the setup.sh cache (tools.local.sh) and falls back to a PATH lookup, so
# there are no machine-specific hardcoded tool paths here. A pre-set env var
# (e.g. CI, or a non-default Verilator) still wins.
# shellcheck source=Scripts/env.sh
. "${ROOT}/Scripts/env.sh"
# shellcheck source=Scripts/vl_make.sh
. "${ROOT}/Scripts/vl_make.sh"

# Every Icarus run writes its waveform as FST, as the manual's commands do
# (vvp -fst): IVERILOG_DUMPER is how vvp takes that option from the
# environment, so it reaches every vvp below, retries included (#217).
export IVERILOG_DUMPER=fst

# load the size ratchet (prname -> num_ins). Lines starting with '#' are skipped.
declare -A SIZE_BASELINE
if [[ -f "${SIZE_BASELINE_FILE}" ]]; then
    while read -r name val || [[ -n "${name}" ]]; do
        case "${name}" in '' | \#*) continue ;; *) ;; esac
        val="${val%$'\r'}"
        [[ -n "${val}" ]] && SIZE_BASELINE[${name}]="${val}"
    done <"${SIZE_BASELINE_FILE}"
fi
declare -A SIZE_CURRENT

# the clocks of each test that never ends and repeats its loop (test -> clocks,
# Scripts/sim_clocks.py); with --update the goldens are written from whole runs
declare -A SIM_CLOCKS
if [[ "${UPDATE}" -eq 0 ]]; then
    while read -r name val || [[ -n "${name}" ]]; do
        case "${name}" in '' | \#*) continue ;; *) ;; esac
        SIM_CLOCKS[${name}]="${val%$'\r'}"
    done <"${CMM_ROOT}/Tests/sim_clocks.txt"
fi

# Up to two retries for a simulation that DIED. On a machine short of memory
# vvp can die mid-run with no message, on a different heavy float test each
# run; the same .vvp re-run then passes (twice in a row was seen once).
# Measured in 2026-09: nothing on stderr, a truncated VCD, and 1 GB free of
# 15.5 GB with one simulation 8x slower than usual -- paging, not YANC or
# Icarus, and not the waveform writer (without $dumpvars the time is the same). A simulation that exits
# non-zero -- or, in the C++ phase, leaves an empty or truncated output (a
# prefix of the golden) -- is run again; a wrong but complete output fails at
# once, never retried. Every retried test is listed at the end, so a flake
# stays visible without failing the board. A long retried list means: free
# memory on the machine before trusting the run's timings, and re-run a
# failing heavy test on its own.
retried_names=()
# On Windows the tools and vvp write text files in text mode, with CRLF, and
# the goldens are stored with LF (.gitattributes): every comparison with a
# golden ignores the CR, which is the line ending, not part of the result.
same() { cmp -s <(tr -d '\r' <"$1") <(tr -d '\r' <"$2"); } # same <a> <b>

vvp_once_more() { # vvp_once_more <name> <file.vvp>: re-run in the cwd (twice at most), 0 if it exits 0
    retried_names+=("$1")
    "${VVP}" "$2" >/dev/null 2>&1 && return 0
    "${VVP}" "$2" >/dev/null 2>&1
}
# The same rule for a pass that reads what vvp prints (tb_fifo, tb_dcfifo,
# KEYPS2, VGATEXT): run it in <dir> and leave its output in VVP_OUT, run again
# (twice at most) only when vvp exits non-zero. Not called in $(...), so that
# retried_names keeps the name.
vvp_capture() { # vvp_capture <name> <dir> <file.vvp>: VVP_OUT, and vvp's exit status
    local rc n=0
    VVP_OUT=$(cd "$2" && "${VVP}" -n "$3" 2>&1)
    rc=$?
    while [[ ${rc} -ne 0 ]] && [[ ${n} -lt 2 ]]; do
        [[ ${n} -eq 0 ]] && retried_names+=("$1")
        VVP_OUT=$(cd "$2" && "${VVP}" -n "$3" 2>&1)
        rc=$?
        n=$((n + 1))
    done
    return "${rc}"
}

# Examples to exclude from the standalone simulation phase (still run cmmcomp
# .asm compare AND asmcomp so their .sv + .mif are available for any
# downstream project-level link):
#   procBlind/procBlindOpt - take too long to simulate (heavy FISTA)
#   ArcTan/Seno/Sqrt   - Math benchmarks: compute internally with no out(...) calls
#   ProcDTW/ZeroCross  - real testbench lives in the multi-proc DTW project pass
#   cmm_define         - synthetic #define fixture; while(1) testbench loop,
#                        asm-golden compare is enough to lock the lexer expansion
#   ResetCheck         - real testbench is the directed reset pass (pulses rst
#                        mid-run); the generated standalone tb would idle in while(1)
#   link_*             - toma/cade need a partner: alone they wait forever; the
#                        real testbench is the LINK project pass
#   sapho_all_a/_b     - the same, real testbench is the LINKALL project pass
#   lk_*               - the same, real testbench is the LINK3 project pass
#   lkb_*              - the same, real testbench is the LINKB project pass
#   cmm_itr            - the generated tb ties itr to 0 and leaves cheguei open;
#                        the real testbench is the ITR project pass
SIM_SKIP=("procBlind" "procBlindOpt" "ArcTan" "Seno" "Sqrt" "ProcDTW" "ZeroCross" "cmm_define" "ResetCheck"
    "link_envia" "link_recebe" "link_ping" "link_pong" "sapho_all_a" "sapho_all_b"
    "lk_chain_a" "lk_chain_b" "lk_chain_c" "lk_fan_w" "lk_echo" "lk_count" "lk_count7" "lk_merge"
    "lk_flt_w" "lk_flt_r" "lkb_w" "lkb_rs" "lkb_ra" "cmm_itr")

# Examples to also skip the asmcomp build for (their .sv / .mif are
# never consumed elsewhere - no standalone sim, no project link).
BUILD_SKIP=("procBlind" "procBlindOpt" "ArcTan" "Seno" "Sqrt" "cmm_define")
build_skipped() {
    local name="$1"
    for s in "${BUILD_SKIP[@]}"; do [[ "${s}" == "${name}" ]] && return 0; done
    return 1
}
sim_skipped() {
    local name="$1"
    for s in "${SIM_SKIP[@]}"; do [[ "${s}" == "${name}" ]] && return 0; done
    return 1
}

# hardware.txt (optional, next to a test's golden): one "<PARAM> <value>" per
# line, held to the parameters the generated top passes the processor (an
# opcode parameter left out of the top counts as 0); "<N" asks for less than
# N. It says what hardware the program must (not) get, e.g. "F_DIV 0" for a
# float division nobody calls, "MDATAS <64" for a heap that must not be there.
# Prints the first mismatch and returns 1, or returns 0.
hw_check() { # hw_check <hardware.txt> <top.sv>
    [[ -f "$1" ]] || return 0
    local p want got
    while IFS=' ' read -r p want || [[ -n "${p}" ]]; do
        want="${want%$'\r'}"
        [[ -z "${p}" ]] && continue
        got=$(grep -oE "\.${p} *\( *[0-9]+ *\)" "$2" | head -1 | sed -E 's/.*\( *([0-9]+) *\)/\1/')
        if [[ "${want#<}" != "${want}" ]]; then # "<N": below N
            [[ "${got:-0}" -lt "${want#<}" ]] || {
                echo "hardware: ${p} is ${got:-0}, expected ${want}"; return 1
            }
        else
            [[ "${got:-0}" == "${want}" ]] || {
                echo "hardware: ${p} is ${got:-0}, expected ${want}"; return 1
            }
        fi
    done <"$1"
    return 0
}

# A stack that overflows in an Icarus run: the simulation's fl_overflow (core.sv,
# stack: a push with the stack full or a pop of an empty one, counted apart
# from the pointer, which wraps at a full power-of-two depth) went to 1 in the
# VCD. With the depths asmcomp works out (the peak itself, #145) it never
# should; a declared depth that is too small shows up here even when the
# outputs happen to match.
# Returns 1 when a flag fired, 0 otherwise (and when there is no VCD).
mk_list() { # mk_list <VAR> [prefix]: a source list of the Makefile, the only place it is written
    local f
    for f in $(make -s -C "${ROOT}" "print-$1"); do printf '%s%s ' "${2:-}" "${f}"; done
}

# The waveform as text, for stack_check and wave_map.py: <wave>.fst written as
# <wave>.vcd by gen_gtkw --vcd (libfst). Nothing when there is no FST.
fst_text() { # fst_text <wave without extension>
    [[ -f "$1.fst" ]] || return 0
    "${GEN_GTKW}" --vcd "$1.fst" >"$1.vcd"
}

stack_check() { # stack_check <tb.vcd>
    [[ -f "$1" ]] || return 0
    awk '{ sub(/\r$/, "") }
         !hdr && $1 == "$var" && $5 == "fl_overflow" { id[$4] = 1; next }
         $1 == "$enddefinitions"                 { hdr = 1; next }
         hdr && substr($0, 1, 1) == "1" && (substr($0, 2) in id) { fired = 1; exit }
         END { exit fired ? 1 : 0 }' "$1"
}

# ---- 1. build the 4 binaries ------------------------------------------------

# shellcheck disable=SC2046,SC2086 # the lists of the Makefile are words on purpose
if [[ "${SKIP_BUILD}" -eq 0 ]]; then
    echo "==> building cmmcomp + cppcomp + asmcomp + yanc"
    mkdir -p "${BIN_DIR}"

    # Wipe stale binaries first: a silently-failing gcc must NOT leave the
    # previous build in place to fool the regress into testing dead code.
    rm -f "${CMMCOMP}" "${CPPC}" "${ASMCOMP}" "${YANC}" "${CMM_UNIT}" "${GEN_GTKW}"

    # Per-binary `set -e` so a build error aborts the script. Without it,
    # a gcc -Werror failure would print to the terminal but the regress
    # would happily continue and run all examples against the (now-missing)
    # binary, hiding the real problem.
    set -e

    # Windows: each tool carries the manifest that makes it work in UTF-8
    # (Compilers/common/utf8.rc, as the Makefile builds it)
    UTF8RES=""
    CMM_STACK=""
    case "$(uname -s)" in
        MINGW* | MSYS* | CYGWIN*)
            CMM_STACK="$(mk_list CMM_STACK)" # cmmcomp's 16 MB stack, as the Makefile
            UTF8RES="${SCRATCH}/utf8_res.o"
            (cd "${ROOT}/Compilers/common" && windres -O coff utf8.rc "${UTF8RES}")
            ;;
        *) ;;
    esac

    pushd "${ROOT}/Compilers/CMMComp/Sources" >/dev/null
    bison -y -d -Wno-yacc CMMComp.y # as the Makefile: see there
    flex CMMComp.l
    gcc -O2 -Wall -Werror $(mk_list CMM_WARN) -o "${CMMCOMP}" \
        $(mk_list CMMCOMP_C) lex.yy.c y.tab.c \
        $(mk_list CMMCOMP_COMMON ../../common/) ${UTF8RES} ${CMM_STACK} -lm
    # cmmcomp's helpers one by one (UnitTest/cmm_unit_test.c): every object of
    # cmmcomp, the parser's main renamed so the test's own runs
    if ! { gcc -O2 -Wall -Werror -c -Dmain=cmmcomp_main -o "${BIN_DIR}/cmm_ytab.o" y.tab.c \
        && gcc -O2 -Wall -Werror $(mk_list CMM_WARN) -o "${CMM_UNIT}" ../UnitTest/cmm_unit_test.c \
            $(mk_list CMMCOMP_C) lex.yy.c "${BIN_DIR}/cmm_ytab.o" \
            $(mk_list CMMCOMP_COMMON ../../common/) ${UTF8RES} -lm; }; then
        rm -f "${CMM_UNIT}"
    fi
    rm -f lex.yy.c y.tab.c y.tab.h "${BIN_DIR}/cmm_ytab.o"
    popd >/dev/null

    pushd "${CPP_ROOT}/Sources" >/dev/null
    bison -y -d CPPComp.y
    flex CPPComp.l
    gcc -O2 -Wall \
        ${CPP_DEFS} -o "${CPPC}" \
        $(mk_list CPPCOMP_C) lex.yy.c y.tab.c \
        $(mk_list CPPCOMP_COMMON ../../common/) ${UTF8RES} -lm
    rm -f lex.yy.c y.tab.c y.tab.h
    popd >/dev/null

    pushd "${ROOT}/Compilers/ASMComp/Sources" >/dev/null
    flex -o ASMComp.c ASMComp.l
    flex -o pass1_lex.c pass1.l
    gcc -O2 -Wall -Werror -o "${ASMCOMP}" \
        ASMComp.c pass1_lex.c $(mk_list ASMCOMP_C) \
        $(mk_list ASMCOMP_COMMON ../../common/) ${UTF8RES} -lm
    rm -f ASMComp.c pass1_lex.c
    popd >/dev/null

    rm -f "${YANC}"
    gcc -O2 -Wall -Werror -o "${YANC}" $(mk_list YANC_SRC "${ROOT}/Compilers/Driver/") \
        $(mk_list YANC_COMMON "${ROOT}/Compilers/common/") ${UTF8RES}

    # leancomp, the dedicated circuit (#266): yanc --lean runs it
    gcc -O2 -Wall -Werror -o "${BIN_DIR}/leancomp${EXE}" \
        $(mk_list LEANCOMP_C "${ROOT}/Compilers/LeanComp/Sources/") \
        $(mk_list LEANCOMP_COMMON "${ROOT}/Compilers/common/") ${UTF8RES}

    # vhdlcomp, the one file in VHDL (#275): yanc --vhdl runs it
    gcc -O2 -Wall -Werror -o "${BIN_DIR}/vhdlcomp${EXE}" "${ROOT}/Compilers/VHDLComp/Sources/vhdlcomp.c" \
        $(mk_list VHDLCOMP_COMMON "${ROOT}/Compilers/common/") ${UTF8RES}

    # the instruction-set simulator, for the tests simulated for less than their golden
    gcc -O2 -Wall -Werror -o "${ISS}" "${ROOT}/Scripts/iss/sapho_iss.c" -lm

    # gen_gtkw, for its --vcd: the waveform checks below read the FST as text.
    # libfst is built as the Makefile builds it (-w, no -Werror, zlib).
    for f in fstapi fastlz lz4; do
        gcc -O2 -w -c -o "${BIN_DIR}/${f}.o" "${ROOT}/Scripts/libfst/${f}.c"
    done
    gcc -O2 -Wall -Werror -o "${GEN_GTKW}" "${ROOT}/Scripts/gen_gtkw.c" "${ROOT}/Compilers/common/exe_dir.c" "${ROOT}/Compilers/common/yanc_lang.c" "${ROOT}/Compilers/common/xstr.c" "${BIN_DIR}/fstapi.o" "${BIN_DIR}/fastlz.o" "${BIN_DIR}/lz4.o" ${UTF8RES} $(mk_list ZLIB) -lm
    rm -f "${BIN_DIR}/fstapi.o" "${BIN_DIR}/fastlz.o" "${BIN_DIR}/lz4.o"

    set +e
fi

mkdir -p "${WORK_DIR}" "${WORK_CPP}" "${TMP_DIR}"

# Accumulators for the combined summary at the end.
pass=0
fail=0
failed_names=()

# ---- the queue ---------------------------------------------------------------
# Each test and each check below is a function that adds to pass and fail and
# prints its lines. The queue at the end of this file runs them, JOBS at once,
# each in a process of its own that counts from zero; when it ends, what it
# printed and counted is added here. A process that ends without leaving its
# count is a failure, never a silence.
JOB_DIR="${SCRATCH}/jobs"
rm -rf "${JOB_DIR}"
mkdir -p "${JOB_DIR}"
if [[ -z "${JOBS:-}" ]]; then # half the processors, 8 at most: a simulation that lacks memory dies
    JOBS=$(($(nproc 2>/dev/null || echo 2) / 2))
    [[ "${JOBS}" -gt 8 ]] && JOBS=8
    [[ "${JOBS}" -lt 1 ]] && JOBS=1
fi
JOBS_IN=$(((JOBS + 3) / 4)) # and inside a job that has programs of its own to run
job_n=0
job_left=()
job_names=()
job_secs=() # job_left: the jobs not shown yet

job_run() { # job_run <n> <function> [argument]: in its own process
    # names no check uses: a check's own variables are the same shell's
    local job_file="${JOB_DIR}/$1" job_start=${SECONDS} job_x; shift
    pass=0
    fail=0
    failed_names=()
    retried_names=()
    SIZE_CURRENT=()
    # a temporary folder of its own: on Windows, vvp processes that write their
    # FST at the same time in one TMP crash (11 of 160; 0 of 320 apart). Outside
    # the repository: check_api.py needs a file yanc's folder does not hold.
    local job_tmp
    job_tmp="$(mktemp -d)"
    TMPDIR="${job_tmp}"
    command -v cygpath >/dev/null 2>&1 && TMPDIR="$(cygpath -m "${job_tmp}")"
    export TMPDIR TMP="${TMPDIR}" TEMP="${TMPDIR}"
    "$@"
    rm -rf "${job_tmp}"
    {
        echo "count ${pass} ${fail} $((SECONDS - job_start))"
        for job_x in "${failed_names[@]}"; do echo "failed ${job_x}"; done
        for job_x in "${retried_names[@]}"; do echo "retried ${job_x}"; done
        for job_x in "${!SIZE_CURRENT[@]}"; do echo "size ${job_x} ${SIZE_CURRENT[${job_x}]}"; done
    } >"${job_file}.part" && mv "${job_file}.part" "${job_file}.end"
}

job_show() { # the jobs that ended since the last time
    local what a b c f i left=()
    for i in "${job_left[@]}"; do
        f="${JOB_DIR}/${i}"
        [[ -e "${f}.end" ]] || {
            left+=("${i}"); continue
        }
        cat "${f}.out"
        while read -r what a b c; do
            case "${what}" in
                count)
                    pass=$((pass + a))
                    fail=$((fail + b))
                    job_secs+=("${c} ${job_names[${i}]}")
                    ;;
                failed) failed_names+=("${a}${b:+ ${b}}${c:+ ${c}}") ;;
                retried) retried_names+=("${a}") ;;
                size) SIZE_CURRENT[${a}]="${b}" ;;
                *) ;;
            esac
        done <"${f}.end"
    done
    job_left=("${left[@]}")
}

job() { # job <name> <function> [argument]: run it when one of the JOBS places is free
    [[ -z "${ONLY}" ]] || [[ ",${ONLY}," == *",$1,"* ]] || return 0
    while [[ "$(jobs -rp | wc -l)" -ge "${JOBS}" ]]; do wait -n; done
    job_names+=("$1"); shift
    job_run "${job_n}" "$@" >"${JOB_DIR}/${job_n}.out" 2>&1 </dev/null &
    job_left+=("${job_n}")
    job_n=$((job_n + 1))
    job_show
}

job_need() { # job_need <from> <to>: those jobs, the last not counted, have ended
    local i
    for ((i = $1; i < $2; i++)); do
        while [[ ! -e "${JOB_DIR}/${i}.end" ]] && [[ -n "$(jobs -rp)" ]]; do
            wait -n
            job_show
        done
    done
}

job_wait() { # every job so far has ended
    local i
    wait
    job_show
    for i in "${job_left[@]}"; do
        cat "${JOB_DIR}/${i}.out"
        echo "FAIL (${job_names[${i}]}): its process ended without a result"
        fail=$((fail + 1))
        failed_names+=("${job_names[${i}]}")
    done
    job_left=()
}

trap 'kill $(jobs -p) 2>/dev/null; exit 130' INT TERM

# ---- 2. CMM phase ----------------------------------------------------------
# Each test is a folder Compilers/CMMComp/Tests/<prname>/ holding
# <prname>.cmm, its own files (array inits, input_N.txt) and golden.asm +
# golden_sim/. Project-pass wrappers (DTW, LINK, FIFO, ...) have no
# <prname>.cmm and are left out. The test is copied to $WORK_DIR/<prname>
# and compiled into $WORK_DIR/<prname>/<prname>/, its output folder.
cmm_test() { # cmm_test <file.cmm>
    local cmm="$1"
    proc_dir_rel="$(dirname "${cmm}")"
    prname="$(basename "${proc_dir_rel}")"
    filename="$(basename "${cmm}")"

    work_proc="${WORK_DIR}/${prname}"
    rm -rf "${work_proc}"
    cp -R "${proc_dir_rel}" "${work_proc}"

    out="${work_proc}/${prname}" # the output folder
    tmp="${out}"

    asm_file="${out}/${prname}.asm"
    golden="${proc_dir_rel}/golden.asm"

    # cmmcomp step ------------------------------------------------------
    msgs="${work_proc}/messages.txt" # what cmmcomp and asmcomp print
    # a test with a wave_arrays.txt has every array element in the
    # waveform too, so wave_map.py --vcd checks the arrays' writes (#234)
    wave_flag=()
    [[ -f "${proc_dir_rel}/wave_arrays.txt" ]] && wave_flag=(--wave-arrays)
    if ! "${CMMCOMP}" "${wave_flag[@]}" -o "${out}" "${work_proc}/${filename}" >"${msgs}" 2>&1; then
        echo "FAIL (${prname}): cmmcomp exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi
    [[ -s "${asm_file}" ]] || {
        echo "FAIL (${prname}): asm missing/empty"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    }

    # size ratchet ------------------------------------------------------
    num_ins=$(grep "^num_ins " "${tmp}/prog_log.txt" 2>/dev/null | awk '{print $2}')
    SIZE_CURRENT[${prname}]="${num_ins:-0}"
    baseline="${SIZE_BASELINE[${prname}]:-}"
    size_grew=0
    if [[ -z "${baseline}" ]]; then
        size_msg="  [size: ${num_ins:-?}, no baseline]"
        # a new example enters with its count, or the ratchet never holds it
        if [[ "${UPDATE_SIZE}" -eq 0 ]]; then
            echo "FAIL (${prname}): no size baseline; add \"${prname} ${num_ins:-?}\" to ${SIZE_BASELINE_FILE}"
            fail=$((fail + 1))
            failed_names+=("${prname}"); return
        fi
    elif [[ "${num_ins:-0}" -gt "${baseline}" ]]; then
        size_msg="  [size: ${num_ins}, GREW +$((num_ins - baseline)) vs ${baseline}]"
        size_grew=1
    elif [[ "${num_ins:-0}" -lt "${baseline}" ]]; then
        size_msg="  [size: ${num_ins}, -$((baseline - num_ins)) vs ${baseline}]"
    else
        size_msg="  [size: ${num_ins}]"
    fi
    if [[ "${size_grew}" -eq 1 ]] && [[ "${UPDATE_SIZE}" -eq 0 ]]; then
        echo "FAIL (${prname}):${size_msg}"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    # .asm capture or compare -------------------------------------------
    if [[ "${UPDATE}" -eq 1 ]]; then
        cp "${asm_file}" "${golden}"
        asm_status="UPDATED"
    elif [[ ! -f "${golden}" ]]; then
        echo "FAIL (${prname}): no golden at ${golden} (run --update?)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    elif same "${asm_file}" "${golden}"; then
        asm_status="PASS"
    else
        echo "FAIL (${prname}): asm differs from golden"
        diff --strip-trailing-cr "${golden}" "${asm_file}" | head -20 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    # asmcomp and the waveform's tables -----------------------------------
    # The source line and the instruction the waveform shows at each
    # address, and its variables, come from tables cmmcomp writes and
    # asmcomp completes, not from the .asm: a change can keep the .asm and
    # move them. wave_map.py checks the tables agree with each other and
    # with the .asm, and that each instruction is on a line that can have
    # produced it; golden_map.txt holds what they show.
    if ! "${ASMCOMP}" -f 100 -c "${SIM_CLOCKS[${prname}]:-100000}" "${asm_file}" >>"${msgs}" 2>&1; then
        echo "FAIL (${prname}): asmcomp exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi
    golden_map="${proc_dir_rel}/golden_map.txt"
    if ! python3 "${ROOT}/Scripts/wave_map.py" "${out}" "${prname}" "${msgs}" >"${work_proc}/map.txt"; then
        echo "FAIL (${prname}): the waveform's tables are wrong (Scripts/wave_map.py, above)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi
    # sapho_all has every construct: the rules must notice its map broken
    if [[ "${prname}" == sapho_all ]] && ! python3 "${ROOT}/Scripts/wave_map.py" "${out}" "${prname}" --selftest >/dev/null; then
        echo "FAIL (${prname}): the waveform's rules miss a broken map (wave_map.py --selftest, above)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi
    if [[ "${UPDATE_MAP}" -eq 1 ]]; then
        cp "${work_proc}/map.txt" "${golden_map}"
    elif [[ ! -f "${golden_map}" ]]; then
        echo "FAIL (${prname}): no golden_map.txt (run --update-map?)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    elif ! same "${work_proc}/map.txt" "${golden_map}"; then
        echo "FAIL (${prname}): what the waveform shows differs from golden_map.txt"
        diff --strip-trailing-cr "${golden_map}" "${work_proc}/map.txt" | head -20 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    # simulation phase --------------------------------------------------
    if [[ "${NO_SIM}" -eq 1 ]] || build_skipped "${prname}"; then
        echo "${asm_status} (${prname})  [sim skipped]${size_msg}"
        pass=$((pass + 1))
        return
    fi

    if ! hw_msg=$(hw_check "${proc_dir_rel}/hardware.txt" "${out}/${prname}.sv"); then
        echo "FAIL (${prname}): ${hw_msg}"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    # Procs whose real testbench lives at the project level (DTW): build their
    # .sv/.mif here for the project pass to link, skip standalone iverilog.
    if sim_skipped "${prname}"; then
        echo "${asm_status} (${prname})  [standalone sim skipped]${size_msg}"
        pass=$((pass + 1))
        return
    fi

    uproc="${out}/${prname}"
    tb="${tmp}/${prname}_tb.sv"
    if [[ ! -s "${uproc}.sv" ]] || [[ ! -s "${tb}" ]]; then
        echo "FAIL (${prname}): asmcomp artifacts missing"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    if ! "${IVERILOG}" -g2012 -s "${prname}_tb" -o "${tmp}/${prname}.vvp" \
        "${tb}" "${uproc}.sv" \
        "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
        "${HDL}/core.sv" "${HDL}/ula.sv" >/dev/null 2>&1; then
        echo "FAIL (${prname}): iverilog exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    pushd "${out}" >/dev/null
    "${VVP}" "${tmp}/${prname}.vvp" >/dev/null 2>&1
    vvp_status=$?
    if [[ ${vvp_status} -ne 0 ]]; then
        vvp_once_more "${prname}" "${tmp}/${prname}.vvp"
        vvp_status=$?
    fi
    popd >/dev/null
    if [[ ${vvp_status} -ne 0 ]]; then
        echo "FAIL (${prname}): vvp exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi
    fst_text "${tmp}/${prname}_tb"
    if ! stack_check "${tmp}/${prname}_tb.vcd"; then
        echo "FAIL (${prname}): a stack overflowed in the simulation (fl_overflow)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi
    if [[ -f "${tmp}/${prname}_tb.vcd" ]] && ! python3 "${ROOT}/Scripts/wave_map.py" "${out}" "${prname}" --vcd "${tmp}/${prname}_tb.vcd" >/dev/null; then
        echo "FAIL (${prname}): the waveform disagrees with the program (wave_map.py --vcd, above)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    sim_dir="${out}"
    golden_sim="${proc_dir_rel}/golden_sim"
    out_files=("${sim_dir}"/output_*.txt)
    if [[ "${#out_files[@]}" -eq 0 ]] || [[ ! -e "${out_files[0]}" ]]; then
        echo "FAIL (${prname}): testbench produced no output_*.txt"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    if [[ "${UPDATE}" -eq 1 ]]; then
        rm -rf "${golden_sim}"
        mkdir -p "${golden_sim}"
        for f in "${out_files[@]}"; do cp "${f}" "${golden_sim}/"; done
        echo "${asm_status} (${prname})  [sim UPDATED, ${#out_files[@]} file(s)]${size_msg}"
        pass=$((pass + 1))
        return
    fi

    if [[ ! -d "${golden_sim}" ]]; then
        echo "FAIL (${prname}): no sim golden at ${golden_sim} (run --update?)"
        fail=$((fail + 1))
        failed_names+=("${prname}"); return
    fi

    # a shortened run has the golden's first lines: as many as the
    # instruction-set simulator writes in the same clocks, so a processor that
    # stops writing is seen too
    golden_dir="${golden_sim}"
    if [[ -n "${SIM_CLOCKS[${prname}]:-}" ]]; then
        golden_dir="${work_proc}/golden_short"
        mkdir -p "${golden_dir}"
        if ! "${ISS}" "${uproc}.sv" "${uproc}_inst.mif" "${uproc}_data.mif" -d "${proc_dir_rel}" -o "${golden_dir}" -q 2>/dev/null; then
            echo "FAIL (${prname}): the instruction-set simulator does not run it"
            fail=$((fail + 1))
            failed_names+=("${prname}"); return
        fi
        for f in "${golden_dir}"/output_*.txt; do
            head -n "$(grep -c '' "${f}")" "${golden_sim}/$(basename "${f}")" >"${f}.golden" && mv "${f}.golden" "${f}"
        done
    fi

    sim_fail=0
    for f in "${out_files[@]}"; do
        base="$(basename "${f}")"
        if ! same "${f}" "${golden_dir}/${base}"; then
            echo "FAIL (${prname}): ${base} differs from sim golden"
            sim_fail=1
        fi
    done
    if [[ ${sim_fail} -eq 0 ]]; then
        echo "${asm_status} (${prname})  [sim OK]${size_msg}"
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("${prname}")
    fi
}

# ---- 3. project pass: multi-proc DTW with top-level testbench ----------
pass_dtw() {
    proj="DTW"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    golden_proj="${CMM_ROOT}/Tests/${proj}/golden_sim"
    procs=("ProcDTW" "ZeroCross")

    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"

    project_ok=1
    proc_vs=()
    for p in "${procs[@]}"; do
        if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
            echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
            project_ok=0; break
        fi
        proc_vs+=("${WORK_DIR}/${p}/${p}/${p}.sv")
        cp "${WORK_DIR}/${p}/${p}/${p}.sv" "${proj_tmp}/"
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${proj_tmp}/"
        cp "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
    done

    if [[ "${project_ok}" -eq 1 ]]; then
        cp "${proj_top}"/*.txt "${proj_tmp}/" 2>/dev/null || true

        if ! "${IVERILOG}" -g2012 -s top_level_tb -o "${proj_tmp}/${proj}.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${HDL}/myFIFO.sv" \
            "${proc_vs[@]}" \
            "${proj_top}"/*.{v,sv} >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        fi
    fi

    if [[ "${project_ok}" -eq 1 ]]; then
        pushd "${proj_tmp}" >/dev/null
        # No waveform here: the tb gates $dumpvars behind +WAVE, so we run
        # without it. Dumping every signal of this heavy multi-proc sim
        # through the FST writer intermittently crashed vvp on Windows
        # (exit 1, empty stderr) -- a flaky DTW failure -- and the dump is
        # pure overhead since this pass only compares the output_*.txt logs,
        # never the trace. multi_proc (--sim iverilog|verilator) passes +WAVE
        # for the interactive GTKWave flow.
        "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
        vvp_status=$?
        if [[ ${vvp_status} -ne 0 ]]; then
            vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
            vvp_status=$?
        fi
        popd >/dev/null
        if [[ ${vvp_status} -ne 0 ]]; then
            echo "FAIL (${proj}): vvp exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        fi
    fi

    if [[ "${project_ok}" -eq 1 ]]; then
        out_files=("${proj_tmp}"/output_*.txt)
        if [[ "${#out_files[@]}" -eq 0 ]] || [[ ! -e "${out_files[0]}" ]]; then
            echo "FAIL (${proj}): testbench produced no output_*.txt"
            fail=$((fail + 1))
            failed_names+=("${proj}")
        elif [[ "${UPDATE}" -eq 1 ]]; then
            rm -rf "${golden_proj}"
            mkdir -p "${golden_proj}"
            for f in "${out_files[@]}"; do cp "${f}" "${golden_proj}/"; done
            echo "UPDATED (${proj})  [sim UPDATED, ${#out_files[@]} file(s)]"
            pass=$((pass + 1))
        elif [[ ! -d "${golden_proj}" ]]; then
            echo "FAIL (${proj}): no sim golden at ${golden_proj} (run --update?)"
            fail=$((fail + 1))
            failed_names+=("${proj}")
        else
            sim_fail=0
            for f in "${out_files[@]}"; do
                base="$(basename "${f}")"
                if ! same "${f}" "${golden_proj}/${base}"; then
                    echo "FAIL (${proj}): ${base} differs from sim golden"
                    sim_fail=1
                fi
            done

            # Correctness anchor: a working DTW emits 459908 on its
            # first DTW output port at @out_en. The byte-equal golden
            # compare above catches regressions only if someone hasn't
            # rerun --update; this assertion stays load-bearing even
            # then, and gives a useful failure message tied to the
            # algorithm rather than to a blob diff.
            anchor_file="${proj_tmp}/output_dtw_1.txt"
            anchor_expect="459908"
            anchor_got=$(tr -d '[:space:]' <"${anchor_file}" 2>/dev/null)
            if [[ "${anchor_got}" != "${anchor_expect}" ]]; then
                echo "FAIL (${proj}): output_dtw_1 expected '${anchor_expect}' got '${anchor_got}'"
                sim_fail=1
            fi

            if [[ ${sim_fail} -eq 0 ]]; then
                echo "PASS (${proj})  [sim OK, output_dtw_1=${anchor_expect}]"
                pass=$((pass + 1))
            else
                fail=$((fail + 1))
                failed_names+=("${proj}")
            fi
        fi
    fi
}

# ---- 3a. project pass: two SAPHOs over toma/cade ------------------------
# docs/design/toma-and-cade.md. link_envia hands 16 values to link_recebe (their
# waits cross over, so each side arrives first in turn); link_ping and
# link_pong use one link both ways. Besides the sim golden, the outputs are
# checked against the sequences computed here (n*7+3, n+1), which stay
# load-bearing after an --update.
pass_link() {
    proj="LINK"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    golden_proj="${CMM_ROOT}/Tests/${proj}/golden_sim"
    procs=("link_envia" "link_recebe" "link_ping" "link_pong")

    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"

    project_ok=1
    proc_vs=()
    for p in "${procs[@]}"; do
        if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
            echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
            project_ok=0; break
        fi
        proc_vs+=("${WORK_DIR}/${p}/${p}/${p}.sv")
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${proj_tmp}/"
        cp "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
    done

    # the C++ partners of the mixed pairs: built here, as the CPP phase
    # builds its tests (it runs after this pass)
    for p in link_cpp_recebe link_cpp_ping; do
        [[ "${project_ok}" -eq 1 ]] || break
        cp_dir="${proj_tmp}/cpp/${p}"
        if ! "${CPPC}" -o "${cp_dir}" "${proj_top}/../cpp/${p}.cpp" >/dev/null 2>&1 \
            || ! "${ASMCOMP}" -f 100 -c 100000 "${cp_dir}/${p}.asm" >/dev/null 2>&1; then
            echo "FAIL (${proj}): building the C++ partner ${p}"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0; break
        fi
        proc_vs+=("${cp_dir}/${p}.sv")
        cp "${cp_dir}/${p}_data.mif" "${cp_dir}/${p}_inst.mif" "${proj_tmp}/"
    done

    if [[ "${project_ok}" -eq 1 ]] && ! "${IVERILOG}" -g2012 -s link_tb -o "${proj_tmp}/${proj}.vvp" \
        "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
        "${HDL}/core.sv" "${HDL}/ula.sv" "${proc_vs[@]}" \
        "${proj_top}/link_tb.v" >/dev/null 2>&1; then
        echo "FAIL (${proj}): iverilog exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${proj}")
        project_ok=0
    fi

    if [[ "${project_ok}" -eq 1 ]]; then
        pushd "${proj_tmp}" >/dev/null
        "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
        vvp_status=$?
        if [[ ${vvp_status} -ne 0 ]]; then
            vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
            vvp_status=$?
        fi
        popd >/dev/null
        if [[ ${vvp_status} -ne 0 ]]; then
            echo "FAIL (${proj}): vvp exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        fi
    fi

    if [[ "${project_ok}" -eq 1 ]]; then
        if [[ "${UPDATE}" -eq 1 ]]; then
            rm -rf "${golden_proj}"
            mkdir -p "${golden_proj}"
            cp "${proj_tmp}"/output_*.txt "${golden_proj}/"
            echo "UPDATED (${proj})  [sim UPDATED]"
        fi
        sim_fail=0
        for f in output_link.txt output_pingpong.txt output_link_cpp.txt output_pingpong_cpp.txt; do
            if [[ ! -s "${proj_tmp}/${f}" ]]; then
                echo "FAIL (${proj}): the testbench wrote no ${f}"
                sim_fail=1
            elif ! same "${proj_tmp}/${f}" "${golden_proj}/${f}"; then
                echo "FAIL (${proj}): ${f} differs from sim golden"
                sim_fail=1
            fi
        done
        # the sequences themselves: every value once, in order
        want_link=$(for n in $(seq 0 15); do echo $((n * 7 + 3)); done | tr '\n' ' ')
        want_pp=$(seq 1 16 | tr '\n' ' ')
        got_link=$(tr -d '\r' <"${proj_tmp}/output_link.txt" 2>/dev/null | tr '\n' ' ')
        got_pp=$(tr -d '\r' <"${proj_tmp}/output_pingpong.txt" 2>/dev/null | tr '\n' ' ')
        if [[ "${got_link}" != "${want_link}" ]]; then
            echo "FAIL (${proj}): envia->recebe got '${got_link}', want '${want_link}'"
            sim_fail=1
        fi
        if [[ "${got_pp}" != "${want_pp}" ]]; then
            echo "FAIL (${proj}): ping<->pong got '${got_pp}', want '${want_pp}'"
            sim_fail=1
        fi
        got_link_cpp=$(tr -d '\r' <"${proj_tmp}/output_link_cpp.txt" 2>/dev/null | tr '\n' ' ')
        got_pp_cpp=$(tr -d '\r' <"${proj_tmp}/output_pingpong_cpp.txt" 2>/dev/null | tr '\n' ' ')
        if [[ "${got_link_cpp}" != "${want_link}" ]]; then
            echo "FAIL (${proj}): envia(C+-)->recebe(C++) got '${got_link_cpp}', want '${want_link}'"
            sim_fail=1
        fi
        if [[ "${got_pp_cpp}" != "${want_pp}" ]]; then
            echo "FAIL (${proj}): ping(C++)<->pong(C+-) got '${got_pp_cpp}', want '${want_pp}'"
            sim_fail=1
        fi
        if [[ ${sim_fail} -eq 0 ]]; then
            echo "PASS (${proj})  [sim OK, 16 values each way, in order; C+- and C+-/C++ pairs]"
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            failed_names+=("${proj}")
        fi
    fi

    # the same programs on two clocks (20 ns and 27.3 ns), LINKAS = 1
    # (docs/design/toma-and-cade.md section 8): checked against the sequences only
    if [[ "${project_ok}" -eq 1 ]]; then
        name2="LINK2"
        if ! "${IVERILOG}" -g2012 -s link2_tb -o "${proj_tmp}/${name2}.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${proc_vs[@]}" \
            "${proj_top}/link2_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${name2}): iverilog exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${name2}")
        else
            pushd "${proj_tmp}" >/dev/null
            "${VVP}" "${proj_tmp}/${name2}.vvp" >/dev/null 2>&1
            vvp_status=$?
            if [[ ${vvp_status} -ne 0 ]]; then
                vvp_once_more "${name2}" "${proj_tmp}/${name2}.vvp"
                vvp_status=$?
            fi
            popd >/dev/null
            sim_fail=0
            if [[ ${vvp_status} -ne 0 ]]; then
                echo "FAIL (${name2}): vvp exited non-zero"
                sim_fail=1
            else
                want_link=$(for n in $(seq 0 15); do echo $((n * 7 + 3)); done | tr '\n' ' ')
                want_pp=$(seq 1 16 | tr '\n' ' ')
                for f in output_link2_fs.txt output_link2_sf.txt output_pingpong2.txt; do
                    want="${want_link}"
                    [[ "${f}" == output_pingpong2.txt ]] && want="${want_pp}"
                    got=$(tr -d '\r' <"${proj_tmp}/${f}" 2>/dev/null | tr '\n' ' ')
                    if [[ "${got}" != "${want}" ]]; then
                        echo "FAIL (${name2}): ${f} got '${got}', want '${want}'"
                        sim_fail=1
                    fi
                done
            fi
            if [[ ${sim_fail} -eq 0 ]]; then
                echo "PASS (${name2})  [two clocks, 20 ns / 27.3 ns: 16 values each way, in order]"
                pass=$((pass + 1))
            else
                fail=$((fail + 1))
                failed_names+=("${name2}")
            fi
        fi
    fi
}

# ---- 3a. project pass LINKALL: the whole processor over toma/cade -------
# sapho_all_a hands its result to sapho_all_b, on one clock (LINKAS 0) and
# on two (LINKAS 1); sapho_all alone runs with its output fed back
# (input = last output XOR 7). Checked against model.py only: A's lines are
# model(7), B's model(model(7)), and each fed-back line is model of the
# previous one XOR 7. The two programs must stay sapho_all plus the lines
# marked // LINK (checked first, also under --no-sim).
pass_linkall() {
    sa_dir="${CMM_ROOT}/Tests/sapho_all"
    mkdir -p "${TMP_DIR}"
    grep -v -E '// LINK|^#PRNAME' "${sa_dir}/sapho_all.cmm" >"${TMP_DIR}/linkall_src0.txt"
    for p in sapho_all_a sapho_all_b; do
        # temp files, not <(...): MSYS2's diff/cmp can't always open /proc paths
        grep -v -E '// LINK|^#PRNAME' "${CMM_ROOT}/Tests/${p}/${p}.cmm" >"${TMP_DIR}/linkall_src1.txt"
        if ! diff "${TMP_DIR}/linkall_src0.txt" "${TMP_DIR}/linkall_src1.txt" >/dev/null; then
            echo "FAIL (LINKALL-source): ${p}.cmm differs from sapho_all.cmm beyond its // LINK lines"
            fail=$((fail + 1))
            failed_names+=("LINKALL-source")
        else
            pass=$((pass + 1))
        fi
    done
    [[ "${NO_SIM}" -eq 0 ]] || return 0

    proj="LINKALL"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"
    project_ok=1
    runs=(.) # the folders with the outputs of each run
    proc_vs=()
    for p in sapho_all sapho_all_a sapho_all_b; do
        if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
            echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0; break
        fi
        proc_vs+=("${WORK_DIR}/${p}/${p}/${p}.sv")
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
    done
    la_vs=("${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" "${HDL}/core.sv" "${HDL}/ula.sv"
        "${proc_vs[@]}" "${ROOT}/Scripts/hw/link_partner.v" "${proj_top}/linkall_tb.v")
    if [[ "${project_ok}" -eq 1 ]] && [[ -n "${VERILATOR:-}" ]]; then
        # five processors with every instruction: six times as fast under
        # Verilator, its build included, as under Icarus
        if ! { "${VERILATOR}" --cc --exe --main --timing --top-module linkall_tb --Mdir "${proj_tmp}/obj" -o sim \
            -Wno-fatal -Wno-lint -Wno-style --x-assign unique --x-initial unique \
            ${YANC_VL_CFLAGS:+-CFLAGS "${YANC_VL_CFLAGS}"} "${la_vs[@]}" \
            && vl_make "${proj_tmp}/obj" Vlinkall_tb sim "${proj_tmp}/runtime"; } >"${proj_tmp}/verilator.log" 2>&1; then
            echo "FAIL (${proj}): Verilator does not build it"
            grep -iE 'error|undefined' "${proj_tmp}/verilator.log" | head -5 | sed 's/^/    /'
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        else
            # eight draws of the registers' initial values: none may reach a result
            runs=()
            for seed in 1 2 3 4 5 6 7 8; do
                while [[ "$(jobs -rp | wc -l)" -ge "${JOBS_IN}" ]]; do wait -n; done
                runs+=("seed${seed}")
                mkdir -p "${proj_tmp}/seed${seed}"
                cp "${proj_tmp}"/*.mif "${proj_tmp}/seed${seed}/"
                {
                    cd "${proj_tmp}/seed${seed}" || exit
                    ../obj/sim +verilator+rand+reset+2 "+verilator+seed+${seed}" || touch died
                } >/dev/null 2>&1 &
            done
            wait
            if compgen -G "${proj_tmp}/seed*/died" >/dev/null; then
                project_ok=0
                echo "FAIL (${proj}): the simulation exited non-zero"
                fail=$((fail + 1))
                failed_names+=("${proj}")
            fi
        fi
    elif [[ "${project_ok}" -eq 1 ]]; then
        if ! "${IVERILOG}" -g2012 -s linkall_tb -o "${proj_tmp}/${proj}.vvp" "${la_vs[@]}" >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        fi
        if [[ "${project_ok}" -eq 1 ]]; then
            pushd "${proj_tmp}" >/dev/null
            "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
            vvp_status=$?
            if [[ ${vvp_status} -ne 0 ]]; then
                vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
                vvp_status=$?
            fi
            popd >/dev/null
            if [[ ${vvp_status} -ne 0 ]]; then
                echo "FAIL (${proj}): vvp exited non-zero"
                fail=$((fail + 1))
                failed_names+=("${proj}")
                project_ok=0
            fi
        fi
    fi
    if [[ "${project_ok}" -eq 1 ]]; then
        sim_fail=0
        la_a=$(python3 "${sa_dir}/model.py" 7)
        la_b=$(python3 "${sa_dir}/model.py" "${la_a}")
        for run in "${runs[@]}"; do
            for f in a1 b1 a2 b2; do
                want=${la_a}
                [[ "${f:0:1}" == b ]] && want=${la_b}
                lines=$(grep -c '' "${proj_tmp}/${run}/output_${f}.txt" 2>/dev/null)
                other=$(tr -d '\r' <"${proj_tmp}/${run}/output_${f}.txt" 2>/dev/null | grep -cvx -- "${want}")
                if [[ "${lines:-0}" -lt 12 ]] || [[ "${other}" -ne 0 ]]; then
                    echo "FAIL (${proj}, ${run}): output_${f}.txt has ${lines:-0} lines, ${other} not ${want}"
                    sim_fail=1
                fi
            done
            prev=0
            n=0
            while IFS= read -r v; do
                v="${v%$'\r'}"
                want=$(python3 "${sa_dir}/model.py" $((prev ^ 7)))
                if [[ "${v}" != "${want}" ]]; then
                    echo "FAIL (${proj}, ${run}): fed back, line $((n + 1)) is ${v}, want model($((prev ^ 7))) = ${want}"
                    sim_fail=1; break
                fi
                prev=${v}
                n=$((n + 1))
            done <"${proj_tmp}/${run}/output_fb.txt"
            [[ "${n}" -ge 12 ]] || {
                [[ "${sim_fail}" -eq 1 ]] || echo "FAIL (${proj}, ${run}): fed back, only ${n} lines"
                sim_fail=1
            }
        done
        if [[ ${sim_fail} -eq 0 ]]; then
            echo "PASS (${proj})  [sapho_all A -> B: one clock and two clocks, A = ${la_a}, B = ${la_b}; alone fed back, ${n} turns = model.py; initial values drawn ${#runs[@]} times]"
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            failed_names+=("${proj}")
        fi
    fi
}

# ---- 3a. project pass LINK3: several links per processor ----------------
# docs/design/toma-and-cade-links.md, on 20 ns / 27.3 ns clocks: a chain A -> B -> C
# (A->B with the _sync forms, B->C synchronized; once more with the C++
# middle lk_cpp_chain_b), fan-out (two TOM links), fan-in (two CAD links)
# and a float word over a link. Checked against the sequences computed here.
pass_link3() {
    proj="LINK3"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"
    project_ok=1
    proc_vs=()
    for p in lk_chain_a lk_chain_b lk_chain_c lk_fan_w lk_echo lk_count lk_count7 lk_merge lk_flt_w lk_flt_r; do
        if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
            echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0; break
        fi
        proc_vs+=("${WORK_DIR}/${p}/${p}/${p}.sv")
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
    done
    p=lk_cpp_chain_b
    if [[ "${project_ok}" -eq 1 ]]; then
        cp_dir="${proj_tmp}/cpp/${p}"
        if ! "${CPPC}" -o "${cp_dir}" "${proj_top}/../cpp/${p}.cpp" >/dev/null 2>&1 \
            || ! "${ASMCOMP}" -f 100 -c 100000 "${cp_dir}/${p}.asm" >/dev/null 2>&1; then
            echo "FAIL (${proj}): building the C++ middle ${p}"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        else
            proc_vs+=("${cp_dir}/${p}.sv")
            cp "${cp_dir}/${p}_data.mif" "${cp_dir}/${p}_inst.mif" "${proj_tmp}/"
        fi
    fi
    if [[ "${project_ok}" -eq 1 ]] && ! "${IVERILOG}" -g2012 -s link3_tb -o "${proj_tmp}/${proj}.vvp" \
        "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
        "${HDL}/core.sv" "${HDL}/ula.sv" "${proc_vs[@]}" \
        "${proj_top}/link3_tb.v" >/dev/null 2>&1; then
        echo "FAIL (${proj}): iverilog exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${proj}")
        project_ok=0
    fi
    if [[ "${project_ok}" -eq 1 ]]; then
        pushd "${proj_tmp}" >/dev/null
        "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
        vvp_status=$?
        if [[ ${vvp_status} -ne 0 ]]; then
            vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
            vvp_status=$?
        fi
        popd >/dev/null
        if [[ ${vvp_status} -ne 0 ]]; then
            echo "FAIL (${proj}): vvp exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        fi
    fi
    if [[ "${project_ok}" -eq 1 ]]; then
        sim_fail=0
        for f in chain chain2 fan0 fan1 merge float; do
            case ${f} in
                chain | chain2) want=$(for n in $(seq 0 15); do echo $(((n * 3 + 1) * 2)); done | tr '\n' ' ') ;;
                fan0) want=$(seq 0 15 | tr '\n' ' ') ;;
                fan1) want=$(seq 100 115 | tr '\n' ' ') ;;
                merge) want=$(for n in $(seq 0 15); do echo $((n * 1000 + n * 7)); done | tr '\n' ' ') ;;
                float) want=$(for n in $(seq 0 15); do echo $((n * 3)); done | tr '\n' ' ') ;;
                *) ;;
            esac
            got=$(tr -d '\r' <"${proj_tmp}/output_${f}.txt" 2>/dev/null | tr '\n' ' ')
            if [[ "${got}" != "${want}" ]]; then
                echo "FAIL (${proj}): output_${f}.txt got '${got}', want '${want}'"
                sim_fail=1
            fi
        done
        if [[ ${sim_fail} -eq 0 ]]; then
            echo "PASS (${proj})  [chains (C+- and C++ middle), fan-out, fan-in, float: 16 values each, in order]"
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            failed_names+=("${proj}")
        fi
    fi
}

# ---- 3a. project pass LINKB: the link bursts (#262) -------------------
# docs/design/burst.md section 11: lkb_w hands arrays with toma_sync(0, a)
# to lkb_rs on its clock (the words after the first a word a clock) and
# with toma(1, a) to lkb_ra on another clock (a word per handshake);
# blocks shorter and longer than the reader's array, a word after a block,
# a block read as words and words read as a block. Checked against the
# sequences the programs say.
pass_linkb() {
    proj="LINKB"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"
    project_ok=1
    proc_vs=()
    for p in lkb_w lkb_rs lkb_ra; do
        if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
            echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0; break
        fi
        proc_vs+=("${WORK_DIR}/${p}/${p}/${p}.sv")
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
    done
    if [[ "${project_ok}" -eq 1 ]] && ! "${IVERILOG}" -g2012 -s linkb_tb -o "${proj_tmp}/${proj}.vvp" \
        "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
        "${HDL}/core.sv" "${HDL}/ula.sv" "${proc_vs[@]}" \
        "${proj_top}/linkb_tb.v" >/dev/null 2>&1; then
        echo "FAIL (${proj}): iverilog exited non-zero"
        fail=$((fail + 1))
        failed_names+=("${proj}")
        project_ok=0
    fi
    if [[ "${project_ok}" -eq 1 ]]; then
        pushd "${proj_tmp}" >/dev/null
        "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
        vvp_status=$?
        if [[ ${vvp_status} -ne 0 ]]; then
            vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
            vvp_status=$?
        fi
        popd >/dev/null
        if [[ ${vvp_status} -ne 0 ]]; then
            echo "FAIL (${proj}): vvp exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${proj}")
            project_ok=0
        fi
    fi
    if [[ "${project_ok}" -eq 1 ]]; then
        sim_fail=0
        for f in sync async; do
            case ${f} in
                sync) want="$(seq 10 17 | tr '\n' ' ')$(seq 20 27 | tr '\n' ' ')30 31 32 20 21 22 23 99 " ;;
                async) want="$(seq 40 47 | tr '\n' ' ')$(seq 40 47 | tr '\n' ' ')30 31 32 5 6 7 30 31 32 77 " ;;
                *) ;;
            esac
            got=$(tr -d '\r' <"${proj_tmp}/output_${f}.txt" 2>/dev/null | tr '\n' ' ')
            if [[ "${got}" != "${want}" ]]; then
                echo "FAIL (${proj}): output_${f}.txt got '${got}', want '${want}'"
                sim_fail=1
            fi
        done
        if [[ ${sim_fail} -eq 0 ]]; then
            echo "PASS (${proj})  [link bursts: a _sync link and a synchronized one, short and long blocks, words and blocks mixed]"
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            failed_names+=("${proj}")
        fi
    fi
}

# ---- 3a. project pass ITR: the #PRACA restart and the #TOAQUI pin -------
# Tests/ITR/TopLevel/itr_tb.v pulls itr up twice while cmm_itr waits at
# @fim, and counts the rising edges of cheguei. Checked against what the
# program says it does: 100 200 300 on port 0, three edges a pass.
pass_itr() {
    proj="ITR"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"
    p=cmm_itr
    if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
        echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
        fail=$((fail + 1))
        failed_names+=("${proj}")
    else
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
        sim_fail=0
        if ! "${IVERILOG}" -g2012 -s itr_tb -o "${proj_tmp}/${proj}.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${WORK_DIR}/${p}/${p}/${p}.sv" \
            "${proj_top}/itr_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            sim_fail=1
        else
            pushd "${proj_tmp}" >/dev/null
            "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
            vvp_status=$?
            if [[ ${vvp_status} -ne 0 ]]; then
                vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
                vvp_status=$?
            fi
            popd >/dev/null
            got=$(tr -d '\r' <"${proj_tmp}/output_itr.txt" 2>/dev/null | tr '\n' ' ')
            got_chg=$(tr -d '\r' <"${proj_tmp}/output_cheguei.txt" 2>/dev/null | tr '\n' ' ')
            if [[ ${vvp_status} -ne 0 ]]; then
                echo "FAIL (${proj}): vvp exited non-zero"
                sim_fail=1
            elif [[ "${got}" != "100 200 300 " ]]; then
                echo "FAIL (${proj}): port 0 got '${got}', want '100 200 300 '"
                sim_fail=1
            elif [[ "${got_chg}" != "9 " ]]; then
                echo "FAIL (${proj}): cheguei rose '${got_chg}' times, want 9"
                sim_fail=1
            fi
        fi
        if [[ ${sim_fail} -eq 0 ]]; then
            echo "PASS (${proj})  [two restarts at #PRACA: 100 200 300; cheguei 9 times]"
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            failed_names+=("${proj}")
        fi
    fi
}

# ---- 3a. project pass FIFO: a SAPHO writes into SAPHO/myFIFO.sv ---------
# fifo_w's out() feeds the FIFO (wrreq = out_en, data = out), back-to-back
# OUTs and OUTs from loops; the tb drains it. Plus Scripts/hw/tb_fifo.v,
# the FIFO alone (full refuses, read right after a write). Then the same
# across two clocks: myDCFIFO between fifo_w and a SAPHO reader
# (Tests/FIFO/fifo_r.cmm), and Scripts/hw/tb_dcfifo.v. docs/design/myfifo.md.
pass_fifo() {
    proj="FIFO"
    proj_top="${CMM_ROOT}/Tests/${proj}/TopLevel"
    proj_tmp="${TMP_DIR}/${proj}"
    rm -rf "${proj_tmp}"
    mkdir -p "${proj_tmp}"
    p="fifo_w"
    if [[ ! -s "${WORK_DIR}/${p}/${p}/${p}.sv" ]]; then
        echo "FAIL (${proj}): ${p} artifacts missing - did its build pass?"
        fail=$((fail + 1))
        failed_names+=("${proj}")
    else
        cp "${WORK_DIR}/${p}/${p}/${p}_data.mif" "${WORK_DIR}/${p}/${p}/${p}_inst.mif" "${proj_tmp}/"
        sim_fail=0
        if ! "${IVERILOG}" -g2012 -s fifo_tb -o "${proj_tmp}/${proj}.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${HDL}/myFIFO.sv" \
            "${WORK_DIR}/${p}/${p}/${p}.sv" "${proj_top}/fifo_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            sim_fail=1
        else
            pushd "${proj_tmp}" >/dev/null
            "${VVP}" "${proj_tmp}/${proj}.vvp" >/dev/null 2>&1
            vvp_status=$?
            if [[ ${vvp_status} -ne 0 ]]; then
                vvp_once_more "${proj}" "${proj_tmp}/${proj}.vvp"
                vvp_status=$?
            fi
            popd >/dev/null
            want="1 2 3 4 5 6 7 8 11 12 13 14 "
            got=$(tr -d '\r' <"${proj_tmp}/output_fifo.txt" 2>/dev/null | tr '\n' ' ')
            if [[ ${vvp_status} -ne 0 ]]; then
                echo "FAIL (${proj}): vvp exited non-zero"
                sim_fail=1
            elif [[ "${got}" != "${want}" ]]; then
                echo "FAIL (${proj}): the FIFO held '${got}', want '${want}'"
                sim_fail=1
            fi
        fi
        # the FIFO alone (Scripts/hw/tb_fifo.v prints "0 of 3 failed")
        if [[ ${sim_fail} -eq 0 ]]; then
            if ! "${IVERILOG}" -g2012 -s tb_fifo -o "${proj_tmp}/tb_fifo.vvp" \
                "${ROOT}/Scripts/hw/tb_fifo.v" "${HDL}/myFIFO.sv" >/dev/null 2>&1; then
                echo "FAIL (${proj}): iverilog on tb_fifo.v exited non-zero"
                sim_fail=1
            else
                vvp_capture "${proj}" "${proj_tmp}" "${proj_tmp}/tb_fifo.vvp"
                tbf=${VVP_OUT}
                if ! grep -q "^0 of 3 failed" <<<"${tbf}"; then
                    echo "FAIL (${proj}): tb_fifo.v:"
                    printf '%s\n' "${tbf}" | grep FAIL
                    sim_fail=1
                fi
            fi
        fi
        # two clocks: myDCFIFO between a SAPHO writer and a SAPHO reader
        # (Tests/FIFO/fifo_r.cmm, built here), both clock ratios; then
        # Scripts/hw/tb_dcfifo.v both ways round ("0 of 4 failed")
        if [[ ${sim_fail} -eq 0 ]]; then
            r="fifo_r"
            rd="${proj_tmp}/${r}"
            mkdir -p "${rd}"
            if ! "${CMMCOMP}" -o "${rd}" "${proj_top}/../${r}.cmm" >/dev/null 2>&1 \
                || ! "${ASMCOMP}" -f 100 -c 100000 "${rd}/${r}.asm" >/dev/null 2>&1; then
                echo "FAIL (${proj}): building the reader ${r}"
                sim_fail=1
            else
                cp "${rd}/${r}_data.mif" "${rd}/${r}_inst.mif" "${proj_tmp}/"
            fi
        fi
        if [[ ${sim_fail} -eq 0 ]]; then
            if ! "${IVERILOG}" -g2012 -s dcfifo_tb -o "${proj_tmp}/dcfifo.vvp" \
                "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
                "${HDL}/core.sv" "${HDL}/ula.sv" "${HDL}/myDCFIFO.sv" \
                "${WORK_DIR}/${p}/${p}/${p}.sv" "${rd}/${r}.sv" \
                "${proj_top}/dcfifo_tb.v" >/dev/null 2>&1; then
                echo "FAIL (${proj}): iverilog on dcfifo_tb.v exited non-zero"
                sim_fail=1
            else
                pushd "${proj_tmp}" >/dev/null
                "${VVP}" "${proj_tmp}/dcfifo.vvp" >/dev/null 2>&1
                vvp_status=$?
                if [[ ${vvp_status} -ne 0 ]]; then
                    vvp_once_more "${proj}" "${proj_tmp}/dcfifo.vvp"
                    vvp_status=$?
                fi
                popd >/dev/null
                if [[ ${vvp_status} -ne 0 ]]; then
                    echo "FAIL (${proj}): vvp on dcfifo_tb.v exited non-zero"
                    sim_fail=1
                fi
                for f in output_dcfifo_fs.txt output_dcfifo_sf.txt; do
                    got=$(tr -d '\r' <"${proj_tmp}/${f}" 2>/dev/null | tr '\n' ' ')
                    if [[ "${got}" != "${want}" ]]; then
                        echo "FAIL (${proj}): ${f} got '${got}', want '${want}'"
                        sim_fail=1
                    fi
                done
            fi
        fi
        if [[ ${sim_fail} -eq 0 ]]; then
            for ratio in "-Ptb_dcfifo.WH=10 -Ptb_dcfifo.RH=13.65" "-Ptb_dcfifo.WH=13.65 -Ptb_dcfifo.RH=10"; do
                # shellcheck disable=SC2086
                if ! "${IVERILOG}" -g2012 -s tb_dcfifo ${ratio} -o "${proj_tmp}/tb_dcfifo.vvp" \
                    "${ROOT}/Scripts/hw/tb_dcfifo.v" "${HDL}/myDCFIFO.sv" >/dev/null 2>&1; then
                    echo "FAIL (${proj}): iverilog on tb_dcfifo.v exited non-zero"
                    sim_fail=1; break
                fi
                vvp_capture "${proj}" "${proj_tmp}" "${proj_tmp}/tb_dcfifo.vvp"
                tbf=${VVP_OUT}
                if ! grep -q "^0 of 4 failed" <<<"${tbf}"; then
                    echo "FAIL (${proj}): tb_dcfifo.v (${ratio}):"
                    printf '%s\n' "${tbf}" | grep FAIL
                    sim_fail=1
                fi
            done
        fi
        if [[ ${sim_fail} -eq 0 ]]; then
            echo "PASS (${proj})  [one clock and two clocks: SAPHO -> FIFO -> 1..8, 11..14; tb_fifo 3/3, tb_dcfifo 4/4 both ways]"
            pass=$((pass + 1))
        else
            fail=$((fail + 1))
            failed_names+=("${proj}")
        fi
    fi
}

# ---- 3a2. project pass KEYPS2: SAPHO/myKeyPS2.sv on whole processors ------
# One simulated keyboard drives two blocks: US on the C+- SAPHO kbd_cmm and
# ABNT2 on the C++ SAPHO kbd_cpp, both with an 8-bit word (a character
# needs no more), both echoing cade_sync(0) to port 0. The testbench checks
# the characters itself (Tests/KEYPS2/TopLevel/keyps2_tb.v). The block
# alone, every key and case: Scripts/hw/tb_keyps2.sh (step 4a0).
# docs/design/ps2-keyboard.md, docs/peripherals.md.
pass_keyps2() {
    proj="KEYPS2"
    kd="${CMM_ROOT}/Tests/${proj}"
    kt="${TMP_DIR}/${proj}"
    rm -rf "${kt}"
    mkdir -p "${kt}"
    k_fail=0
    if ! "${CMMCOMP}" -o "${kt}/kbd_cmm" "${kd}/kbd_cmm.cmm" >/dev/null 2>&1 \
        || ! "${ASMCOMP}" -f 100 -c 1000 "${kt}/kbd_cmm/kbd_cmm.asm" >/dev/null 2>&1; then
        echo "FAIL (${proj}): building kbd_cmm"
        k_fail=1
    elif ! "${CPPC}" -o "${kt}/kbd_cpp" "${kd}/kbd_cpp.cpp" >/dev/null 2>&1 \
        || ! "${ASMCOMP}" -f 100 -c 1000 "${kt}/kbd_cpp/kbd_cpp.asm" >/dev/null 2>&1; then
        echo "FAIL (${proj}): building kbd_cpp"
        k_fail=1
    else
        for p in kbd_cmm kbd_cpp; do
            cp "${kt}/${p}/${p}_data.mif" "${kt}/${p}/${p}_inst.mif" "${kt}/${p}/pc_${p}_mem.txt" "${kt}/"
        done
        if ! "${IVERILOG}" -g2012 -s keyps2_tb -o "${kt}/k.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${HDL}/myKeyPS2.sv" \
            "${kt}/kbd_cmm/kbd_cmm.sv" "${kt}/kbd_cpp/kbd_cpp.sv" \
            "${kd}/TopLevel/keyps2_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            k_fail=1
        else
            vvp_capture "${proj}" "${kt}" "${kt}/k.vvp"
            k_out=${VVP_OUT}
            if [[ "$(printf '%s\n' "${k_out}" | grep -c ': ok$')" -ne 2 ]]; then
                printf '%s\n' "${k_out}" | grep "KEYPS2" | sed 's/^/    /'
                echo "FAIL (${proj}): a processor did not echo the keys"
                k_fail=1
            fi
        fi
    fi
    if [[ ${k_fail} -eq 0 ]]; then
        echo "PASS (${proj})  [C+- (US) and C++ (ABNT2) SAPHOs, 8 bits, echo the keys through myKeyPS2]"
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("${proj}")
    fi
}

# ---- 3a3. project pass VGATEXT: myKeyPS2 and myVGAText on whole processors --
# One simulated keyboard drives two systems, each a SAPHO of 8 bits with a
# keyboard block (link 0, cade_sync) and a screen block (link 1,
# toma_sync), all on 25 MHz: the C+- vga_cmm (US) and the C++ vga_cpp
# (ABNT2), both echoing the keys to the screen; and a third, the 32-bit
# C++ vga_io, which uses <iostream> on a keyboard and screen of its own.
# The testbench reads each screen memory and checks the text and the cursor itself
# (Tests/VGATEXT/TopLevel/vgatext_tb.v). The screen block alone:
# Scripts/hw/tb_vgatext.sh (step 4a0). docs/design/vga-text.md.
pass_vgatext() {
    proj="VGATEXT"
    vd="${CMM_ROOT}/Tests/${proj}"
    vt="${TMP_DIR}/${proj}"
    rm -rf "${vt}"
    mkdir -p "${vt}"
    v_fail=0
    if ! "${CMMCOMP}" -o "${vt}/vga_cmm" "${vd}/vga_cmm.cmm" >/dev/null 2>&1 \
        || ! "${ASMCOMP}" -f 25 -c 1000 "${vt}/vga_cmm/vga_cmm.asm" >/dev/null 2>&1; then
        echo "FAIL (${proj}): building vga_cmm"
        v_fail=1
    elif ! "${CPPC}" -o "${vt}/vga_cpp" "${vd}/vga_cpp.cpp" >/dev/null 2>&1 \
        || ! "${ASMCOMP}" -f 25 -c 1000 "${vt}/vga_cpp/vga_cpp.asm" >/dev/null 2>&1; then
        echo "FAIL (${proj}): building vga_cpp"
        v_fail=1
    elif ! "${CPPC}" -o "${vt}/vga_io" "${vd}/vga_io.cpp" >/dev/null 2>&1 \
        || ! "${ASMCOMP}" -f 25 -c 1000 "${vt}/vga_io/vga_io.asm" >/dev/null 2>&1; then
        echo "FAIL (${proj}): building vga_io"
        v_fail=1
    else
        for p in vga_cmm vga_cpp vga_io; do
            cp "${vt}/${p}/${p}_data.mif" "${vt}/${p}/${p}_inst.mif" "${vt}/${p}/pc_${p}_mem.txt" "${vt}/"
        done
        if ! "${IVERILOG}" -g2012 -s vgatext_tb -o "${vt}/v.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${HDL}/myKeyPS2.sv" "${HDL}/myVGAText.sv" \
            "${vt}/vga_cmm/vga_cmm.sv" "${vt}/vga_cpp/vga_cpp.sv" "${vt}/vga_io/vga_io.sv" \
            "${vd}/TopLevel/vgatext_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            v_fail=1
        else
            vvp_capture "${proj}" "${vt}" "${vt}/v.vvp"
            v_out=${VVP_OUT}
            if [[ "$(printf '%s\n' "${v_out}" | grep -c ': ok$')" -ne 3 ]]; then
                printf '%s\n' "${v_out}" | grep "VGATEXT\|screen\|cursor" | sed 's/^/    /'
                echo "FAIL (${proj}): a system did not show the keys"
                v_fail=1
            fi
        fi
    fi
    if [[ ${v_fail} -eq 0 ]]; then
        echo "PASS (${proj})  [C+- (US) and C++ (ABNT2) SAPHOs, 8 bits: keyboard -> SAPHO -> screen; C++ <iostream>, 32 bits]"
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("${proj}")
    fi
}

# ---- 3a4. project pass ADV7513TEXT: myADV7513Text on a whole processor ---
# The DE10-Nano demonstration (Boards/DE10-Nano/hdmi_text/hdmi_demo.cpp,
# a C++ SAPHO of 8 bits on link 1, toma_sync) with SAPHO/myADV7513Text.sv on
# one 25 MHz clock, as the board's top wires them. The testbench reads the
# screen memory and checks the test card the program writes
# (Tests/ADV7513TEXT/TopLevel/adv7513text_tb.v). The block alone, with its I2C:
# Scripts/hw/tb_adv7513text.sh (step 4a0). docs/design/adv7513-text.md.
pass_adv7513text() {
    proj="ADV7513TEXT"
    hd="${CMM_ROOT}/Tests/${proj}"
    ht="${TMP_DIR}/${proj}"
    rm -rf "${ht}"
    mkdir -p "${ht}"
    h_fail=0
    if ! "${CPPC}" -o "${ht}/hdmi_demo" "${ROOT}/Boards/DE10-Nano/hdmi_text/hdmi_demo.cpp" >/dev/null 2>&1 \
        || ! "${ASMCOMP}" -f 25 -c 1000 "${ht}/hdmi_demo/hdmi_demo.asm" >/dev/null 2>&1; then
        echo "FAIL (${proj}): building hdmi_demo"
        h_fail=1
    else
        cp "${ht}/hdmi_demo/hdmi_demo_data.mif" "${ht}/hdmi_demo/hdmi_demo_inst.mif" "${ht}/hdmi_demo/pc_hdmi_demo_mem.txt" "${ht}/"
        if ! "${IVERILOG}" -g2012 -s adv7513text_tb -o "${ht}/h.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" "${HDL}/myVGAText.sv" "${HDL}/myADV7513Text.sv" \
            "${ht}/hdmi_demo/hdmi_demo.sv" "${hd}/TopLevel/adv7513text_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${proj}): iverilog exited non-zero"
            h_fail=1
        else
            vvp_capture "${proj}" "${ht}" "${ht}/h.vvp"
            h_out=${VVP_OUT}
            if [[ "$(printf '%s\n' "${h_out}" | grep -c ': ok$')" -ne 1 ]]; then
                printf '%s\n' "${h_out}" | grep "ADV7513TEXT\|screen\|counter\|I2C\|scrolled" | sed 's/^/    /'
                echo "FAIL (${proj}): the test card is not on the screen"
                h_fail=1
            fi
        fi
    fi
    if [[ ${h_fail} -eq 0 ]]; then
        echo "PASS (${proj})  [C++ SAPHO, 8 bits, the DE10-Nano test card on myADV7513Text]"
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("${proj}")
    fi
}

# ---- 3b. directed reset pass: single-cycle rst mid-run ------------------
# ResetCheck emits one deterministic burst then parks in while(1); its
# custom tb (TopLevel/reset_tb.v) pulses rst across exactly one posedge
# and requires the identical burst again -- the synchronous global reset
# must restart the processor cleanly (PC to 0, stacks rewound, racc /
# ula_op / en_out cleared, dirty data memory rewritten by the program).
pass_reset() {
    rname="ResetCheck"
    rtest="reset" # summary/failure label
    rtop="${CMM_ROOT}/Tests/${rname}/TopLevel"
    rtmp="${TMP_DIR}/${rname}_proj"
    golden_rst="${CMM_ROOT}/Tests/${rname}/golden_sim"

    rm -rf "${rtmp}"
    mkdir -p "${rtmp}"

    reset_ok=1
    if [[ ! -s "${WORK_DIR}/${rname}/${rname}/${rname}.sv" ]]; then
        echo "FAIL (${rtest}): ${rname} artifacts missing - did its build pass?"
        fail=$((fail + 1))
        failed_names+=("${rtest}")
        reset_ok=0
    else
        cp "${WORK_DIR}/${rname}/${rname}/${rname}.sv" "${rtmp}/"
        cp "${WORK_DIR}/${rname}/${rname}/${rname}_data.mif" "${rtmp}/"
        cp "${WORK_DIR}/${rname}/${rname}/${rname}_inst.mif" "${rtmp}/"
    fi

    if [[ "${reset_ok}" -eq 1 ]]; then
        if ! "${IVERILOG}" -g2012 -s reset_tb -o "${rtmp}/${rname}.vvp" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" \
            "${rtmp}/${rname}.sv" \
            "${rtop}/reset_tb.v" >/dev/null 2>&1; then
            echo "FAIL (${rtest}): iverilog exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${rtest}")
            reset_ok=0
        fi
    fi

    if [[ "${reset_ok}" -eq 1 ]]; then
        pushd "${rtmp}" >/dev/null
        "${VVP}" "${rtmp}/${rname}.vvp" >/dev/null 2>&1
        vvp_status=$?
        if [[ ${vvp_status} -ne 0 ]]; then
            vvp_once_more "${rtest}" "${rtmp}/${rname}.vvp"
            vvp_status=$?
        fi
        popd >/dev/null
        if [[ ${vvp_status} -ne 0 ]]; then
            echo "FAIL (${rtest}): vvp exited non-zero"
            fail=$((fail + 1))
            failed_names+=("${rtest}")
            reset_ok=0
        fi
    fi

    if [[ "${reset_ok}" -eq 1 ]]; then
        out_f="${rtmp}/output_reset.txt"
        if [[ ! -s "${out_f}" ]]; then
            echo "FAIL (${rtest}): testbench produced no output_reset.txt"
            fail=$((fail + 1))
            failed_names+=("${rtest}")
        else
            # Correctness anchor, independent of the golden file (stays
            # load-bearing even right after an --update): the post-reset
            # burst must repeat the boot burst line-for-line. Plain temp
            # files, not process substitution -- MSYS2 cmp cannot open the
            # /proc/<pid>/fd/N paths <(...) expands to (exit 2, ENOENT).
            # six bursts: the boot one and one after each of the tb's five
            # resets, every reset at a different phase of the spin loop
            nbursts=6
            nlines=$(grep -c '' "${out_f}")
            blen=$((nlines / nbursts))
            anchor_ok=1
            if [[ "${nlines}" -eq 0 ]] || [[ $((blen * nbursts)) -ne "${nlines}" ]]; then
                anchor_ok=0
            else
                head -n "${blen}" "${out_f}" >"${rtmp}/burst_boot.txt"
                for k in $(seq 2 "${nbursts}"); do
                    head -n $((blen * k)) "${out_f}" | tail -n "${blen}" >"${rtmp}/burst_rst.txt"
                    same "${rtmp}/burst_boot.txt" "${rtmp}/burst_rst.txt" || anchor_ok=0
                done
            fi
            if [[ "${anchor_ok}" -eq 0 ]]; then
                echo "FAIL (${rtest}): a post-reset burst differs from the boot burst (${nlines} lines)"
                fail=$((fail + 1))
                failed_names+=("${rtest}")
            fi

            if [[ "${anchor_ok}" -eq 1 ]]; then
                if [[ "${UPDATE}" -eq 1 ]]; then
                    mkdir -p "${golden_rst}"
                    cp "${out_f}" "${golden_rst}/"
                    echo "UPDATED (${rtest})  [burst repeated after 5 one-cycle mid-run resets]"
                    pass=$((pass + 1))
                elif [[ ! -f "${golden_rst}/output_reset.txt" ]]; then
                    echo "FAIL (${rtest}): no golden at ${golden_rst} (run --update?)"
                    fail=$((fail + 1))
                    failed_names+=("${rtest}")
                elif same "${out_f}" "${golden_rst}/output_reset.txt"; then
                    echo "PASS (${rtest})  [burst repeated after 5 one-cycle mid-run resets]"
                    pass=$((pass + 1))
                else
                    echo "FAIL (${rtest}): output differs from sim golden"
                    fail=$((fail + 1))
                    failed_names+=("${rtest}")
                fi
            fi
        fi
    fi
}

# ---- 4. CPP phase ----------------------------------------------------------
cpp_test() { # cpp_test <Tests/testN/>
    local entry="$1"
    base="$(basename "${entry}")"
    # The test folder holds testN.cpp and its own files.
    src="${entry%/}/${base}.cpp"
    if [[ ! -f "${src}" ]]; then
        echo "FAIL (${base}): folder layout needs ${base}/${base}.cpp as entry"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi

    prname="${base}" # the processor takes the source file's name

    proc="${WORK_CPP}/${base}"
    tmp="${WORK_CPP}/${base}/_tmp" # cppcomp.log, Verilator's build
    od="${proc}/${prname}"         # the output folder
    rm -rf "${proc}"
    mkdir -p "${tmp}"

    asm="${od}/${prname}.asm"

    if ! "${CPPC}" -o "${od}" "${src}" >"${tmp}/cppcomp.log" 2>&1; then
        echo "FAIL (${base}): cppcomp"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi
    # warnings.txt (optional): one expected cppcomp warning per line (a
    # substring); every one must appear, and no other warning may.
    wfile="${entry%/}/warnings.txt"
    if [[ -f "${wfile}" ]]; then
        wbad=""
        while IFS= read -r w || [[ -n "${w}" ]]; do
            w="${w%$'\r'}"
            [[ -z "${w}" ]] && continue
            grep -qF -- "${w}" "${tmp}/cppcomp.log" || wbad="missing warning: ${w}"
        done <"${wfile}"
        wexp=$(grep -c . "${wfile}")
        wgot=$(grep -c 'warning:' "${tmp}/cppcomp.log")
        [[ -z "${wbad}" ]] && [[ "${wgot}" -ne "${wexp}" ]] && wbad="${wgot} warnings, expected ${wexp}"
        if [[ -n "${wbad}" ]]; then
            echo "FAIL (${base}): ${wbad}"
            fail=$((fail + 1))
            failed_names+=("${base}"); return
        fi
    fi
    if ! "${ASMCOMP}" -f 100 -c 5000000 "${asm}" >/dev/null 2>&1; then
        echo "FAIL (${base}): asmcomp"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi
    if ! hw_msg=$(hw_check "${entry%/}/hardware.txt" "${od}/${prname}.sv"); then
        echo "FAIL (${base}): ${hw_msg}"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi
    # the waveform's tables agree with each other and with the .asm
    # (wave_map.py part 1; its rules of part 2 are C±'s, #87)
    if ! python3 "${ROOT}/Scripts/wave_map.py" "${od}" "${prname}" >/dev/null; then
        echo "FAIL (${base}): the waveform's tables are wrong (Scripts/wave_map.py, above)"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi

    uproc="${od}/${prname}"
    tb="${od}/${prname}_tb.sv"
    if [[ ! -s "${uproc}.sv" ]] || [[ ! -s "${tb}" ]]; then
        echo "FAIL (${base}): asmcomp artifacts missing"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi

    out="${od}/output_0.txt"
    infile="${entry%/}/${base}.in"
    if [[ -f "${infile}" ]]; then
        if [[ "${NO_SIM}" -eq 1 ]]; then
            echo "PASS (${base})  [verilator sim skipped]"
            pass=$((pass + 1)); return
        fi
        # heavy / input-driven test: simulate with Verilator (iverilog too slow).
        # Verilator's make->g++ chain wants env-propagated TMP/TEMP, which
        # the bash->Win32 boundary sometimes strips; delegate to a
        # PowerShell helper which propagates env reliably.
        gold="${entry%/}/golden.txt"
        exp=0
        [[ -f "${gold}" ]] && exp=$(grep -c '' "${gold}")
        clocks_file="${infile%.in}.clocks"
        clocks=200000000
        [[ -f "${clocks_file}" ]] && clocks=$(tr -d '[:space:]' <"${clocks_file}")
        # On Windows the PowerShell helper works around bash->make env
        # stripping under MSYS2; elsewhere (Linux) Verilator runs straight
        # from bash -- no env boundary, no hardcoded paths.
        if [[ -z "${VERILATOR}" ]]; then
            echo "FAIL (${base}): verilator not found (Scripts/setup.sh, docs/install.md)"
            fail=$((fail + 1))
            failed_names+=("${base}"); return
        fi
        if command -v powershell.exe >/dev/null 2>&1 && command -v cygpath >/dev/null 2>&1; then
            vlflags=()
            [[ -n "${YANC_VL_CFLAGS}" ]] && vlflags=(-VlCflags "${YANC_VL_CFLAGS}")
            # PowerShell takes verilator_bin.exe for a program only through
            # PATHEXT, which it reads once, at its start. An MSYS2 bash
            # started from Git Bash has none, and PowerShell then refuses
            # the .exe ("Cannot run a document in the middle of a pipeline"):
            # give it Windows' default when it is missing.
            if ! PATHEXT="${PATHEXT:-.COM;.EXE;.BAT;.CMD}" \
                powershell.exe -ExecutionPolicy Bypass -NoProfile \
                -File "${CPP_ROOT}/Tests/Verilator/run_verilator_step.ps1" \
                -Prname "${prname}" \
                -TmpDir "${tmp}" \
                -UprocV "${uproc}.sv" \
                -SimMain "${SIMMAIN}" \
                -HdlDir "${HDL}" \
                -InFile "${infile}" \
                -OutFile "${out}" \
                -Clocks "${clocks}" \
                -Expected "${exp}" \
                -VlBin "$(cygpath -m "$(dirname "${VERILATOR}")")" "${vlflags[@]}" \
                -WinTmp "${TMP}" >/dev/null 2>&1; then
                echo "FAIL (${base}): verilator"
                fail=$((fail + 1))
                failed_names+=("${base}"); return
            fi
        else
            vldir="${tmp}/vl"
            if ! "${VERILATOR}" --cc --exe --build --top-module "${prname}" --prefix Vtop \
                ${YANC_VL_CFLAGS:+-CFLAGS "${YANC_VL_CFLAGS}"} \
                -o "sim_${prname}" -Wno-lint -Wno-UNOPTFLAT -Wno-MULTIDRIVEN \
                -Wno-BLKANDNBLK -Wno-WIDTH -Wno-CASEINCOMPLETE -Wno-IMPLICIT \
                -Wno-COMBDLY --no-timing --Mdir "${vldir}" \
                "${SIMMAIN}" "${uproc}.sv" \
                "${HDL}/processor.sv" "${HDL}/core.sv" "${HDL}/ula.sv" \
                "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" >/dev/null 2>&1 \
                || [[ ! -x "${vldir}/sim_${prname}" ]]; then
                echo "FAIL (${base}): verilator"
                fail=$((fail + 1))
                failed_names+=("${base}"); return
            fi
            # Output is compared separately; the sim's idle-detector can exit
            # non-zero on programs that legitimately stall between out() calls.
            # In the output folder: the processor names its .mif files relative to it.
            (cd "${od}" && "${vldir}/sim_${prname}" "${infile}" "${out}" "${clocks}" "${exp}") >/dev/null 2>&1 || true
        fi
    else
        if ! "${IVERILOG}" -g2012 -s "${prname}_tb" -o "${od}/${prname}.vvp" \
            "${tb}" "${uproc}.sv" \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" \
            "${HDL}/core.sv" "${HDL}/ula.sv" >/dev/null 2>&1; then
            echo "FAIL (${base}): iverilog"
            fail=$((fail + 1))
            failed_names+=("${base}"); return
        fi

        pushd "${od}" >/dev/null
        "${VVP}" "${od}/${prname}.vvp" >/dev/null 2>&1
        vvp_status=$?
        # died: non-zero, or an empty / truncated output (a strict prefix
        # of the golden) -- once more (see vvp_once_more)
        gold_c="${entry%/}/golden.txt"
        died=0
        [[ ${vvp_status} -ne 0 ]] && died=1
        [[ ! -s "${out}" ]] && died=1
        if [[ ${died} -eq 0 ]] && [[ -f "${gold_c}" ]]; then
            osz=$(tr -d '\r' <"${out}" | wc -c)
            gsz=$(tr -d '\r' <"${gold_c}" | wc -c)
            if [[ "${osz}" -lt "${gsz}" ]] && head -c "${osz}" <(tr -d '\r' <"${gold_c}") | cmp -s - <(tr -d '\r' <"${out}"); then died=1; fi
        fi
        [[ ${died} -eq 1 ]] && vvp_once_more "${base}" "${od}/${prname}.vvp"
        popd >/dev/null
        fst_text "${od}/${prname}_tb"
        if ! stack_check "${od}/${prname}_tb.vcd"; then
            echo "FAIL (${base}): a stack overflowed in the simulation (fl_overflow)"
            fail=$((fail + 1))
            failed_names+=("${base}"); return
        fi
        if [[ -f "${od}/${prname}_tb.vcd" ]] && ! python3 "${ROOT}/Scripts/wave_map.py" "${od}" "${prname}" --vcd "${od}/${prname}_tb.vcd" >/dev/null; then
            echo "FAIL (${base}): the waveform disagrees with the program (wave_map.py --vcd, above)"
            fail=$((fail + 1))
            failed_names+=("${base}"); return
        fi
    fi
    if [[ ! -f "${out}" ]]; then
        echo "FAIL (${base}): no simulation output"
        fail=$((fail + 1))
        failed_names+=("${base}"); return
    fi

    gold="${entry%/}/golden.txt"
    if [[ "${UPDATE}" -eq 1 ]]; then
        cp "${out}" "${gold}"
        echo "UPDATED (${base}): $(tr '\n' ' ' <"${out}")"
        pass=$((pass + 1))
    elif [[ ! -f "${gold}" ]]; then
        echo "FAIL (${base}): no golden at ${gold} (run --update?)"
        fail=$((fail + 1))
        failed_names+=("${base}")
    elif ! same "${out}" "${gold}"; then
        echo "FAIL (${base}): output differs from golden"
        echo "    golden: $(tr '\n' ' ' <"${gold}")"
        echo "    got:    $(tr '\n' ' ' <"${out}")"
        fail=$((fail + 1))
        failed_names+=("${base}")
    else
        # what toma(k) wrote (std::cout on a link), when the test has a
        # golden_toma_k.txt for it
        tbad=""
        for gt in "${entry%/}"/golden_toma_*.txt; do
            [[ -e "${gt}" ]] || continue
            tk="${gt##*/golden_toma_}"
            { [[ -f "${od}/toma_${tk}" ]] && same "${od}/toma_${tk}" "${gt}"; } || tbad="${tbad} toma_${tk}"
        done
        if [[ -n "${tbad}" ]]; then
            echo "FAIL (${base}): differs from its golden:${tbad}"
            fail=$((fail + 1))
            failed_names+=("${base}")
        else
            echo "PASS (${base}): $(tr '\n' ' ' <"${out}")"
            pass=$((pass + 1))
        fi
    fi
}

# ---- 4a2. ISA table ---------------------------------------------------------
# The instruction set is written down in four places that nothing keeps in
# step; a disagreement between them is silent (a program assembles and then
# runs as a different program). Hold them to Compilers/common/isa.tsv.
# GitHub issue #33.
check_tables() {
    echo ""
    echo "==> ISA table"
    if python3 "${ROOT}/Scripts/check_isa.py" "${ROOT}"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("isa-table")
    fi
    # the manual's instruction page is generated from the same table
    if python3 "${ROOT}/Scripts/gen_isa_doc.py" "${ROOT}" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("isa-doc")
    fi
    # and the manual's message reference from the compilers' sources
    if python3 "${ROOT}/Scripts/gen_messages_doc.py" "${ROOT}" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("messages-doc")
    fi
    # and CHANGELOG.md's link lines to its version headings (issue #51)
    if python3 "${ROOT}/Scripts/check_changelog.py" "${ROOT}"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("changelog-links")
    fi
    # and the cost of each mathematical function in docs/library.md, measured
    # again with this yanc (issue #214)
    if YANC_EXE="${YANC}" python3 "${ROOT}/Scripts/lib_costs.py" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("lib-costs")
    fi
    # and every combination of the Dirac notation through cmmcomp
    # (Compilers/CMMComp/DiracCases/cases.tsv)
    dirac_cmm="${CMMCOMP}"
    command -v cygpath >/dev/null 2>&1 && dirac_cmm=$(cygpath -w "${CMMCOMP}")
    if python3 "${ROOT}/Scripts/dirac_cases.py" "${ROOT}" "${dirac_cmm}"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("dirac-cases")
    fi
    # the sim goldens of the Dirac fixtures against values computed apart
    # from YANC: dirac_shapes exactly (Scripts/dirac_ref.py), proc_rls against
    # an RLS filter in double precision (Scripts/rls_ref.py)
    if python3 "${ROOT}/Scripts/dirac_ref.py" "${ROOT}" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("dirac-ref")
    fi
    if python3 "${ROOT}/Scripts/rls_ref.py" "${ROOT}"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("rls-ref")
    fi
    # no statement of a C± test leaves a word on the data stack: the depth
    # worked out from isa.tsv is 0 at every output and at @fim (Scripts/stack_balance.py)
    if python3 "${ROOT}/Scripts/stack_balance.py" "${ROOT}"; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("stack-balance")
    fi
    # the generated tests of Scripts/cov_tests.py: their source and golden_sim
    # are what the script computes, apart from YANC
    if python3 "${ROOT}/Scripts/cov_tests.py" "${ROOT}" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("cov-tests")
    fi
}

check_cmm_cov() {
    # how many of cmmcomp's assembly-emitting calls no test reaches, and how
    # many no test with an independent reference checks (Scripts/cmm_cov.sh,
    # Compilers/CMMComp/Tests/cov_baseline.txt): neither may grow
    if bash "${ROOT}/Scripts/cmm_cov.sh" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("cmm-cov")
    fi
}

# ---- cmmcomp's helpers, one by one ---------------------------------------------
# Compilers/CMMComp/UnitTest/cmm_unit_test.c, built with cmmcomp above: each
# helper called directly, its state set in cfg, pctx and ectx (context.h)
check_cmm_unit() {
    echo ""
    echo "==> cmmcomp unit tests"
    if [[ -x "${CMM_UNIT}" ]] && "${CMM_UNIT}" 2>/dev/null; then
        pass=$((pass + 1))
    else
        echo "FAIL (cmm_unit): a helper of cmmcomp fails its unit test (or it did not build)"
        [[ -x "${CMM_UNIT}" ]] && "${CMM_UNIT}" 2>/dev/null | grep '^FAIL' | head -10 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("cmm_unit")
    fi
}

# ---- 4a1. the exact constant encoder ------------------------------------------
# Compilers/common/yanc_num.c against an exact Python model:
# fixed constants, constructed ties, the denormal / overflow edges and random
# decimal text, at 32/23/8, 32/25/6, 16/10/5 and two narrow formats.
check_constants() {
    echo ""
    echo "==> Constant encoder (yanc_num)"
    yn_exe="${SCRATCH}/yanc_num_test.exe"
    if gcc -O2 -Wall -Werror -o "${yn_exe}" "${ROOT}/Compilers/common/yanc_num.c" \
        "${ROOT}/Compilers/common/yanc_num_test.c" >/dev/null 2>&1 \
        && python3 "${ROOT}/Scripts/check_yanc_num.py" "${yn_exe}" 3000; then
        pass=$((pass + 1))
    else
        echo "FAIL (yanc_num): the encoder disagrees with the exact model (or did not build)"
        fail=$((fail + 1))
        failed_names+=("yanc_num")
    fi
    # the same model end to end: C± brace lists of float
    # literals in every form, through cmmcomp and asmcomp, against the data
    # .mif word for word, at 32/23/8, 32/25/6, 16/10/5 and 32/23/8 #FROUND 1
    if [[ "${CPP_ONLY}" -eq 0 ]]; then
        if python3 "${ROOT}/Scripts/check_const_e2e.py" "${CMMCOMP}" "${ASMCOMP}" "${SCRATCH}/const_e2e"; then
            pass=$((pass + 1))
        else
            echo "FAIL (const_e2e): a constant in the .mif differs from the exact model"
            fail=$((fail + 1))
            failed_names+=("const_e2e")
        fi
    fi
}

# ---- 4a0l. the HDL's lint ------------------------------------------------------
# Scripts/hw/lint.sh lints SAPHO on sapho_all with Verilator -Wall; every
# warning that is meant is waived in Scripts/hw/lint.vlt with its reason, so
# a new one (a wire left unused, a width that does not match) fails here
# (GitHub issue #35). Without Verilator it is skipped and says so.
check_lint() {
    echo ""
    echo "==> HDL lint (Verilator)"
    lint_out=$(bash "${ROOT}/Scripts/hw/lint.sh" 2>&1)
    lint_rc=$?
    if [[ ${lint_rc} -eq 0 ]]; then
        echo "PASS (hdl-lint): ${lint_out}"
        pass=$((pass + 1))
    elif [[ ${lint_rc} -eq 2 ]]; then
        echo "SKIP (hdl-lint): ${lint_out}"
    else
        echo "FAIL (hdl-lint):"
        printf '%s\n' "${lint_out}" | head -12 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("hdl-lint")
    fi
}

# ---- 4a0. the ALU against what each operation means ---------------------------
# Scripts/hw/tb_ula.sh drives the whole ula (every opcode on, and at levels 1
# and 2 once more without the adds, for I2F's direct path, #155) through each
# operation number and checks every result against a reference derived in the
# testbench, never blessed; Scripts/hw/tb_alu.sh does the same
# for the shared shifter, the integer divider, F2I and the float comparison as
# blocks, in four formats. Both at every #FROUND level. Scripts/hw/tb_dec_reset.sh
# checks that the decoder drives no memory write and no input read in reset
# (#165); Scripts/hw/tb_nrm.sh NRM against the division for every 8-bit
# input and NUGAIN 1 to 64 (#160); Scripts/hw/tb_ret_priority.sh that a RET in decode does not win over
# a reset or an interrupt (#164, #166); Scripts/hw/tb_praca_restart.sh that a
# #PRACA pulse empties both stacks, and warns during a TOM wait (#188);
# Scripts/hw/tb_ckstep.sh the pins of a processor with #CKSTEP against logic
# that runs every clock (#270);
# Scripts/hw/tb_toaqui_return.sh that cheguei rises at a #TOAQUI point reached
# through a RET (#189); Scripts/hw/tb_div_monitor.sh that the rounding-error
# monitors show a division's real error (#183); Scripts/hw/tb_scl.sh F_SCL at
# the ends of the exponent's range, at every #FROUND level (#184);
# Scripts/hw/tb_fft_size.sh the FFT's
# addressing with an array that is the whole data memory, and asmcomp's
# refusal of a smaller one (#168). Scripts/hw/tb_keyps2.sh
# checks SAPHO/myKeyPS2.sv alone (both layouts, two clocks, three queue sizes);
# Scripts/hw/tb_vgatext.sh 8, SAPHO/myVGAText.sv alone with an 8-bit word;
# Scripts/hw/tb_adv7513text.sh 8:1:11 8:1:11:600, SAPHO/myADV7513Text.sv alone at
# 640x480 and 800x600, its I2C writes
# after a wait four times shorter than the block's own.
check_tb() { # check_tb <testbench>
    local t="$1" t_arg
    t_arg=""
    [[ "${t}" == tb_vgatext ]] && t_arg=8                       # one width, three runs (640x480 twice, 800x600 with history)
    [[ "${t}" == tb_adv7513text ]] && t_arg="8:1:11 8:1:11:600" # 640x480 and 800x600, the short wait
    # shellcheck disable=SC2086 # the words are the arguments
    if t_out=$(bash "${ROOT}/Scripts/hw/${t}.sh" ${t_arg} 2>&1); then
        echo "PASS (${t}): $(printf '%s\n' "${t_out}" | grep -c ': ok') configurations"
        pass=$((pass + 1))
    else
        echo "FAIL (${t}):"
        printf '%s\n' "${t_out}" | grep -v ': ok' | head -12 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("${t}")
    fi
}

# ---- 4a0i. the whole processor against the instruction-set simulator --------
# Scripts/iss/iss_diff.sh (#32): random programs (Scripts/iss/rand_asm.py, seeds
# 1 to 40, half with an interrupt, a quarter with TOM and CAD, #222) run on the instruction-set simulator
# (Scripts/iss/sapho_iss.c) and on the RTL under Icarus, and the two traces,
# cycle by cycle (fetch address, data-memory writes, input reads, outputs,
# the stacks' depths), must be the same: the decoder, the jumps, calls,
# stacks, memory, I/O, interrupt and links, where the unit testbenches above check
# the ALU. About 2.5 seconds a seed; seeds 1 to 8 then under Verilator too
# (#223), about 10 seconds a seed. Scripts/iss/iss_mutants.sh, not run here,
# checks that this catches a broken core.sv or instr_dec.sv.
check_iss_diff() {
    if t_out=$(YANC_EXE="${YANC}" bash "${ROOT}/Scripts/iss/iss_diff.sh" -s 1 -n 40 -q 2>&1); then
        echo "PASS (iss_diff): $(printf '%s\n' "${t_out}" | tail -1 | sed 's/^iss_diff: //')"
        pass=$((pass + 1))
    else
        echo "FAIL (iss_diff):"
        printf '%s\n' "${t_out}" | tail -14 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("iss_diff")
    fi
}

check_iss_diff_vl() {
    # the first 8 seeds under Verilator as well (#223): its own build, about
    # 10 seconds a seed
    if [[ -n "${VERILATOR:-}" ]]; then
        if t_out=$(YANC_EXE="${YANC}" VERILATOR="${VERILATOR}" YANC_VL_CFLAGS="${YANC_VL_CFLAGS:-}" bash "${ROOT}/Scripts/iss/iss_diff.sh" -s 1 -n 8 -V -q 2>&1); then
            echo "PASS (iss_diff-verilator): $(printf '%s\n' "${t_out}" | tail -1 | sed 's/^iss_diff: //')"
            pass=$((pass + 1))
        else
            echo "FAIL (iss_diff-verilator):"
            printf '%s\n' "${t_out}" | tail -14 | sed 's/^/    /'
            fail=$((fail + 1))
            failed_names+=("iss_diff-verilator")
        fi
    else
        echo "SKIP (iss_diff-verilator): verilator not found"
    fi
}

# ---- the clocks of the tests that never end -----------------------------------
# Each test of Compilers/CMMComp/Tests/sim_clocks.txt still shows two turns of
# its loop in the clocks the list gives (Scripts/sim_clocks.py).
check_sim_clocks() {
    if python3 "${ROOT}/Scripts/sim_clocks.py" "${ISS}" "${WORK_DIR}" --check; then
        pass=$((pass + 1))
    else
        fail=$((fail + 1))
        failed_names+=("sim_clocks")
    fi
}

# ---- 4a0j. every test program on the ISS with its own files ----------------
# Scripts/iss/iss_files.sh (#226): each test the CMM and CPP phases built runs
# on the instruction-set simulator as its testbench runs it (input_N.txt and
# cade_k.txt in, output_N.txt and toma_k.txt out), and must write what the
# simulation wrote (golden_sim/, golden.txt, golden_toma_k.txt). No simulator
# is needed, so it runs under --no-sim too; about a minute.
check_iss_files() {
    echo ""
    echo "==> every test program on the instruction-set simulator, with its files"
    iss_c="${WORK_DIR}"
    iss_p="${WORK_CPP}"
    [[ "${CPP_ONLY}" -eq 1 ]] && iss_c="-"
    [[ "${CMM_ONLY}" -eq 1 ]] && iss_p="-"
    if t_out=$(bash "${ROOT}/Scripts/iss/iss_files.sh" -c "${iss_c}" -p "${iss_p}" -q 2>&1); then
        echo "PASS (iss_files): $(printf '%s\n' "${t_out}" | tail -1 | sed 's/^iss_files: //')"
        pass=$((pass + 1))
    else
        echo "FAIL (iss_files):"
        printf '%s\n' "${t_out}" | tail -14 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("iss_files")
    fi
}

# ---- 4a0k. the dedicated circuit of a dozen programs -------------------------
# Scripts/lean/lean_all.sh (#266): each program of Scripts/lean/regress_list.txt
# is built with yanc, leancomp writes its circuit with no processor, and that
# circuit under Icarus must write the output_N.txt the instruction-set
# simulator writes. About a minute; the whole suite the same way is
# `bash Scripts/lean/lean_all.sh`, about 20 minutes, for a change to leancomp.
mapfile -t lean_list < <(tr -d '\r' <"${ROOT}/Scripts/lean/regress_list.txt" | grep -v -e '^#' -e '^ *$')
check_lean() {
    if [[ "${NO_SIM}" -eq 1 ]]; then
        echo "SKIP (lean): --no-sim, the circuit runs under Icarus"
    elif l_out=$(JOBS=${JOBS_IN} BIN="${BIN_DIR}" bash "${ROOT}/Scripts/lean/lean_all.sh" -q "${lean_list[@]}" 2>&1) \
        && ! grep -q 'not cover [1-9]' <<<"${l_out##*$'\n'}"; then
        echo "PASS (lean): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^lean_all: //')"
        pass=$((pass + 1))
    else
        echo "FAIL (lean):"
        printf '%s\n' "${l_out}" | tail -14 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("lean")
    fi
}

# the smallest circuit of the same programs (yanc --lean=size)
check_lean_size() {
    if [[ "${NO_SIM}" -eq 1 ]]; then
        echo "SKIP (lean=size): --no-sim, the circuit runs under Icarus"
    elif l_out=$(JOBS=${JOBS_IN} BIN="${BIN_DIR}" bash "${ROOT}/Scripts/lean/lean_all.sh" -q -z "${lean_list[@]}" test97 2>&1) \
        && ! grep -q 'not cover [1-9]' <<<"${l_out##*$'\n'}"; then
        echo "PASS (lean=size): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^lean_all: //')"
        pass=$((pass + 1))
    else
        echo "FAIL (lean=size):"
        printf '%s\n' "${l_out}" | tail -14 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("lean_size")
    fi
}

# the circuit of a real program, which may only shrink (CI holds it: the limits are for its Yosys)
check_lean_area() {
    l_out=$(BIN="${BIN_DIR}" bash "${ROOT}/Scripts/lean/lean_area.sh" 2>&1)
    l_rc=$?
    case ${l_rc} in
        0)
            echo "PASS (lean_area): $(printf '%s\n' "${l_out}" | grep -oE '[0-9]+ logic elements' | paste -sd, | sed 's/,/, /')"
            pass=$((pass + 1))
            ;;
        2) echo "SKIP (lean_area): $(printf '%s\n' "${l_out}" | tail -1)" ;;
        *)
            echo "FAIL (lean_area):"
            printf '%s\n' "${l_out}" | sed 's/^/    /'
            fail=$((fail + 1))
            failed_names+=("lean_area")
            ;;
    esac
}

# the link bursts between two circuits (the simulator's partner is not one): the LINKB project with
# each processor as SAPHO or as its circuit (Scripts/lean/lean_linkb.sh)
check_lean_linkb() {
    for n in 1 5; do # and with the counted step (#CKSTEP 5, #270)
        if l_out=$(CKSTEP=${n} BIN="${BIN_DIR}" bash "${ROOT}/Scripts/lean/lean_linkb.sh" 2>&1); then
            printf '%s\n' "${l_out}" | tail -1
            pass=$((pass + 1))
        else
            printf '%s\n' "${l_out}" | tail -6
            fail=$((fail + 1))
            failed_names+=("lean_linkb_${n}")
        fi
    done
}

# the processor in one file (yanc --single): the same programs and sapho_all,
# which the circuit refuses (#PRACA), the same outputs
check_single() {
    if l_out=$(JOBS=${JOBS_IN} BIN="${BIN_DIR}" bash "${ROOT}/Scripts/lean/lean_all.sh" -q -s "${lean_list[@]}" sapho_all 2>&1); then
        echo "PASS (single): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^lean_all: //')"
        pass=$((pass + 1))
    else
        echo "FAIL (single):"
        printf '%s\n' "${l_out}" | tail -14 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("single")
    fi
}

# the circular buffer: an FIR whose delay line the circuit does not move,
# against a reference computed apart from YANC (Scripts/lean/lean_fir.sh)
check_lean_fir() {
    if l_out=$(BIN="${BIN_DIR}" bash "${ROOT}/Scripts/lean/lean_fir.sh" 2>&1); then
        printf '%s\n' "${l_out}" | tail -1
        pass=$((pass + 1))
    else
        printf '%s\n' "${l_out}" | tail -6
        fail=$((fail + 1))
        failed_names+=("lean_fir")
    fi
}

# ---- 3g. the VHDL ------------------------------------------------------------
check_vhdl() { # check_vhdl <i/n>: part i of n
    if [[ "${NO_SIM}" -eq 1 ]]; then
        echo "SKIP (vhdl $1): --no-sim, the circuits run under Icarus and GHDL"
    else
        l_out=$(JOBS=1 BIN="${BIN_DIR}" bash "${ROOT}/Scripts/vhdl/vhdl_all.sh" -q -k "$1" "${lean_list[@]}" sapho_all 2>&1)
        rc=$?
        if [[ ${rc} -eq 0 ]]; then
            echo "PASS (vhdl $1): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^vhdl_all: //')"
            pass=$((pass + 1))
        elif [[ ${rc} -eq 2 ]]; then
            echo "SKIP (vhdl $1): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^vhdl_all: //')"
        else
            echo "FAIL (vhdl $1):"
            printf '%s\n' "${l_out}" | tail -14 | sed 's/^/    /'
            fail=$((fail + 1))
            failed_names+=("vhdl-${1%/*}")
        fi
    fi
}

# the smallest circuits (yanc --lean=size) in VHDL: four short programs
check_vhdl_size() {
    if [[ "${NO_SIM}" -eq 1 ]]; then
        echo "SKIP (vhdl=size): --no-sim, the circuits run under Icarus and GHDL"
    else
        l_out=$(JOBS=${JOBS_IN} BIN="${BIN_DIR}" bash "${ROOT}/Scripts/vhdl/vhdl_all.sh" -q -z -c 2000 cmm_switch cmm_arr_stat cmm_burst lk_count 2>&1)
        rc=$?
        case ${rc} in
            0)
                echo "PASS (vhdl=size): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^vhdl_all: //')"
                pass=$((pass + 1))
                ;;
            2) echo "SKIP (vhdl=size): $(printf '%s\n' "${l_out}" | tail -1 | sed 's/^vhdl_all: //')" ;;
            *)
                echo "FAIL (vhdl=size):"
                printf '%s\n' "${l_out}" | tail -14 | sed 's/^/    /'
                fail=$((fail + 1))
                failed_names+=("vhdl_size")
                ;;
        esac
    fi
}

# ---- 4a. every SAPHO block ---------------------------------------------------
# sapho_all is a program written to instantiate every optional block of the
# processor. Its sim golden ran in the CMM phase; here: (1) the generated .sv
# really sets every opcode parameter (bar the listed exceptions) plus FFT,
# #PRACA and #TOAQUI, and (2) the sim golden is the value Tests/sapho_all/
# model.py computes from the ULA's operator definitions, so it cannot be
# re-blessed from a wrong run; the block it sends to port 1 each turn and the
# words it hands over on its two links are checked against the model too.
check_sapho_all() {
    echo ""
    echo "==> SAPHO blocks (sapho_all)"
    sa="${CMM_ROOT}/Tests/sapho_all"
    sa_v="${WORK_DIR}/sapho_all/sapho_all/sapho_all.sv"
    if [[ "${NO_SIM}" -eq 1 ]]; then
        # --no-sim stops before asmcomp: there is no .sv to check
        echo "SKIP (sapho_all-blocks): --no-sim builds no .sv"
    elif [[ ! -s "${sa_v}" ]]; then
        echo "FAIL (sapho_all-blocks): ${sa_v} missing - did its build pass?"
        fail=$((fail + 1))
        failed_names+=("sapho_all-blocks")
    elif python3 "${ROOT}/Scripts/check_blocks.py" "${sa_v}" "${HDL}/processor.sv" "${sa}/blocks_except.txt"; then
        pass=$((pass + 1))
    else
        echo "FAIL (sapho_all-blocks): a block is not instantiated (see above)"
        fail=$((fail + 1))
        failed_names+=("sapho_all-blocks")
    fi
    # one output line per turn of the program's while (1): every line must be
    # the model's value
    sa_in=$(head -n 1 "${sa}/input_0.txt" | tr -d '\r')
    sa_want=$(python3 "${sa}/model.py" "${sa_in}")
    sa_lines=$(grep -c '' "${sa}/golden_sim/output_0.txt")
    sa_other=$(tr -d '\r' <"${sa}/golden_sim/output_0.txt" | grep -cvx -- "${sa_want}")
    if [[ "${sa_lines}" -gt 0 ]] && [[ "${sa_other}" -eq 0 ]]; then
        echo "PASS (sapho_all-model): all ${sa_lines} golden lines = model.py(${sa_in}) = ${sa_want}"
        pass=$((pass + 1))
    else
        echo "FAIL (sapho_all-model): ${sa_other} of ${sa_lines} golden lines differ from model.py(${sa_in}) = ${sa_want}"
        fail=$((fail + 1))
        failed_names+=("sapho_all-model")
    fi
    # the bursts: port 1 (BOT) is the model's block of eight, over and over
    # (the run may stop inside one); the links' words (TMB, TOM) are in the
    # simulation's toma_k.txt, which the ISS writes the same
    python3 "${sa}/model.py" "${sa_in}" --port1 | tr -d '\r' >"${TMP_DIR}/sa_port1.txt"
    sa_bad=$(tr -d '\r' <"${sa}/golden_sim/output_1.txt" | awk 'NR==FNR {w[NR-1]=$0; n=NR; next} $0 != w[(FNR-1)%n] {b++} END {print b+0; if (!FNR) print "no words"}' "${TMP_DIR}/sa_port1.txt" -)
    if [[ "${NO_SIM}" -eq 0 ]]; then
        for k in 0 1; do
            python3 "${sa}/model.py" "${sa_in}" --toma"${k}" | tr -d '\r' >"${TMP_DIR}/sa_toma${k}.txt"
            same "${TMP_DIR}/sa_toma${k}.txt" "${WORK_DIR}/sapho_all/sapho_all/toma_${k}.txt" || sa_bad="${sa_bad} toma_${k}"
        done
    fi
    if [[ "${sa_bad}" == 0 ]]; then
        echo "PASS (sapho_all-bursts): the words of the port and link bursts = model.py"
        pass=$((pass + 1))
    else
        echo "FAIL (sapho_all-bursts): the words of the bursts differ from model.py (${sa_bad})"
        fail=$((fail + 1))
        failed_names+=("sapho_all-bursts")
    fi
}

# ---- 4a-min. the smallest processor (sapho_min) -----------------------------
# sapho_min writes a constant out with an 8-bit processor: it must get no block
# it does not use. Yosys synthesises it flattened, as Quartus does, so a block
# whose opcodes the program lacks folds away; the two memories are black boxes,
# or Yosys would fold the program itself into constants. The flip-flops and
# LUTs are held to Tests/sapho_min/cells.txt, both ways: fewer means the
# baseline is lowered on purpose.
check_sapho_min() {
    echo ""
    echo "==> the smallest processor (sapho_min)"
    sm_v="${WORK_DIR}/sapho_min/sapho_min/sapho_min.sv"
    if [[ "${NO_SIM}" -eq 1 ]]; then
        echo "SKIP (sapho_min-cells): --no-sim builds no .sv"
    elif ! command -v yosys >/dev/null 2>&1; then
        echo "SKIP (sapho_min-cells): no yosys on PATH"
    elif [[ ! -s "${sm_v}" ]]; then
        echo "FAIL (sapho_min-cells): ${sm_v} missing - did its build pass?"
        fail=$((fail + 1))
        failed_names+=("sapho_min-cells")
    else
        # Yosys is a native Windows build there: it gets relative names only
        # flattened first: a module's register optimized before its enable is
        # known to be 1 (`ce` with no #CKSTEP) cost a LUT that is not there
        sm_dir="${TMP_DIR}/sapho_min_cells"
        mkdir -p "${sm_dir}"
        cp "${sm_v}" "${HDL}"/{processor,core,ula,addr_dec,instr_dec}.sv "${sm_dir}/"
        printf '%s\n' "read_verilog -sv sapho_min.sv processor.sv core.sv ula.sv addr_dec.sv instr_dec.sv" \
            "blackbox mem_instr mem_data" "hierarchy -top sapho_min" \
            "flatten" "synth -top sapho_min -noshare -lut 4" "stat" >"${sm_dir}/cells.ys"
        (cd "${sm_dir}" && yosys -q -l cells.log cells.ys >/dev/null 2>&1)
        # the last statistics block; Yosys 0.56 prints "<cell> <count>", 0.66
        # "<count> <cell>": the number is taken from whichever side it is on
        sm_ff=$(awk '/Printing statistics/{ff=0} $1 ~ /^[0-9]+$/ && $2 ~ /^\$_[A-Z]*DFF/ {ff+=$1} $2 ~ /^[0-9]+$/ && $1 ~ /^\$_[A-Z]*DFF/ {ff+=$2} END{print ff+0}' "${sm_dir}/cells.log")
        sm_lut=$(awk '/Printing statistics/{n=""} $1 ~ /^[0-9]+$/ && $2 == "$lut" {n=$1} $2 ~ /^[0-9]+$/ && $1 == "$lut" {n=$2} END{print n}' "${sm_dir}/cells.log")
        sm_want_ff=$(awk '{ sub(/\r$/, "") } $1 == "FF"  {print $2}' "${CMM_ROOT}/Tests/sapho_min/cells.txt")
        sm_want_lut=$(awk '{ sub(/\r$/, "") } $1 == "LUT" {print $2}' "${CMM_ROOT}/Tests/sapho_min/cells.txt")
        if [[ -z "${sm_lut}" ]]; then
            echo "FAIL (sapho_min-cells): Yosys gave no count (see ${sm_dir}/cells.log)"
            fail=$((fail + 1))
            failed_names+=("sapho_min-cells")
        elif [[ "${sm_ff}" == "${sm_want_ff}" ]] && [[ "${sm_lut}" == "${sm_want_lut}" ]]; then
            echo "PASS (sapho_min-cells): ${sm_ff} flip-flops, ${sm_lut} LUT4 = cells.txt"
            pass=$((pass + 1))
        else
            echo "FAIL (sapho_min-cells): ${sm_ff} flip-flops, ${sm_lut} LUT4; cells.txt says ${sm_want_ff} and ${sm_want_lut}"
            fail=$((fail + 1))
            failed_names+=("sapho_min-cells")
        fi
    fi
}

# ---- 4a2b. round to nearest on varying data -----------------------------------
# cmm_fround_mean accumulates pseudo-random addends at #FROUND 2.
# Its sim golden is checked line by line against model.py, which rounds
# by the definition (nearest, ties to even), so a wrong run cannot be blessed.
# The golden holds several turns of the while (1); a turn is 32 lines.
check_fround_mean() {
    fm="${CMM_ROOT}/Tests/cmm_fround_mean"
    fm_want="${SCRATCH}/fround_mean_model.txt"
    python3 "${fm}/model.py" 2 | tr -d '\r' >"${fm_want}" # a model that fails leaves it empty
    fm_lines=$(grep -c '' "${fm}/golden_sim/output_0.txt")
    fm_other=$(tr -d '\r' <"${fm}/golden_sim/output_0.txt" \
        | awk 'NR==FNR { m[FNR-1] = $0; n = FNR; next } $0 != m[(FNR-1) % n] { bad++ } END { print bad+0 }' "${fm_want}" -)
    if [[ -s "${fm_want}" ]] && [[ "${fm_lines}" -gt 0 ]] && [[ "${fm_other}" -eq 0 ]]; then
        echo "PASS (fround_mean-model): all ${fm_lines} golden lines = model.py 2 (final error $(tail -n 1 "${fm_want}") / 64 ULP)"
        pass=$((pass + 1))
    else
        echo "FAIL (fround_mean-model): ${fm_other} of ${fm_lines} golden lines differ from model.py 2"
        fail=$((fail + 1))
        failed_names+=("fround_mean-model")
    fi
}

# ---- 4a3. a float or a complex as a condition -------------------------------
# Scripts/fcond: the same cases (if, while, for, do, !, &&, ||, ?:, bool) on
# the host compiler, which gives C's answer, and on cppcomp and cmmcomp at
# three float formats and the three #FROUND levels, simulated; every 0/1
# must agree. Needs the simulator and python3.
check_fcond() {
    echo ""
    echo "==> Float and complex conditions against the host C compiler (fcond)"
    if [[ "${NO_SIM}" -eq 1 ]]; then
        echo "SKIP (float-conditions): --no-sim"
    elif BIN="${BIN_DIR}" HDL="${HDL}" SHORT=1 bash "${ROOT}/Scripts/fcond/run.sh" "${WORK_DIR}/fcond" >"${WORK_DIR}/fcond.log" 2>&1; then
        echo "PASS (float-conditions)"
        pass=$((pass + 1))
    else
        echo "FAIL (float-conditions): see ${WORK_DIR}/fcond.log"
        grep -E "differ|BUILD FAILED" "${WORK_DIR}/fcond.log" | grep -v " 0 differ" | head -10 | sed 's/^/    /'
        fail=$((fail + 1))
        failed_names+=("float-conditions")
    fi
}

# ---- 4b. CMM negative phase (error reporting) ------------------------------
# Error-path coverage the golden phases lack: each fixture is a malformed
# program that cmmcomp must REJECT with a clean non-zero exit and the right
# diagnostic -- never a crash, never a silent accept. Fixtures live in
# NegTests/ (a sibling of Tests/) so the CI smoke, which walks Tests/*/,
# never tries to compile them. The log of --sarif must hold what the terminal
# says (Scripts/check_sarif.py), of an error and of a warning.
#
# ---- 4b2. float format (and #FFTSIZ) refused by asmcomp ----------------------
# cmmcomp accepts these two; asmcomp must stop on the float format,
# checked only because they use float (Tests/cmm_nofloat is the other side:
# no float, a format that does not add up, accepted). The two itrad_ fixtures:
# a stack not empty right before the #ITRAD point (#188). one_instruction: a
# program of a single instruction (#190). inc_write / inc_read: the
# instruction right after an INC writes a data word, or reads its word (#203).
# div_slot: a jump between a division and the read of its result (#113).
# div_bot, div_bin: a burst between a division and the read of its result
# (#242, #260).
# port_*: an INN or an OUT on a port the processor does not have (#177).
# unknown_mnemonic: a word that is not an instruction, read as an operand
# nobody waits for and dropped.
# fpfmt_fmlt, fpfmt_fdiv: a mantissa too narrow for the float multiplier at
# #FROUND 2 or for the float divider (#191).
# arrayo_*: an #arrayo whose base is not an array declared before it, that
# runs past its base's end, or whose name is taken (#234).
# pipe_range: a #PIPELN past the sum of its options (#237, #240).
# ckstep_range: a #CKSTEP past the clocks a step may take (#270).
check_neg_cmm() {
    echo ""
    echo "==> CMM negative phase (error reporting)"
    neg_dir="${CMM_ROOT}/NegTests"
    neg_work="${SCRATCH}/work_neg"
    neg_listed=("manifest.txt" "nowarn.txt") # every file of NegTests/ must be run (4b2 checks)
    while IFS='|' read -r fixture expect; do
        fixture="${fixture%$'\r'}"
        expect="${expect%$'\r'}"                              # tolerate CRLF manifest
        case "${fixture}" in '' | \#*) continue ;; *) ;; esac # skip blanks/comments
        name="neg:${fixture%.cmm}"
        neg_listed+=("${fixture}")
        if [[ ! -f "${neg_dir}/${fixture}" ]]; then
            echo "FAIL (${name}): fixture missing (${neg_dir}/${fixture})"
            fail=$((fail + 1))
            failed_names+=("${name}"); continue
        fi
        rm -rf "${neg_work}"
        mkdir -p "${neg_work}"
        cp "${neg_dir}/${fixture}" "${neg_work}/${fixture}" # its own name: the processor's
        out="$("${CMMCOMP}" -o "${neg_work}/p" --sarif "${neg_work}/log.sarif" "${neg_work}/${fixture}" 2>&1)"
        rc=$?
        printf '%s\n' "${out}" >"${neg_work}/said.txt"
        if [[ "${rc}" -eq 0 ]]; then
            echo "FAIL (${name}): compiled (exit 0) but should have been rejected"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ "${rc}" -ge 128 ]]; then
            echo "FAIL (${name}): crashed (exit ${rc}) instead of a clean error"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif ! grep -qF "${expect}" <<<"${out}"; then
            echo "FAIL (${name}): exit ${rc} but missing diagnostic '${expect}'"
            echo "    got: $(printf '%s' "${out}" | head -1)"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ -n "$(ls -A "${neg_work}/p" 2>/dev/null)" ]]; then
            # a rejected program leaves no .asm or table behind (#94 N)
            echo "FAIL (${name}): rejected, but left $(cd "${neg_work}/p" && printf '%s ' *)in its output folder"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif command -v python3 >/dev/null 2>&1 \
            && ! msg="$(python3 "${ROOT}/Scripts/check_sarif.py" "${neg_work}/log.sarif" "${neg_work}/said.txt" "${neg_work}/${fixture}" 2>&1)"; then
            echo "FAIL (${name}): its --sarif log: $(printf '%s' "${msg}" | tail -1)"
            fail=$((fail + 1))
            failed_names+=("${name}")
        else
            echo "PASS (${name}): rejected (exit ${rc}) -- \"${expect}\""
            pass=$((pass + 1))
        fi
    done <"${neg_dir}/manifest.txt"
    # the reverse: a valid program that must compile WITHOUT a given message
    # (a spurious warning), format <fixture.cmm>|<forbidden substring>; or
    # WITH one (a warning that must fire), format <fixture.cmm>|+<substring>
    while IFS='|' read -r fixture forbid; do
        fixture="${fixture%$'\r'}"
        forbid="${forbid%$'\r'}"
        case "${fixture}" in '' | \#*) continue ;; *) ;; esac
        name="warn:${fixture%.cmm}"
        neg_listed+=("${fixture}")
        want=0
        if [[ "${forbid}" == +* ]]; then
            want=1
            forbid="${forbid#+}"
        fi
        rm -rf "${neg_work}"
        mkdir -p "${neg_work}"
        cp "${neg_dir}/${fixture}" "${neg_work}/p.cmm"
        out="$("${CMMCOMP}" -o "${neg_work}/p" --sarif "${neg_work}/log.sarif" "${neg_work}/p.cmm" 2>&1)"
        rc=$?
        printf '%s\n' "${out}" >"${neg_work}/said.txt"
        printed=0
        grep -qF "${forbid}" <<<"${out}" && printed=1
        if [[ "${rc}" -ne 0 ]]; then
            echo "FAIL (${name}): rejected (exit ${rc}), should compile"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ "${printed}" -ne "${want}" ]]; then
            if [[ "${want}" -eq 1 ]]; then
                echo "FAIL (${name}): did not print '${forbid}'"
            else echo "FAIL (${name}): printed '${forbid}'"; fi
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif command -v python3 >/dev/null 2>&1 \
            && ! msg="$(python3 "${ROOT}/Scripts/check_sarif.py" "${neg_work}/log.sarif" "${neg_work}/said.txt" "${neg_work}/p.cmm" 2>&1)"; then
            echo "FAIL (${name}): its --sarif log: $(printf '%s' "${msg}" | tail -1)"
            fail=$((fail + 1))
            failed_names+=("${name}")
        else
            if [[ "${want}" -eq 1 ]]; then
                echo "PASS (${name}): printed \"${forbid}\""
            else echo "PASS (${name}): compiled without \"${forbid}\""; fi
            pass=$((pass + 1))
        fi
    done <"${neg_dir}/nowarn.txt"
    rm -rf "${neg_work}"

    echo ""
    echo "==> float format (asmcomp)"
    neg_work="${SCRATCH}/work_neg"
    for fe in "fpfmt_sum|doesn't add up" "fpfmt_expo|exponent is too short" "fpfmt_wide|With float a word is at most 32 bits" "nubits_wide|#NUBITS 65 is past 64" "fftsiz_wide|#FFTSIZ 40 is out of range" "itrad_data|holds 1 word(s) right before the #ITRAD point" "itrad_call|is in a routine a CAL enters" "one_instruction|has a single instruction" "inc_write|also writes the data memory" "inc_read|reads that word before the write" "div_slot|stands between DIV and the read" "div_bot|BOT stands between DIV and the read" "div_bin|BIN stands between DIV and the read" "port_in|INN 5, but #NUIOIN is 2" "port_in_none|INN 0, but #NUIOIN is 0" "port_in_wide|P_INN 300, but #NUIOIN is 2" "port_out|OUT 2, but #NUIOOU is 2" "port_out_none|OUT 0, but #NUIOOU is 0" "port_name|is the port number" "unknown_mnemonic|Error on line 12: 'P_XPO_M' is not a SAPHO instruction" "fpfmt_fmlt|at #FROUND 2 needs at least 4 mantissa bits" "fpfmt_fdiv|float divider needs at least 2 mantissa bits" "arrayo_base|'__ovl' is not an array declared before it" "arrayo_past|words 2 to 4 run past the end of '__ovl', which has 4" "arrayo_twice|that name was already declared" "pipe_range|#PIPELN 9 is out of range" "ckstep_range|#CKSTEP 17 is out of range"; do
        fixture="${fe%%|*}"
        expect="${fe#*|}"
        name="asm:${fixture}"
        neg_listed+=("${fixture}.cmm" "${fixture}.asm")
        rm -rf "${neg_work}"
        mkdir -p "${neg_work}/p"
        if [[ -f "${CMM_ROOT}/NegTests/${fixture}.asm" ]]; then # written by hand: asmcomp alone
            cp "${CMM_ROOT}/NegTests/${fixture}.asm" "${neg_work}/p/"
        else
            cp "${CMM_ROOT}/NegTests/${fixture}.cmm" "${neg_work}/"
            if ! "${CMMCOMP}" -o "${neg_work}/p" "${neg_work}/${fixture}.cmm" >/dev/null 2>&1; then
                echo "FAIL (${name}): cmmcomp rejected it, the check is asmcomp's"
                fail=$((fail + 1))
                failed_names+=("${name}"); continue
            fi
        fi
        out="$("${ASMCOMP}" --sarif "${neg_work}/log.sarif" "${neg_work}/p/${fixture}.asm" 2>&1)"
        rc=$?
        printf '%s\n' "${out}" >"${neg_work}/said.txt"
        if [[ "${rc}" -eq 0 ]]; then
            echo "FAIL (${name}): asmcomp accepted it"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ "${rc}" -ge 128 ]] || ! grep -qF "${expect}" <<<"${out}"; then
            echo "FAIL (${name}): exit ${rc}, missing '${expect}'"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ -e "${neg_work}/p/${fixture}.sv" ]]; then
            echo "FAIL (${name}): refused, but the .sv was written"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif command -v python3 >/dev/null 2>&1 \
            && ! msg="$(python3 "${ROOT}/Scripts/check_sarif.py" "${neg_work}/log.sarif" "${neg_work}/said.txt" "${neg_work}/p/${fixture}.asm" 2>&1)"; then
            echo "FAIL (${name}): its --sarif log: $(printf '%s' "${msg}" | tail -1)"
            fail=$((fail + 1))
            failed_names+=("${name}")
        else
            echo "PASS (${name}): refused (exit ${rc}) -- \"${expect}\""
            pass=$((pass + 1))
        fi
    done
    rm -rf "${neg_work}"
    # the report names each circuit once, however many opcodes use it: PF_INN
    # and I2F_M share the int to float converter
    mkdir -p "${neg_work}"
    cp "${CMM_ROOT}/NegTests/circuit_once.asm" "${neg_work}/"
    neg_listed+=("circuit_once.asm")
    out="$("${ASMCOMP}" --lang=en "${neg_work}/circuit_once.asm" 2>&1)"
    rc=$?
    n=$(printf '%s\n' "${out}" | grep -c 'int to float converter')
    if [[ "${rc}" -eq 0 ]] && [[ "${n}" -eq 1 ]]; then
        echo "PASS (asm:circuit_once)"
        pass=$((pass + 1))
    else
        echo "FAIL (asm:circuit_once): exit ${rc}, the converter reported ${n} times, not once"
        fail=$((fail + 1))
        failed_names+=("asm:circuit_once")
    fi
    rm -rf "${neg_work}"
    # a fixture in none of the lists above would never run
    for f in "${CMM_ROOT}"/NegTests/*; do
        f=$(basename "${f}")
        listed=0
        for l in "${neg_listed[@]}"; do [[ "${l}" == "${f}" ]] && {
            listed=1; break
        }; done
        if [[ ${listed} -eq 0 ]]; then
            echo "FAIL (neg:${f}): in NegTests/ but in no list, so it never runs"
            fail=$((fail + 1))
            failed_names+=("neg:${f}")
        fi
    done
}

# ---- 4c. CPP negative phase (error reporting) ------------------------------
# The same for cppcomp: Compilers/CPPComp/NegTests/manifest.txt, format
# <fixture.cpp>|<expected substring>[|<lang>], <lang> en (default) or pt.
# The log of --sarif must hold what the terminal says (Scripts/check_sarif.py).
check_neg_cpp() {
    echo ""
    echo "==> CPP negative phase (error reporting)"
    neg_dir="${CPP_ROOT}/NegTests"
    neg_work="${SCRATCH}/work_cppneg"
    while IFS='|' read -r fixture expect lang; do
        fixture="${fixture%$'\r'}"
        expect="${expect%$'\r'}"
        lang="${lang%$'\r'}"
        case "${fixture}" in '' | \#*) continue ;; *) ;; esac
        name="cppneg:${fixture%.cpp}"
        if [[ ! -f "${neg_dir}/${fixture}" ]]; then
            echo "FAIL (${name}): fixture missing (${neg_dir}/${fixture})"
            fail=$((fail + 1))
            failed_names+=("${name}"); continue
        fi
        rm -rf "${neg_work}"
        mkdir -p "${neg_work}/tmp"
        out="$(YANC_LANG="${lang:-en}" "${CPPC}" -o "${neg_work}/p" --sarif "${neg_work}/tmp/log.sarif" "${neg_dir}/${fixture}" 2>&1)"
        rc=$?
        printf '%s\n' "${out}" >"${neg_work}/tmp/said.txt"
        if [[ "${rc}" -eq 0 ]]; then
            echo "FAIL (${name}): compiled (exit 0) but should have been rejected"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ "${rc}" -ge 128 ]]; then
            echo "FAIL (${name}): crashed (exit ${rc}) instead of a clean error"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif ! grep -qF "${expect}" <<<"${out}"; then
            echo "FAIL (${name}): exit ${rc} but missing diagnostic '${expect}'"
            echo "    got: $(printf '%s' "${out}" | head -1)"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif [[ -n "$(ls -A "${neg_work}/p" 2>/dev/null)" ]]; then
            # a rejected program leaves no .asm or table behind (#94 N)
            echo "FAIL (${name}): rejected, but left $(cd "${neg_work}/p" && printf '%s ' *)in its output folder"
            fail=$((fail + 1))
            failed_names+=("${name}")
        elif command -v python3 >/dev/null 2>&1 \
            && ! msg="$(python3 "${ROOT}/Scripts/check_sarif.py" "${neg_work}/tmp/log.sarif" "${neg_work}/tmp/said.txt" 2>&1)"; then
            echo "FAIL (${name}): rejected, but its --sarif log: $(printf '%s' "${msg}" | tail -1)"
            fail=$((fail + 1))
            failed_names+=("${name}")
        else
            echo "PASS (${name}): rejected (exit ${rc}) -- \"${expect}\""
            pass=$((pass + 1))
        fi
    done <"${neg_dir}/manifest.txt"
    rm -rf "${neg_work}"
}

# ---- 4d. the driver, yanc --------------------------------------------------
# yanc runs the tools next to it: on a C+- test its .asm must be the golden;
# -S then the .asm must give the same processor; on a C++ test its .asm must
# be cppcomp's own; a bad input and a failing compile must stop it non-zero;
# a program in a folder with accents and spaces, compiled from the folder
# above, is written beside its source (#199) and simulates there; an .asm
# with no compiler tables beside it assembles and simulates, and loses the
# routines nobody calls (#175).
# shellcheck disable=SC2034 # r1 to r13 are read by their numbers, at the end
check_driver() {
    echo ""
    echo "==> yanc (the driver)"
    drv="${SCRATCH}/work_yanc"
    rm -rf "${drv}"
    mkdir -p "${drv}"
    cp -R "${CMM_ROOT}/Tests/sw_test" "${drv}/sw_test"
    cp -R "${CPP_ROOT}/Tests/test1" "${drv}/test1"
    (cd "${drv}/sw_test" && "${YANC}" sw_test.cmm >/dev/null 2>&1) && [[ -f "${drv}/sw_test/sw_test.sv" ]] \
        && diff -q --strip-trailing-cr "${drv}/sw_test/golden.asm" "${drv}/sw_test/sw_test.asm" >/dev/null
    r1=$?
    (cd "${drv}/sw_test" && rm -f sw_test.asm sw_test.sv && "${YANC}" -S sw_test.cmm >/dev/null 2>&1 && [[ ! -f sw_test.sv ]] \
        && "${YANC}" sw_test.asm >/dev/null 2>&1) && [[ -f "${drv}/sw_test/sw_test.sv" ]]
    r2=$?
    (cd "${drv}/test1" && "${YANC}" -o by_yanc test1.cpp >/dev/null 2>&1 && "${CPPC}" -o direct test1.cpp >/dev/null 2>&1) \
        && diff -q --strip-trailing-cr "${drv}/test1/by_yanc/test1.asm" "${drv}/test1/direct/test1.asm" >/dev/null && [[ -f "${drv}/test1/by_yanc/test1.sv" ]]
    r3=$?
    printf 'void main()\n{\n    int a = 1\n}\n' >"${drv}/bad.cmm"
    cp "${CMM_ROOT}/Tests/cmm_bigin/golden.asm" "${drv}/bad-name.asm" # an .asm names the processor too
    (cd "${drv}" && ! "${YANC}" bad.cmm >/dev/null 2>&1 && ! "${YANC}" bad.txt >/dev/null 2>&1 \
        && ! "${YANC}" bad-name.asm >/dev/null 2>&1 && [[ ! -f bad-name.sv ]])
    r4=$?
    # a folder with accents and spaces: the tools work in UTF-8 on every system,
    # the Verilog names its files relative to the output folder (no absolute
    # path), and the simulation, run there, reads ./input_0.txt; run from the
    # folder above, yanc writes beside the source, not where it runs (#199)
    acc="${drv}/Pasta Ação ü"
    mkdir -p "${acc}"
    cp "${CMM_ROOT}/Tests/cmm_bigin/cmm_bigin.cmm" "${acc}/eco.cmm"
    cp "${CMM_ROOT}/Tests/cmm_bigin/input_0.txt" "${acc}/"
    (cd "${drv}" && "${YANC}" "Pasta Ação ü/eco.cmm" >/dev/null 2>&1) && [[ -f "${acc}/eco.sv" ]] && [[ ! -e "${drv}/eco" ]] \
        && grep -q '^srcdir .*/Pasta Ação ü$' "${acc}/prog_log.txt" \
        && ! grep -E '(fopen|readmem[bh]|FILE)\("(/|[A-Za-z]:)' "${acc}/eco.sv" "${acc}/eco_tb.sv" >/dev/null \
        && grep -q '"\./input_0\.txt"' "${acc}/eco_tb.sv"
    r5=$?
    if [[ "${r5}" -eq 0 ]] && [[ "${NO_SIM}" -eq 0 ]]; then
        (cd "${acc}" && "${IVERILOG}" -g2012 -s eco_tb -o eco.vvp eco_tb.sv eco.sv \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" "${HDL}/core.sv" "${HDL}/ula.sv" >/dev/null 2>&1 \
            && "${VVP}" eco.vvp >/dev/null 2>&1) \
            && same "${acc}/output_0.txt" "${CMM_ROOT}/Tests/cmm_bigin/golden_sim/output_0.txt"
        r5=$?
    fi
    # an .asm on its own (written by hand: no prog_log.txt beside it, no
    # #PRNAME line): it assembles with exit 0, its file name names the
    # processor, its testbench reads input_0.txt from the same folder, and it
    # simulates to the golden
    hand="${drv}/hand"
    mkdir -p "${hand}"
    grep -v '^#PRNAME' "${CMM_ROOT}/Tests/cmm_bigin/golden.asm" >"${hand}/eco_hand.asm"
    cp "${CMM_ROOT}/Tests/cmm_bigin/input_0.txt" "${hand}/"
    (cd "${drv}" && "${YANC}" hand/eco_hand.asm >/dev/null 2>&1) && [[ -f "${hand}/eco_hand_tb.sv" ]]
    r6=$?
    if [[ "${r6}" -eq 0 ]] && [[ "${NO_SIM}" -eq 0 ]]; then
        (cd "${hand}" && "${IVERILOG}" -g2012 -s eco_hand_tb -o h.vvp eco_hand_tb.sv eco_hand.sv \
            "${HDL}/addr_dec.sv" "${HDL}/instr_dec.sv" "${HDL}/processor.sv" "${HDL}/core.sv" "${HDL}/ula.sv" >/dev/null 2>&1 \
            && "${VVP}" h.vvp >/dev/null 2>&1) \
            && same "${hand}/output_0.txt" "${CMM_ROOT}/Tests/cmm_bigin/golden_sim/output_0.txt"
        r6=$?
    fi
    # a routine nobody calls, in an .asm written by hand, is not in the
    # processor (#175): no divider for its DIV, four instructions left; the
    # user's file keeps the routine, and asmcomp's copy of it is gone, after an
    # error too
    dead="${drv}/dead"
    mkdir -p "${dead}"
    printf 'NOP\n#NUBITS 32\n#NUIOIN 1\n#NUIOOU 1\n@main INN 0\nOUT 0\n@fim JMP fim\n@half DIV 2\nNOP\nNOP\nNOP\nQUO\nRET\n' >"${dead}/dead.asm"
    cp "${dead}/dead.asm" "${dead}/orig.txt"
    printf 'NOP\n#NUBITS 32\n#NUIOIN 1\n#NUIOOU 1\n@main INN 0\nDIV 2\nNOP\nOUT 0\n@fim JMP fim\n@half LOD 1\nRET\n' >"${dead}/bad.asm"
    (cd "${dead}" && "${YANC}" dead.asm >/dev/null 2>&1 && ! "${YANC}" bad.asm >/dev/null 2>&1) \
        && grep -q '\.MINSTS(4)' "${dead}/dead.sv" && ! grep -q '\.DIV(1)' "${dead}/dead.sv" \
        && cmp -s "${dead}/dead.asm" "${dead}/orig.txt" \
        && [[ ! -e "${dead}/dead_reach.asm" ]] && [[ ! -e "${dead}/bad_reach.asm" ]]
    r7=$?
    # --lean writes the dedicated circuit beside the processor, in one file that
    # names no other; with -S, which stops before the processor, it is an error (#266)
    cp -R "${CMM_ROOT}/Tests/proc_sim" "${drv}/lean"
    (cd "${drv}/lean" && "${YANC}" --lean --no-measure proc_sim.cmm >lean.out 2>&1 && ! "${YANC}" --lean -S proc_sim.cmm >/dev/null 2>&1) \
        && [[ -s "${drv}/lean/proc_sim.sv" ]] && grep -q '^module proc_sim_lean ' "${drv}/lean/proc_sim_lean.sv" \
        && grep -q '^module proc_sim_lean_ula #($' "${drv}/lean/proc_sim_lean.sv" \
        && ! grep -qE 'readmem|\.mif|`include' "${drv}/lean/proc_sim_lean.sv" \
        && grep -q '^Processor or dedicated circuit' "${drv}/lean/lean.out" && grep -qE '^(Verdict|Guess)' "${drv}/lean/lean.out"
    r8=$?
    # with #PIPELN the circuit is the one of the program without it, and the
    # processor is left as asked for, byte by byte
    mkdir -p "${drv}/leanp/a" "${drv}/leanp/b" "${drv}/leanp/c"
    printf '#PIPELN 7\n' | cat - "${CMM_ROOT}/Tests/cmm_exp/cmm_exp.cmm" >"${drv}/leanp/a/cmm_exp.cmm"
    cp "${drv}/leanp/a/cmm_exp.cmm" "${drv}/leanp/b/"
    printf '#PIPELN 0\n' | cat - "${CMM_ROOT}/Tests/cmm_exp/cmm_exp.cmm" >"${drv}/leanp/c/cmm_exp.cmm"
    (cd "${drv}/leanp" && "${YANC}" --lean --no-measure a/cmm_exp.cmm >a.out 2>&1 && "${YANC}" b/cmm_exp.cmm >/dev/null 2>&1 \
        && "${YANC}" --lean --no-measure c/cmm_exp.cmm >/dev/null 2>&1) \
        && cmp -s "${drv}/leanp/a/cmm_exp_lean.sv" "${drv}/leanp/c/cmm_exp_lean.sv" && grep -q '^\.PIPELN(7)' "${drv}/leanp/a/cmm_exp.sv" \
        && cmp -s "${drv}/leanp/a/cmm_exp.sv" "${drv}/leanp/b/cmm_exp.sv" && cmp -s "${drv}/leanp/a/cmm_exp_inst.mif" "${drv}/leanp/b/cmm_exp_inst.mif" \
        && cmp -s "${drv}/leanp/a/cmm_exp.asm" "${drv}/leanp/b/cmm_exp.asm" && cmp -s "${drv}/leanp/a/data_map.txt" "${drv}/leanp/b/data_map.txt"
    r10=$?
    # --single writes the processor in one file: its modules renamed, the memories
    # in it, no file read, nothing of the waveform's
    (cd "${drv}/lean" && "${YANC}" --single proc_sim.cmm >/dev/null 2>&1 && ! "${YANC}" --single -S proc_sim.cmm >/dev/null 2>&1) \
        && grep -q '^module proc_sim_single ' "${drv}/lean/proc_sim_single.sv" \
        && grep -q '^module proc_sim_single_processor #($' "${drv}/lean/proc_sim_single.sv" \
        && grep -q "mem\[0\] = " "${drv}/lean/proc_sim_single.sv" \
        && ! grep -qE "\\\$readmem|\`include|\`ifdef YANC_SIM_VIS" "${drv}/lean/proc_sim_single.sv"
    r9=$?
    # --vhdl writes that file in VHDL too, goes only with --single or --lean, and
    # vhdlcomp stops at what it does not know, naming the line, and writes nothing
    printf 'module m (input clk, input a, output reg q);\nalways @(negedge clk) q <= a;\nendmodule\n' >"${drv}/lean/m.sv"
    (cd "${drv}/lean" && "${YANC}" --single --lean --no-measure --vhdl proc_sim.cmm >/dev/null 2>&1 && ! "${YANC}" --vhdl proc_sim.cmm >/dev/null 2>&1 \
        && ! "${BIN_DIR}/vhdlcomp${EXE}" m.sv >/dev/null 2>m.err && [[ ! -e m.vhd ]] && grep -q 'line 2' m.err) \
        && grep -q '^entity proc_sim_single is' "${drv}/lean/proc_sim_single.vhd" \
        && grep -q '^entity proc_sim_lean is' "${drv}/lean/proc_sim_lean.vhd"
    r11=$?
    # --lean=speed is --lean, --lean=size another circuit, and any other value an error
    (cd "${drv}/lean" && cp proc_sim_lean.sv speed.txt \
        && "${YANC}" --lean=speed --no-measure proc_sim.cmm >/dev/null 2>&1 && cmp -s proc_sim_lean.sv speed.txt \
        && "${YANC}" --lean=size --no-measure proc_sim.cmm >/dev/null 2>&1 && ! cmp -s proc_sim_lean.sv speed.txt \
        && ! "${YANC}" --lean=small proc_sim.cmm >/dev/null 2>small.err && grep -q 'lean=small' small.err) || r11=1
    # --sarif: a warning of the source and an error of a header, in a folder with
    # accents and spaces, are in the log as on the terminal, in both languages; a
    # program that compiles gives a log without errors; the log never goes over the
    # source. The same for a C± program, and for the messages of the tools after
    # the compiler: a wrong line of a data file beside the source (asmcomp), the
    # circuit --lean cannot make of a program with an interrupt (leancomp), and
    # Verilog vhdlcomp does not know
    sar="${drv}/Erro ü"
    mkdir -p "${sar}/inc"
    printf '#warning "a" \\ b\n#include "inc/h.h"\nvoid main() { }\n' >"${sar}/w.cpp"
    printf 'int f()\n{\n    return nada;\n}\n' >"${sar}/inc/h.h"
    printf '#warning only this\nvoid main() { }\n' >"${sar}/ok.cpp"
    printf 'void main()\n{\n    int a = 1.5;\n    b = a;\n}\n' >"${sar}/c.cmm"
    printf 'void main()\n{\n    int v[3] "d.txt";\n    out(0, v[in(0)]);\n}\n' >"${sar}/d.cmm"
    printf '1\nx\n3\n' >"${sar}/d.txt"
    printf 'void main()\n{\n    #PRACA\n    out(0, in(0));\n}\n' >"${sar}/i.cmm"
    cp "${sar}/w.cpp" "${drv}/w.orig"
    r12=0
    for l in en pt; do
        (cd "${drv}" && ! "${YANC}" -S --lang="${l}" --sarif w.sarif "Erro ü/w.cpp" >w.txt 2>&1 \
            && "${YANC}" -S --lang="${l}" --sarif ok.sarif "Erro ü/ok.cpp" >ok.txt 2>&1) \
            && grep -q '"startLine": 3' "${drv}/w.sarif" && grep -q "\"language\": \"${l}\"" "${drv}/w.sarif" \
            && ! grep -q '"error"' "${drv}/ok.sarif" && grep -q '"warning"' "${drv}/ok.sarif" || r12=1
        if command -v python3 >/dev/null 2>&1; then
            python3 "${ROOT}/Scripts/check_sarif.py" "${drv}/w.sarif" "${drv}/w.txt" "${drv}" \
                && python3 "${ROOT}/Scripts/check_sarif.py" "${drv}/ok.sarif" "${drv}/ok.txt" "${drv}" || r12=1
        fi
        (cd "${drv}" && ! "${YANC}" -S --lang="${l}" --sarif c.sarif "Erro ü/c.cmm" >c.txt 2>&1) \
            && grep -q '"warning".*"startLine": 3}' "${drv}/c.sarif" && grep -q '"error".*"startLine": 4}' "${drv}/c.sarif" || r12=1
        (cd "${drv}" && ! "${YANC}" --lang="${l}" --sarif d.sarif "Erro ü/d.cmm" >d.out 2>&1 \
            && ! "${YANC}" --lang="${l}" --lean --no-measure --sarif i.sarif "Erro ü/i.cmm" >i.out 2>&1 \
            && ! "${BIN_DIR}/vhdlcomp${EXE}" --lang="${l}" --sarif v.sarif lean/m.sv >/dev/null 2>&1) \
            && grep -q '"error".*/d\.txt"}, "region": {"startLine": 2}' "${drv}/d.sarif" && grep -q '"error".*#ITRAD.*"locations": \[\]' "${drv}/i.sarif" \
            && grep -q '"error".*/m\.sv"}, "region": {"startLine": 2}' "${drv}/v.sarif" && [[ -z "$(find "${drv}" -maxdepth 1 -name '*.part')" ]] || r12=1
        if command -v python3 >/dev/null 2>&1; then
            for f in c:c.txt d:d.out; do
                python3 "${ROOT}/Scripts/check_sarif.py" "${drv}/${f%%:*}.sarif" "${drv}/${f#*:}" "${drv}" || r12=1
            done
        fi
    done
    (cd "${sar}" && ! "${CPPC}" --sarif w.cpp w.cpp >/dev/null 2>&1 && cmp -s w.cpp ../w.orig \
        && ! "${YANC}" --sarif w.cpp w.cpp >/dev/null 2>&1 && cmp -s w.cpp ../w.orig) || r12=1
    # a file that cannot be written or that is empty is an error, never "good to
    # go" nor a crash (#247); and the filter of GTKWave's complex numbers gives
    # back a word that is not one
    wr="${drv}/write"
    mkdir -p "${wr}"
    cp "${CMM_ROOT}/Tests/sw_test/golden.asm" "${wr}/w.asm"
    r13=0
    for f in w_inst.mif w_data.mif w.sv w_tb.sv trad_opcode.txt data_map.txt app_log.txt; do
        rm -rf "${wr:?}/${f}"
        mkdir "${wr}/${f}" # a folder where the file goes
        "${ASMCOMP}" "${wr}/w.asm" >"${wr}/out" 2>"${wr}/err"
        rc=$?
        [[ ${rc} -eq 1 ]] && grep -qF "${f}" "${wr}/err" && ! grep -q 'good to go' "${wr}/out" || r13=1
        rmdir "${wr}/${f}"
    done
    "${ASMCOMP}" "${wr}/w.asm" >/dev/null 2>&1 || r13=1
    : >"${wr}/w_inst.mif"
    "${BIN_DIR}/leancomp${EXE}" --no-measure "${wr}/w.sv" >"${wr}/out" 2>&1
    rc=$?
    [[ ${rc} -eq 1 ]] && grep -qF 'w_inst.mif has no instruction' "${wr}/out" || r13=1
    if gcc -O2 -Wall -Werror -o "${wr}/comp2gtkw${EXE}" "${ROOT}/Scripts/comp2gtkw.c" -lm; then
        ones=$(printf '%0300d' 0 | tr 0 1)
        [[ "$(printf '%s\n' "${ones}" xz 00010111 0000010000000011"01110000"11101000 | "${wr}/comp2gtkw${EXE}" | tr -d '\r' | tr '\n' ' ')" == "${ones} xz 00010111 0.000 -2.000i " ]] || r13=1
    else
        r13=1
    fi
    for t in "1 C+- to Verilog, .asm = golden" "2 -S then the .asm" "3 C++ .asm = cppcomp's" "4 errors stop it" "5 a folder with accents and spaces" "6 an .asm on its own" "7 an uncalled routine of an .asm" "8 --lean, the dedicated circuit in one file" "9 --single, the processor in one file" "10 --lean of a program with #PIPELN" "11 --vhdl, that file in VHDL" "12 --sarif, the errors and warnings as data" "13 a file it cannot write or read stops it"; do
        n="${t%% *}"
        eval "r=\$r${n}"
        if [[ "${r}" -eq 0 ]]; then
            echo "PASS (yanc:${t#* })"
            pass=$((pass + 1))
        else
            echo "FAIL (yanc:${t#* })"
            fail=$((fail + 1))
            failed_names+=("yanc${n}")
        fi
    done
    rm -rf "${drv}"
}

# ---- 4e. the API of yanc (#269) ----------------------------------------------
# The conformance cases of the laboratory's standard, and yanc's own tests: with
# the command that builds yanc, the deadline and the size of an output too.
check_api() {
    echo ""
    echo "==> the API of yanc"
    api_yanc="${YANC}"
    command -v cygpath >/dev/null 2>&1 && api_yanc="$(cygpath -m "${YANC}")"
    api_run() { # api_run <name> <command...>
        local name="$1" msg; shift
        if msg="$("$@" 2>&1)"; then
            echo "PASS (api: ${name})"
            pass=$((pass + 1))
        else
            echo "FAIL (api: ${name}):"
            printf '%s\n' "${msg}" | grep -v -e '^ok ' -e '^skip ' | tail -8
            fail=$((fail + 1))
            failed_names+=("api-${name}")
        fi
    }
    api_run conformance python3 "${ROOT}/tests/conformance/run_cases.py" --program yanc -- "${api_yanc}" serve --stdio
    # shellcheck disable=SC2046 # the lists of the Makefile are words on purpose
    api_run "own tests" python3 "${ROOT}/Scripts/check_api.py" "${api_yanc}" -- gcc -O1 $(mk_list YANC_SRC "${ROOT}/Compilers/Driver/") $(mk_list YANC_COMMON "${ROOT}/Compilers/common/")
}

# ---- the run -----------------------------------------------------------------
# What needs nothing but the tools goes first; the passes that read what the
# tests built wait for them. The API's own tests measure a deadline in
# seconds, so they run alone, at the end.
shopt -s globstar nullglob
SIM=0
[[ "${NO_SIM}" -eq 0 ]] && SIM=1
CMM=0
[[ "${CPP_ONLY}" -eq 0 ]] && CMM=1
CPP=0
[[ "${CMM_ONLY}" -eq 0 ]] && CPP=1
PY=0
command -v python3 >/dev/null 2>&1 && PY=1
on() {
    local x
    for x in "$@"; do [[ "${x}" -eq 1 ]] || return 1; done
} # on <flag...>: all of them

# the longest first, so that the run does not end waiting for one of them
on "${SIM}" && for i in 1 2 3 4 5 6; do job "vhdl-${i}" check_vhdl "${i}/6"; done
if on "${CMM}" "${SIM}"; then
    for t in tb_ula tb_keyps2 tb_adv7513text tb_vgatext tb_alu tb_nrm tb_dec_reset tb_ret_priority \
        tb_praca_restart tb_ckstep tb_toaqui_return tb_div_monitor tb_scl tb_fft_size; do
        job "${t}" check_tb "${t}"
    done
fi

job_tests=${job_n}
if on "${CMM}"; then
    for d in "${CMM_ROOT}"/Tests/*/; do
        d="${d%/}"
        t="${d##*/}"
        [[ -f "${d}/${t}.cmm" ]] && job "${t}" cmm_test "${d}/${t}.cmm"
    done
fi
if on "${CPP}"; then
    for d in "${CPP_ROOT}"/Tests/test*/; do
        d="${d%/}"
        job "${d##*/}" cpp_test "${d}/"
    done
fi
job_tests_end=${job_n}

on "${CMM}" "${SIM}" && job iss_diff check_iss_diff
on "${CMM}" "${SIM}" && job iss_diff-verilator check_iss_diff_vl
if on "${SIM}"; then
    job lean check_lean
    job lean_size check_lean_size
    job lean_linkb check_lean_linkb
    job single check_single
    job lean_fir check_lean_fir
    job vhdl_size check_vhdl_size
fi
job lean_area check_lean_area
on "${PY}" && command -v g++ >/dev/null 2>&1 && job fcond check_fcond
if on "${PY}"; then
    job tables check_tables
    job cmm_cov check_cmm_cov
    job constants check_constants
else
    echo "the checks in Python are skipped: no python3"
fi
on "${CMM}" && job cmm_unit check_cmm_unit
on "${CMM}" && job hdl_lint check_lint
on "${CMM}" "${PY}" && job fround_mean check_fround_mean
on "${CMM}" && job neg_cmm check_neg_cmm
on "${CPP}" && job neg_cpp check_neg_cpp
job yanc check_driver

job_need "${job_tests}" "${job_tests_end}"
if on "${CMM}"; then
    job LINKALL pass_linkall
    if on "${SIM}"; then
        job DTW pass_dtw
        job LINK pass_link
        job LINK3 pass_link3
        job LINKB pass_linkb
        job ITR pass_itr
        job FIFO pass_fifo
        job KEYPS2 pass_keyps2
        job VGATEXT pass_vgatext
        job ADV7513TEXT pass_adv7513text
        job reset pass_reset
    fi
fi
job iss_files check_iss_files
on "${CMM}" "${PY}" && job sim_clocks check_sim_clocks
on "${CMM}" "${PY}" && job sapho_all-blocks check_sapho_all
on "${CMM}" && job sapho_min check_sapho_min
job_wait

on "${CMM}" "${CPP}" "${PY}" && job api check_api
job_wait
printf '%s\n' "${job_secs[@]}" | sort -rn >"${JOB_DIR}/seconds.txt"
echo ""
echo "the longest: $(head -5 "${JOB_DIR}/seconds.txt" | awk '{printf "%s%s %d s", (NR > 1 ? ", " : ""), $2, $1}') (all of them in .smoke/jobs/seconds.txt)"

# ---- 5. summary ------------------------------------------------------------

echo ""
if [[ "${#retried_names[@]}" -gt 0 ]]; then
    echo "retried (simulation died, likely short of memory): $(printf '%s ' "${retried_names[@]}")"
fi
echo "===== ${pass} passed, ${fail} failed ====="
if [[ "${fail}" -ne 0 ]]; then
    echo "failed: $(printf '%s ' "${failed_names[@]}")"
    exit 1
fi

# write the new baseline if --update-size was requested
if [[ "${UPDATE_SIZE}" -eq 1 ]]; then
    {
        echo "# num_ins ratchet: each line is \"<prname> <count>\"."
        echo "# Captures the number of real instructions cmmcomp emits per example"
        echo "# (excludes labels, directives and macros). regress.sh fails any run where"
        echo "# a count grows or an example has no line. To update after a refactor that shrinks"
        echo "# things, run: Scripts/regress.sh --update-size"
        # bash's `set -u` raises "unbound variable" on ${assoc[$key]} even
        # when the key is in ${!assoc[@]} (seen on bash 5.2). Build the
        # output lines first, then sort, then print.
        if [[ "${#SIZE_CURRENT[@]}" -gt 0 ]]; then
            set +u
            lines=""
            for name in "${!SIZE_CURRENT[@]}"; do
                lines+=$(printf "%-10s %s" "${name}" "${SIZE_CURRENT[${name}]}")$'\n'
            done
            set -u
            printf "%s" "${lines}" | sort
        fi
    } >"${SIZE_BASELINE_FILE}"
    echo ""
    echo "===== size baseline rewritten (${SIZE_BASELINE_FILE}) ====="
fi
exit 0
