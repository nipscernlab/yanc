#!/bin/bash
# Does the differential test (Scripts/iss/iss_diff.sh) catch a broken
# processor? Each mutant below is one small change to a copy of SAPHO/, in
# core.sv or instr_dec.sv (the ALU has its own test, Scripts/hw/tb_ula.sh); the
# test must fail on every one within the seeds given (GitHub issue #32).
#
# Usage: bash Scripts/iss/iss_mutants.sh [-n seeds]     (default 12)
# Exit status 1 if a mutant survives, or a change no longer applies (the
# line it edits moved: the mutant then tests nothing).
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
N=12
while getopts "n:" o; do case ${o} in n) N=${OPTARG} ;; *) exit 2 ;; esac; done

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# name | file | sed expression (it must change the file)
MUTANTS=(
    "JIZ tests the wrong bit|core.sv|s/assign wJIZ = (opcode == OP_JIZ) \& ~acc_nz;/assign wJIZ = (opcode == OP_JIZ) \& acc_nz;/"
    "RET goes one word too far|core.sv|s/assign addr = (ret_go) ? stack_out : pf_addr;/assign addr = (ret_go) ? stack_out + 1'b1 : pf_addr;/"
    "the interrupt keeps the data stack|core.sv|s/assign sp_clr = rst | itr;/assign sp_clr = rst;/"
    "the interrupt keeps the INC write|core.sv|s/inc_w <= id_inc \& ~(INC_ITR \& itr);/inc_w <= id_inc;/"
    "ILI reads without the bit reversal|core.sv|s/\.USEFFT(ILI)/.USEFFT(0)/"
    "the stack top is read before the push (a stack of 32 words)|core.sv|s/assign out = (byp) ? bword : rtop;/assign out = rtop;/"
    "a pop leaves the stack pointer|core.sv|s/else if (pop) pointer <= pmenoum;/else if (pop) pointer <= pointer;/"
    "S_ADD does not pop|instr_dec.sv|/d24 /s/{6'd2 , 8'b0100_/{6'd2 , 8'b0000_/"
    "SET_P keeps the accumulator|instr_dec.sv|/d6 /s/{6'd1 ,/{6'd0 ,/"
    "F_SU1 runs as F_SU2|instr_dec.sv|/d35 /s/{6'd47,/{6'd48,/"
    "P_INN does not push|instr_dec.sv|/d13 /s/8'b1001_/8'b0001_/"
    "QUO reads the remainder|instr_dec.sv|/d111/s/{6'd6 ,/{6'd8 ,/"
    "OUT does not raise out_en|instr_dec.sv|/d15 /s/8'b0000_1000/8'b0000_0000/"
    "TOM goes on before the partner takes the word|core.sv|s/assign tgo\[k\] *= rW \& (c_in == rT);/assign tgo[k] = rW;/"
    "TOM sees the partner through one flip-flop|core.sv|/s1 <= valeu\[k\];/,/s2 <= s1;/s/s2 <= s1;/s2 <= valeu[k];/"
    "CAD sees the partner through one flip-flop|core.sv|/s1 <= taqui\[k\];/,/s2 <= s1;/s/s2 <= s1;/s2 <= taqui[k];/"
    "CAD goes on without a word offered|core.sv|s/assign cgo\[k\] *= (t_in != rC);/assign cgo[k] = 1'b1;/"
)

survived=0
stale=0
for m in "${MUTANTS[@]}"; do
    IFS='|' read -r name file expr <<<"${m}"
    rm -rf "${TMP}/H"
    cp -R SAPHO "${TMP}/H"
    sed -i "${expr}" "${TMP}/H/${file}"
    if cmp -s "SAPHO/${file}" "${TMP}/H/${file}"; then
        echo "STALE   ${name}: the change no longer applies to ${file}"
        stale=$((stale + 1)); continue
    fi
    if bash Scripts/iss/iss_diff.sh -n "${N}" -q -H "${TMP}/H" >"${TMP}/out" 2>&1; then
        echo "SURVIVED ${name} (${N} seeds)"
        survived=$((survived + 1))
    else
        echo "caught  ${name}: $(grep -m1 '^FAIL' "${TMP}/out" | sed 's/:.*//')"
    fi
done
echo "iss_mutants: ${#MUTANTS[@]} mutants, ${survived} survived, ${stale} stale"
[[ ${survived} -eq 0 ]] && [[ ${stale} -eq 0 ]]
