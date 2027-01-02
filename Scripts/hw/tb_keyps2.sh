#!/bin/bash
# Runs Scripts/hw/tb_keyps2.v (SAPHO/myKeyPS2.sv) for both layouts, at a small
# clock (fast) and at 25 MHz (the board's PLL clock), with the default queue
# (DEPTH 4), and the queue at 1 and 16 once, the reader on another clock
# (LINK_SYNC 0); and both layouts once with the reader on the block's clock
# (LINK_SYNC 1). Under Verilator, or Icarus without it
# (Scripts/hw/tb_run.sh). Exit status 1 on any mismatch.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# shellcheck source=Scripts/hw/tb_run.sh
. Scripts/hw/tb_run.sh
rc=0
for C in "US 2000 4 0" "US 25000 4 0" "ABNT2 2000 4 0" "ABNT2 25000 4 0" "US 2000 1 0" "ABNT2 2000 16 0" \
    "US 2000 4 1" "ABNT2 25000 4 1"; do
    # shellcheck disable=SC2086 # the words are the arguments
    set -- ${C}
    ICARUS=""
    [[ "${C}" == "US 2000 4 0" ]] && ICARUS=-i
    tb_run ${ICARUS:+"${ICARUS}"} tb_keyps2 "LAYOUT=\"$1\" CLK_KHZ=$2 DEPTH=$3 LINK_SYNC=$4" SAPHO/myKeyPS2.sv || rc=1
done
exit "${rc}"
