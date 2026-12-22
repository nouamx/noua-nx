// noua nx: los sonidos del menú.
#pragma once
#include <cstdint>
#include <future>
#include <map>
#include <atomic>
#include <string>
#include <utility>
#include <vector>

struct Mix_Chunk;
struct _Mix_Music;

namespace bib {

class Audio {
public:
    using Rutas = std::map<std::string, std::vector<std::string>>; // sonido -> de dónde leerlo: el primero que exista
    void start(Rutas r);                    // abre el audio en otro hilo
    void elegir(Rutas r);                   // cambia esos sonidos por otros
    void probar(const std::string& s) { m_prueba = s; } // suena en cuanto esté listo
    void stop();
    void update();
    void setSounds(bool on); // su volumen es el de la consola
    void play(const char* sound);           // "navigation", "activation", "launch_game", ...

    // La música de fondo: las canciones en orden aleatorio, una tras otra. Empieza por la pista 'primera' desde el
    // segundo 'desde' (así sigue donde iba al volver de un juego). Vacía: sin música.
    void musica(std::vector<std::string> pistas, int primera, double desde);
    void volumenMusica(int pct);            // 0..100
    void pausarMusica(bool pausa);          // dormida, o con un juego delante
    void callarMusica(int ms);              // se apaga poco a poco (al abrir un juego)
    void seguir();                          // si se calló y no se abrió nada: vuelve donde iba
    int pista() const { return m_pista; }   // la que suena, y cuánto lleva: para seguir ahí la próxima vez
    double segundos() const;
    bool hayMusica() const { return !m_pistas.empty(); }
    std::string nombrePista() const;        // la que suena, sin carpeta ni extensión ("" si ninguna)
    double duracion() const { return m_dura.load(); } // cuánto dura en segundos (0: no se sabe)

private:
    using Leidos = std::vector<std::pair<std::string, std::vector<unsigned char>>>;
    struct Abierto { bool ok = false; Leidos s; };
    static Leidos leer(const Rutas& r);
    std::future<Abierto> m_job;
    std::vector<std::pair<std::string, Mix_Chunk*>> m_chunks;
    Rutas m_nuevas;
    std::string m_prueba;
    bool m_open = false, m_on = true;
    void siguiente();
    std::vector<std::string> m_pistas;
    std::vector<int> m_orden;               // el orden aleatorio
    int m_pista = -1, m_vol = 60;
    double m_desde = 0, m_llevaba = 0;      // segundos: donde empezó la pista que suena, y lo que llevaba al pausarse
    std::uint64_t m_empezo = 0;             // ms del sistema al empezar a sonar (0: pausada)
    bool m_pausada = false, m_callada = false;
    std::future<struct _Mix_Music*> m_mus;
    struct _Mix_Music* m_suena = nullptr;
    std::atomic<double> m_dura{0};          // de la que suena: se lee del archivo al abrirla
};

} // namespace bib
