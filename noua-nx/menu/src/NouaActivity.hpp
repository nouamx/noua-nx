// nouaNX: une la pantalla (Ui) con el Switch.
#pragma once
#include "Luz.hpp"
#include "Ui.hpp"
#include "Audio.hpp"
#include "Library.hpp"
#include "Ajustes.hpp"
#include "Ota.hpp"
#include <nxui/Activity.hpp>
#include <nxui/core/Font.hpp>
#include <nxui/core/Renderer.hpp>
#include <nxui/core/Texture.hpp>
#include "AppletLauncher.hpp"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

namespace noua {

class LienzoNx;

class NouaActivity final : public nxui::Activity, private Consola {
public:
    NouaActivity(std::uint64_t suspendido = 0, bool abierta = false, bool arranque = false);
    ~NouaActivity() override;
    void setWakeStart(bool w) { m_despierta = w; }

    bool onCreate() override;
    void onDestroy() override;
    void onUpdate(float dt) override;
    void onAfterPresent(nxui::Renderer&) override;
    bool wantsFullRate() const override;
    bool supportsDeepIdle() const override { return true; }

private:
    enum Que { Icono, Alta, Paisaje, Datos };
    struct Pedido { bib::Game g; Que que; bool propia; std::uint32_t gen; std::string accion; };
    struct Llegada { std::uint64_t id = 0; Que que = Icono; std::uint32_t gen = 0; std::vector<std::uint8_t> px; int w = 0, h = 0; Ficha ficha; noua::C color[2]; bool hayColor = false; };
    struct Imagen { std::unique_ptr<nxui::Texture> t; bool pedida = false; std::uint32_t gen = 0; float usada = 0, reintenta = 0; int fallos = 0; };
    struct Artes { Imagen i[3]; noua::C color[2]; bool hayColor = false; Ficha ficha; bool fichaPedida = false; };
    struct Listas { std::vector<bib::Game> juegos, apps; std::uint64_t hash = 0; bool ok = false; };
    struct UsuarioPx { bib::User u; std::vector<std::uint8_t> px; int w = 0, h = 0; };
    struct Eleccion { // ‹ › en Carátula o Fondo
        std::uint64_t id = 0;
        Arte cual = Arte::Caratula;
        bool lista = false, sucia = false;
        int i = 0, pide = 0;
        float espera = 0;
        std::vector<bib::TitleChoice> v;
        std::future<std::vector<bib::TitleChoice>> trabajo;
        std::unique_ptr<nxui::Texture> vista;
    };

    // Consola
    Tex cuadrada(const Elem& e) override;
    Tex alta(const Elem& e) override;
    Tex soloAlta(const Elem& e) override;
    Tex paisaje(const Elem& e) override;
    bool colores(const noua::Elem& e, noua::C out[2]) override;
    Ficha ficha(const Elem& e) override;
    Estado estado() override;
    std::uint64_t milis() override { return noua::Luz::ms(); }
    std::function<bool()> camino() { return [this] { return m_ota == Ota::Hay || m_ota == Ota::Bajando || m_ota == Ota::Lista; }; } // las filas que llevan a actualizar, en azul
    std::uint64_t abierto() override;
    std::string nombreAbierto() override;
    bool lanzar(const Elem& e) override;
    bool reanudar() override;
    void cerrarJuego(std::function<void()> luego) override;
    void menos() override;
    std::string nombreMenos() override;
    void menuHomebrew();
    void hbConJuego(const std::string& ruta, const std::string& nombre); // con un juego en pausa: cerrarlo (toda la memoria) o no

    std::string puedeAbrir(const Elem& e) override;
    void apariencia(const Elem& e, Arte q, int d) override;
    std::string aparienciaTexto(const Elem& e, Arte q) override;
    void restablecer(const Elem& e) override;
    void renombrar(const Elem& e) override;
    void fijar(const Elem& e) override;
    void mostrarEnJuegos(const Elem& e) override;
    void ocultar(const Elem& e) override;
    void desbloqueada() override;
    void borrar(const Elem& e) override;
    void finOpciones(const Elem& e) override;
    void refrescaRapido() override;
    std::vector<Fila> panelRapido() override;
    void rapidoAbierto() override;
    void abrirAjustes() override { ajustes(); }
    std::vector<Fila> panelUsuarios() override;
    std::string usuario() override { return m_aj.usuario; }
    void sonido(const char* cual) override { m_audio.play(cual); }

