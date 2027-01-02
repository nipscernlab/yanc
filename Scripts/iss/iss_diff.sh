#!/bin/bash
# The random differential test of the whole processor (GitHub issue #32).
#
# For each seed, Scripts/iss/rand_asm.py writes a program, yanc builds its
# processor, and the program runs on the instruction-set simulator
# (Scripts/iss/sapho_iss.c) and on the RTL under Icarus (Scripts/iss/tb_iss.v),
# and with -V under Verilator as well; each RTL trace, cycle by cycle (the
# fetch address, every data-memory write, input read and output, the depth of
# both stacks), must be the ISS's. Half the seeds are #ITRAD programs, with the
# interrupt pin raised in one or two cycles the seed picks; one in four, the
# seeds 3, 7, 11 and on, talk on links with TOM and CAD (rand_asm.py --link,
# #222), to the partner both sides model, salted with the seed, or, on the
# seeds 7, 15, 23 and on, to a partner file rand_asm.py writes (--partner).
#
# Usage: bash Scripts/iss/iss_diff.sh [-s first_seed] [-n seeds] [-z size]
#                                     [-H sapho_dir] [-V] [-k] [-q]
#   -s, -n   seeds first_seed .. first_seed+n-1 (default 1, 50)
#   -z       blocks per program (rand_asm.py --size, default 24)
#   -H       the SAPHO Verilog to simulate (default SAPHO/; a mutant's copy)
#   -V       simulate each seed under Verilator too (#223): its own build,
#            about 10 seconds a seed; $VERILATOR, or verilator on PATH, and
#            $YANC_VL_CFLAGS as Scripts/env.sh sets it (-D_GLIBCXX_ASSERTIONS
#            under MSYS2, so that Verilator's C++ links, #117). On Windows run
#            it from an MSYS2 UCRT64 shell, as regress.sh runs
#   -k       keep going after the first difference
#   -q       print only the summary
# Needs bin/yanc built (or YANC_EXE set to one), gcc, python and iverilog.
# Exit status 1 on any difference or on a program that does not build or run.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "${ROOT}" || exit 1

S0=1
N=50
SIZE=24
H="${ROOT}/SAPHO"
KEEP=0
QUIET=0
VL=0
while getopts "s:n:z:H:Vkq" o; do
    case ${o} in
        s) S0=${OPTARG} ;; n) N=${OPTARG} ;; z) SIZE=${OPTARG} ;;
        H) H=$(cd "${OPTARG}" && pwd) ;; V) VL=1 ;; k) KEEP=1 ;; q) QUIET=1 ;;
        *)
            sed -n '2,26p' "$0"; exit 2
            ;;
    esac
done

PY=python3
command -v python >/dev/null 2>&1 && python -c "" 2>/dev/null && PY=python
# the yanc to build with: $YANC_EXE (regress.sh passes its own), or bin/yanc
# (not $YANC_BIN, which Scripts/env.sh sets to the bin folder)
YANC="${YANC_EXE:-${ROOT}/bin/yanc}"
[[ -f "${YANC}" ]] || YANC="${YANC}.exe"
[[ -f "${YANC}" ]] || {
    echo "iss_diff: ${YANC_EXE:-bin/yanc} not built (make)"; exit 1
}

if [[ ${VL} -eq 1 ]]; then
    VERILATOR="${VERILATOR:-$(command -v verilator 2>/dev/null)}"
    [[ -n "${VERILATOR}" ]] || {
        echo "iss_diff: -V and no verilator (Scripts/setup.sh)"; exit 1
    }
    # shellcheck source=Scripts/vl_make.sh
    . Scripts/vl_make.sh
    if [[ -z "${YANC_VL_CFLAGS+set}" ]]; then
        case "$(uname -s)" in MINGW* | MSYS* | UCRT* | CLANG*) YANC_VL_CFLAGS="-D_GLIBCXX_ASSERTIONS" ;; *) YANC_VL_CFLAGS="" ;; esac
    fi
    # Verilator's g++ needs a temporary folder in Windows form (regress.sh)
    if command -v cygpath >/dev/null 2>&1; then
        mkdir -p /tmp
        TMP="$(cygpath -m /tmp)"
        export TMP TEMP="${TMP}" TMPDIR="${TMP}"
    fi
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# compare an RTL trace with the ISS's: prints the first difference, returns 1
compare() { # <simulator> <trace>
    LC_ALL=C sort -k1,1n -k2 "$2" >"${d}/b" 2>/dev/null
    cmp -s "${d}/a" "${d}/b" && return 0
    local first
    first=$(diff "${d}/a" "${d}/b" | grep '^[<>]' | head -1 | awk '{print $2}')
    echo "FAIL (seed ${seed}): the ISS and the RTL under $1 differ from cycle ${first}${icyc:+ (interrupt at ${icyc})}"
    echo "  ISS:"
    awk -v c="${first}" '$1 >= c && $1 < c + 3' "${d}/a" | sed 's/^/    /'
    echo "  $1:"
    awk -v c="${first}" '$1 >= c && $1 < c + 3' "${d}/b" | sed 's/^/    /'
    if [[ -n "${ISS_KEEP}" ]]; then
        mkdir -p "${ISS_KEEP}"
        cp -R "${d}" "${ISS_KEEP}/"
        echo "  kept in ${ISS_KEEP}/s${seed}"
    fi
    return 1
}

