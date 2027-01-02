#!/bin/bash
# The circular buffer of the dedicated circuit (#266), on Scripts/lean/fir8.
#
# Usage:  bash Scripts/lean/lean_fir.sh
#
# fir8.cmm shifts its delay line with a loop, x[k] = x[k-1]. leancomp has to
# turn that loop into a base that moves (it says so: "circular"), the
# circuit has to write what Scripts/lean/fir8/ref.py computes apart from
# YANC, for every sample it gets through in 4000 clocks, and to write the
# processor's outputs (lean_check.sh, with the circular buffer and with
# --no-rotate). Needs the tools in BIN (default bin/), Icarus and Python.
# Exit status 1 on any failure.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
BIN=${BIN:-${ROOT}/bin}
PY=$(command -v python3 || command -v python)
W="${ROOT}/.smoke/lean_fir"
rm -rf "${W}"
mkdir -p "${W}/run" "${W}/bin"
cp Scripts/lean/fir8/fir8.cmm Scripts/lean/fir8/h.txt Scripts/lean/fir8/input_0.txt "${W}/"
gcc -O2 -Wall -Werror -o "${W}/bin/sapho_iss${EXE}" Scripts/iss/sapho_iss.c -lm || {
    echo "FAIL (lean_fir): sapho_iss.c does not build"; exit 1
}
msg=$("${BIN}/yanc${EXE}" --lean --no-measure "${W}/fir8.cmm" 2>&1) || {
    echo "FAIL (lean_fir): fir8 does not build: $(printf '%s\n' "${msg}" | tail -1)"; exit 1
}
printf '%s\n' "${msg}" | grep -q '^  circular  *1 ' || {
    echo "FAIL (lean_fir): leancomp did not make x a circular buffer"; exit 1
}
cp "${W}/input_0.txt" "${W}/run/"
(cd "${W}/run" && iverilog -g2012 -s fir8_lean_tb -o fir.vvp ../fir8_lean_tb.sv ../fir8_lean.sv >iv.log 2>&1 && vvp -n fir.vvp +cycles=4000 >vvp.log 2>&1) \
    || {
        echo "FAIL (lean_fir): the circuit does not run: $(head -2 "${W}/run/iv.log" | tr '\n' ' ')"; exit 1
    }
n=$(grep -c '' "${W}/run/output_0.txt")
[[ "${n}" -ge 300 ]] || {
    echo "FAIL (lean_fir): ${n} outputs in 4000 clocks; with the circular buffer a sample takes 12"; exit 1
}
"${PY}" Scripts/lean/fir8/ref.py "${W}/h.txt" "${W}/input_0.txt" "${n}" >"${W}/ref.txt"
cmp -s <(tr -d '\r' <"${W}/ref.txt") <(tr -d '\r' <"${W}/run/output_0.txt") \
    || {
        echo "FAIL (lean_fir): the circuit's outputs are not ref.py's (line $(diff <(tr -d '\r' <"${W}/ref.txt") <(tr -d '\r' <"${W}/run/output_0.txt") | head -1)); the run is in .smoke/lean_fir/"; exit 1
    }
for o in "" "--no-rotate"; do
    r=$(LEANCOMP="${BIN}/leancomp${EXE}" ISS="${W}/bin/sapho_iss${EXE}" bash Scripts/lean/lean_check.sh "${W}/fir8.sv" ${o:+"${o}"} 2>&1 | tail -1)
    case "${r}" in PASS*) ;; *)
        echo "FAIL (lean_fir): against the processor${o:+ with ${o}}: ${r}"; exit 1
        ;;
    esac
done
rm -rf "${W}"
echo "PASS (lean_fir): x a circular buffer, ${n} outputs in 4000 clocks = ref.py, and the processor's outputs with it and without"
