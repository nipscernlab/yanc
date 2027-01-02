#!/bin/bash
# Runs Scripts/hw/tb_praca_restart.v on the processors of praca_restart.asm
# and praca_tom.asm: a #PRACA pulse empties both stacks, and a pulse during a
# TOM wait makes the simulation warn (#188).
# Needs bin/yanc built and iverilog. Exit status 1 on any mismatch.
#
# Usage: bash Scripts/hw/tb_praca_restart.sh
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
for p in praca_restart praca_tom; do
    cp "Scripts/hw/${p}.asm" "${TMP}/"
    if ! (cd "${TMP}" && "${ROOT}/bin/yanc" "${p}.asm" >"${p}.log" 2>&1); then
        echo "tb_praca_restart: ${p} does not build"
        cat "${TMP}/${p}.log"; exit 1
    fi
done
H=SAPHO
if ! iverilog -g2012 -s tb_praca_restart -o "${TMP}/tb.vvp" Scripts/hw/tb_praca_restart.v "${TMP}/praca_restart.sv" "${TMP}/praca_tom.sv" \
    "${H}"/processor.sv "${H}"/core.sv "${H}"/ula.sv "${H}"/addr_dec.sv "${H}"/instr_dec.sv 2>"${TMP}/e.log"; then
    echo "tb_praca_restart: ELABORATION FAILED"
    head -10 "${TMP}/e.log"; exit 1
fi
out=$(cd "${TMP}" && vvp -n tb.vvp | grep -vF "\$finish")
echo "${out}"
case ${out} in *"while toma(0) waits"*) ;; *)
    echo "FAIL: no warning for the pulse during TOM 0"; exit 1
    ;;
esac
case ${out} in *FAIL*) exit 1 ;; *": ok"*) exit 0 ;; *) exit 1 ;; esac
