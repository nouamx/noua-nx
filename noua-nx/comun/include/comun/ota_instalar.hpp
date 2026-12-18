// noua nx: pone en su lugar una actualización ya descargada y revisada, y sabe deshacerla.
// El menú deja los archivos en config/noua-nx/ota/nuevo y el estado "lista"; el servicio los cambia
// al encender, cuando nadie los tiene abiertos. Los anteriores quedan en ota/respaldo hasta que el
// menú nuevo arranca bien. Solo usa la biblioteca estándar, así se prueba en una computadora.
#pragma once
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace comun::ota {

inline constexpr const char* kCarpeta = "/config/noua-nx/ota";
inline constexpr const char* kServicio = "atmosphere/contents/0100000000001000/exefs.nsp";
inline constexpr int kIntentos = 3; // arranques sin que el menú confirme: se vuelve a la versión anterior

struct Estado {
    std::string fase, version; // "" nada, "lista", "cambiando", "instalada", "deshecha"
    int intentos = 0;
};

// Solo se escriben archivos de noua nx.
inline bool rutaPermitida(const std::string& r) {
    if (r.empty() || r.size() > 300 || r.back() == '/' || r.find("//") != std::string::npos) return false;
    for (unsigned char c : r) if (c < 32 || c == '\\' || c == ':') return false;
    for (const auto& p : std::filesystem::path(r)) if (p == ".." || p == ".") return false;
    return r == kServicio || r.rfind("switch/noua-nx/", 0) == 0;
}

inline Estado leer(const std::string& raiz) {
    Estado e;
    std::ifstream in(raiz + kCarpeta + "/estado.txt");
    if (!in) { in.clear(); in.open(raiz + kCarpeta + "/estado.txt.tmp"); } // se apagó justo al cambiarlo
    if (!in) return e;
    std::getline(in, e.fase);
    std::getline(in, e.version);
    in >> e.intentos;
    return e;
}
inline bool escribir(const std::string& raiz, const Estado& e) {
    const std::string f = raiz + kCarpeta + "/estado.txt";
    std::error_code ec;
    std::filesystem::create_directories(raiz + kCarpeta, ec);
    {
        std::ofstream o(f + ".tmp", std::ios::trunc);
        o << e.fase << '\n' << e.version << '\n' << e.intentos << '\n';
        if (!o.flush()) return false;
    }
    std::filesystem::remove(f, ec);
    std::filesystem::rename(f + ".tmp", f, ec);
    return !ec;
}

inline std::vector<std::string> lista(const std::string& raiz) {
    std::vector<std::string> v;
    std::ifstream in(raiz + kCarpeta + "/archivos.txt");
    for (std::string l; std::getline(in, l);) if (rutaPermitida(l)) v.push_back(l);
    return v;
}

inline bool iguales(const std::string& a, const std::string& b) {
    std::error_code ec;
    const auto ta = std::filesystem::file_size(a, ec);
    if (ec) return false;
    if (ta != std::filesystem::file_size(b, ec) || ec) return false;
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    std::vector<char> x(1 << 16), y(1 << 16);
    for (;;) {
        fa.read(x.data(), static_cast<std::streamsize>(x.size()));
        fb.read(y.data(), static_cast<std::streamsize>(y.size()));
        if (fa.gcount() != fb.gcount()) return false;
        if (fa.gcount() <= 0) return fa.eof() && fb.eof();
        if (std::char_traits<char>::compare(x.data(), y.data(), static_cast<std::size_t>(fa.gcount()))) return false;
    }
}

// Borra una carpeta con todo. En la Switch no se puede quitar una carpeta mientras está abierta, y
// std::filesystem::remove_all lo intenta así: se detenía en la primera vacía y dejaba el resto. Aquí
// se anota lo que hay, se cierra y luego se borra.
inline bool borrar(const std::string& ruta) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> dirs, otros;
    if (fs::is_directory(ruta, ec)) {
        {
            fs::directory_iterator it(ruta, ec), fin;
            for (; !ec && it != fin; it.increment(ec)) {
                std::error_code e;
                (it->is_directory(e) ? dirs : otros).push_back(it->path().string());
            }
        }
        for (const auto& d : dirs) borrar(d);
        for (const auto& o : otros) { ec.clear(); fs::remove(o, ec); }
    }
    ec.clear();
    fs::remove(ruta, ec);
    ec.clear();
    return !fs::exists(ruta, ec);
}

// El menú nuevo funciona: ya no hace falta el respaldo.
inline void confirmar(const std::string& raiz) {
    std::error_code ec;
    for (const char* d : {"/respaldo", "/nuevo"}) borrar(raiz + kCarpeta + d);
    for (const char* f : {"/archivos.txt", "/puestos.txt", "/estado.txt", "/estado.txt.tmp"}) std::filesystem::remove(raiz + kCarpeta + f, ec);
}

