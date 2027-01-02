#!/bin/bash
# The VHDL vhdlcomp writes against the Verilog it was written from (#275).
#
# Usage:  bash Scripts/vhdl/vhdl_all.sh [-q] [-z] [-c cycles] [-p directives] [-k i/n] [test ...]
#
# Each test named (a folder of Compilers/CMMComp/Tests or
# Compilers/CPPComp/Tests; with none, every one) is built with
# `yanc --single` and leancomp in .smoke/vhdl_all/<test>, and each of its two
# files, <test>_single.sv and <test>_lean.sv, goes through vhdlcomp. Then:
#
#   1. GHDL compiles the VHDL, as VHDL-93 and as VHDL-2008;
#   2. GHDL synthesizes it back to Verilog, and that circuit and the one
#      vhdlcomp read run under Icarus with the testbench leancomp wrote, on
#      the test's own files, for the same number of clocks: every output file
#      must be the same, so every value and the clock it comes at agree;
#   3. a program with no input and no link also runs as VHDL, in GHDL itself,
#      for 2000 clocks at most (it is slow), and writes the same values.
#
# GHDL writes a memory with several writes as gates, and a large circuit then
# comes back as hundreds of megabytes. When step 2 takes more than LIMIT
# seconds (default 300) step 3 alone decides, and the line says "ghdl only"; a
# program step 3 cannot run fails.
#
# Before the programs, edge5.v: a memory keeps its number of words, and an
# address past its end does not stop a simulation; and sv1.sv, what
# SystemVerilog adds (#290): the VHDL gives the values Icarus gives, and a few
# lines vhdlcomp must refuse are refused. And in every file no
# variable has its first value in its declaration: Quartus (Lite 23.1) makes
# latches of one that an if then changes, which GHDL does not show.
#
# What the Verilog itself computes is checked against the instruction-set
# simulator by Scripts/lean/lean_all.sh.
#
#   -q   print only the failures and the summary
#   -z   the dedicated circuit is the smallest one (yanc --lean=size)
#   -c   clocks to run (default 10000)
#   -p   lines put at the start of the program, as '#CKSTEP 5'
#   -k   part i of n: the tests i, i+n, i+2n ... of the list; edge5.v and sv1.sv
#        go with part 1. The regression runs the parts side by side
#
# The tools come from BIN (default: bin/). JOBS tests run at once (default 4).
# With -z the folder is .smoke/vhdl_all--size, and with -k its name ends in the
# part, so that they may run side by side.
# Exit status 1 on any failure, 2 without ghdl or iverilog.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
QUIET=0
SIZE=
PRE=
CYC=10000
SIM=2000
PART=1
PARTS=1
while :; do
    case "$1" in
        -q)
            QUIET=1; shift
            ;;
        -z)
            SIZE=--size; shift
            ;;
        -c)
            CYC=$2; shift 2
            ;;
        -p)
            PRE=$2; shift 2
            ;;
        -k)
            PART=${2%/*}
            PARTS=${2#*/}; shift 2
            ;;
        *) break ;;
    esac
done
[[ "${CYC}" -lt ${SIM} ]] && SIM=${CYC}
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
BIN=$(cd "${BIN:-${ROOT}/bin}" && pwd)
JOBS=${JOBS:-4}
LIMIT=${LIMIT:-300}
for x in ghdl iverilog; do command -v "${x}" >/dev/null || {
    echo "vhdl_all: no ${x}"; exit 2
}; done
[[ -x "${BIN}/vhdlcomp${EXE}" ]] || {
    echo "vhdl_all: no ${BIN}/vhdlcomp${EXE} (run make, or set BIN)"; exit 1
}
OUT="${ROOT}/.smoke/vhdl_all${SIZE}"
[[ "${PARTS}" -eq 1 ]] || OUT="${OUT}-${PART}"
rm -rf "${OUT}"
mkdir -p "${OUT}"

# first_of <path>...: the first that exists
first_of() {
    local f
    for f in "$@"; do [[ -e "${f}" ]] && {
        printf '%s\n' "${f}"; return
    }; done
}

