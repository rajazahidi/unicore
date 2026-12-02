#!/bin/sh
# Executes x86_64/x86 Windows .exe via Kron4ek Wine WoW64 inside an isolated x86_64 glibc runtime.
set -eu

RT="${UNICORE_X86_64_WIN32_DIR:-/usr/share/unicore/x86_64-win32}"
LD="${RT}/sysroot/lib/ld-linux-x86-64.so.2"
LIBPATH="${RT}/sysroot/lib/x86_64-linux-gnu:${RT}/opt/wine/lib/wine/x86_64-unix"

export WINELOADER="${RT}/run-wine-x86_64.sh"
export WINESERVER="${RT}/wineserver"
export WINEDLLPATH="${RT}/opt/wine/lib/wine/x86_64-unix:${RT}/opt/wine/lib/wine/x86_64-windows:${RT}/opt/wine/lib/wine/i386-windows"

if [ -d "${RT}/sysroot/lib/x86_64-linux-gnu/dri" ]; then
    export LIBGL_DRIVERS_PATH="${RT}/sysroot/lib/x86_64-linux-gnu/dri"
fi

if [ "${LIBGL_ALWAYS_SOFTWARE:-0}" = "1" ] && [ -f "${RT}/sysroot/share/vulkan/icd.d/lvp_icd.x86_64.json" ]; then
    export VK_ICD_FILENAMES="${RT}/sysroot/share/vulkan/icd.d/lvp_icd.x86_64.json"
fi

case "${0##*/}" in
    wineserver)
        exec "${LD}" --library-path "${LIBPATH}" "${RT}/opt/wine/bin/wineserver" "$@"
        ;;
    wineboot|winecfg)
        exec "${LD}" --library-path "${LIBPATH}" "${RT}/opt/wine/bin/wine" "${0##*/}" "$@"
        ;;
    *)
        exec "${LD}" --library-path "${LIBPATH}" "${RT}/opt/wine/bin/wine" "$@"
        ;;
esac
