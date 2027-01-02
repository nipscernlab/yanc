#!/bin/bash
# The dedicated circuit of a program against its processor (#266).
#
# Usage:  bash Scripts/lean/lean_check.sh <folder>/<name>.sv [--single] [leancomp options]
#
# <folder> is where yanc built the processor (<name>.sv, the two .mif,
# data_map.txt, and input_N.txt if the program reads). The processor's side
# is the instruction-set simulator on the program's files (sapho_iss -d),
# which gives the output_N.txt the processor's own testbench gives; the
# circuit's side is <name>_lean.sv under Icarus with <name>_lean_tb.sv, for the
# same number of clocks. For each output port the two files must agree line
# by line as far as the shorter goes, and the circuit's must not be the
# shorter one unless both halted.
#
# With --single the circuit is <name>_single.sv, the processor in one file: the
# same check, and it is the same processor, so the two sides must also write
# the same number of lines, one apart at most (the run ends at one clock or
# the next).
#
# Prints one line, "PASS (lean:<name>) ..." or "FAIL (lean:<name>) ...", and
# returns 0 or 1; 2 when leancomp refuses the program (printed as "SKIP").
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
V=$1; shift
[[ -f "${V}" ]] || {
    echo "usage: lean_check.sh <folder>/<name>.sv [leancomp options]"; exit 1
}
DIR=$(cd "$(dirname "${V}")" && pwd)
NAME=$(basename "${V}" .sv)
# the tools: leancomp from BIN (default bin/, what make builds), or LEANCOMP;
# the simulator from ISS, or built here from Scripts/iss/sapho_iss.c
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
BIN=${BIN:-${ROOT}/bin}
LEAN=${LEANCOMP:-${BIN}/leancomp${EXE}}
if [[ -z "${ISS:-}" ]]; then
    ISS="${ROOT}/.smoke/lean_check_iss${EXE}"
    [[ -x "${ISS}" ]] && [[ "${ISS}" -nt "${ROOT}/Scripts/iss/sapho_iss.c" ]] || gcc -O2 -Wall -Werror -o "${ISS}" "${ROOT}/Scripts/iss/sapho_iss.c" -lm \
        || {
            echo "FAIL (lean): sapho_iss.c does not build"; exit 1
        }
fi
W="${DIR}/lean_check"
rm -rf "${W}"
mkdir -p "${W}/iss" "${W}/lean"
# what is checked: the dedicated circuit, or with --single the processor in one
# file; the comparison with Yosys (--no-measure) is not this script's
S=lean
O=--no-measure
for a in "$@"; do [[ "${a}" == "--single" ]] && {
    S=single
    O=
}; done

msg=$("${LEAN}" "${DIR}/${NAME}.sv" ${O:+"${O}"} "$@" 2>&1) || {
    echo "SKIP (${S}:${NAME}): $(echo "${msg}" | head -1)"
    rm -rf "${W}"; exit 2
}
states=$(echo "${msg}" | awk '/states|estados/ {print $2; exit}')
circ=""
echo "${msg}" | grep -qE '^  circular' && circ=", a circular buffer"

cyc=$("${ISS}" "${DIR}/${NAME}.sv" "${DIR}/${NAME}_inst.mif" "${DIR}/${NAME}_data.mif" -d "${DIR}" -o "${W}/iss" -q 2>&1 | awk '/^cycles/ {print $2}')
[[ -n "${cyc}" ]] || {
    echo "SKIP (${S}:${NAME}): the instruction-set simulator does not run this program"
    rm -rf "${W}"; exit 2
}

# with #CKSTEP the bench counts clocks, the simulator steps
stp=$(sed -n 's/^\.CKSTEP(\([0-9]*\)),.*/\1/p' "${DIR}/${NAME}.sv")
cyc=$((cyc * ${stp:-1}))

cp "${DIR}"/input_*.txt "${DIR}"/cade_*.txt "${W}/lean/" 2>/dev/null
(cd "${W}/lean" && iverilog -g2012 -s "${NAME}_${S}_tb" -o lean.vvp "${DIR}/${NAME}_${S}_tb.sv" "${DIR}/${NAME}_${S}.sv" 2>iverilog.log) \
    || {
        echo "FAIL (${S}:${NAME}): the circuit does not compile: $(head -2 "${W}/lean/iverilog.log" | tr '\n' ' ')"; exit 1
    }
run=$(cd "${W}/lean" && vvp -n lean.vvp +cycles="${cyc}" 2>&1 | grep '^lean:')
lcyc=$(echo "${run}" | awk '{print $2}')

bad=""
total_i=0
total_l=0
for f in "${W}"/iss/output_*.txt "${W}"/iss/toma_*.txt; do
    [[ -f "${f}" ]] || continue
    p=$(basename "${f}")
    g="${W}/lean/${p}"
    ni=$(grep -c "" "${f}")
    nl=$(grep -c "" "${g}" 2>/dev/null)
    nl=${nl:-0} # an empty file: grep prints 0 and fails
    total_i=$((total_i + ni))
    total_l=$((total_l + nl))
    n=$((ni < nl ? ni : nl))
    if ! cmp -s <(head -n "${n}" "${f}" | tr -d '\r') <(head -n "${n}" "${g}" | tr -d '\r'); then
        d=$(diff <(head -n "${n}" "${f}" | tr -d '\r') <(head -n "${n}" "${g}" | tr -d '\r') | head -1)
        bad="${bad} ${p} differs (line ${d})"
    elif [[ ${nl} -lt ${ni} ]] && ! echo "${run}" | grep -q halted && [[ ${S} == lean ]]; then
        bad="${bad} ${p}: the circuit wrote ${nl} lines, the processor ${ni}"
    elif [[ ${S} == single ]] && { [[ $((nl - ni)) -gt 1 ]] || [[ $((ni - nl)) -gt 1 ]]; }; then
        bad="${bad} ${p}: the single file wrote ${nl} lines, the processor ${ni}"
    fi
done
if [[ -n "${bad}" ]]; then
    echo "FAIL (${S}:${NAME}):${bad}"; exit 1
fi
if [[ ${S} == single ]]; then
    echo "PASS (${S}:${NAME}): ${total_i} output lines in ${cyc} processor cycles, ${total_l} from the single file"
else echo "PASS (${S}:${NAME}): ${states} states${circ}, ${total_i} output lines in ${cyc} processor cycles, ${total_l} in ${lcyc} of the circuit"; fi
rm -rf "${W}"
