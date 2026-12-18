#include "../../noua-nx/menu/src/Ajustes.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
namespace fs = std::filesystem;
namespace bib { void writeLater(const std::string& p, std::string t) { fs::create_directories(fs::path(p).parent_path()); std::ofstream(p) << t; } }
#define ES(a) do { if (!(a)) { std::cout << "FALLA linea " << __LINE__ << ": " #a "\n"; return 1; } } while (0)
int main() {
    const std::string v = "sdmc:/config/CardsNX/";
    fs::remove_all("sdmc:"); fs::create_directories(v + "cards"); fs::create_directories("sdmc:/config/noua-nx");
    std::ofstream(v + "settings.json") << R"({"names":{"01":"Mi juego"},"user":"abc","clock24":false,"hiddenCards":{"02":"X"},"motion":7})";
    std::ofstream(v + "noua.json") << R"({"fijos":["01"],"caratulas":["01"],"usuario":"noua","sonidos":false})";
    std::ofstream(v + "home.json") << R"({"steamGridDbApiKey":"clave1"})";
    std::ofstream(v + "homebrew_playtime.log") << "x"; std::ofstream(v + "cards/a.coverme") << "x"; std::ofstream(v + "cards/a.otro") << "x";
    { bib::Ajustes a; ES(!a.cargar()); ES(a.nombres["01"] == "Mi juego"); ES(a.fijos.count("01")); ES(a.ocultos.count("02")); ES(!a.reloj24); ES(a.movimiento); ES(!a.sonidos); ES(a.clave == "clave1"); ES(a.uid == "abc"); }
    ES(fs::exists("sdmc:/config/noua-nx/imagenes/a.coverme")); ES(!fs::exists("sdmc:/config/noua-nx/imagenes/a.otro")); ES(fs::exists("sdmc:/config/noua-nx/homebrew_playtime.log"));
    fs::remove_all("sdmc:/config/CardsNX");
    { bib::Ajustes a; ES(a.cargar()); ES(a.nombres["01"] == "Mi juego"); a.tema = 2; a.enJuegos.insert("sdmc:/switch/r.nro"); a.bloqueo = false; a.guardar(); }
    { bib::Ajustes a; ES(a.cargar()); ES(a.tema == 2); ES(a.enJuegos.size() == 1); ES(a.miniaturas.count("01")); ES(!a.alfabetico); ES(!a.bloqueo); ES(a.color(7) == 1); ES(a.color(8) == 3); ES(a.color(19) == 3); ES(a.color(20) == 1); ES(a.color(-1) == 1); a.tema = 10; ES(a.color(9) == 10); a.tema = 12; ES(a.color(8) == 0); ES(a.color(20) == 1); a.vistaBloqueo = 1; a.guardar(); bib::Ajustes b; b.cargar(); ES(b.tema == 12); ES(b.vistaBloqueo == 1); }
    std::ofstream(bib::kAjustes) << R"({"tema":99,"bloqueo":"x","volumen":500,"caratulas":["07"],"usuario":"u"})";
    { bib::Ajustes a; ES(a.cargar()); ES(a.bloqueo); ES(a.volumen == 100); ES(a.usuario == "u"); ES(a.miniaturas.count("07")); }
    ES([] { bib::Ajustes a; a.cargar(); return a.tema; }() == 1);
    for (int t = 4; t <= 9; ++t) { std::ofstream(bib::kAjustes) << "{\"tema\":" << t << "}"; { bib::Ajustes a; ES(a.cargar()); ES(a.tema == 11); ES(t != 9 || a.matiz == 6); a.matiz = 99; a.guardar(); } bib::Ajustes b; ES(b.cargar()); ES(b.tema == 11); ES(b.matiz == 99); }
    std::ofstream(bib::kAjustes) << "{roto"; { bib::Ajustes a; a.soloLectura = true; ES(!a.cargar()); ES(a.bloqueo); }
    std::cout << "Ajustes: todo bien\n";
}
