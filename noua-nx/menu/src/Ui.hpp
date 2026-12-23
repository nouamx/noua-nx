// nouaNX: la pantalla de inicio, sin nada propio de la consola.
// Dibuja con un Lienzo y pide cosas a una Consola; así se puede ver también en una computadora.
// Licencia GPL-3.0.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace noua {

struct R { float x = 0, y = 0, w = 0, h = 0; };
struct C { float r = 1, g = 1, b = 1, a = 1; };
using Tex = const void*;
enum Fuente { F192, F33, F30, F24, F21, F20, F20m, F18, F16, F14, kFuentes };

class Lienzo {
public:
    virtual ~Lienzo() = default;
    virtual void fondo(Tex a, Tex b, float mezcla, float par, float velo) = 0; // velo: cuánto se oscurece
    virtual void capa(int n) = 0; // qué copia se usa y se captura: 0 el fondo, 1 un panel, 2 una pregunta
    virtual void capturar() = 0; // lo dibujado hasta ahora pasa a ser lo que se ve tras el cristal
    virtual void cristal(R r, float rad, float tinte, float luz, float alfa, float blanco, float claro, C tono, C tono2, float liso) = 0; // claro: 0 esmerilado, 1 transparente; liso: solo el color, sin lo de atrás
    virtual void lente(R r, float rad, float zoom, float dobla, float alfa) = 0; // una gota transparente: aumenta y dobla lo ya dibujado
    virtual void recorte(const R* r) = 0; // lo siguiente solo se ve dentro de r; nullptr: ya no
    virtual void imagen(Tex t, R r, float rad, float alfa) = 0; // recortada para llenar r
    virtual void caja(R r, C c, float rad) = 0;
    virtual void contorno(R r, C c, float rad, float grosor) = 0;
    virtual void texto(const std::string& s, float x, float cy, Fuente f, C c) = 0;
    virtual float ancho(const std::string& s, Fuente f) = 0;
    virtual void icono(const char* nombre, float cx, float cy, float t, C c) = 0;
};

enum class Bloqueo { Juego, Inicio, Color, Foto }; // lo que se ve tras la pantalla de bloqueo: se guardan en ese orden
enum class Boton { Izq, Der, Arr, Aba, A, B, X, Y, Mas, Menos, L, Rr, ZL, ZR, Home };
enum class Arte { Miniatura, Caratula, Fondo }; // lo que se puede cambiar de una tarjeta
enum class Tipo { Juego, Homebrew, Sistema };

struct Elem {
    std::uint64_t id = 0;
    std::string nombre, sub;     // sub: lo que dice bajo el nombre una app
    std::string accion;          // Sistema: qué abre
    std::uint64_t segundos = 0;  // jugados
    std::uint64_t ultima = 0;    // cuándo se abrió
    Tipo tipo = Tipo::Juego;
    bool fijo = false;
    bool enJuegos = false;       // un homebrew que también sale en Juegos
    bool oculto = false;         // un homebrew que no sale en Homebrew, salvo que se pidan los ocultos
};
// Un tema: el cristal con un ligero color. `vidrio` es oscuro para que las letras blancas se lean.
struct Tono {
    const char* nombre;
    C muestra;          // el color como se ve al elegirlo
    C vidrio;           // a: cuánto pinta
    float claro;        // 0 esmerilado, 1 transparente
};
enum { kTransparente, kOscuro, kAutomatico, kClaro, kAdaptativo = 10, kPersonalizado = 11, kTransOscuro = 12 }; // como se guardan
const Tono& tono(int i);
C deHsv(float h, float s, float v);                                           // h, s, v: 0..1
void aHsv(C c, float& h, float& s, float& v);
bool coloresDe(const std::uint8_t* rgba, int w, int h, C out[2]);             // los dos que dominan; false: no tiene color
struct Ficha { std::string version, tam, lugar; };
struct Usuario { std::string nombre; Tex foto = nullptr; };
struct Estado {
    std::string hora, fecha, bateria;
    bool cargando = false, wifi = true;
    int carga = 100;
    int senal = 3;                // la del Wi-Fi, de 1 a 3
    float descarga = -1;          // una actualización: de 0 a 1 mientras baja, 1 ya lista; -1 ninguna
    bool nueva = false;           // hay una versión nueva, todavía sin bajar
};

