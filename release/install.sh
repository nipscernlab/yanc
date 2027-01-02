#!/bin/sh
# Puts the tools of this package on your PATH, so that a terminal finds yanc,
# cmmcomp, cppcomp, asmcomp, ... by name, and the tools keep finding SAPHO/,
# Macros/ and Header/ next to bin/. Then checks what simulating and looking at
# the waveform take, and Yosys, with which yanc --lean compares the processor
# and the dedicated circuit, and says how to get what is missing.
#
#   On Linux: one small launcher per tool in ~/.local/bin (or $PREFIX/bin),
#   each running the real one here.
#   In MSYS2's terminal on Windows: /etc/profile.d/yanc.sh, which puts this
#   package's bin/ on the PATH of every new MSYS2 terminal; pacman installs
#   what is missing, if you say so.
#
#   ./install.sh                     # install
#   PREFIX=/usr/local ./install.sh   # Linux: into /usr/local/bin (may need sudo)
#   ./install.sh --uninstall         # take it off again
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
case "$(uname -s)" in
    MINGW* | MSYS* | UCRT* | CLANG*) MSYS2=1 ;;
    *) MSYS2=0 ;;
esac

if [ "${MSYS2}" = 1 ]; then
    PROFILE=/etc/profile.d/yanc.sh
    if [ "${1:-}" = "--uninstall" ]; then
        rm -f "${PROFILE}"
        echo "removed ${PROFILE}"
        exit 0
    fi
    # After MSYS2's own folders, so that nothing here shadows them.
    # shellcheck disable=SC2016 # the shell that reads the file expands PATH
    if ! printf '# YANC on the PATH, written by %s\nexport PATH="$PATH:%s"\n' \
        "${HERE}/install.sh" "${HERE}/bin" >"${PROFILE}" 2>/dev/null; then
        echo "cannot write ${PROFILE}; add this line to ~/.bashrc instead:"
        echo "  export PATH=\"\$PATH:${HERE}/bin\""
        exit 1
    fi
    echo "YANC tools: ${HERE}/bin, on the PATH of every new MSYS2 terminal (${PROFILE})"
else
    DEST=${PREFIX:-${HOME}/.local}/bin
    mkdir -p "${DEST}"
    for t in yanc cmmcomp cppcomp asmcomp leancomp vhdlcomp gen_gtkw comp2gtkw; do
        if [ "${1:-}" = "--uninstall" ]; then
            rm -f "${DEST}/${t}"
        else
            printf '#!/bin/sh\n# YANC launcher, written by %s\nexec "%s" "$@"\n' "${HERE}/install.sh" "${HERE}/bin/${t}" >"${DEST}/${t}"
            chmod +x "${DEST}/${t}"
        fi
    done
    if [ "${1:-}" = "--uninstall" ]; then
        echo "removed the YANC launchers from ${DEST}"
        exit 0
    fi
    echo "YANC tools on ${DEST}"
    case ":${PATH}:" in
        *":${DEST}:"*) ;;
        *) echo "${DEST} is not on your PATH: add  export PATH=\"${DEST}:\$PATH\"  to ~/.profile" ;;
    esac
fi

# What the Quick start takes: Icarus to simulate, GTKWave to look at the
# waveform. Verilator, the faster simulator, is asked for apart.
missing=""
for t in iverilog vvp gtkwave; do
    if command -v "${t}" >/dev/null 2>&1; then echo "[found]   ${t}: $(command -v "${t}")"; else missing="${missing} ${t}"; fi
done
vl_missing=""
for t in verilator make g++ python3; do
    command -v "${t}" >/dev/null 2>&1 || vl_missing="${vl_missing} ${t}"
done
if [ "${MSYS2}" = 1 ] && [ ! -f "${MINGW_PREFIX:-/ucrt64}/include/lz4.h" ]; then
    vl_missing="${vl_missing} lz4"
fi
# MSYS2's gcc ships libatomic apart since 16.2.0-9, and Verilator's simulator links it
if [ "${MSYS2}" = 1 ] && [ ! -f "${MINGW_PREFIX:-/ucrt64}/lib/libatomic.dll.a" ]; then
    vl_missing="${vl_missing} libatomic"
fi
[ -z "${vl_missing}" ] && echo "[found]   verilator: $(command -v verilator)"
# Yosys (optional): with it, yanc --lean synthesizes the processor and the
# dedicated circuit and says how much logic each takes
ys_missing=""
if command -v yosys >/dev/null 2>&1; then echo "[found]   yosys: $(command -v yosys)"; else ys_missing=1; fi

if [ "${MSYS2}" = 1 ]; then
    if [ "${MSYSTEM:-}" != UCRT64 ]; then
        echo "note: this is MSYS2's ${MSYSTEM:-MSYS} terminal; YANC's simulators come from UCRT64:"
        echo "      open the \"MSYS2 UCRT64\" terminal and run ./install.sh there."
        exit 0
    fi
    P=${MINGW_PACKAGE_PREFIX:-mingw-w64-ucrt-x86_64}
    pk=""
    case "${missing}" in *iverilog* | *vvp*) pk="${pk} ${P}-iverilog" ;; *) ;; esac
    case "${missing}" in *gtkwave*) pk="${pk} ${P}-gtkwave" ;; *) ;; esac
    if [ -n "${pk}" ]; then
        echo "missing:${missing}"
        printf "install them now with  pacman -S%s ? [y/N] " "${pk}"
        ans=""
        read -r ans || ans=""
        # shellcheck disable=SC2086 # the words are the packages
        case "${ans}" in y | Y) pacman -S --needed --noconfirm ${pk} ;; *) ;; esac
    fi
    if [ -n "${vl_missing}" ]; then
        vk="${P}-verilator ${P}-lz4 ${P}-libatomic make ${P}-gcc ${P}-python"
        echo "Verilator, the faster simulator (optional), lacks:${vl_missing}"
        printf "install it now with  pacman -S %s ? [y/N] " "${vk}"
        ans=""
        read -r ans || ans=""
        # shellcheck disable=SC2086 # the words are the packages
        case "${ans}" in y | Y) pacman -S --needed --noconfirm ${vk} ;; *) ;; esac
    fi
    if [ -n "${ys_missing}" ]; then
        echo "Yosys (optional) is missing: with it, yanc --lean compares the logic of the processor and of the dedicated circuit."
        printf "install it now with  pacman -S %s ? [y/N] " "${P}-yosys"
        ans=""
        read -r ans || ans=""
        case "${ans}" in y | Y) pacman -S --needed --noconfirm "${P}-yosys" ;; *) ;; esac
    fi
    echo "Open a NEW UCRT64 terminal and type: yanc -h"
else
    [ -n "${missing}" ] && echo "missing:${missing}  (install iverilog and gtkwave with your package manager, e.g. sudo apt install iverilog gtkwave)"
    [ -n "${vl_missing}" ] && echo "Verilator, the faster simulator (optional), lacks:${vl_missing}  (e.g. sudo apt install verilator make g++ python3)"
    [ -n "${ys_missing}" ] && echo "Yosys (optional) is missing: with it, yanc --lean compares the logic of the processor and of the dedicated circuit  (e.g. sudo apt install yosys)"
    case ":${PATH}:" in
        *":${DEST}:"*) echo "try: yanc -h" ;;
        *) ;;
    esac
fi
