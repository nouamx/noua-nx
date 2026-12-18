// noua nx: abre el Álbum de Nintendo y no el homebrew.
// Atmosphère cambia el Álbum por hbl en cada arranque según override_config.ini, aunque se le entregue el
// código original. Mientras el Álbum está abierto se añade una regla que lo impide; al cerrarlo se quita.
// Si la consola se apaga a la mitad, el servicio lo deshace al iniciar.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <strings.h>

namespace comun::album {

inline constexpr std::uint64_t kId = 0x010000000000100DULL;

struct Reglas { std::string normal, sinHbl; }; // normal: lo del usuario; sinHbl: vacío si no hace falta cambiar nada

inline Reglas reglas(std::string ini) {
    std::uint64_t id[8] = {kId}; // (la primera viene de fábrica)
    bool tecla[8] = {};
    std::string seccion;
    auto limpia = [](std::string s) {
        const auto a = s.find_first_not_of(" \t\r\xEF\xBB\xBF"), b = s.find_last_not_of(" \t\r");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    for (std::size_t i = 0; i < ini.size();) {
        const auto fin = std::min(ini.find('\n', i), ini.size());
        std::string l = limpia(ini.substr(i, fin - i));
        i = fin + 1;
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { seccion = l.substr(1, l.find(']') - 1); continue; }
        const auto eq = l.find_first_of("=:");
        if (eq == std::string::npos || strcasecmp(seccion.c_str(), "hbl_config")) continue;
        const std::string n = limpia(l.substr(0, eq)), v = limpia(l.substr(eq + 1));
        for (int k = 0; k < 8; ++k) {
            const std::string suf = "_" + std::to_string(k);
            auto es = [&](const char* q) { return !strcasecmp(n.c_str(), (q + suf).c_str()) || (!k && !strcasecmp(n.c_str(), q)); };
            if (es("program_id")) id[k] = std::strtoull(v.c_str(), nullptr, 16);
            if (es("override_key")) tecla[k] = true;
        }
    }
    Reglas r{ini, ""};
    std::string sin;
    for (int k = 0; k < 8; ++k)
        if (id[k] == kId) sin += "override_key_" + std::to_string(k) + "=NINGUNA\n";
    if (sin.empty()) return r;
    // Atmosphère recuerda lo último que leyó: la regla de fábrica tiene que quedar escrita para que regrese.
    if (id[0] == kId && !tecla[0]) r.normal += std::string(ini.empty() || ini.back() == '\n' ? "" : "\n") + "\n[hbl_config]\noverride_key_0=!R\n";
    r.sinHbl = r.normal + (r.normal.empty() || r.normal.back() == '\n' ? "" : "\n") + "\n[hbl_config]\n" + sin;
    return r;
}

namespace detalle {
inline std::string ini(const std::string& raiz) { return raiz + "/atmosphere/config/override_config.ini"; }
inline std::string copia(const std::string& raiz) { return raiz + "/config/noua-nx/override_config.antes.ini"; }
inline std::string leer(const std::string& f) {
    std::ifstream in(f, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
inline bool escribir(const std::string& f, const std::string& s) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(f).parent_path(), ec);
    { std::ofstream o(f, std::ios::binary | std::ios::trunc); o << s; o.close(); if (!o.good()) return false; }
    return leer(f) == s;
}
} // namespace detalle

// Deja lo del usuario como estaba. `asienta` guarda la tarjeta SD. true: no queda nada pendiente.
template <class F> bool restaurar(const std::string& raiz, F asienta) {
    std::error_code ec;
    const std::string c = detalle::copia(raiz);
    if (!std::filesystem::exists(c, ec)) return true;
    const std::string s = detalle::leer(c);
    if (!s.empty() && !detalle::escribir(detalle::ini(raiz), s)) return false;
    asienta();
    std::filesystem::remove(c, ec);
    asienta();
    return true;
}
// false: no se pudo, y abrir el Álbum abriría el homebrew.
template <class F> bool preparar(const std::string& raiz, F asienta) {
    if (!restaurar(raiz, asienta)) return false;
    const Reglas r = reglas(detalle::leer(detalle::ini(raiz)));
    if (r.sinHbl.empty()) return true;
    std::error_code ec;
    if (!detalle::escribir(detalle::copia(raiz), r.normal)) { std::filesystem::remove(detalle::copia(raiz), ec); return false; }
    asienta(); // primero la copia
    if (!detalle::escribir(detalle::ini(raiz), r.sinHbl)) { restaurar(raiz, asienta); return false; }
    asienta();
    return true;
}

} // namespace comun::album
