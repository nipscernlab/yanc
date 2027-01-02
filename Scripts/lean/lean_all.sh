#!/bin/bash
# The dedicated circuit of the test programs against their processors (#266).
#
# Usage:  bash Scripts/lean/lean_all.sh [-q] [-s] [-z] [test ...]
#
# Each test named (a folder of Compilers/CMMComp/Tests or
# Compilers/CPPComp/Tests with <test>.cmm or <test>.cpp; with none, every
# one) is built with yanc in .smoke/lean_all/<test> (lean_all--single, lean_all--size
# with -s, -z) and goes through
# Scripts/lean/lean_check.sh: the circuit leancomp writes and the
# instruction-set simulator, on the test's own input files, must put the
# same values on each output port. A program leancomp does not cover is
# counted apart, not a failure.
#
#   -q   print only the failures and the summary
#   -s   check <test>_single.sv, the processor in one file (yanc --single), in
#        place of the dedicated circuit
#   -z   check the smallest circuit (yanc --lean=size)
#
# The tools come from BIN (default: bin/, what `make` builds); the
# simulator is built here. JOBS tests run at once (default 4), and each of the
# three forms has its own folder, so they may run side by side. The whole suite takes about 20 minutes on the lab
# machine, a dozen tests about one: Scripts/regress.sh runs the list in
# Scripts/lean/regress_list.txt, and the whole suite is for a change to
# leancomp or to what asmcomp writes for it. Exit status 1 on any failure.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
QUIET=0
SINGLE=
while [[ "$1" == "-q" ]] || [[ "$1" == "-s" ]] || [[ "$1" == "-z" ]]; do
    [[ "$1" == "-q" ]] && QUIET=1
    [[ "$1" == "-s" ]] && SINGLE=--single
    [[ "$1" == "-z" ]] && SINGLE=--size
    shift
done
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
BIN=${BIN:-${ROOT}/bin}
JOBS=${JOBS:-4}
OUT="${ROOT}/.smoke/lean_all${SINGLE}"
rm -rf "${OUT}"
mkdir -p "${OUT}/bin"
if ! gcc -O2 -Wall -Werror -o "${OUT}/bin/sapho_iss${EXE}" Scripts/iss/sapho_iss.c -lm 2>"${OUT}/gcc.log"; then
    echo "lean_all: sapho_iss.c does not build"
    cat "${OUT}/gcc.log"; exit 1
fi
[[ -x "${BIN}/leancomp${EXE}" ]] || {
    echo "lean_all: no ${BIN}/leancomp${EXE} (run make, or set BIN)"; exit 1
}

if [[ $# -eq 0 ]]; then
    # shellcheck disable=SC2046 # the words are the arguments
    set -- $(for d in Compilers/CMMComp/Tests/*/ Compilers/CPPComp/Tests/*/; do
        t=$(basename "${d}")
        [[ -f "${d}${t}.cmm" ]] || [[ -f "${d}${t}.cpp" ]] && echo "${t}"
    done)
fi

# first_of <path>...: the first that exists
first_of() {
    local f
    for f in "$@"; do [[ -e "${f}" ]] && {
        printf '%s\n' "${f}"; return
    }; done
}

one() { # one <test>: its line, PASS, SKIP or FAIL
    local t="$1" d src w r
    d=$(first_of "Compilers/CMMComp/Tests/${t}/" "Compilers/CPPComp/Tests/${t}/")
    src=$(first_of "${d}${t}.cmm" "${d}${t}.cpp")
    [[ -n "${src}" ]] || {
        echo "FAIL (lean:${t}): no such test"; return
    }
    w="${OUT}/${t}"
    mkdir -p "${w}"
    cp "${d}"* "${w}/" 2>/dev/null
    "${BIN}/yanc${EXE}" "${w}/$(basename "${src}")" >"${w}/yanc.log" 2>&1 || {
        echo "FAIL (lean:${t}): yanc did not build it"; return
    }
    r=$(LEANCOMP="${BIN}/leancomp${EXE}" ISS="${OUT}/bin/sapho_iss${EXE}" bash Scripts/lean/lean_check.sh "${w}/${t}.sv" ${SINGLE:+"${SINGLE}"} 2>&1 | tail -1)
    case "${r}" in
        PASS* | SKIP*)
            echo "${r}"
            rm -rf "${w}"
            ;;
        *) echo "FAIL (lean:${t}): ${r#FAIL *: }" ;;
    esac
}
for t in "$@"; do
    while [[ "$(jobs -rp | wc -l)" -ge "${JOBS}" ]]; do wait -n; done
    one "${t}" >"${OUT}/${t}.line" &
done
wait

# the lines in the tests' order; a test that left none is a failure
pass=0
skip=0
fail=0
failed=()
for t in "$@"; do
    r=$(cat "${OUT}/${t}.line")
    case "${r}" in
        PASS*)
            pass=$((pass + 1))
            [[ ${QUIET} -eq 1 ]] || echo "${r}"
            ;;
        SKIP*)
            skip=$((skip + 1))
            [[ ${QUIET} -eq 1 ]] || echo "${r}"
            ;;
        *)
            fail=$((fail + 1))
            failed+=("${t}")
            echo "${r:-FAIL (lean:${t}): its process ended without a result}"
            ;;
    esac
done

if [[ ${fail} -eq 0 ]]; then
    rm -rf "${OUT}"
    if [[ "${SINGLE}" == "--single" ]]; then
        echo "lean_all: ${pass} single files give their processors' outputs; ${skip} programs are not checked this way"
    else echo "lean_all: ${pass} circuits give their processors' outputs; leancomp does not cover ${skip} programs"; fi
    exit 0
fi
echo "lean_all: ${fail} of $((pass + fail)) circuits differ: ${failed[*]} (their runs are in ${OUT#"${ROOT}/"}/)"
exit 1
