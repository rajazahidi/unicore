#!/bin/sh
# Executes x86_64/x86 Windows .exe via Kron4ek Wine WoW64 inside an isolated x86_64 glibc runtime.
set -eu

RT="${UNICORE_X86_64_WIN32_DIR:-/usr/share/unicore/x86_64-win32}"
export LD_LIBRARY_PATH="${RT}/sysroot/lib/x86_64-linux-gnu:${RT}/opt/wine/lib/wine/x86_64-unix${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export WINELOADER="${RT}/opt/wine/bin/wine"
export WINESERVER="${RT}/opt/wine/bin/wineserver"
export WINEDLLPATH="${RT}/opt/wine/lib/wine/x86_64-unix:${RT}/opt/wine/lib/wine/x86_64-windows:${RT}/opt/wine/lib/wine/i386-windows"

if [ -d "${RT}/sysroot/lib/x86_64-linux-gnu/dri" ]; then
    export LIBGL_DRIVERS_PATH="${RT}/sysroot/lib/x86_64-linux-gnu/dri"
fi

if [ "${LIBGL_ALWAYS_SOFTWARE:-0}" = "1" ] && [ -f "${RT}/sysroot/share/vulkan/icd.d/lvp_icd.x86_64.json" ]; then
    export VK_ICD_FILENAMES="${RT}/sysroot/share/vulkan/icd.d/lvp_icd.x86_64.json"
fi

case "${0##*/}" in
    wineserver)
        exec "${RT}/opt/wine/bin/wineserver" "$@"
        ;;
    wineboot|winecfg)
        exec "${RT}/opt/wine/bin/wine" "${0##*/}" "$@"
        ;;
    *)
        exec "${RT}/opt/wine/bin/wine" "$@"
        ;;
esac
