#!/bin/bash
# vista/probar.sh <carpeta de salida> "<guion>"
D="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$1"
clang++ -std=c++20 -O1 -g -fsanitize=address,undefined -w -I"$D" "$D/vista/main.cpp" "$D/noua-nx/menu/src/Ui.cpp" -framework OpenGL -framework CoreText -framework CoreGraphics -framework ImageIO -framework CoreFoundation -o "$1/vista" && "$1/vista" "$D/noua-nx" "$1" "$2"
