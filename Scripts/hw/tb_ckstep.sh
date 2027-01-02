#!/bin/bash
# Runs Scripts/hw/tb_ckstep.v on the processor of ckstep.cmm: with #CKSTEP the
# pins do, against logic that runs every clock, what they do without it (#270).
# Then the same on the dedicated circuit of the program (yanc --lean).
# Needs bin/yanc built and iverilog. Exit status 1 on any mismatch.
#
# Usage: bash Scripts/hw/tb_ckstep.sh [clocks a step ...]
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
H=SAPHO

one() { # one number of clocks a step
    local n=$1 out
    mkdir "${TMP}/${n}"
    sed "s/^#CKSTEP .*/#CKSTEP ${n}/" Scripts/hw/ckstep.cmm >"${TMP}/${n}/ckstep.cmm"
    if ! (cd "${TMP}/${n}" && "${ROOT}/bin/yanc" ckstep.cmm >y.log 2>&1); then
        echo "FAIL: ckstep.cmm does not build at #CKSTEP ${n}"
        tail -5 "${TMP}/${n}/y.log"; return
    fi
    if ! iverilog -g2012 -s tb_ckstep -P tb_ckstep.STEP="${n}" -o "${TMP}/${n}/tb.vvp" Scripts/hw/tb_ckstep.v "${TMP}/${n}/ckstep.sv" \
        "${H}"/processor.sv "${H}"/core.sv "${H}"/ula.sv "${H}"/addr_dec.sv "${H}"/instr_dec.sv 2>"${TMP}/${n}/e.log"; then
        echo "FAIL: the bench does not elaborate at #CKSTEP ${n}"
        head -10 "${TMP}/${n}/e.log"; return
    fi
    out=$(cd "${TMP}/${n}" && vvp -n tb.vvp | grep -vF "\$finish")
    echo "${out}" | head -12
}

lean() { # the same, with the dedicated circuit
    local n=$1 d="${TMP}/lean_$1" out
    mkdir "${d}"
    # no interrupt and no marker in it: the six rounds in a loop
    sed -e "s/^#CKSTEP .*/#CKSTEP ${n}/" -e 's/^#PRACA.*/while (n < 6) {/' -e 's/^#TOAQUI.*/}/' Scripts/hw/ckstep.cmm >"${d}/ckstep.cmm"
    if ! (cd "${d}" && "${ROOT}/bin/yanc" --lean --no-measure ckstep.cmm >y.log 2>&1); then
        echo "FAIL: ckstep.cmm has no dedicated circuit at #CKSTEP ${n}"
        tail -5 "${d}/y.log"; return
    fi
    # a register that runs every clock is only right in the modules at the pins:
    # the timing constraint takes every other as one that waits for the step
    if [[ "${n}" -gt 1 ]] && out=$(awk '/^module /{pins = ($2 ~ /_step_/)} /always *@ *\(posedge/ && !pins {l = $0; sub(/\/\/.*/, "", l)
            if (l !~ /if \(ce\)/) {if ((getline nx) <= 0 || nx !~ /^[ \t]*if \(ce\)/) print FILENAME ":" FNR ": " l}}' "${d}/ckstep_lean.sv") && [[ -n "${out}" ]]; then
        echo "FAIL: clocked with no enable in the dedicated circuit:"
        echo "${out}" | head -5; return
    fi
    if ! iverilog -g2012 -DLEAN -s tb_ckstep -P tb_ckstep.STEP="${n}" -o "${d}/tb.vvp" Scripts/hw/tb_ckstep.v "${d}/ckstep_lean.sv" 2>"${d}/e.log"; then
        echo "FAIL: the bench does not elaborate on the dedicated circuit at #CKSTEP ${n}"
        head -10 "${d}/e.log"; return
    fi
    out=$(cd "${d}" && vvp -n tb.vvp | grep -vF "\$finish")
    echo "${out}" | sed 's/^ckstep /ckstep, dedicated circuit, /' | head -12
}

[[ $# -gt 0 ]] || set -- 1 3 4 5 8 16
for n in "$@"; do
    one "${n}" >"${TMP}/out_${n}" &
    lean "${n}" >"${TMP}/out_lean_${n}" &
done
wait
out=$(cat "${TMP}"/out_*)
echo "${out}"
case ${out} in *FAIL* | *Warning*) exit 1 ;; *": ok"*) exit 0 ;; *) exit 1 ;; esac
