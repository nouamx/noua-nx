// noua nx: quién es el menú de inicio. Atmosphère usa el de noua nx si su exefs.nsp está en la tarjeta;
// con otro nombre no lo ve y arranca el de Nintendo. Todo vale desde el siguiente reinicio.
#pragma once
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace comun::activar {

inline constexpr const char* kPuesto = "/atmosphere/contents/0100000000001000/exefs.nsp";
enum class Fue { Bien, Ya, Falta, Fallo };

inline bool nuestro(const std::string& f) {
    std::ifstream in(f, std::ios::binary);
    const std::string s{std::istreambuf_iterator<char>(in), {}};
    return s.find("noua-servicio") != std::string::npos;
}
inline bool mover(const std::string& de, const std::string& a) {
    std::error_code ec;
    std::filesystem::remove(a, ec);
    ec.clear();
    std::filesystem::rename(de, a, ec);
    return !ec;
}

inline Fue desactivar(const std::string& raiz) {
    const std::string f = raiz + kPuesto;
    std::error_code ec;
    if (!std::filesystem::exists(f, ec)) return Fue::Ya;
    return mover(f, f + ".apagado") ? Fue::Bien : Fue::Fallo;
}
inline Fue activar(const std::string& raiz) {
    const std::string f = raiz + kPuesto, apagado = f + ".apagado", otro = f + ".otro";
    std::error_code ec;
    const bool hay = std::filesystem::exists(f, ec);
    if (hay && nuestro(f)) return Fue::Ya;
    if (!nuestro(apagado)) return Fue::Falta;
    if (hay && !mover(f, otro)) return Fue::Fallo; // el menú de otro programa: se guarda
    if (mover(apagado, f)) return Fue::Bien;
    if (hay) mover(otro, f);
    return Fue::Fallo;
}

} // namespace comun::activar