# the pins of the module, "name width" a line, from its port list
pins() { awk -v m="$2" '$1=="module" && $2==m {on=1; next} on && /^(input|output)/ {
             d=$1; w=1; l=$0; sub(/^(input|output) */, "", l); sub(/^signed */, "", l)
             if (match(l, /^\[[0-9]+:0\]/)) { w=substr(l, 2, RLENGTH-4)+1; l=substr(l, RLENGTH+1) }
             gsub(/[ ;)]/, "", l); n=split(l, a, ","); for (i=1; i<=n; i++) if (a[i]!="") print d, a[i], w }
             on && /\);/ {exit}' "$1"; }

# a memory whose number of words is no power of two, addressed past its end
edge() {
    local d="${OUT}/edge5"
    mkdir -p "${d}"
    cp Scripts/vhdl/edge5.v Scripts/vhdl/edge5_tb.vhd "${d}/"
    cd "${d}" || return 1
    "${BIN}/vhdlcomp${EXE}" edge5.v >log 2>&1 || {
        echo "vhdlcomp: $(tail -1 log)"; return 1
    }
    grep -q 'array (0 to 4)' edge5.vhd || {
        echo "the memory does not have 5 words"; return 1
    }
    { ghdl -a --std=93 edge5.vhd edge5_tb.vhd && ghdl -e --std=93 -o "edge5_tb${EXE}" edge5_tb && "./edge5_tb${EXE}" --ieee-asserts=disable-at-0; } >log 2>&1 \
        || {
            grep -m1 -E 'error|failure' log; return 1
        }
}

# a module that vhdlcomp must refuse: <what the message says> <the module's lines>
refuses() {
    printf 'module m (input logic clk, a, input logic [1:0] s, output logic [1:0] q);\n%s\nendmodule\n' "$2" >m.sv
    ! "${BIN}/vhdlcomp${EXE}" m.sv >log 2>&1 && grep -qF "line 2: vhdlcomp does not translate this: $1" log && [[ ! -e m.vhd ]] \
        || {
            echo "vhdlcomp does not refuse, or not for its reason: $2"; return 1
        }
}

# the SystemVerilog vhdlcomp takes, and what in it would be a latch or a guess
sv() {
    local d="${OUT}/sv1" s
    mkdir -p "${d}"
    cp Scripts/vhdl/sv1.sv Scripts/vhdl/sv1_tb.v Scripts/vhdl/sv1_tb.vhd "${d}/"
    cd "${d}" || return 1
    "${BIN}/vhdlcomp${EXE}" sv1.sv >log 2>&1 || {
        echo "vhdlcomp: $(tail -1 log)"; return 1
    }
    iverilog -g2012 -s sv1_tb -o sv1.vvp sv1_tb.v sv1.sv >log 2>&1 && vvp -n sv1.vvp | grep '^[01x]*$' | tr -d '\r' >sv1.txt
    for s in 93 08; do
        mkdir -p "${s}"
        rm -f sv1_vhdl.txt
        { ghdl -a --std="${s}" --workdir="${s}" sv1.vhd sv1_tb.vhd && ghdl -e --std="${s}" --workdir="${s}" -o "sv1_tb${EXE}" sv1_tb && "./sv1_tb${EXE}" --ieee-asserts=disable-at-0; } >log 2>&1 \
            || {
                echo "GHDL, VHDL-${s}: $(grep -m1 error log)"; return 1
            }
        if [[ "$(wc -l <sv1.txt)" -ne 3000 ]] || ! cmp -s sv1.txt <(tr -d '\r' <sv1_vhdl.txt); then
            echo "VHDL-${s} gives other values"; return 1
        fi
    done
    ghdl --synth --std=93 --workdir=93 sv1 >/dev/null 2>log || {
        echo "GHDL does not synthesize it: $(grep -m1 error log)"; return 1
    }
    s="an always_comb that can leave q with no value"
    refuses "${s}" 'always_comb if (a) q = s;' || return 1
    refuses "${s}" 'always_comb begin q[0] = a; if (a) q[1] = s[1]; end' || return 1
    refuses "${s}" "always_comb case (s) 2'd0: q = s; 2'd1, 2'd1: q = '0; 2'd2: q = '1; endcase" || return 1
    refuses "always_latch" 'always_latch if (a) q = s;' || return 1
    refuses "<= in a combinational block" 'always_comb q <= s;' || return 1
    refuses "import" 'import p::*;' || return 1
}