struct Fila { // una opción de un panel
    enum Clase { Accion, Barra, Interruptor, Valor, Dato } clase = Accion;
    std::string nombre, sub;
    Tex foto = nullptr;
    int tono = -1;                        // un círculo con el color de ese tema
    bool ancha = false;                   // una foto apaisada, en lugar de la redonda
    bool redonda = false, activa = false, separa = false, queda = false, grupo = false, callada = false; // callada: su acción ya suena; grupo: un Dato que encabeza a los que siguen; queda: el panel no se cierra
    std::function<int()> num;             // Barra: 0..100
    std::function<bool()> si;             // Interruptor
    std::function<std::string()> dice;    // Valor, Dato
    std::function<void(int)> cambia;      // Barra, Valor: -1 / +1
    std::function<void()> pulsa;
    const char* icono = nullptr;          // un botón cuadrado; los que van seguidos comparten renglón
    std::function<C(float)> pinta;        // Barra ancha: su color de 0 a 1
    std::function<void(float)> pon;       // y al tocarla
    bool llena = false;                   // con progreso: se llena la cápsula entera, no una barra fina
    bool roja = false;                    // cierra, borra o apaga: en vidrio rojo
    bool agarra = false;                  // Valor: A hace pulsa (tomarla para moverla) y ← → la cambian
    std::function<bool()> azul;           // el camino a una actualización: en azul, como la cápsula
    std::function<float()> progreso;      // una barra fina abajo, de 0 a 1 (1: lista); < 0, nada
    bool cabeza = false;                  // la primera, en lugar del título: nombre grande, sub abajo y su progreso ("1:24 / 3:41")
    bool fija = false;                    // las últimas: quedan abajo del panel, sin recorrerse con lo demás
    bool arriba = false;                  // las primeras: quedan arriba del panel, y lo demás se desliza abajo de ellas sin taparlas
    bool parrafo = false;                 // Dato: el nombre es un texto largo, en varios renglones
};

class Consola {
public:
    virtual ~Consola() = default;
    virtual Tex cuadrada(const Elem& e) = 0;
    virtual Tex alta(const Elem& e) = 0;
    virtual Tex soloAlta(const Elem& e) { return alta(e); } // la carátula alta, sin caer en el icono: nullptr si no hay
    virtual Tex paisaje(const Elem& e) = 0;
    virtual Tex foto() = 0;                               // la del usuario; nullptr: no hay o viene en camino
    virtual bool colores(const Elem& e, C out[2]) = 0;    // los de su imagen; false: todavía no se sabe o no tiene
    virtual Ficha ficha(const Elem& e) = 0;
    virtual Estado estado() = 0;
    virtual std::uint64_t milis() = 0;                    // el reloj del sistema, en ms: el mismo que usa la luz del botón HOME
    virtual std::uint64_t abierto() = 0;                  // la tarjeta del juego en pausa, 0 = ninguno
    virtual std::string nombreAbierto() = 0;
    virtual bool lanzar(const Elem& e) = 0;               // al terminar la animación
    virtual bool reanudar() = 0;
    virtual void cerrarJuego(std::function<void()> luego) = 0;
    virtual void menos() = 0;                 // el botón −: en Homebrew, ver los ocultos; en lo demás, lo que eligió el usuario
    virtual std::string nombreMenos() = 0;    // lo que eligió
    virtual std::string puedeAbrir(const Elem& e) = 0;    // "" = sí; si no, por qué no
    // Opciones de una tarjeta
    virtual void apariencia(const Elem& e, Arte q, int d) = 0;
    virtual std::string aparienciaTexto(const Elem& e, Arte q) = 0;
    virtual void restablecer(const Elem& e) = 0;
    virtual void renombrar(const Elem& e) = 0;
    virtual void fijar(const Elem& e) = 0;
    virtual void mostrarEnJuegos(const Elem& e) = 0;
    virtual void ocultar(const Elem& e) = 0;              // o volver a mostrarlo en Homebrew
    virtual void desbloqueada() {}                        // se quitó la pantalla de bloqueo
    virtual void borrar(const Elem& e) = 0;
    virtual void finOpciones(const Elem& e) = 0;
    // Paneles
    virtual void refrescaRapido() {} // brillo, volumen, Wi-Fi: se leen sin detener la pantalla
    virtual std::vector<Fila> panelRapido() = 0;
    virtual void rapidoAbierto() {} // se abrió el panel rápido (con R o tocando la cápsula)
    virtual void abrirAjustes() {}                       // la burbuja del engrane, junto a la batería
    virtual std::vector<Fila> panelUsuarios() = 0;
    virtual std::string usuario() = 0;
    virtual void sonido(const char* cual) = 0;
};

