#!/bin/bash
# The dedicated circuit may only shrink.
#
# Usage:  bash Scripts/lean/lean_area.sh [base]
#
# Scripts/lean/weights/weights.cmm is built with `yanc --lean=size` and with
# `yanc --lean=speed`, and Yosys counts the logic elements of each circuit: its
# LUTs and its flip-flops, added. Scripts/lean/area_limit.txt has the number
# each may not pass:
#
#   - larger: fails;
#   - smaller: fails too, and says the number to write in the file, so that the
#     gain is kept from then on;
#   - with <base>, a commit (CI gives the pull request's base): fails if a limit
#     in the file is above the one in <base>. A limit only goes down.
#
# The count is Yosys's for a Cyclone V, not Quartus's, and depends on its
# version and on its build: for the same circuit, the 0.66 of MSYS2 and the one
# of YoWASP (Yosys in WebAssembly, `pip install yowasp-yosys`) differ by about
# 7% in LUTs (2026-12-31). The limits are YoWASP's, which CI installs; with any
# other Yosys the script says the two sizes, holds them to nothing and ends
# with status 2. Exit status 1 on any failure.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
BIN=${BIN:-${ROOT}/bin}
LIMITS=Scripts/lean/area_limit.txt
OUT="${ROOT}/.smoke/lean_area"
BASE=$1

command -v yosys >/dev/null || {
    echo "lean_area: no Yosys here"; exit 2
}
# YoWASP's is yosys as a link to yowasp-yosys, as CI makes it
want=$(tr -d '\r' <"${LIMITS}" | sed -n 's/^yowasp-yosys //p')
have=
[[ "$(basename "$(readlink -f "$(command -v yosys)")")" == yowasp-yosys ]] && have=$(yosys -V 2>/dev/null | sed -n 's/^Yosys \([0-9.]*\).*/\1/p')

limit() { tr -d '\r' | sed -n "s/^$1 //p"; }

rm -rf "${OUT}"
for m in size speed; do
    mkdir -p "${OUT}/${m}"
    cp Scripts/lean/weights/* "${OUT}/${m}/"
    "${BIN}/yanc${EXE}" --lean="${m}" "${OUT}/${m}/weights.cmm" >"${OUT}/${m}.log" 2>&1 &
done
wait

fail=0
told=
for m in size speed; do
    # logic (Yosys)  <processor's> LUTs, <n> flip-flops   <circuit's> LUTs, <n> flip-flops: ...
    # shellcheck disable=SC2046 # the words are the arguments
    set -- $(grep 'logic (Yosys)' "${OUT}/${m}.log" | grep -oE '[0-9]+ (LUTs|flip-flops)' | grep -oE '^[0-9]+')
    if [[ $# -ne 4 ]]; then
        echo "FAIL (lean_area ${m}): no measure"
        tail -5 "${OUT}/${m}.log"
        fail=1; continue
    fi
    n=$(($3 + $4))
    max=$(limit "${m}" <"${LIMITS}")
    told="${told}${told:+, }${m} ${n}"
    if [[ "${have}" != "${want}" ]]; then continue; fi
    if [[ "${n}" -gt "${max}" ]]; then
        echo "FAIL (lean_area ${m}): ${n} logic elements ($3 LUTs, $4 flip-flops), and the limit is ${max}"
        fail=1
    elif [[ "${n}" -lt "${max}" ]]; then
        echo "FAIL (lean_area ${m}): the circuit shrank to ${n} logic elements: write \"${m} ${n}\" in ${LIMITS}, in place of ${max}"
        fail=1
    else
        echo "PASS (lean_area ${m}): ${n} logic elements ($3 LUTs, $4 flip-flops)"
    fi
done

# the file against the base's; a base from before the file has no limit
if [[ -n "${BASE}" ]]; then
    old=$(git show "${BASE}:${LIMITS}" 2>/dev/null)
    for m in size speed; do
        was=$(printf '%s\n' "${old}" | limit "${m}")
        now=$(limit "${m}" <"${LIMITS}")
        if [[ -n "${was}" ]] && [[ "${now}" -gt "${was}" ]]; then
            echo "FAIL (lean_area ${m}): ${LIMITS} raises the limit from ${was} to ${now}, and it only goes down"
            fail=1
        fi
    done
fi
if [[ ${fail} -eq 0 ]] && [[ "${have}" != "${want}" ]]; then
    echo "lean_area: ${told} logic elements by this Yosys; the limits are for YoWASP's ${want}, in CI"; exit 2
fi
exit "${fail}"
