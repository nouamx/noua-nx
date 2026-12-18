// Prueba la actualización completa en la Mac, con un servidor local. uso: ota <tarjeta> <url json>
#include "../../noua-nx/menu/src/Ota.hpp"
#include <comun/ota_instalar.hpp>
#include <curl/curl.h>
#include <cassert>
#include <iostream>
namespace fs = std::filesystem; using namespace comun::ota;
static std::string lee(const std::string& f) { std::ifstream i(f, std::ios::binary); return {std::istreambuf_iterator<char>(i), {}}; }
static void pon(const std::string& f, const std::string& s) { fs::create_directories(fs::path(f).parent_path()); std::ofstream(f, std::ios::binary) << s; }
#define ES(a) do { if (!(a)) { std::cout << "FALLA linea " << __LINE__ << ": " #a "\n"; return 1; } } while (0)
int main(int, char** v) {
    const std::string r = v[1], u = v[2], S = r + "/" + kServicio, M = r + "/switch/noua-nx/bin/menu/main", N = r + "/switch/noua-nx/nuevo.txt", X = r + "/config/ajeno.txt";
    curl_global_init(CURL_GLOBAL_DEFAULT);
    auto limpia = [&] { fs::remove_all(r); pon(S, "servicio viejo"); pon(M, "menu viejo"); pon(M + ".npdm", "npdm"); pon(r + ota::kClave, std::string(64, 'k') + "\n"); };
    ES(ota::masNueva("v1.0.10", "1.0.9")); ES(!ota::masNueva("1.0.0", "v1.0.0")); ES(!ota::masNueva("0.9", "1.0.0"));
    ES(ota::direccion("a/b") == "https://api.github.com/repos/a/b/releases/latest"); ES(ota::direccion("a/b/c").empty()); ES(ota::direccion("").empty()); ES(ota::direccion("8.8.8.8").empty()); ES(ota::direccion("http://8.8.8.8/a").empty()); ES(ota::direccion("http://192.168.1.2.mal.com/a").empty()); ES(ota::direccion("http://10.0.0.1@mal.com/").empty()); ES(ota::direccion("192.168.1.20") == "http://192.168.1.20:48211/noua-nx.json"); ES(ota::direccion("http://x.com/a").empty());
    for (auto m : {"../x", "atmosphere/contents/0100000000001000/../x", "switch/noua-nx/../../x", "switch/otra/a", "/switch/noua-nx/a", "switch/noua-nx/", "switch\\noua-nx\\a"}) ES(!rutaPermitida(m));
    std::atomic<int> p{0}; ota::Lugar l{r, "", nullptr}; ota::Version q;
    auto baja = [&](const std::string& cual) { const std::string e = ota::buscar(u + cual, l, q); return e.empty() ? ota::bajar(q, l, p) : e; };
    // normal
    limpia(); ES(baja("bien.json").empty()); ES(leer(r).fase == "lista"); ES(lee(S) == "servicio viejo");
    ES(alArrancar(r)); ES(lee(S) == "servicio nuevo"); ES(lee(M).size() == 300000); ES(lee(N) == "hola"); ES(!fs::exists(X)); ES(leer(r).fase == "instalada");
    ES(!alArrancar(r)); confirmar(r); ES(leer(r).fase.empty()); ES(!fs::exists(r + kCarpeta + "/respaldo")); ES(lee(S) == "servicio nuevo");
    // la versión nueva no arranca: vuelve la anterior sola
    limpia(); ES(baja("bien.json").empty()); ES(alArrancar(r)); ES(!alArrancar(r)); ES(!alArrancar(r)); ES(alArrancar(r));
    ES(lee(S) == "servicio viejo"); ES(lee(M) == "menu viejo"); ES(!fs::exists(N)); ES(leer(r).fase == "deshecha"); ES(!alArrancar(r));
    // se apaga a la mitad del cambio
    limpia(); ES(baja("bien.json").empty()); { const std::string b = r + kCarpeta; fs::create_directories(fs::path(b + "/respaldo/" + kServicio).parent_path()); escribir(r, {"cambiando", "v2", 0}); pon(b + "/puestos.txt", std::string("c ") + kServicio + "\nn switch/noua-nx/nuevo.txt\n"); fs::rename(S, b + "/respaldo/" + kServicio); }
    ES(!alArrancar(r)); ES(lee(S) == "servicio viejo"); ES(lee(M) == "menu viejo");
    // sigue una descarga a medias, y sin soporte del servidor
    for (auto c : {"bien.json", "sinrango.json", "salto.json", "redir/salto.json"}) { limpia(); ES(ota::buscar(u + c, l, q).empty()); const std::string z = lee(std::string(v[3]) + "/noua-nx.zip"); pon(r + kCarpeta + "/paquete.txt", q.sha + "\n"); pon(r + kCarpeta + "/paquete.zip.part", z.substr(0, z.size() / 2)); const std::string e = ota::bajar(q, l, p); std::cout << c << ": " << e << "\n"; ES(e.empty()); ES(p == 100); }
    // malas
    for (auto c : {"firma.json", "huella.json", "sinhuella.json", "incompleto.json", "noexiste.json", "basura.json", "corto.json"}) { limpia(); const std::string e = baja(c); std::cout << c << ": " << e << "\n"; ES(!e.empty()); ES(leer(r).fase.empty()); ES(!alArrancar(r)); ES(lee(S) == "servicio viejo"); }
    std::cout << "OTA: todo bien\n";
}