struct Muelle {
    float v = 0, t = 0, s = 0;
    void paso(float dt, float k = 210.f, float z = .86f); // z = 1: sin rebote
    void fija(float x) { v = t = x; s = 0; }
    bool quieto(float e = .25f) const;
};

class Ui {
public:
    explicit Ui(Consola& c) : con(c) {}
    void listas(std::vector<Elem> juegos, std::vector<Elem> homebrew, std::vector<Elem> sistema);
    void elegir(std::uint64_t id, int pagina = -1); // sin animar; pagina: buscarlo solo en esa pestaña
    void volverDeJuego(std::uint64_t id);      // la imagen se encoge hasta su tarjeta
    void boton(Boton b);
    const std::string& panelAbierto() const { static const std::string no; return m_panel.abierto ? m_panel.titulo : no; }
    void tocar(float x, float y);
    // El dedo, en píxeles de la pantalla. Se queda en un toque o arrastra lo que haya debajo.
    void dedoBaja(float x, float y);
    void dedoMueve(float x, float y, float dt);
    void dedoSube();
    void paso(float dt);
    void dibujar(Lienzo& l);
    void aviso(const std::string& s);
    void jugar(const Elem& e);                // abre, continúa o pregunta antes de cerrar otro
    void abrirPanel(std::string titulo, std::vector<Fila> f, bool izquierda, std::function<void()> atras = nullptr); // atras: lo que hace B
    void abrirAjustes(std::vector<Fila> secciones);
    int filaElegida() const { return m_panel.i; }
    void elegirFila(int i) { if (i >= 0 && i < static_cast<int>(m_panel.f.size())) m_panel.i = i; }
    void alTeclear(std::function<bool(Boton)> f) { m_panel.tecla = std::move(f); } // del panel abierto; abrir otro lo quita // el panel grande: las secciones a la izquierda y la elegida a la derecha
    const std::string& panel() const { static const std::string nada; return m_panel.abierto ? m_panel.titulo : nada; }
    // El teclado. `f` recibe el texto al terminar; cancelar no avisa.
    void pedirTexto(std::string titulo, std::string guia, std::string inicial, int max, std::function<void(std::string)> f);
    bool enGama() const { return m_panel.abierto && m_panel.i < static_cast<int>(m_panel.f.size()) && m_panel.f[static_cast<size_t>(m_panel.i)].pinta; }
    bool escribiendo() const { return m_tec.abierto; }
    bool hayTexto() const { return !m_tec.texto.empty(); }
    void tema(int cual, C propio = {}, bool deGolpe = false); // kTransparente, kOscuro...
    void ponVerticales(bool v) { verticales = v; colocar(); }
    void bloquear(bool suave = false);
    void desbloquear();
    bool bloqueada() const { return m_bloq; }
    bool rAbreRapido() const { return m_lanza <= 0 && !m_bloq && !m_tec.abierto && !m_menu.abierto && !m_panel.abierto; } // R, aquí, abriría el panel rápido
    void preguntar(std::string titulo, std::vector<Fila> f);
    bool cerrarTodo();                         // true si había algo abierto
    void regresar();                           // no se abrió: de vuelta al menú
    bool animando() const;
    bool quieta() const { return escenaQuieta(); } // nada se desliza ni se desbloquea
    bool ocupada() const { return m_lanza > 0; }
    void refrescar() { colocar(); }            // cambió algo de lo que se muestra
    const Elem* actual() const;
    const std::vector<Elem>& pagina(int i) const { return m_pag[i]; }
    bool fotoInicio = false;                   // el fondo es la foto del usuario, no la imagen de cada juego
    int ocultos = 0;                           // cuántos homebrew están ocultos
    bool verOcultos = false;
    std::uint64_t elegida() const { const Elem* e = actual(); return e ? e->id : 0; }
    int enPagina() const { return m_p; }       // 0 Juegos, 1 Homebrew, 2 Sistema
    bool sinHomebrew = false;                  // la pestaña Homebrew no se ve: ZL/ZR y el dedo la saltan
    void ponHomebrew(bool ver) { if (sinHomebrew == !ver) return; sinHomebrew = !ver; m_dockListo = false; if (!ver && m_p == 1) { m_p = 0; armar(); colocar(); } }
    const std::vector<Elem>& visibles() const { return m_pag[m_p]; }
    int elegido() const { return m_sel[m_p]; }
    bool enOpciones() const { return m_det; }
    int brilloSim = 100;                       // solo la vista previa
    Bloqueo vista = Bloqueo::Color;            // el fondo de la pantalla de bloqueo
    bool verTiempo = true;                     // el tiempo jugado bajo el nombre de un juego
    bool verticales = false;                   // la vista del inicio: tarjetas verticales con su carátula
    bool tocaDesbloquea = true;                // tocar la pantalla de bloqueo la desbloquea
    bool ampm = true;                          // a.m. o p.m. junto al reloj del bloqueo
    bool quietud = false;                      // sin animaciones

private:
    enum class Salto { No, Entra, Sale, Pega };
    struct Ficha3 { // una tarjeta en movimiento
        Muelle x, y, w, h, o, m, cw, ch, wh, a;
        Salto salto = Salto::No;
        float hx = 0;
        R cara;
        C tono{}, tono2{};            // tema adaptativo: el color de su propio juego
        std::uint64_t tonoDe = ~0ull; // de qué juego es ese color
    };
    struct Foco { Muelle x, y, w, h; bool hay = false; }; // el marco de lo elegido: se desliza de una opción a otra
    struct Panel {
        std::string titulo;
        std::vector<Fila> f;
        int i = 0;
        bool izq = false, abierto = false;
        Muelle e, b;   // 0 fuera, 1 dentro; b: lo mismo a lo alto
        R de;          // de dónde nace (las preguntas)
        Foco fo;
        float desp = 0, vel = 0, tope = 0;
        bool tirado = false;     // lo lleva el dedo hacia su orilla
        bool libre = false;      // recorrido con el dedo: no sigue a lo elegido
        std::function<void()> atras;
        std::function<bool(Boton)> tecla; // si la toma, el panel no hace lo suyo (mover una opción)
        bool grande = false;     // Ajustes: a toda la pantalla, con sus secciones a la izquierda
        bool enLado = false;     // grande: lo elegido está en las secciones
        Muelle g;                // 0 el panel de siempre, 1 grande
    };
    struct Teclado {
        std::string titulo, guia, texto;
        int max = 64, f = 1, c = 0;
        bool abierto = false, mayus = false, simbolos = false;
        std::function<void(std::string)> listo;
        Muelle e;
    };
    enum Op { Jugar, Miniatura, Caratula, Fondo, Nombre, Fijar, EnJuegos, EnHomebrew, Restablecer, Borrar };
    struct Zona { R r; std::function<void()> f; };
    struct ZonaBarra { R r; Panel* p; int i; float x, w; }; // x, w: donde va de 0 a 1
    enum class Gesto { Nada, Toque, Muerto, Barra, Lista, Panel, Dock, Fila, Todo };