# one file: <folder> <module>
check() {
    local d=$1 m=$2 p s rc back=1
    cd "${d}" || return 1
    "${BIN}/vhdlcomp${EXE}" "${m}.sv" >"${m}.log" 2>&1 || {
        echo "vhdlcomp: $(tail -1 "${m}.log")"; return 1
    }
    ! grep -nE '^ *variable .*:=' "${m}.vhd" >"${m}.log" || {
        echo "a variable with its first value in its declaration, line $(head -1 "${m}.log")"; return 1
    }
    mkdir -p "${m}.93" "${m}.08" "${m}.a" "${m}.b"
    for s in 08 93; do
        ghdl -a --std="${s}" --workdir="${m}.${s}" "${m}.vhd" >"${m}.log" 2>&1 || {
            echo "GHDL, VHDL-${s}: $(grep -m1 error "${m}.log")"; return 1
        }
    done
    # (GHDL names wires of its own n<k> in that Verilog, as leancomp does)
    sed -E 's/\bn([0-9]+)\b/node\1/g' "${m}.vhd" >"${m}.syn.vhd"
    mkdir -p "${m}.syn"
    ghdl -a --std=93 --workdir="${m}.syn" "${m}.syn.vhd" >"${m}.log" 2>&1
    timeout "${LIMIT}" ghdl --synth --std=93 --workdir="${m}.syn" --out=verilog "${m}" >"${m}.all" 2>"${m}.log"
    rc=$?
    if [[ ${rc} -eq 124 ]]; then
        back=0
        : >"${m}.back"
    elif [[ ${rc} -ne 0 ]]; then
        echo "GHDL does not synthesize it: $(grep -m1 error "${m}.log")"; return 1
    else
        # (a memory's first contents are one constant, too long a line for Icarus)
        awk 'length($0) > 8000 && match($0, /[0-9]+\047b[01]+/) {
                 h=substr($0, 1, RSTART-1); c=substr($0, RSTART, RLENGTH); t=substr($0, RSTART+RLENGTH); sub(/^[0-9]+\047b/, "", c)
                 printf "%s{", h; for (i=1; i<=length(c); i+=1024) { x=substr(c, i, 1024); printf "%s%d\047b%s", (i>1 ? ",\n" : ""), length(x), x }
                 print "}" t; next } {print}' "${m}.all" >"${m}.back"
    fi
    rm -f "${m}.all"
    pins "${m}.sv" "${m}" >"${m}.pins"
    # the module the testbench names, around the one that came back
    {
        sed "s/^module ${m}\$/module ${m}_vhdl/" "${m}.back"
        echo "module ${m} ("
        awk '{ printf "%s%s [%d:0] %s", (NR>1 ? ",\n" : ""), $1, $3-1, $2 }' "${m}.pins"
        echo ");"
        echo "${m}_vhdl u ("
        awk '{ printf "%s.%s(%s)", (NR>1 ? ", " : ""), $2, $2 }' "${m}.pins"
        echo "); endmodule"
    } >"${m}.back.v"
    for s in a b; do
        [[ ${s} == b ]] && [[ ${back} -eq 0 ]] && break
        cp input_*.txt cade_*.txt "${m}.${s}/" 2>/dev/null
        p="${m}.sv"
        cp "${m}_tb.sv" "${m}.${s}/tb.v"
        [[ ${s} == b ]] && {
            p="${m}.back.v"
            sed -i 's/\bdut\./dut.u./g' "${m}.${s}/tb.v"
        }
        (
            iverilog -g2012 -s "${m}_tb" -o "${m}.${s}/x.vvp" "${m}.${s}/tb.v" "${p}" >"${m}.log" 2>&1 || exit 1
            cd "${m}.${s}" || exit 1
            timeout "${LIMIT}" vvp -n x.vvp +cycles="${CYC}" >all.txt 2>&1 || exit $?
            grep '^lean:' all.txt >run.txt
        )
        rc=$?
        if [[ ${rc} -eq 124 ]] && [[ ${s} == b ]]; then
            back=0
        elif [[ ${rc} -ne 0 ]]; then
            echo "Icarus: $(head -1 "${m}.log")"; return 1
        fi
    done
    for p in "${m}.a"/output_*.txt "${m}.a"/toma_*.txt "${m}.a/run.txt"; do
        [[ ${back} -eq 1 ]] && [[ -f "${p}" ]] || continue
        cmp -s "${p}" "${m}.b/${p##*/}" || {
            echo "${p##*/} differs (line $(cmp "${p}" "${m}.b/${p##*/}" 2>&1 | sed 's/.*line //'))"; return 1
        }
    done
    n=$(cat "${m}.a"/output_*.txt "${m}.a"/toma_*.txt 2>/dev/null | wc -l)
    if grep -qvE '^(input (clk|rst) |output )' "${m}.pins" || ! grep -q '^output out_en ' "${m}.pins"; then
        [[ ${back} -eq 1 ]] || {
            echo "GHDL's Verilog of it takes more than ${LIMIT} s, and it has inputs or links"; return 1
        }
        echo "ok ${n}"; return 0
    fi
    # in GHDL itself: one file a port, the value at each clock the port is written
    local wo wd
    wo=$(awk '$2=="out_en" {print $3}' "${m}.pins")
    wd=$(awk '$2=="out_sig" {print $3}' "${m}.pins")
    {
        echo "library ieee; use ieee.std_logic_1164.all; use ieee.numeric_std.all; use std.textio.all;"
        echo "entity ${m}_vtb is end entity; architecture sim of ${m}_vtb is"
        echo "  signal clk : std_logic := '0'; signal rst : std_logic := '1'; signal d : std_logic_vector($((wd - 1)) downto 0); signal e : std_logic_vector($((wo - 1)) downto 0); signal stop : boolean := false;"
        echo "begin clk <= not clk after 5 ns when not stop else '0'; rst <= '0' after 10 ns;"
        echo "  u : entity work.${m} port map (clk => clk, rst => rst, out_sig => d, out_en => $([[ ${wo} == 1 ]] && echo 'e(0)' || echo e)$(awk '$1=="output" && $2!="out_sig" && $2!="out_en" { printf ", %s => open", $2 }' "${m}.pins"));"
        for ((i = 0; i < wo; i++)); do
            echo "  process (clk) file f : text open write_mode is \"${m}.a/vhdl_${i}.txt\"; variable l : line; begin if rising_edge(clk) and e(${i}) = '1' then write(l, to_integer(signed(d))); writeline(f, l); end if; end process;"
        done
        echo "  process (clk) variable n : natural := 0; begin if rising_edge(clk) then n := n + 1; if n > ${SIM} then stop <= true; end if; end if; end process; end architecture;"
    } >"${m}.vtb.vhd"
    { ghdl -a --std=93 --workdir="${m}.93" "${m}.vtb.vhd" && ghdl -e --std=93 --workdir="${m}.93" -o "${m}.vtb${EXE}" "${m}_vtb" && "./${m}.vtb${EXE}" --ieee-asserts=disable-at-0; } >"${m}.log" 2>&1 \
        || {
            echo "GHDL's simulation: $(grep -m1 error "${m}.log")"; return 1
        }
    mkdir -p "${m}.c"
    (cd "${m}.c" && vvp -n "../${m}.a/x.vvp" +cycles="${SIM}" >run.txt 2>&1)
    for ((i = 0; i < wo; i++)); do
        cmp -s <(tr -d '\r' <"${m}.c/output_${i}.txt") <(tr -d '\r' <"${m}.a/vhdl_${i}.txt") || {
            echo "GHDL's simulation: port ${i} differs"; return 1
        }
    done
    if [[ ${back} -eq 1 ]]; then echo "ok ${n} ghdl"; else echo "ok ${n} ghdl only"; fi
}

