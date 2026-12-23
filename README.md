# nouaNX

Un launcher personalizado para Switch con Atmosphère. nouaNX reemplaza el menú HOME por uno hecho de vidrio:
tus juegos en tarjetas esmeriladas que dejan ver el fondo, animaciones suaves con rebote y todo pensado para que tu
consola se vea y se sienta como tuya.

![La pantalla de inicio](docs/inicio.png)

| Pantalla de bloqueo | Panel rápido |
|---|---|
| ![La pantalla de bloqueo](docs/bloqueo.png) | ![El panel rápido](docs/panel.png) |

![La información de un juego](docs/juego.png)

Hecho y probado en una Switch Lite con sistema 23.0.1 y Atmosphère 1.12.1.

> **Importante.** Con una consola modificada no entres a la eShop ni a otros servicios de Nintendo: pueden
> bloquearla. nouaNX no se conecta a los servidores de Nintendo.

## Qué trae

- Juegos, homebrew y apps del sistema en tres pestañas, con miniatura, carátula y fondo que puedes cambiar
  (de SteamGridDB, GameTDB o tus propias imágenes).
- Tiempo de juego.
- Pantalla de bloqueo con tu foto, el juego en pausa o el color del tema.
- Botón − personalizable: abre el juego, homebrew o app del sistema que tú elijas.
- Fondo de pantalla de nouaNX incluido, y puedes poner el tuyo desde el Álbum o la carpeta `wallpapers`.
- Panel rápido personalizable: brillo, volumen, Wi-Fi, modo avión, Bluetooth, tema, reiniciar o entrar a hekate.
  Cada opción puede ir como botón, como acceso o quedar oculta, en el orden que quieras.
- Ajustes en grande, con las secciones a la izquierda: Apariencia, Panel rápido, Juegos y homebrew, Internet y
  Bluetooth, Pantalla y sonido, Controles, Energía, Usuarios y Acerca de la consola.
- Temas claro, oscuro, automático, adaptativo al juego y personalizado.
- Homebrew dentro de un juego (con toda la memoria) o sobre el Álbum.
- Dos paquetes de sonidos (puedes agregar más manualmente).
- Se actualiza desde la consola: busca una versión nueva en el primer desbloqueo del día y cada vez que abres el panel rápido.
  Un camino en azul (la cápsula de la batería, Acerca de la consola, Actualizaciones) te lleva hasta ella, y el
  panel rápido muestra cómo va la descarga.
- La luz del botón HOME avisa de las actualizaciones, también en la Switch Lite: parpadea si hay una nueva, respira
  mientras se descarga y queda fija cuando está lista. Se activa o desactiva en Ajustes > Apariencia.

## Instalar

1. Descarga `noua-nx-<versión>.zip` de [Releases](../../releases/latest).
2. Apaga la consola y pon la tarjeta SD en tu computadora.
3. Guarda una copia de `atmosphere/contents/0100000000001000`, si existe.
4. Copia las carpetas `atmosphere` y `switch` del zip a la raíz de la tarjeta y acepta reemplazar.
5. Enciende la consola.

Para volver al menú de Nintendo: Ajustes > Acerca de la consola > Desactivar nouaNX. Si la pantalla queda negra, borra
`atmosphere/contents/0100000000001000` de la tarjeta. Más detalles en [LEEME.txt](LEEME.txt).

## Sugerencias y errores

¿Encontraste un error o quieres que nouaNX haga algo más? Cuéntamelo en
[Issues](https://github.com/nouamx/nouaNX/issues) y lo reviso para una próxima versión.

## Licencia

GPL-3.0 ([LICENSE](LICENSE)). nouaNX deriva de [CardsNX](https://github.com/ad3333m/CardsNX), HomeNX y
[SwitchU](https://github.com/PoloNX/SwitchU). Los créditos de cada parte están en
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

nouaNX no tiene relación con Nintendo. Nintendo Switch es una marca de Nintendo.
