// noua nx: los sonidos del menú.
#pragma once
#include <future>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct Mix_Chunk;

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

private:
    using Leidos = std::vector<std::pair<std::string, std::vector<unsigned char>>>;
    struct Abierto { bool ok = false; Leidos s; };
    static Leidos leer(const Rutas& r);
    std::future<Abierto> m_job;
    std::vector<std::pair<std::string, Mix_Chunk*>> m_chunks;
    Rutas m_nuevas;
    std::string m_prueba;
    bool m_open = false, m_on = true;
};

} // namespace bib
