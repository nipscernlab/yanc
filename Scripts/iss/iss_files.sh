#!/bin/bash
# Every test program on the instruction-set simulator with its own files
# (GitHub issue #226).
#
# Scripts/iss/sapho_iss.c with -d runs a program as its generated testbench
# does: the input ports read input_N.txt, the CAD links cade_k.txt, and the
# outputs go to output_N.txt and toma_k.txt. Here each test the regression
# built runs that way, and what it writes must be what the simulation wrote:
#   - a C± test with a golden_sim/ folder (Compilers/CMMComp/Tests/<t>/):
#     every output_N.txt of golden_sim/, and no other. A test of
#     Tests/sim_clocks.txt, which the regression simulates for two turns of
#     its loop, runs here for its golden's 100,000 clocks;
#   - a C++ test (Compilers/CPPComp/Tests/testN/): output_0.txt against
#     golden.txt, and toma_k.txt against golden_toma_k.txt when there is one.
#     A test with testN.in runs under the Verilator harness, which feeds
#     testN.in to port 0 and stops after the outputs golden.txt has: here
#     testN.in is the run's input_0.txt, the run lasts testN.clocks cycles
#     (200,000,000 without one) or until the halt, and the first lines of
#     output_0.txt must be golden.txt.
# Left out: the projects of several processors (DTW, LINK), whose goldens
# come from a top of their own, and ResetCheck, whose golden comes from a
# testbench that pulses the reset (regress.sh's directed reset pass), which
# the ISS does not model. No simulator is needed, so this runs under --no-sim too.
#
# Usage: bash Scripts/iss/iss_files.sh [-c work_cmm] [-p work_cpp] [-q]
#   -c   the CMM phase's work folder (default .smoke/work); "-" skips C±
#   -p   the CPP phase's work folder (default .smoke/work_cpp); "-" skips C++
#   -q   print only the failures and the summary
# Needs gcc. Exit status 1 on any difference.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1

WC="${ROOT}/.smoke/work"
WP="${ROOT}/.smoke/work_cpp"
QUIET=0
while getopts "c:p:q" o; do
    case ${o} in
        c) WC=${OPTARG} ;; p) WP=${OPTARG} ;; q) QUIET=1 ;;
        *)
            sed -n '2,31p' "$0"; exit 2
            ;;
    esac
done

TMP="${ROOT}/.smoke/iss_files"
rm -rf "${TMP}"
mkdir -p "${TMP}"
ISS="${TMP}/sapho_iss"
if ! gcc -O2 -Wall -Werror -o "${ISS}" Scripts/iss/sapho_iss.c -lm 2>"${TMP}/gcc.log"; then
    echo "iss_files: sapho_iss.c does not build"
    cat "${TMP}/gcc.log"; exit 1
fi

pass=0
fail=0
failed=()
# same <golden> <got> [lines]: the same lines, the CRs aside (a golden of a
# Windows clone may keep them); with lines, only that many of <got>
same() {
    if [[ -n "$3" ]]; then
        cmp -s <(tr -d '\r' <"$1") <(tr -d '\r' <"$2" 2>/dev/null | head -n "$3")
    else cmp -s <(tr -d '\r' <"$1") <(tr -d '\r' <"$2" 2>/dev/null); fi
}
verdict() { # verdict <test> <why, empty when it passed> <the ISS's stderr>
    if [[ -z "$2" ]]; then
        pass=$((pass + 1))
        [[ ${QUIET} -eq 1 ]] || echo "PASS ($1)"
    else
        fail=$((fail + 1))
        failed+=("$1")
        echo "FAIL ($1):$2"
        grep -v '^cycles ' "$3" | head -3 | sed 's/^/    /'
    fi
}

if [[ "${WC}" != "-" ]]; then
    for d in Compilers/CMMComp/Tests/*/; do
        t=$(basename "${d}")
        [[ -d "${d}/golden_sim" ]] || continue
        [[ -f "${d}/${t}.cmm" ]] || continue # DTW, LINK: several processors, a top of their own
        [[ "${t}" == ResetCheck ]] && continue
        w="${WC}/${t}/${t}"
        if [[ ! -s "${w}/${t}.sv" ]]; then
            verdict "${t}" " not built in ${WC}" /dev/null; continue
        fi
        o="${TMP}/cmm/${t}"
        mkdir -p "${o}"
        n=()
        grep -q "^${t} " Compilers/CMMComp/Tests/sim_clocks.txt && n=(-n 99998) # the golden's 100,000 clocks
        "${ISS}" "${w}/${t}.sv" "${w}/${t}_inst.mif" "${w}/${t}_data.mif" -d "${d}" -o "${o}" -q "${n[@]}" 2>"${o}/err"
        st=$?
        why=""
        [[ ${st} -ne 0 ]] && why=" the ISS stopped (status ${st})"
        for g in "${d}"/golden_sim/output_*.txt; do
            b=$(basename "${g}")
            same "${g}" "${o}/${b}" || why="${why} ${b} differs"
        done
        for f in "${o}"/output_*.txt; do
            [[ -e "${f}" ]] && [[ ! -e "${d}/golden_sim/$(basename "${f}")" ]] && why="${why} $(basename "${f}") is not in golden_sim"
        done
        verdict "${t}" "${why}" "${o}/err"
    done
fi

if [[ "${WP}" != "-" ]]; then
    for d in Compilers/CPPComp/Tests/test*/; do
        t=$(basename "${d}")
        [[ -f "${d}/golden.txt" ]] || continue
        w="${WP}/${t}/${t}"
        if [[ ! -s "${w}/${t}.sv" ]]; then
            verdict "${t}" " not built in ${WP}" /dev/null; continue
        fi
        o="${TMP}/cpp/${t}"
        mkdir -p "${o}"
        din="${d}"
        n=()
        lines=""
        if [[ -f "${d}/${t}.in" ]]; then
            din="${o}/in"
            mkdir -p "${din}"
            cp "${d}/${t}.in" "${din}/input_0.txt"
            c=200000000
            [[ -f "${d}/${t}.clocks" ]] && c=$(tr -d '[:space:]' <"${d}/${t}.clocks")
            n=(-n "${c}")
            lines=$(grep -c '' "${d}/golden.txt")
        fi
        "${ISS}" "${w}/${t}.sv" "${w}/${t}_inst.mif" "${w}/${t}_data.mif" -d "${din}" -o "${o}" -q "${n[@]}" 2>"${o}/err"
        st=$?
        why=""
        [[ ${st} -ne 0 ]] && why=" the ISS stopped (status ${st})"
        same "${d}/golden.txt" "${o}/output_0.txt" ${lines:+"${lines}"} || why="${why} output_0.txt differs from golden.txt"
        for g in "${d}"/golden_toma_*.txt; do
            [[ -e "${g}" ]] || continue
            b=$(basename "${g}")
            b=${b#golden_}
            same "${g}" "${o}/${b}" || why="${why} ${b} differs"
        done
        verdict "${t}" "${why}" "${o}/err"
    done
fi

if [[ ${fail} -eq 0 ]]; then
    rm -rf "${TMP}"
    echo "iss_files: ${pass} programs, the same outputs as the simulation"
    exit 0
fi
echo "iss_files: ${fail} of $((pass + fail)) programs differ: ${failed[*]} (their runs are in .smoke/iss_files/)"
exit 1