    Consola& con;
    std::vector<Elem> m_pag[3];
    bool m_respira = false;                // la cápsula de la batería respira: baja una actualización
    std::vector<Ficha3> m_t;
    int m_p = 0, m_sel[3] = {0, 0, 0}, m_di = 0;
    bool m_todo = false, m_det = false;
    bool m_edita = false; // en opciones: izquierda y derecha cambian la imagen elegida
    int m_tira = 1;       // la última de las tres que se eligió
    int m_cambio = 0; // 1 entra a Ver todo, 2 sale
    float m_suave = 0, m_reloj = 0;
    Muelle m_lev;            // las pestañas: 0 relleno, 1 gota que aumenta lo de abajo
    float m_dockDed = 0;     // arrastrándola: dónde va el dedo
    bool enDock() const { return (m_g == Gesto::Toque && m_gelP == 1 && m_g0y >= 638 && m_g0y < 694 && m_g0x >= 106 && m_g0x < 106 + m_dockAncho) || m_g == Gesto::Dock; }
    Foco m_foD;              // en la información de un juego
    R foco(Foco& f, R r);
    bool escenaQuieta() const; // nada se mueve detrás de un panel
    void entibiar(Lienzo& l);
    float m_tibio = 0;
    int m_tibias = 0;
    float m_copiaP = -1, m_copiaM = -1; // cuándo se copió lo de atrás (-1: hace falta)
    bool panelVisible() const { return m_panel.abierto || !m_panel.e.quieto(.0008f) || !m_panel.b.quieto(.0008f); }
    void dibujaFoco(Lienzo& l, R r, float rad, float a);
    static void pasoFoco(Foco& f, float dt);
    R m_rU, m_rE, m_rG{1172, 32, 48, 48}, m_rX, m_rJugar, m_rFoco; // (m_rG: la burbuja de Ajustes) // dónde quedó cada cosa: de ahí nace lo que abre
    Boton m_ult = Boton::A;
    Muelle m_gel, m_gsx, m_gsy; // el cristal que se está tocando: cuánto cede y hacia dónde
    int m_gelP = 0;          // 1: en la pantalla, 2: en un panel
    R gel(R r, int donde = 1) const;
    Muelle m_barL, m_barV;   // la gota de una barra
    Panel* m_barP = nullptr;
    int m_barI = -1;
    float m_barT = 0;
    void tocaBarra(Panel* p, int i) { if (m_barP != p || m_barI != i) m_barL.fija(0); m_barP = p; m_barI = i; m_barT = .45f; }
    static constexpr float kCasFin = .62f;
    static constexpr float kCasPFin = .84f;
    float m_casP = 0; // lo mismo, para lo de adentro de un panel
    static constexpr float kCasMFin = .6f;
    float m_casM = 0; // y para lo de adentro de una pregunta
    bool m_crece = false;  // la tarjeta va creciendo por su cuenta, con rebote
    Muelle m_tar{1, 1, 0}; // 0 la tarjeta del bloqueo, 1 la barra de abajo
    Muelle m_cap{1, 1, 0}; // las cápsulas: 0 cortas (bloqueo), 1 con su L y su R
    Muelle m_bat;     // la batería de la cápsula, en la esquina del panel rápido
    float m_cas = 0; // segundos desde que empezaron a aparecer las opciones
    Muelle m_dv, m_lx, m_lw, m_par, m_nombre;
    Tex m_fa = nullptr, m_fb = nullptr;
    float m_fm = 1;
    Panel m_panel, m_menu;
    Panel m_lado;                 // las secciones de Ajustes
    bool m_entraAj = false;       // abriendo una sección: el panel sigue grande
    bool m_mudo = false;          // cambiando de sección con las flechas: sin el sonido de abrir
    R finPanel() const;           // dónde queda el panel abierto
    void abrirSeccion();
    Teclado m_tec;
    Muelle m_claro;          // 0 esmerilado, 1 transparente
    int m_cual = -1;
    C m_propio{};
    void adaptar();
    C m_tono2{}, m_tono2T{};
    C m_tono{}, m_tonoT{};   // el color del cristal: el de ahora y al que va
    bool m_bloq = false;
    Muelle m_bloqE;          // 1 bloqueada, 0 no
    std::string m_aviso;
    float m_avisoT = 0;
    Muelle m_avisoE;
    // abrir / volver
    float m_lanza = 0;   // >0: abriéndose (0..1)
    float m_vuelve = 0;  // >0: encogiéndose (1..0)
    bool m_lanzado = false, m_reanuda = false;
    Elem m_lanzaE;
    std::vector<Zona> m_zonas;
    std::vector<ZonaBarra> m_barras;
    Gesto m_g = Gesto::Nada;
    float m_g0x = 0, m_g0y = 0, m_gx = 0, m_gy = 0, m_gvx = 0, m_gvy = 0, m_gBase = 0, m_gt = 0; // m_gt: cuánto lleva puesto
    ZonaBarra m_gBarra{};
    float m_pos = 0;         // arrastrando: la tarjeta (o el renglón de Ver todo) que va al frente, con decimales
    int m_arriba = 0;        // Ver todo: el primer renglón que se ve
    void suelta() { m_gel.t = m_gsx.t = m_gsy.t = 0; if (m_g != Gesto::Nada) { m_g = Gesto::Nada; colocar(); } }
    void mantenido();        // un toque largo
    const Elem* delBloqueo() const; // el juego que se ve bloqueada
    const ZonaBarra* barraEn(float x, float y) const;
    void ponBarra(const ZonaBarra& b, float x);
    // medidas del dock, hechas al dibujar
    float m_dockX[3] = {}, m_dockW[3] = {}, m_dockAncho = 0;
    bool m_dockListo = false;
    // fondo ya copiado
    Tex m_ca = nullptr, m_cb = nullptr;
    float m_cm = -1, m_cp = -9;

