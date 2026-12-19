# Avisos de terceros

noua nx se distribuye con la licencia GNU General Public License v3.0 ([LICENSE](LICENSE)). Está hecho a partir del
trabajo de otras personas, cada uno con su propia licencia. Los avisos de copyright de los archivos fuente se
conservan como estaban.

## De dónde viene

- **CardsNX** y **HomeNX**, de ad3333m, <https://github.com/ad3333m/CardsNX>, GPL-3.0. noua nx empezó como una
  versión modificada de CardsNX en 2026. El motor de interfaz (`motor/`, nxui), el servicio que
  sustituye al menú HOME (`servicio/`) y partes de `comun/` vienen de ahí, muy cambiados. Varios íconos de
  `recursos/icons` (gear, pad, photo, store, wifi) también son de CardsNX.
- **SwitchU**, de PoloNX, <https://github.com/PoloNX/SwitchU>, GPL-3.0: el proyecto del que partieron HomeNX y
  CardsNX. A su vez se inspiró en **uLaunch**, de XorTroll, <https://github.com/XorTroll/uLaunch>.

- La luz del botón HOME de la Switch Lite (`menu/src/Luz.hpp`) usa el mismo pin y la misma forma de hacerla respirar
  que **JKSV-BACAN**, de ohquebacan, <https://github.com/ohquebacan/JKSV-BACAN>, GPL-3.0, y **Lite-LED+**.

## Bibliotecas

| Componente | Autor | Licencia |
|---|---|---|
| libnx | switchbrew | ISC |
| deko3d | fincs | zlib |
| Atmosphère-libs 1.11.2 (`lib/Atmosphere-libs`) | Atmosphère-NX | GPL-2.0 |
| SDL2, SDL2_mixer, SDL2_ttf | Sam Lantinga y colaboradores | zlib |
| FreeType (dentro de SDL2_ttf) | The FreeType Project | FreeType License |
| libcurl | Daniel Stenberg y colaboradores | curl (estilo MIT) |
| Mbed TLS (dentro de libcurl) | Arm y colaboradores | Apache-2.0 |
| zlib | Jean-loup Gailly, Mark Adler | zlib |
| libwebp | Google | BSD-3-Clause |
| JSON for Modern C++ | Niels Lohmann | MIT |
| stb_image | Sean Barrett | MIT o dominio público |

Las bibliotecas que no vienen en este repositorio las instala devkitPro (<https://devkitpro.org>); el texto completo
de cada licencia viene con su código.

## Letra

- **Inter**, de Rasmus Andersson: SIL Open Font License 1.1.

## Sonidos

`recursos/sonidos/vidrio` y `recursos/sonidos/seco` son de noua nx: los genera `herramientas/sonidos.py`, sin
grabaciones. noua nx también admite un paquete `wiiu` que no viene incluido, porque esos sonidos son de Nintendo.

## Se descarga mientras se usa (no viene incluido)

- Carátulas y fondos de **SteamGridDB** (con la clave de cada usuario), **GameTDB** y **nlib.cc**: pertenecen a
  sus dueños.
