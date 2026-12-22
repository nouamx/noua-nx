#pragma once
// noua nx en otros idiomas. El texto se escribe en español en todo el código y se traduce en un solo lugar: al
// dibujarlo y al medirlo (los lienzos llaman a ver()). Así la lógica, que compara nombres de paneles y opciones,
// sigue en español, y nada que se muestre se queda sin pasar por aquí.
//
// Cada idioma es un archivo idiomas/<código>.json con tres partes:
//   "textos":     el texto exacto -> su traducción
//   "plantillas": con huecos: {} es cualquier cosa y {n} solo cifras ("{n} de {n}" -> "{n} of {n}"); los huecos
//                 pasan en el mismo orden, y lo que va en ellos también se traduce si es un texto conocido
//   "trozos":     pedazos de los textos armados con un nombre ("¿Cerrar " + juego + " para abrir " + otro + "?"):
//                 se cambian donde aparezcan, los más largos primero
// El español no tiene archivo: es el original.
#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace noua::idioma {

namespace detalle {
struct Tabla {
    std::string codigo = "es";
    std::unordered_map<std::string, std::string> textos;
    std::vector<std::pair<std::vector<std::string>, std::string>> plantillas; // trozos fijos (y huecos entre ellos) -> traducción
    std::vector<std::pair<std::string, std::string>> trozos;                 // del más largo al más corto
    std::unordered_map<std::string, std::string> memo;                       // lo ya traducido (se dibuja cada cuadro)
    std::mutex mu;
};
inline Tabla& tabla() { static Tabla t; return t; }

// "{} jugadas" -> {"", "{}", " jugadas"}: los huecos van como "{}" o "{n}".
inline std::vector<std::string> partir(const std::string& p) {
    std::vector<std::string> r;
    std::string fijo;
    for (std::size_t i = 0; i < p.size();) {
        if (p.compare(i, 2, "{}") == 0 || p.compare(i, 3, "{n}") == 0) {
            r.push_back(fijo);
            fijo.clear();
            const bool n = p[i + 1] == 'n';
            r.push_back(n ? "{n}" : "{}");
            i += n ? 3 : 2;
        } else fijo += p[i++];
    }
    r.push_back(fijo);
    return r;
}

inline bool cifras(const std::string& s) {
    if (s.empty()) return false;
    for (const char c : s) if (!std::isdigit(static_cast<unsigned char>(c)) && c != '.' && c != ',') return false;
    return true;
}

// Si s calza con la plantilla, lo que va en cada hueco.
inline bool calza(const std::string& s, const std::vector<std::string>& p, std::vector<std::string>& huecos) {
    huecos.clear();
    std::size_t en = 0;
    for (std::size_t k = 0; k < p.size(); k += 2) { // p: fijo, hueco, fijo, hueco, ..., fijo
        const std::string& fijo = p[k];
        if (k == 0) {
            if (s.compare(0, fijo.size(), fijo) != 0) return false;
            en = fijo.size();
            continue;
        }
        const std::string& hueco = p[k - 1];
        std::size_t hasta;
        if (k + 1 == p.size()) { // el último fijo va al final
            if (fijo.size() > s.size() - en || s.compare(s.size() - fijo.size(), fijo.size(), fijo) != 0) return false;
            hasta = s.size() - fijo.size();
        } else {
            if (fijo.empty()) return false; // (dos huecos seguidos: no se sabe dónde parte)
            hasta = s.find(fijo, en);
            if (hasta == std::string::npos) return false;
        }
        std::string h = s.substr(en, hasta - en);
        if (h.empty() || (hueco == "{n}" && !cifras(h))) return false;
        huecos.push_back(std::move(h));
        en = hasta + fijo.size();
    }
    return true;
}
} // namespace detalle

inline const std::string& codigo() { return detalle::tabla().codigo; }

// Pone un idioma: "es", "en" o "pt", leyendo su archivo de la carpeta 'dir' (que termina en /).
inline void poner(const std::string& cod, const std::string& dir) {
    auto& t = detalle::tabla();
    std::lock_guard<std::mutex> lk(t.mu);
    t.codigo = "es";
    t.textos.clear(); t.plantillas.clear(); t.trozos.clear(); t.memo.clear();
    if (cod == "es" || cod.empty()) return;
    std::ifstream in(dir + cod + ".json");
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object()) return;
    t.codigo = cod;
    auto cada = [&](const char* parte, auto f) {
        if (j.contains(parte) && j[parte].is_object())
            for (const auto& [k, v] : j[parte].items()) if (v.is_string() && !k.empty()) f(k, v.template get<std::string>());
    };
    cada("textos", [&](const std::string& k, std::string v) { t.textos.emplace(k, std::move(v)); });
    cada("plantillas", [&](const std::string& k, std::string v) { t.plantillas.emplace_back(detalle::partir(k), std::move(v)); });
    cada("trozos", [&](const std::string& k, std::string v) { t.trozos.emplace_back(k, std::move(v)); });
    std::stable_sort(t.trozos.begin(), t.trozos.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
}

// El texto en el idioma puesto (el mismo, si es español o no se conoce).
inline const std::string& ver(const std::string& s) {
    auto& t = detalle::tabla();
    if (t.codigo == "es" || s.empty()) return s;
    std::lock_guard<std::mutex> lk(t.mu);
    if (const auto m = t.memo.find(s); m != t.memo.end()) return m->second;
    if (t.memo.size() > 4096) t.memo.clear(); // (la hora, los porcentajes: no crece sin fin)
    std::string r;
    if (const auto e = t.textos.find(s); e != t.textos.end()) r = e->second;
    else {
        bool hecho = false;
        std::vector<std::string> h;
        for (const auto& [p, v] : t.plantillas)
            if (detalle::calza(s, p, h)) {
                std::size_t k = 0;
                for (std::size_t i = 0; i < v.size();) {
                    const bool n = v.compare(i, 3, "{n}") == 0;
                    if ((n || v.compare(i, 2, "{}") == 0) && k < h.size()) {
                        const auto e2 = t.textos.find(h[k]);
                        r += e2 != t.textos.end() ? e2->second : h[k];
                        ++k;
                        i += n ? 3 : 2;
                    } else r += v[i++];
                }
                hecho = true;
                break;
            }
        if (!hecho) {
            r = s;
            for (const auto& [de, a] : t.trozos)
                for (std::size_t i = r.find(de); i != std::string::npos; i = r.find(de, i + a.size())) r.replace(i, de.size(), a);
        }
    }
    return t.memo.emplace(s, std::move(r)).first->second;
}

// El de la consola: español (de España o de Latinoamérica), portugués (de Portugal o de Brasil) o, si es otro, inglés.
inline std::string deConsola(const std::string& lenguaje) { // "es-419", "pt-BR", "en-US", "ja", ...
    if (lenguaje.rfind("es", 0) == 0) return "es";
    if (lenguaje.rfind("pt", 0) == 0) return "pt";
    return "en";
}

} // namespace noua::idioma