    void dibujar(nxui::Renderer& r);
    void entradas(float dt);
    void tiempoDeBloqueo();
    void obrero(int i);
    void estadoHilo();
    void hacer(const Pedido& p, Llegada& l);
    Imagen& pedir(const Elem& e, Que q);
    void recibir();
    void soltar(std::unique_ptr<nxui::Texture> t); // se borra cuando ya nadie la dibuja
    void limpiar();
    void olvidar(std::uint64_t id, Que q);
    void pedirListas(bool todo);
    void publicar();
    void pedirTiempos();
    void pedirUsuarios();
    void ponerUsuario(bib::AccountUidLike uid, const std::string& nombre);
    const bib::Game* juego(std::uint64_t id) const;
    std::string llave(const bib::Game& g) const;
    void usado(std::uint64_t id);
    void abrirNro(const std::string& ruta, bool applet);
    std::uint64_t anfitrion() const;
    void ajustes();
    void ajRed();
    void ajAudifonos();
    void ajPantalla();
    void ajSonido();
    void ajPaquetes();                         // de qué paquete es cada sonido
    void buscarPaquetes();
    std::string paquete(const std::string& accion) const;
    bib::Audio::Rutas rutasSonido(const std::string& accion = "") const; // "" = todos
    void ajControles();
    void ajFecha();
    void ajEnergia();
    void ajCaratulas();
    void ajActualizar();
    void ajAcerca(bool entra = true); // entra: viene de afuera (busca actualización); false: regresa de un subpanel o se refresca
    void reiniciar();
    void pedirClave();
    void ponerTema();
    Fila filaTema(std::function<void()> atras);
    void elegirTema(std::function<void()> atras);
    void ajBloqueo();
    void desactivar();
    void ajColor(std::function<void()> atras);
    noua::C colorPropio() const;
    Fila filaOrden(bool homebrew);
    Fila filaBrillo();
    void otaBuscar(bool callada);
    void otaBajar();
    std::string otaFuente() const;
    void otaPaso();
    void aplicarEleccion();
    void nuevaEleccion(const Elem& e, Arte q);
    static Que que(Arte q) { return q == Arte::Miniatura ? Icono : q == Arte::Caratula ? Alta : Paisaje; }
    void bombear();
    AppletLauncher m_lanzador;
    Ui m_ui{*this};
    std::unique_ptr<LienzoNx> m_lienzo;
    std::shared_ptr<nxui::Widget> m_pintor;
    bib::Ajustes m_aj;
    bib::Audio m_audio;
    std::vector<std::pair<std::string, std::string>> m_paquetes; // clave y nombre
    std::vector<bib::Game> m_juegos, m_apps, m_sis;
    std::map<std::uint64_t, Artes> m_arte;
    std::vector<std::pair<float, std::unique_ptr<nxui::Texture>>> m_adios;
    Eleccion m_el;
    std::future<bool> m_guarda;
    std::uint64_t m_guardaId = 0;
    Arte m_guardaCual = Arte::Caratula;

    std::mutex m_mu;
    std::condition_variable m_cv;
    std::deque<Pedido> m_pedidos;
    std::deque<Llegada> m_llegadas;
    std::vector<std::thread> m_hilos;
    std::atomic<bool> m_fin{false}, m_redLista{false}, m_dormida{false}, m_24{true};
    int m_dormirEn = 0; // al irse a dormir: cuántos cuadros faltan (antes se dibuja el bloqueo)
    bool m_red = false;
    std::string m_clave;
    Estado m_est, m_estNuevo;
    bool m_estFresco = false;

    std::future<Listas> m_listasJob;
    std::future<std::map<std::uint64_t, bib::PlayTotal>> m_tiemposJob;
    std::future<std::vector<UsuarioPx>> m_usuariosJob;
    std::future<std::uint32_t> m_borraJob;
    std::uint64_t m_borraId = 0;
    std::string m_borraNombre;
    bool m_listasOtra = false;
    float m_listasEn = -1;
    float m_calma = 0;  // cuánto lleva esperando a que la pantalla se quede quieta

