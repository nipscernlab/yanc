#!/bin/bash
# The link bursts of the dedicated circuit (#266), on the LINKB project.
#
# Usage:  [CKSTEP=n] bash Scripts/lean/lean_linkb.sh [leancomp options]
#
# The partner of the instruction-set simulator offers a word per handshake,
# never the stream of a _sync link, so a circuit with toma(k, a) or
# cade(k, a) is also checked against the processors themselves:
# the project of Compilers/CMMComp/Tests/LINKB (lkb_w writes to lkb_rs on its
# clock and to lkb_ra on another) runs under Icarus eight times, with each of
# the three processors as SAPHO or as its dedicated circuit, and
# output_sync.txt and output_async.txt must be the all-SAPHO run's every
# time, and that run's the sequences the
# programs say (as in regress.sh, project pass LINKB). With CKSTEP=n the three
# programs take #CKSTEP n (#270): the words are the same. Needs the tools in BIN (default bin/) and Icarus; a few seconds a
# run. Exit status 1 on any difference.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1
if [[ "${OS:-}" == "Windows_NT" ]]; then EXE=".exe"; else EXE=""; fi
BIN=${BIN:-${ROOT}/bin}
T=Compilers/CMMComp/Tests
N=${CKSTEP:-1}
W="${ROOT}/.smoke/lean_linkb_${N}"
rm -rf "${W}"
mkdir -p "${W}"
for p in lkb_w lkb_rs lkb_ra; do
    mkdir -p "${W}/${p}"
    {
        echo "#CKSTEP ${N}"
        cat "${T}/${p}/${p}.cmm"
    } >"${W}/${p}/${p}.cmm"
    "${BIN}/yanc${EXE}" --lean --no-measure "${W}/${p}/${p}.cmm" >"${W}/${p}/yanc.log" 2>&1 \
        || {
            echo "FAIL (lean_linkb): ${p} does not build: $(tail -1 "${W}/${p}/yanc.log")"; exit 1
        }
    # with options, leancomp runs again with them (--async 0: every memory registered)
    if [[ $# -gt 0 ]]; then "${BIN}/leancomp${EXE}" "${W}/${p}/${p}.sv" "$@" >"${W}/${p}/lean.log" 2>&1 || {
        echo "FAIL (lean_linkb): leancomp $* on ${p}"; exit 1
    }; fi
    cp "${W}/${p}"/"${p}"_*.mif "${W}/"
done
HDL="SAPHO/processor.sv SAPHO/core.sv SAPHO/ula.sv SAPHO/addr_dec.sv SAPHO/instr_dec.sv"
fail=0
n=0
for combo in 000 100 010 001 110 101 011 111; do
    tb="${W}/tb_${combo}.v"
    s=$(cat "${T}/LINKB/TopLevel/linkb_tb.v")
    [[ "${combo:0:1}" == 1 ]] && s=$(printf '%s\n' "${s}" | sed 's/^lkb_w  W /lkb_w_lean W /')
    [[ "${combo:1:1}" == 1 ]] && s=$(printf '%s\n' "${s}" | sed 's/^lkb_rs S /lkb_rs_lean S /')
    [[ "${combo:2:1}" == 1 ]] && s=$(printf '%s\n' "${s}" | sed 's/^lkb_ra A /lkb_ra_lean A /')
    printf '%s\n' "${s}" >"${tb}"
    (cd "${W}" && iverilog -g2012 -s linkb_tb -o "c${combo}.vvp" "tb_${combo}.v" lkb_w/lkb_w.sv lkb_rs/lkb_rs.sv lkb_ra/lkb_ra.sv \
        lkb_w/lkb_w_lean.sv lkb_rs/lkb_rs_lean.sv lkb_ra/lkb_ra_lean.sv $(for f in ${HDL}; do echo "${ROOT}/${f}"; done) >"iv_${combo}.log" 2>&1 \
        && vvp -n "c${combo}.vvp" >"vvp_${combo}.log" 2>&1) || {
            echo "FAIL (lean_linkb): combination ${combo} does not run: $(head -2 "${W}/iv_${combo}.log" | tr '\n' ' ')"
            fail=1; continue
        }
    mv "${W}/output_sync.txt" "${W}/sync_${combo}.txt"
    mv "${W}/output_async.txt" "${W}/async_${combo}.txt"
    if [[ "${combo}" == 000 ]]; then
        for o in sync async; do
            case ${o} in
                sync) want=$(echo $(seq 10 17) $(seq 20 27) 30 31 32 20 21 22 23 99) ;;
                async) want=$(echo $(seq 40 47) $(seq 40 47) 30 31 32 5 6 7 30 31 32 77) ;;
            esac
            got=$(echo $(tr -d '\r' <"${W}/${o}_000.txt"))
            [[ "${got}" == "${want}" ]] || {
                echo "FAIL (lean_linkb): the processors at #CKSTEP ${N} give, on the ${o} link, ${got}"
                fail=1
            }
        done
    else
        n=$((n + 1))
        cmp -s <(tr -d '\r' <"${W}/sync_000.txt") <(tr -d '\r' <"${W}/sync_${combo}.txt") \
            && cmp -s <(tr -d '\r' <"${W}/async_000.txt") <(tr -d '\r' <"${W}/async_${combo}.txt") \
            || {
                echo "FAIL (lean_linkb): writer, _sync reader, other reader as ${combo} (1: the dedicated circuit) differ from the processors"
                fail=1
            }
    fi
done
[[ ${fail} -eq 0 ]] || {
    echo "lean_linkb: the runs are in .smoke/lean_linkb_${N}/"; exit 1
}
ls=$(grep -c '' "${W}/sync_000.txt")
la=$(grep -c '' "${W}/async_000.txt")
rm -rf "${W}"
echo "PASS (lean_linkb, #CKSTEP ${N}): ${n} mixes of processors and dedicated circuits, the processors' ${ls} and ${la} output lines"
