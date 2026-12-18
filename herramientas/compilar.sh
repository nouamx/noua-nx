#!/bin/bash
# Compila noua nx: cargador, servicio y menú.   uso: compilar.sh [cargador activador servicio menu]
set -eo pipefail
. "$(dirname "$0")/entorno.sh"; sincronizar; cd "$OBRA"
C="$(ls -d $XMAKE_GLOBALDIR/.xmake/packages/c/cmake/*/*/bin/cmake 2>/dev/null | head -1 || true)"; [ -z "$C" ] || export PATH="$(dirname "$C"):$PATH"
if [ ! -f build/.listo ]; then xmake f -c -y -p cross -a aarch64 -m release --toolchain=devkita64; mkdir -p build; touch build/.listo; fi
R=build/cross/aarch64/release
for t in ${@:-cargador activador servicio menu}; do
    xmake b -j8 "$t"
    if [ "$t" = cargador ]; then mkdir -p menu/src/generado; python3 herramientas/incrustar.py "$R/noua-nx-cargador.nro" menu/src/generado/cargador.inc; fi
    echo "### $t ok"
done
