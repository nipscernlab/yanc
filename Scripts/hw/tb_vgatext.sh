#!/bin/bash
# Runs Scripts/hw/tb_vgatext.v (SAPHO/myVGAText.v) with an 8-bit and a 32-bit
# word (or the widths given: tb_vgatext.sh 8), each three times: at 640x480
# with the block on another clock (LINK_SYNC 0) and the word arriving after T
# (SKEW 1), at 640x480 on the SAPHO's clock (LINK_SYNC 1), and at 800x600 on
# the SAPHO's clock with three lines of history (#232: the dark lines below
# the text, -126 and -125). Needs iverilog only. Exit status 1 on any
# mismatch. About 3 minutes a run at 640x480 (measured before #232); the
# 800x600 run is longer.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
rc=0
for N in ${@:-8 32}; do
  for CFG in "480 0 0 1" "480 0 1 0" "600 3 1 0"; do
    set -- $CFG
    if iverilog -g2012 -s tb -Ptb.NUBITS=$N -Ptb.RESOLUCAO=$1 -Ptb.HIST_LINES=$2 -Ptb.LINK_SYNC=$3 -Ptb.SKEW=$4 \
                -o "$TMP/v.vvp" Scripts/hw/tb_vgatext.v SAPHO/myVGAText.v 2>"$TMP/e.log"; then
        out=$(vvp -n "$TMP/v.vvp" | grep -v '\$finish')
        echo "$out"
        case $out in *FAIL*|"") rc=1 ;; esac
    else
        echo "RESOLUCAO=$1 HIST_LINES=$2 NUBITS=$N LINK_SYNC=$3: ELABORATION FAILED"; head -10 "$TMP/e.log"; rc=1
    fi
  done
done
exit $rc
