// nouaNX: lo que se guarda en config/noua-nx/ajustes.json.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <vector>
#include <string>

namespace bib {

inline constexpr const char* kConfig = "sdmc:/config/noua-nx/";
inline constexpr const char* kFondo = "sdmc:/config/noua-nx/fondo.bin";
inline constexpr const char* kAjustes = "sdmc:/config/noua-nx/ajustes.json"; // (el servicio lee "bloqueo")

struct Ajustes {
    int tema = 1;                                // los de noua::tono: 0 transparente, 1 oscuro, 2 automático, 3 claro, 10 adaptativo, 11 personalizado, 12 transparente y oscuro
    int matiz = 205, saturacion = 75, brillo = 85; // el color personalizado: 0..359, 0..100, 0..100
    bool alfabetico = false, alfabeticoHb = true; // los juegos y, aparte, los homebrew: por nombre, o los más recientes primero
    int vistaBloqueo = 2;                          // 0 el juego, 1 la pantalla de inicio, 2 el color del tema, 3 la foto
    bool fotoInicio = false;                       // la foto también (o solo) es el fondo del inicio
    bool luzHome = true;                           // la luz del botón HOME avisa de las actualizaciones
    int ultimaBusqueda = 0;                        // el día (aaaammdd) en que se buscó la última actualización
    int fallosBusqueda = 0;                        // búsquedas automáticas fallidas ese día (a las 3 se deja)
    bool fondoNoua = false;                        // el wallpaper de nouaNX ya se copió a la carpeta wallpapers
    std::string foto;                              // de dónde salió; lista para usarse está en kFondo
    bool bloqueo = true, movimiento = true, reloj24 = true, ampm = true, sonidos = true;
    bool verTiempo = true;                       // el tiempo jugado de cada juego
    int vistaInicio = 0;                         // 0: una tarjeta grande y las demás cuadradas; 1: tarjetas verticales con su carátula
    bool tocarDesbloquea = true;                 // en la pantalla de bloqueo, tocar la pantalla desbloquea
    int tiempoBloqueo = 2;                       // en la pantalla de bloqueo, a cuánto se suspende (kTiempoBloqueo); fuera de ella manda la de la consola
    bool soloBloquea = false;                    // el botón de bloqueo: primero bloquea y otra vez apaga (también la lee el servicio)
    std::map<std::string, std::string> sonido;   // de qué paquete es cada uno (los que no están, del seco)
    std::string clave;                           // SteamGridDB
    std::string usuario, uid;                    // quién juega: nombre y cuenta (32 hex)
    std::map<std::string, std::string> nombres;  // cambiados: id o ruta -> nombre
    std::set<std::string> fijos, miniaturas, caratulas, enJuegos, ocultos;
    std::string menos, menosNombre;              // el botón −: id o ruta de lo que abre ("" = el menú de homebrew), y cómo se llama
    std::set<std::string> rapido{"brillo", "volumen", "wifi", "avion", "sonidos", "reiniciar", "tema", "orden", "controles", "suspender"}; // lo que sale en el panel rápido
    std::set<std::string> rapidoBoton{"wifi", "avion", "sonidos", "reiniciar"}; // de eso, lo que va como botón
    std::vector<std::string> rapidoOrden;        // en qué orden; vacío: como viene
    std::string ultimo;                          // la última tarjeta abierta
    std::string hbRuta, hbPrestado;              // el homebrew abierto y el juego que le presta su memoria
    std::uint64_t huellaNro = 0;
    long long listas = 0;                        // cuándo se leyeron
    std::string fuente;                          // de dónde se actualiza ("" = la computadora que conteste en la red)
    bool musica = true;                          // la música de fondo (si hay canciones en noua_nx/musica)
    int volMusica = 50;                          // 0..100
    std::string musicaPista;                     // la que sonaba al cerrarse el menú, y en qué segundo: ahí sigue al volver
    double musicaSeg = 0;
    bool musicaPausa = false;
    bool verHomebrew = true;                     // la pestaña Homebrew del inicio                    // la pausó el usuario: sigue en pausa al volver
    std::string idioma;                          // "" = el de la consola; si no, "es", "en" o "pt"
    bool desarrollador = true;                   // con pruebas.txt: apagado, se ve como la versión pública
    bool soloLectura = false;                    // modo mínimo: no se toca lo guardado

    bool cargar();                               // false: no había (la primera vez)
    void guardar() const;
    int color(int hora) const { return tema != 2 && tema != 12 ? tema : hora < 8 || hora >= 20 ? 1 : tema == 2 ? 3 : 0; }
};

} // namespace bib