// Vuelven los archivos que había. puestos.txt dice qué se tocó: "c ruta" cambiado, "n ruta" que no existía.
inline bool deshacer(const std::string& raiz) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = raiz + kCarpeta;
    const Estado antes = leer(raiz);
    bool bien = true;
    std::ifstream in(base + "/puestos.txt");
    for (std::string l; std::getline(in, l);) {
        if (l.size() < 3 || !rutaPermitida(l.substr(2))) continue;
        const std::string rel = l.substr(2), dest = raiz + "/" + rel, viejo = base + "/respaldo/" + rel;
        if (fs::is_regular_file(viejo, ec)) {
            fs::remove(dest, ec);
            ec.clear();
            fs::rename(viejo, dest, ec);
            if (ec) bien = false;
        } else if (l[0] == 'n') fs::remove(dest, ec);
        // (cambiado y sin respaldo: no alcanzó a moverse, sigue el de antes)
    }
    in.close();
    if (bien) {
        for (const char* d : {"/respaldo", "/nuevo"}) borrar(base + d);
        for (const char* f : {"/archivos.txt", "/puestos.txt"}) fs::remove(base + f, ec);
        escribir(raiz, {"deshecha", antes.version, 0}); // el menú lo avisa una vez
    }
    return bien;
}

// Cambia los archivos. false: no se pudo y todo quedó como estaba.
inline bool cambiar(const std::string& raiz, bool& servicio) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = raiz + kCarpeta;
    Estado e = leer(raiz);
    servicio = false;
    const auto v = lista(raiz);
    if (v.empty()) { confirmar(raiz); return false; }
    for (const auto& r : v) // todo completo antes de tocar nada
        if (!fs::is_regular_file(base + "/nuevo/" + r, ec)) { confirmar(raiz); return false; }
    borrar(base + "/respaldo");
    fs::remove(base + "/puestos.txt", ec);
    e.fase = "cambiando";
    if (!escribir(raiz, e)) return false;
    for (const auto& r : v) {
        const std::string nuevo = base + "/nuevo/" + r, dest = raiz + "/" + r, viejo = base + "/respaldo/" + r;
        if (iguales(nuevo, dest)) continue;
        const bool habia = fs::exists(dest, ec);
        // Un respaldo de otra versión estorba, y al deshacer regresaría un archivo equivocado.
        if (fs::exists(viejo, ec) && !borrar(viejo)) { deshacer(raiz); return false; }
        { // se anota antes de tocarlo: si se corta la luz, se sabe qué regresar
            std::ofstream o(base + "/puestos.txt", std::ios::app);
            o << (habia ? "c " : "n ") << r << '\n';
            if (!o.flush()) { o.close(); deshacer(raiz); return false; }
        }
        ec.clear();
        fs::create_directories(fs::path(dest).parent_path(), ec);
        fs::create_directories(fs::path(viejo).parent_path(), ec);
        ec.clear();
        if (habia) fs::rename(dest, viejo, ec);
        if (!ec) fs::rename(nuevo, dest, ec);
        if (ec) { deshacer(raiz); return false; }
        servicio |= r == kServicio;
    }
    e.fase = "instalada";
    e.intentos = 0;
    if (!escribir(raiz, e)) { deshacer(raiz); return false; }
    return true;
}

// Lo que hace el servicio al encender. true: cambió el propio servicio y hay que reiniciar.
inline bool alArrancar(const std::string& raiz) {
    Estado e = leer(raiz);
    if (e.fase == "lista") {
        bool servicio = false;
        return cambiar(raiz, servicio) && servicio;
    }
    if (e.fase == "cambiando") { deshacer(raiz); return false; } // se apagó a la mitad
    if (e.fase == "instalada") {
        if (++e.intentos >= kIntentos) {
            const bool servicio = std::filesystem::exists(raiz + kCarpeta + "/respaldo/" + kServicio);
            return deshacer(raiz) && servicio;
        }
        escribir(raiz, e);
    }
    return false;
}

// ¿La que está lista cambia el servicio? Ese solo arranca con la consola; lo demás se cambia sin apagarla.
inline bool tocaServicio(const std::string& raiz) {
    return !iguales(raiz + kCarpeta + "/nuevo/" + kServicio, raiz + "/" + kServicio);
}
// ¿Nadie tiene abierto lo que se va a cambiar?
inline bool libres(const std::string& raiz) {
    std::error_code ec;
    for (const auto& r : lista(raiz)) {
        const std::string dest = raiz + "/" + r;
        if (!std::filesystem::exists(dest, ec)) continue;
        std::FILE* f = std::fopen(dest.c_str(), "r+b");
        if (!f) return false;
        std::fclose(f);
    }
    return true;
}
// Con el menú cerrado y la consola encendida. true: ya está la nueva. Si algo sigue abierto o cambia el
// servicio no toca nada: se queda "lista" y se instala al reiniciar.
template <class Espera> bool alVuelo(const std::string& raiz, Espera espera) {
    if (leer(raiz).fase != "lista" || tocaServicio(raiz)) return false;
    for (int i = 0; !libres(raiz); ++i) {
        if (i == 20) return false;
        espera();
    }
    bool servicio = false;
    return cambiar(raiz, servicio);
}

} // namespace comun::ota