    bib::AccountUidLike m_uid;
    struct Persona { bib::AccountUidLike uid; std::string nombre; std::unique_ptr<nxui::Texture> foto; };
    std::vector<Persona> m_personas;
    bib::QuickStatus m_rapido;
    bib::ConsoleSettings m_cs;
    int m_volumen = -1;
    struct Rapido { bib::QuickStatus q; int vol = -1, tope = 0; AudioTarget sal = AudioTarget_Speaker; };
    void medir();
    void ajRapido();
    void ajJuegos();
    void moverRapida(const std::string& k, const std::string& a);
    std::vector<std::string> ordenRapido() const;
    Fila filaRapida(const std::string& k);
    std::vector<std::string> personalizables() const; // las del panel rápido que se pueden poner, quitar y mover
    void limitarRapido();                              // hasta 4 botones y 4 accesos
    void abrirMusica(std::function<void()> atras = nullptr); // el reproductor: la canción, sus botones y la lista
    std::function<void()> m_musicaAtras;
    std::string firmaMusica() const;   // si cambia, el reproductor se vuelve a armar
    std::string m_firmaMusica;
    std::string m_cancionPanel;                        // la canción que dice el panel rápido: si cambia, se vuelve a armar
    std::string m_mueve;                       // Panel rápido: la opción que se está moviendo
    // La foto del usuario como fondo
    struct Foto { std::string ruta, nombre; bool captura = false; std::unique_ptr<nxui::Texture> t; };
    struct Cruda { std::vector<std::uint8_t> px; int w = 0, h = 0; std::string ruta; };
    Tex foto() override { return m_foto.get(); }
    void verFondo();                           // pasa lo elegido a la pantalla y pide la foto si hace falta
    void usarFoto(bool inicio);
    void fondoNoua(bool primera);
    void ponerFoto(const std::string& ruta, bool inicio);
    void ajFotos(bool inicio);
    void pasoFotos();
    std::unique_ptr<nxui::Texture> m_foto;
    std::future<Cruda> m_fotoJob;              // la que se prepara; ruta vacía: era la guardada
    bool m_fotoInicio = false, m_fotoNueva = false, m_fotosVistas = false, m_fotosPara = false;
    std::vector<Foto> m_fotos;                 // las que se pueden elegir, mientras se ve su panel
    std::deque<Cruda> m_fotosPx;               // sus miniaturas (m_mu)
    std::vector<Foto> m_fotosNuevas;           // (m_mu)
    bool m_fotosListas = false;                // (m_mu)
    std::atomic<bool> m_fotosCorta{false};
    std::future<void> m_fotosJob;
    void ajInicio();
    void ajMenos();
    void ajMenosDe(int pagina);
    const bib::Game* elegidoMenos() const;
    bool m_repasa = false;                     // volver a armar las listas al cerrar las opciones
    std::uint64_t m_antesOcultos = 0;          // lo que estaba elegido antes de ver los ocultos
    void apagar();
    void energia();
    void oirVolumen(float dt);
    Fila filaVolumen();
    float m_volEn = 0;
    bool m_audctl = false;
    std::vector<std::string> canciones() const; // las de noua_nx/musica, en orden
    void ponerMusica();
    void ponerIdioma();
    // Arranque rápido (Arranque.hpp): la imagen del inicio al volver de un juego, y la medición de cada arranque.
    void marca(const char* que);
    bool sinPendientes();
    void medir(float dt);
    std::string m_medidas;                      // " paso=ms" de este arranque
    float m_imagenesEn = -1, m_quietaEn = -1;
    bool m_primerCuadro = false, m_medido = false;
    bool m_pruebas = false;                     // versión de prueba (pruebas.txt): trae el modo desarrollador
    bool dev() const { return m_pruebas && m_aj.desarrollador; } // modo desarrollador: idioma a elegir, sonidos de Wii U y actualizar desde tu computadora
    void ponerDesarrollador(bool si);
    std::atomic<int> m_lengua{0};               // 0 español, 1 inglés, 2 portugués (la fecha la arma otro hilo)                         // empieza, cambia o calla la música según los ajustes          // abierto todo el tiempo: abrirlo y cerrarlo cada 0.12 s atoraba el panel rápido
    std::uint64_t m_cuadro0 = 0, m_dibujo0 = 0; // para el registro de cuadros lentos
    int m_subidas = 0;              // imágenes subidas en este cuadro
    std::vector<std::string> m_lentos; float m_lentosEn = 0;
    void lento(float msUpd, float msDib);
    std::uint64_t m_medT = 0, m_medC = 0;
    std::string m_medMem, m_medFps;
    std::future<Rapido> m_rapidoJob;
    void ponerRapido(const Rapido& r) { m_rapido = r.q; m_volumen = r.vol; m_volTope = r.tope; m_volSal = r.sal; }
    int m_toques = 0, m_toquesJob = 0, m_volTope = 0; // toques: si se movió algo mientras se leía, vale lo del dedo
    AudioTarget m_volSal = AudioTarget_Speaker;

