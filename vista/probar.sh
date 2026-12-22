#!/bin/bash
# vista/probar.sh <carpeta de salida> "<guion>"
D="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$1"
source "$D/herramientas/entorno.sh" >/dev/null 2>&1
NL="$(ls -d "$XMAKE_GLOBALDIR"/.xmake/packages/n/nlohmann_json/*/*/include 2>/dev/null | head -1)" # (lo baja xmake al compilar para la consola)
clang++ -std=c++20 -O1 -g -fsanitize=address,undefined -w -I"$D" -I"$NL" "$D/vista/main.cpp" "$D/noua-nx/menu/src/Ui.cpp" -framework OpenGL -framework CoreText -framework CoreGraphics -framework ImageIO -framework CoreFoundation -o "$1/vista" && "$1/vista" "$D/noua-nx" "$1" "$2"
