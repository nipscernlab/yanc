#!/bin/bash
# Runs Scripts/hw/tb_vgatext.v (SAPHO/myVGAText.sv) with an 8-bit and a 32-bit
# word (or the widths given: tb_vgatext.sh 8), each three times: at 640x480
# with the block on another clock (LINK_SYNC 0) and the word arriving after T
# (SKEW 1), at 640x480 on the SAPHO's clock (LINK_SYNC 1), and at 800x600 on
# the SAPHO's clock with three lines of history (#232: the dark lines below
# the text, -126 and -125). Under Verilator, or Icarus without it
# (Scripts/hw/tb_run.sh). Exit status 1 on any mismatch.
# One width, the three runs: 2.5 minutes under Icarus (2026-12-15, the lab PC).
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# shellcheck source=Scripts/hw/tb_run.sh
. Scripts/hw/tb_run.sh
rc=0
[[ $# -gt 0 ]] || set -- 8 32
for N in "$@"; do
    for CFG in "480 0 0 1" "480 0 1 0" "600 3 1 0"; do
        # shellcheck disable=SC2086 # the words are the arguments
        set -- ${CFG}
        ICARUS=""
        [[ "${N} ${CFG}" == "8 480 0 1 0" ]] && ICARUS=-i
        tb_run ${ICARUS:+"${ICARUS}"} tb_vgatext "NUBITS=${N} RESOLUCAO=$1 HIST_LINES=$2 LINK_SYNC=$3 SKEW=$4" SAPHO/myVGAText.sv || rc=1
    done
done
exit "${rc}"