ISS="${TMP}/sapho_iss"
if ! gcc -O2 -Wall -Werror -o "${ISS}" Scripts/iss/sapho_iss.c -lm 2>"${TMP}/gcc.log"; then
    echo "iss_diff: sapho_iss.c does not build"
    cat "${TMP}/gcc.log"; exit 1
fi

pass=0
fail=0
failed=()
for ((seed = S0; seed < S0 + N; seed++)); do
    d="${TMP}/s${seed}"
    mkdir -p "${d}"
    itr=""
    [[ $((seed % 2)) -eq 0 ]] && itr="--itr"
    [[ $((seed % 4)) -eq 3 ]] && itr="--link"
    pfa=()
    pfi=()
    pfp=()
    if [[ $((seed % 8)) -eq 7 ]]; then
        pfa=(--partner "${d}/partner.txt")
        pfi=(-p "${d}/partner.txt")
        pfp=(+P=partner.txt)
    fi
    if ! ${PY} -I Scripts/iss/rand_asm.py "${seed}" --size "${SIZE}" ${itr:+"${itr}"} "${pfa[@]}" >"${d}/rnd.asm" 2>"${d}/gen.log"; then
        echo "FAIL (seed ${seed}): rand_asm.py"
        cat "${d}/gen.log"
        fail=$((fail + 1))
        failed+=("${seed}")
        [[ ${KEEP} -eq 1 ]] && continue
        break
    fi
    if ! (cd "${d}" && "${YANC}" rnd.asm >yanc.log 2>&1); then
        echo "FAIL (seed ${seed}): the program does not build"
        tail -5 "${d}/yanc.log"
        fail=$((fail + 1))
        failed+=("${seed}")
        [[ ${KEEP} -eq 1 ]] && continue
        break
    fi

    # the run's length, and the interrupt cycles inside its first half
    if ! "${ISS}" "${d}/rnd.sv" "${d}/rnd_inst.mif" "${d}/rnd_data.mif" -l "${seed}" "${pfi[@]}" >/dev/null 2>"${d}/iss0.err"; then
        echo "FAIL (seed ${seed}): sapho_iss"
        cat "${d}/iss0.err"
        fail=$((fail + 1))
        failed+=("${seed}")
        [[ ${KEEP} -eq 1 ]] && continue
        break
    fi
    ncyc=$(awk '/^cycles/ {print $2}' "${d}/iss0.err")
    icyc=""
    plus=()
    idef=""
    if [[ "${itr}" == "--itr" ]]; then
        idef="-DITR"
        a=$(((seed * 7919) % (ncyc / 2 + 1) + 3))
        b=$(((seed * 104729) % (ncyc / 2 + 1) + 3))
        # the first pulse lands where it shows the most, every other seed: on
        # an INC (it drops the write) or else where the data stack holds words
        # (it empties it)
        if [[ $((seed % 4)) -eq 2 ]]; then
            "${ISS}" "${d}/rnd.sv" "${d}/rnd_inst.mif" "${d}/rnd_data.mif" -h >/dev/null 2>"${d}/hot"
            half=$((ncyc / 2))
            hot=$(awk -v h="${half}" '$1 == "inc" && $2 < h {print $2}' "${d}/hot")
            [[ -n "${hot}" ]] || hot=$(awk -v h="${half}" '$1 == "stk" && $2 < h {print $2}' "${d}/hot")
            if [[ -n "${hot}" ]]; then
                # shellcheck disable=SC2086 # the words are the arguments
                set -- ${hot}
                k=$(((seed / 4) % $# + 1))
                a=${!k}
            fi
        fi
        icyc="${a}"
        plus=("+ITR0=${a}")
        if [[ $((seed % 4)) -eq 0 ]] && [[ ${b} -ne ${a} ]]; then
            icyc="${a},${b}"
            plus+=("+ITR1=${b}")
        fi
        # a restart makes the run longer: measure it again with the pulses
        "${ISS}" "${d}/rnd.sv" "${d}/rnd_inst.mif" "${d}/rnd_data.mif" -i "${icyc}" >/dev/null 2>"${d}/iss0.err"
        ncyc=$(awk '/^cycles/ {print $2}' "${d}/iss0.err")
    fi
    if ! "${ISS}" "${d}/rnd.sv" "${d}/rnd_inst.mif" "${d}/rnd_data.mif" -l "${seed}" "${pfi[@]}" -n "${ncyc}" ${icyc:+-i "${icyc}"} \
        >"${d}/iss.trace" 2>"${d}/iss.err"; then
        echo "FAIL (seed ${seed}): sapho_iss"
        cat "${d}/iss.err"
        fail=$((fail + 1))
        failed+=("${seed}")
        [[ ${KEEP} -eq 1 ]] && continue
        break
    fi

    nu=$(grep -o '\.NUBITS([0-9]*)' "${d}/rnd.sv" | grep -o '[0-9]*')
    ni=$(grep -o 'output \[[0-9]*:0\] req_in' "${d}/rnd.sv" | grep -o '[0-9]*' | head -1)
    no=$(grep -o 'output \[[0-9]*:0\] out_en' "${d}/rnd.sv" | grep -o '[0-9]*' | head -1)
    cdef=""
    grep -q '\.CAL(1)' "${d}/rnd.sv" && cdef="-DCAL"
    # the links the top has, 0 to 2 (tb_iss.v connects those)
    ldef=()
    lt=0
    lc=0
    for k in 0 1 2; do
        grep -q "output toma_${k}," "${d}/rnd.sv" && {
            ldef+=("T${k}")
            lt=$((lt | 1 << k))
        }
        grep -q "output cade_${k}," "${d}/rnd.sv" && {
            ldef+=("C${k}")
            lc=$((lc | 1 << k))
        }
    done
    grep -q "output signed \[[0-9]*:0\] toma_dado" "${d}/rnd.sv" && ldef+=(TOMD)
    ldef+=("LT=3'd${lt}" "LC=3'd${lc}")
    ivl=()
    for x in "${ldef[@]}"; do ivl+=("-D${x}"); done
    plus+=("+LS=${seed}" "${pfp[@]}")
    if ! iverilog -g2012 -s tb_iss -DPROC=rnd -DPINST=dut.p_rnd -DNU="${nu}" -DNI=$((ni + 1)) -DNO=$((no + 1)) ${idef:+"${idef}"} ${cdef:+"${cdef}"} "${ivl[@]}" \
        -o "${d}/tb.vvp" Scripts/iss/tb_iss.v "${d}/rnd.sv" \
        "${H}/processor.sv" "${H}/core.sv" "${H}/ula.sv" "${H}/addr_dec.sv" "${H}/instr_dec.sv" 2>"${d}/iv.log"; then
        echo "FAIL (seed ${seed}): elaboration"
        head -5 "${d}/iv.log"
        fail=$((fail + 1))
        failed+=("${seed}")
        [[ ${KEEP} -eq 1 ]] && continue
        break
    fi
    (cd "${d}" && vvp -n tb.vvp +N="${ncyc}" +T=rtl.trace "${plus[@]}" >vvp.log 2>&1)

    # in cycle order, the lines of one cycle in one order on both sides
    LC_ALL=C sort -k1,1n -k2 "${d}/iss.trace" >"${d}/a"
    ok=1
    compare Icarus "${d}/rtl.trace" || ok=0
    if [[ ${ok} -eq 1 ]] && [[ ${VL} -eq 1 ]]; then
        vdef=(+define+YANC_TRACE +define+PROC=rnd +define+PINST=dut.p_rnd +define+NU="${nu}"
            +define+NI=$((ni + 1)) +define+NO=$((no + 1)))
        [[ -n "${idef}" ]] && vdef+=(+define+ITR)
        [[ -n "${cdef}" ]] && vdef+=(+define+CAL)
        for x in "${ldef[@]}"; do vdef+=("+define+${x}"); done
        if ! (cd "${d}" && "${VERILATOR}" --cc --exe --main --timing -Wno-lint -Wno-UNOPTFLAT -Wno-MULTIDRIVEN \
            -Wno-BLKANDNBLK -Wno-WIDTH -Wno-CASEINCOMPLETE -Wno-IMPLICIT -Wno-COMBDLY \
            ${YANC_VL_CFLAGS:+-CFLAGS "${YANC_VL_CFLAGS}"} "${vdef[@]}" --top-module tb_iss -o simv \
            "${ROOT}/Scripts/iss/tb_iss.v" rnd.sv "${H}/processor.sv" "${H}/core.sv" "${H}/ula.sv" \
            "${H}/addr_dec.sv" "${H}/instr_dec.sv" && vl_make obj_dir Vtb_iss simv "${TMP}/runtime") >"${d}/vl.log" 2>&1; then
            echo "FAIL (seed ${seed}): Verilator does not build it"
            grep -m3 -i error "${d}/vl.log"
            ok=0
        else
            (cd "${d}" && ./obj_dir/simv +N="${ncyc}" +T=vl.trace "${plus[@]}" >vlrun.log 2>&1)
            compare Verilator "${d}/vl.trace" || ok=0
        fi
    fi
    if [[ ${ok} -eq 1 ]]; then
        pass=$((pass + 1))
        [[ ${QUIET} -eq 1 ]] || echo "PASS (seed ${seed})  [$(sed -n 2p "${d}/rnd.asm" | sed 's#// rand_asm.py [0-9]* --size [0-9]*##'), ${ncyc} cycles${icyc:+, interrupt at ${icyc}}$([[ ${VL} -eq 1 ]] && echo ', Icarus and Verilator')]"
    else
        fail=$((fail + 1))
        failed+=("${seed}")
        [[ ${KEEP} -eq 1 ]] || break
    fi
done

echo "iss_diff: ${pass} passed, ${fail} failed${failed:+ (seeds ${failed[*]})}"
[[ ${fail} -eq 0 ]]
