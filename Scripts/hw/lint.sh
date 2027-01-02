#!/bin/bash
# Lints SAPHO with Verilator (-Wall) on sapho_all, the program that builds
# every block it can (as written and with #PIPELN 7, every option), with the waivers of
# Scripts/hw/lint.vlt, each of which
# says why the warning is meant (GitHub issue #35). Exit status 1 on any
# warning left, 2 when Verilator or the tools are missing.
#
# Usage: bash Scripts/hw/lint.sh          (bin/yanc built, verilator on PATH)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 2
VL=$(command -v verilator_bin || command -v verilator_bin.exe || command -v verilator)
[[ -n "${VL}" ]] || {
    echo "lint: verilator not found"; exit 2
}
# verilator_bin finds its own include files through VERILATOR_ROOT, which a
# Windows build does not always know (MSYS2 UCRT64: <prefix>/share/verilator)
if [[ -z "${VERILATOR_ROOT}" ]]; then
    vr="$(dirname "${VL}")/../share/verilator"
    [[ -d "${vr}" ]] && VERILATOR_ROOT=$(cd "${vr}" && { pwd -W 2>/dev/null || pwd; }) && export VERILATOR_ROOT
fi
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# twice: as written (#PIPELN 0) and with #PIPELN 7, whose generate branches (the
# short jump test, the two-cycle multiplier and normaliser, #237, #240)
# #PIPELN 0 does not build
mkdir -p "${TMP}/p2"
cp Compilers/CMMComp/Tests/sapho_all/* "${TMP}/p2/" 2>/dev/null
{
    echo "#PIPELN 7"
    cat Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm
} >"${TMP}/p2/sapho_all.cmm"
# and five more times with fewer bursts (#242, #260, #262), so that each
# branch of the bursts' block is built, and each of the links' logic for one
# link of a kind (sapho_all has the four bursts and a link of each kind): the
# same program without the lines a pattern picks; linted only, never simulated
less_copy() { # less_copy <folder> <lines to take out>
    mkdir -p "${TMP}/$1"
    cp Compilers/CMMComp/Tests/sapho_all/* "${TMP}/$1/" 2>/dev/null
    grep -vE "$2" Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm >"${TMP}/$1/sapho_all.cmm"
}
L0='(toma|cade)_sync\(0, ia\);'
L1='^ *((toma|cade)\(1, |if \(cade\(1\))'
less_copy p3 "${L0}|${L1}|^ *in\(0, ia\);"                     # BOT alone
less_copy p4 "${L0}|${L1}|^ *out\(1, ia\);"                    # BIN alone
less_copy p5 "${L0}|${L1}"                                     # the two port bursts
less_copy p6 "${L1}"                                           # the four, one link, on my clock
less_copy p7 "${L0}"                                           # the four, one link, synchronized
sed -i -E 's/\b(toma|cade)\(1/\1(0/' "${TMP}/p7/sapho_all.cmm" # as link 0: no unused link 0 beside it
# and with the counted step (#CKSTEP, #270), whose modules nothing else builds
mkdir -p "${TMP}/p8"
cp Compilers/CMMComp/Tests/sapho_all/* "${TMP}/p8/" 2>/dev/null
{
    echo "#CKSTEP 5"
    cat Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm
} >"${TMP}/p8/sapho_all.cmm"
H=SAPHO
rc=0
for src in Compilers/CMMComp/Tests/sapho_all/sapho_all.cmm "${TMP}/p2/sapho_all.cmm" "${TMP}/p3/sapho_all.cmm" \
    "${TMP}/p4/sapho_all.cmm" "${TMP}/p5/sapho_all.cmm" "${TMP}/p6/sapho_all.cmm" "${TMP}/p7/sapho_all.cmm" "${TMP}/p8/sapho_all.cmm"; do
    out="${TMP}/out_$(basename "$(dirname "${src}")")"
    top=$(basename "${src}" .cmm)
    if ! bin/yanc -o "${out}" "${src}" >"${TMP}/yanc.log" 2>&1; then
        echo "lint: ${top} does not build (${src})"
        cat "${TMP}/yanc.log"; exit 2
    fi
    if ! "${VL}" --lint-only -Wall --top-module "${top}" Scripts/hw/lint.vlt \
        "${out}/${top}.sv" "${H}"/processor.sv "${H}"/core.sv "${H}"/ula.sv \
        "${H}"/addr_dec.sv "${H}"/instr_dec.sv >"${TMP}/lint.log" 2>&1; then
        grep -E "^%(Warning|Error)" "${TMP}/lint.log"
        rc=1
    fi
done
# A register of the core without the step's enable would move N times a step
# and break the timing constraint asmcomp writes: outside the step_* modules,
# every clocked block starts with it, on its line or on the next one
if ! awk '
    /^module /    { step = ($2 ~ /^step_/) }
    wait          { wait = 0; if ($0 !~ /^ *if \(ce\)/) { print where; bad = 1 } }
    /posedge clk/ && !step {
        n++
        where = FILENAME ":" FNR ": " $0
        if ($0 ~ /@\(posedge clk\)$/) wait = 1
        else if ($0 !~ /@\(posedge clk\) if \(ce\)/) { print where; bad = 1 }
    }
    END           { if (!n) print "no clocked block found"; exit bad || !n }' \
    "${H}"/core.sv "${H}"/ula.sv "${H}"/instr_dec.sv "${H}"/processor.sv; then
    echo "lint: the clocked blocks above do not take the step's enable, ce (#CKSTEP)"
    rc=1
fi
[[ ${rc} -eq 0 ]] && echo "lint: SAPHO is clean (sapho_all at #PIPELN 0 and 7, at #CKSTEP 5, with each port burst, both, and the four with one link of each kind; Verilator -Wall, Scripts/hw/lint.vlt)"
exit "${rc}"
