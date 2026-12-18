# Se compila en una ruta sin espacios: los Makefile de devkitPro no los admiten.
export RAIZ="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")/.." && pwd)"
export BASE="${BASE:-${TMPDIR:-/tmp}/noua-nx-obra}"
export OBRA="$BASE/nx" XMAKE_GLOBALDIR="$BASE/noua-xmake" XMAKE_COLORTERM=nocolor
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$RAIZ/herramientas:$DEVKITPRO/tools/bin:$PATH"
sincronizar() { mkdir -p "$OBRA" && rsync -a --delete --exclude build --exclude .xmake --exclude 'libstratosphere/lib' --exclude 'libstratosphere/build' --exclude generado "$RAIZ/noua-nx/" "$OBRA/"; }
