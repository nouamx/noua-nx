#include <comun/album_original.hpp>
#include <cstdio>
#include <map>
using namespace comun::album;
static int mal = 0;
#define ES(x) do { if (!(x)) { std::printf("FALLA %d: %s\n", __LINE__, #x); ++mal; } } while (0)
// Lo mismo que hace Atmosphère: recuerda lo leído y solo cambia las claves presentes.
struct Ams { std::uint64_t id[8] = {kId}; std::string k[8] = {"!R"};
    bool hbl(const std::string& f) { std::ifstream in(f); std::string l; bool s = false; while (std::getline(in, l)) { if (l[0] == '[') { s = l == "[hbl_config]"; continue; } auto e = l.find('='); if (!s || e == std::string::npos) continue; std::string n = l.substr(0, e), v = l.substr(e + 1); for (int i = 0; i < 8; ++i) { auto q = "_" + std::to_string(i); if (n == "program_id" + q || (!i && n == "program_id")) id[i] = std::strtoull(v.c_str(), nullptr, 16); if (n == "override_key" + q || (!i && n == "override_key")) k[i] = v; } }
        for (int i = 0; i < 8; ++i) if (id[i] == kId && k[i][0] == '!') return true; return false; } };
int main(int, char** v) {
    auto nada = [] {};
    const char* casos[] = {"", "[hbl_config]\nprogram_id_0=010000000000100D\noverride_key_0=!R\n[default_config]\noverride_key=!L", "[hbl_config]\nprogram_id=010000000000100D\noverride_key=!L\npath=atmosphere/hbl.nsp\n",
        "; nada\n[default_config]\noverride_key=!L\n", "[hbl_config]\nprogram_id_0=0100000000001013\noverride_key_0=!R\nprogram_id_3=010000000000100D\noverride_key_3=!X\n", "[hbl_config]\nprogram_id_0=0100000000001013\noverride_key_0=!R\n"};
    int n = 0;
    for (std::string c : casos) {
        const std::string r = std::string(v[1]) + "/" + std::to_string(n++), f = r + "/atmosphere/config/override_config.ini", a = r + "/config/noua-nx/override_config.antes.ini";
        std::filesystem::remove_all(r); std::filesystem::create_directories(r + "/atmosphere/config"); if (!c.empty()) detalle::escribir(f, c);
        Ams x; const bool antes = x.hbl(f); ES(antes == (n != 6));
        for (int k = 0; k < 2; ++k) {
            ES(preparar(r, nada)); ES(!x.hbl(f));
            if (k) { ES(preparar(r, nada)); ES(!x.hbl(f)); } // se apagó con el Álbum abierto
            ES(restaurar(r, nada)); ES(x.hbl(f) == antes); ES(!std::filesystem::exists(a));
            ES(detalle::leer(f).rfind(c, 0) == 0);
            if (n == 2 || n == 3 || n == 5 || n == 6) ES(detalle::leer(f) == c);
        }
    }
    std::puts(mal ? "Álbum: hay fallas" : "Álbum: todo bien"); return mal;
}