    std::vector<Elem>& lista() { return m_pag[m_p]; }
    int& sel() { return m_sel[m_p]; }
    void armar();
    void colocar();
    void pagina_(int d);
    void mover(int d);
    void empezar(const Elem& e, bool reanuda);
    void pedirCierre();
    void verTodo();
    void opciones(Boton b);
    void pulsaOpcion();
    void panelBoton(Panel& p, Boton b);
    void pulsaFila(Panel& p);
    static std::vector<Op> ops(const Elem& e);
    int filas() const { const Elem* e = actual(); return e ? static_cast<int>(ops(*e).size()) : 1; }
    Op op() const { const Elem* e = actual(); return e ? ops(*e)[static_cast<size_t>(m_di)] : Jugar; }
    // El cristal según el tema: esmerilado oscuro o transparente. activa 0..1: el blanco esmerilado.
    void vidrio(Lienzo& l, R r, float rad, float tinte, float luz, float alfa, float activa = 0, float liso = 0, float hacia = 0);
    void burbuja(Lienzo& l, R g, float k, float a); // la tarjeta del bloqueo (k 0) hecha burbuja de Ajustes (k 1)
    C letra(float a = 1, float activa = 0) const; // el texto sobre ese cristal
    C realce(float a) const;                      // el relleno de lo elegido
    void teclaEn(Lienzo& l, const char* s, float cx, float cy, float d, float a, bool alargada); // sobre cristal
    void tecladoBoton(Boton b);
    void teclear(const std::string& s);
    void borrarLetra();
    void dibujaTeclado(Lienzo& l);
    void dibujaBloqueo(Lienzo& l);
    R tarjetaBloqueo() const;
    void mideDock(Lienzo& l);
    void dock(Lienzo& l, R r, float a);
    float controles() const; // cuánto se ven las cápsulas y los botones del inicio
    float abrir() const;
    bool esAbierto(const Elem& e) const;
    const Elem* elemAbierto() const;
    std::string horas(const Elem& e, bool siempre = false) const; // siempre: también si el usuario lo ocultó (en las opciones)
    void dibujaTarjeta(Lienzo& l, int i, float abre = 0); // abre 0..1: hasta llenar la pantalla
    static Arte arte(Op o) { return o == Miniatura ? Arte::Miniatura : o == Caratula ? Arte::Caratula : Arte::Fondo; }
    static bool esArte(Op o) { return o == Miniatura || o == Caratula || o == Fondo; }
    void dibujaOpciones(Lienzo& l, const Ficha3& t, C txt, float activa);
    void dibujaArriba(Lienzo& l);
    float capsulaUsuario(Lienzo& l, float a, float sube, float pista, bool cristal = true); // devuelve su ancho
    void capsulaEstado(Lienzo& l, float a, float sube, float pista, bool cristal = true, float bat = 1);
    void dibujaAbajo(Lienzo& l);
    void dibujaPanel(Lienzo& l);
    void dibujaMenu(Lienzo& l);
    void dibujaBoton(Lienzo& l, Panel& p, int i, R r, float a);
    void dibujaFila(Lienzo& l, Panel& p, int i, R r, float a);
    void corre(Lienzo& l, const std::string& s, float x, float cy, Fuente f, C c, float w, bool elegida, bool traduce = true);
    std::unordered_map<std::size_t, std::pair<float, float>> m_corren; // texto que se recorre: cuándo empezó y cuándo se vio
    void zona(R r, std::function<void()> f) { m_zonas.push_back({r, std::move(f)}); }
};

// Para ordenar por nombre: sin mayúsculas, acentos ni signos al inicio; la ñ va después de la n.
std::string claveOrden(const std::string& s);

// Parte un texto en líneas que caben en `w` (la última se corta con puntos).
std::vector<std::string> renglones(Lienzo& l, const std::string& s, Fuente f, float w, int max);
std::string recorta(Lienzo& l, const std::string& s, Fuente f, float w);

// Las notas de una versión (Markdown de GitHub) en filas: los títulos, como grupo; lo demás, en párrafos.
std::vector<Fila> filasNotas(const std::string& md);

// Un paisaje suave de ondas para lo que no tiene arte propio (RGBA, w*h*4).
std::vector<std::uint8_t> paisajeSuave(int w, int h, std::uint32_t oscuro, std::uint32_t medio, std::uint32_t claro, int semilla);

} // namespace noua