one() {
    local t=$1 d src w r k res=""
    d=$(first_of "Compilers/CMMComp/Tests/${t}/" "Compilers/CPPComp/Tests/${t}/")
    src=$(first_of "${d}${t}.cmm" "${d}${t}.cpp")
    [[ -n "${src}" ]] || {
        echo "FAIL (vhdl:${t}): no such test"; return
    }
    w="${OUT}/${t}"
    mkdir -p "${w}"
    cp "${d}"* "${w}/" 2>/dev/null
    [[ -z "${PRE}" ]] || {
        printf '%s\n' "${PRE}"
        cat "${src}"
    } >"${w}/$(basename "${src}")"
    "${BIN}/yanc${EXE}" --single "${w}/$(basename "${src}")" >"${w}/yanc.log" 2>&1 || {
        echo "FAIL (vhdl:${t}): yanc did not build it"; return
    }
    "${BIN}/leancomp${EXE}" ${SIZE:+"${SIZE}"} --no-measure "${w}/${t}.sv" >"${w}/lean.log" 2>&1 || rm -f "${w}/${t}_lean.sv"
    for k in single lean; do
        [[ -f "${w}/${t}_${k}.sv" ]] || {
            res="${res}, no dedicated circuit"; continue
        }
        r=$(check "${w}" "${t}_${k}")
        case "${r}" in ok*) res="${res}, ${k}:${r#ok}" ;; *)
            echo "FAIL (vhdl:${t}): ${k}: ${r}"; return
            ;;
        esac
    done
    echo "PASS (vhdl:${t})${res/,/:}"
    rm -rf "${w}"
}

