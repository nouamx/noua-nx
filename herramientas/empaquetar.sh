#!/bin/bash
# Arma entrega/noua-nx-<versión>.zip con lo ya compilado.
# PUBLICA=1: el de GitHub, en entrega/publica, sin la clave de actualización ni los sonidos de Wii U (son de Nintendo).
set -eo pipefail
. "$(dirname "$0")/entorno.sh"; cd "$OBRA"
V="$(sed -n 's/.*kVersion = "\([^"]*\)".*/\1/p' comun/include/comun/version.hpp)"; grep -q "\"$V\"" xmake.lua || { echo "La versión no coincide con xmake.lua"; exit 1; }
for t in servicio menu cargador activador; do xmake b "$t" >/dev/null || { echo "No compila: $t"; exit 1; }; done
E="$RAIZ/entrega"; [ "$PUBLICA" = 1 ] && E="$E/publica"; C="$OBRA-sd"; rm -rf "$C"; mkdir -p "$E" "$C"
for t in servicio menu; do xmake install -o "$C" --root "$t" >/dev/null; done
B="$C/switch/noua-nx"; mkdir -p "$B/shaders"
cp build/recursos/shaders/*.dksh "$B/shaders/"
cp -R recursos/fonts recursos/icons recursos/certs recursos/sonidos recursos/wallpapers recursos/idiomas "$B/"
P=vidrio,seco,wiiu; if [ "$PUBLICA" = 1 ]; then rm -rf "$B/sonidos/wiiu"; P=vidrio,seco; fi
cp "build/cross/aarch64/release/noua nx.nro" "$B/noua-nx.nro"
cp LICENSE THIRD_PARTY_NOTICES.md "$RAIZ/LEEME.txt" "$B/"
K="$RAIZ/herramientas/clave-ota.txt"; [ -s "$K" ] || openssl rand -hex 32 > "$K" # con ella firma repartir.py; debe ser siempre la misma
[ "$PUBLICA" = 1 ] || cp "$K" "$B/clave-ota.txt" # sin ella, la consola se actualiza desde GitHub
[ "$PUBLICA" = 1 ] || echo "Versión de prueba: deja elegir el idioma en Ajustes > Apariencia" > "$B/pruebas.txt"
find "$C" -name .DS_Store -delete
for f in atmosphere/contents/0100000000001000/exefs.nsp switch/noua-nx/bin/menu/main switch/noua-nx/bin/menu/main.npdm switch/noua-nx/noua-nx.nro switch/noua-nx/shaders/noua_glass_fsh.dksh switch/noua-nx/shaders/noua_lente_fsh.dksh switch/noua-nx/fonts/Inter-700.ttf switch/noua-nx/icons/gear.png switch/noua-nx/wallpapers/noua.jpg $(for q in ${P//,/ }; do for a in navigation tab_transition activation confirm show_modal hide_modal launch_game toggle_on toggle_off; do echo switch/noua-nx/sonidos/$q/$a.wav; done; done); do [ -s "$C/$f" ] || { echo "FALTA $f"; exit 1; }; done
Z="$E/noua-nx-$V.zip"; rm -f "$E"/*.zip; (cd "$C" && zip -qrX "$Z" atmosphere switch); unzip -tq "$Z"; ls -lh "$Z"; unzip -l "$Z"; shasum -a 256 "$Z"