    std::uint64_t m_susp = 0, m_volverA = 0;
    bool m_corre = false, m_arranque = false, m_despierta = false, m_marcado = false, m_audioOn = false;
    float m_t = 0, m_repite = 0, m_borra = 0;
    float m_lentoDesde = 0; int m_lentoN = 0; bool m_avisoLento = false; // cuadros lentos con algo en pausa: ¿lo traba?
    std::uint64_t m_quieta = 0;  // desde cuándo (tick) nadie toca nada mientras se ve nouaNX
    bool m_sinAutoSuspender = false; // la de la consola, apagada mientras se ve nouaNX (los tiempos los lleva ella)
    bool m_quietaBloq = false;   // si m_quieta cuenta en el bloqueo o fuera de él
    int m_repiteB = -1;
    std::uint64_t m_despertoEn = 0; // al despertar: el botón que la despertó no la vuelve a dormir
    bool m_tocaDiaria = false; // se desbloqueó (o, sin bloqueo, se abrió o despertó): toca la búsqueda del día si no se hizo hoy
    bool m_rMantiene = false; float m_rLleva = 0; // R mantenido: Ajustes
    bool m_toque = false;
    std::function<void()> m_alCerrar;
    bool m_creada = false;
    std::atomic<int> m_hora{-1};
    bool m_bt = false;
    struct { int anio = 2026, mes = 1, dia = 1, hora = 0, minuto = 0; bool sola = true; } m_fecha;

    enum class Ota { Nada, Buscando, Hay, Bajando, Lista } m_ota = Ota::Nada;
    bool m_otaRapida = false;                  // la que está lista se instala sin reiniciar la consola
    ota::Version m_otaV;
    std::string m_otaMsg;
    std::future<std::string> m_otaJob;
    std::future<void> m_otaLimpia;
    std::atomic<int> m_otaPor{0};
    int m_otaVisto = -1;
    std::atomic<bool> m_otaCorta{false};
    bool m_otaCallada = false;
    bool m_acercaRapido = false;  // Acerca se abrió desde el panel rápido: B vuelve ahí, no a Ajustes
    std::string m_actRapido;      // Actualizaciones, igual: la opción del panel rápido de donde se vino; vacío, de Acerca
    void abrirRapido(const std::string& en) { // y queda elegida la opción de donde se salió
        refrescaRapido();
        auto r = panelRapido();
        int i = 0;
        for (size_t k = 0; k < r.size(); ++k) if (r[k].nombre == en) i = static_cast<int>(k);
        m_ui.abrirPanel("Panel rápido", std::move(r), false);
        m_ui.elegirFila(i);
    }
    bool m_otaAcerca = false; // la búsqueda al abrir el panel rápido: no cuenta como intento del día
    float m_otaOtraVez = 0;                    // la búsqueda del día falló: cuándo intentarlo de nuevo
    std::atomic<int> m_dia{0};                 // hoy, aaaammdd
    noua::Luz m_luz;                           // la del botón HOME: avisa de las actualizaciones
};

} // namespace noua