if [[ $# -eq 0 ]]; then
    # shellcheck disable=SC2046 # the words are the arguments
    set -- $(for d in Compilers/CMMComp/Tests/*/ Compilers/CPPComp/Tests/*/; do
        t=$(basename "${d}")
        [[ -f "${d}${t}.cmm" ]] || [[ -f "${d}${t}.cpp" ]] && echo "${t}"
    done)
fi
if [[ "${PARTS}" -gt 1 ]]; then
    all=("$@")
    set --
    for ((i = PART - 1; i < ${#all[@]}; i += PARTS)); do set -- "$@" "${all[i]}"; done
    [[ $# -gt 0 ]] || {
        echo "vhdl_all: part ${PART} of ${PARTS} has no test"; exit 1
    }
fi
if [[ "${PART}" -eq 1 ]]; then
    r=$(edge) || {
        echo "FAIL (vhdl:edge5): ${r} (its run is in ${OUT#"${ROOT}/"}/edge5/)"; exit 1
    }
    rm -rf "${OUT}/edge5"
    r=$(sv) || {
        echo "FAIL (vhdl:sv1): ${r} (its run is in ${OUT#"${ROOT}/"}/sv1/)"; exit 1
    }
    rm -rf "${OUT}/sv1"
fi
for t in "$@"; do
    while [[ "$(jobs -rp | wc -l)" -ge "${JOBS}" ]]; do wait -n; done
    one "${t}" >>"${OUT}/result.txt" &
done
wait
if [[ ${QUIET} -eq 1 ]]; then grep '^FAIL' "${OUT}/result.txt"; else sort "${OUT}/result.txt"; fi
pass=$(grep -c '^PASS' "${OUT}/result.txt")
fail=$(grep -c '^FAIL' "${OUT}/result.txt")
sim=$(grep -c 'ghdl' "${OUT}/result.txt")
only=$(grep -c 'ghdl only' "${OUT}/result.txt")
[[ ${only} -eq 0 ]] && only= || only=" (${only} by it alone, for the dedicated circuit or the processor)"
# (a program that writes nothing in that time, as one waiting on a link, is run and not compared)
none=$(grep -cE 'single: 0( |,|$)' "${OUT}/result.txt")
[[ ${none} -eq 0 ]] && none= || none="; ${none} wrote nothing to compare"
if [[ ${fail} -eq 0 ]] && [[ ${pass} -eq $# ]]; then
    rm -rf "${OUT}"
    echo "vhdl_all: ${pass} programs give the same outputs in VHDL, ${sim} of them also simulated by GHDL${only}${none}"
    exit 0
fi
echo "vhdl_all: ${fail} of $# programs differ (their runs are in ${OUT#"${ROOT}/"}/)"
exit 1
