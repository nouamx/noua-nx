#include "Ajustes.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace bib {
void writeLater(const std::string& path, std::string text); // Library.cpp
namespace {
using nlohmann::json;

template <class T> void toma(const json& j, const char* k, T& v) { // una clave dañada no pierde las demás
    try { if (const auto i = j.find(k); i != j.end()) v = i->get<T>(); } catch (const std::exception&) {}
}
json leer(const std::string& f) {
    std::ifstream in(f);
    if (!in) return nullptr;
    return json::parse(in, nullptr, false);
}

// Una sola vez: lo que el usuario ya había arreglado en la versión que iba sobre Cards NX.
void traer(Ajustes& a) {
    const std::string v = "sdmc:/config/CardsNX/";
    if (const json j = leer(v + "settings.json"); j.is_object()) {
        toma(j, "names", a.nombres); toma(j, "user", a.uid); toma(j, "clock24", a.reloj24); toma(j, "motion", a.movimiento);
        std::map<std::string, std::string> o;
        toma(j, "hiddenCards", o);
        for (const auto& [k, n] : o) a.ocultos.insert(k);
    }
    if (const json j = leer(v + "noua.json"); j.is_object()) {
        toma(j, "fijos", a.fijos); toma(j, "caratulas", a.caratulas); toma(j, "usuario", a.usuario); toma(j, "sonidos", a.sonidos);
    }
    if (const json j = leer(v + "home.json"); j.is_object()) toma(j, "steamGridDbApiKey", a.clave);
    std::error_code ec;
    const std::string horas = "homebrew_playtime.log";
    if (!std::filesystem::exists(kConfig + horas, ec)) std::filesystem::copy_file(v + horas, kConfig + horas, ec);
    const std::string nueva = std::string(kConfig) + "imagenes";
    std::filesystem::create_directories(nueva, ec);
    for (const auto& e : std::filesystem::directory_iterator(v + "cards", ec)) { // las elegidas a mano
        const std::string x = e.path().extension().string();
        if (x == ".coverme" || x == ".bgme") std::filesystem::copy_file(e.path(), nueva + "/" + e.path().filename().string(), ec);
    }
}
} // namespace

bool Ajustes::cargar() {
    const json j = leer(kAjustes);
    if (!j.is_object()) {
        if (!soloLectura) { traer(*this); miniaturas = caratulas; guardar(); }
        return false;
    }
    toma(j, "tema", tema);
    toma(j, "matiz", matiz); toma(j, "saturacion", saturacion); toma(j, "brillo", brillo);
    if (tema >= 4 && tema <= 9) { // los colores fijos de la 1.2.0: ahora son uno personalizado
        static const int k[6][3] = {{190, 96, 90}, {50, 90, 98}, {353, 50, 100}, {273, 63, 90}, {40, 53, 80}, {6, 84, 100}};
        matiz = k[tema - 4][0]; saturacion = k[tema - 4][1]; brillo = k[tema - 4][2];
        tema = 11;
    }
    if (tema < 0 || (tema > 3 && (tema < 10 || tema > 12))) tema = 1;
    matiz = std::clamp(matiz, 0, 359); saturacion = std::clamp(saturacion, 0, 100); brillo = std::clamp(brillo, 0, 100);
    toma(j, "vistaBloqueo", vistaBloqueo);
    vistaBloqueo = std::clamp(vistaBloqueo, 0, 3);
    toma(j, "bloqueo", bloqueo); toma(j, "movimiento", movimiento); toma(j, "reloj24", reloj24); toma(j, "ampm", ampm); toma(j, "soloBloquea", soloBloquea); toma(j, "foto", foto); toma(j, "fondoNoua", fondoNoua); toma(j, "luzHome", luzHome); toma(j, "ultimaBusqueda", ultimaBusqueda); toma(j, "fallosBusqueda", fallosBusqueda); toma(j, "fotoInicio", fotoInicio); toma(j, "sonidos", sonidos);
    toma(j, "tocarDesbloquea", tocarDesbloquea); toma(j, "tiempoBloqueo", tiempoBloqueo); tiempoBloqueo = std::clamp(tiempoBloqueo, 0, 6);
    toma(j, "verTiempo", verTiempo); toma(j, "vistaInicio", vistaInicio); vistaInicio = std::clamp(vistaInicio, 0, 1);
    toma(j, "clave", clave); toma(j, "usuario", usuario); toma(j, "uid", uid); toma(j, "nombres", nombres);
    toma(j, "alfabetico", alfabetico); toma(j, "fijos", fijos); toma(j, "caratulas", caratulas); toma(j, "enJuegos", enJuegos); toma(j, "ocultos", ocultos); toma(j, "rapido", rapido); toma(j, "rapidoBoton", rapidoBoton); toma(j, "rapidoOrden", rapidoOrden); toma(j, "alfabeticoHb", alfabeticoHb); toma(j, "menos", menos); toma(j, "menosNombre", menosNombre);
    toma(j, "ultimo", ultimo); toma(j, "hbRuta", hbRuta); toma(j, "hbPrestado", hbPrestado); toma(j, "huellaNro", huellaNro);
    toma(j, "listas", listas); toma(j, "fuente", fuente); toma(j, "sonido", sonido);
    toma(j, "musica", musica); toma(j, "volMusica", volMusica); toma(j, "musicaPista", musicaPista); toma(j, "musicaSeg", musicaSeg); toma(j, "musicaPausa", musicaPausa); toma(j, "verHomebrew", verHomebrew); toma(j, "idioma", idioma); toma(j, "desarrollador", desarrollador);
    volMusica = std::clamp(volMusica, 0, 100);
    if (j.contains("miniaturas")) toma(j, "miniaturas", miniaturas);
    else miniaturas = caratulas; // antes la carátula elegida era también la miniatura
    return true;
}
void Ajustes::guardar() const {
    if (soloLectura) return;
    const json j = {{"tema", tema}, {"matiz", matiz}, {"saturacion", saturacion}, {"brillo", brillo}, {"bloqueo", bloqueo}, {"soloBloquea", soloBloquea}, {"foto", foto}, {"fondoNoua", fondoNoua}, {"luzHome", luzHome}, {"ultimaBusqueda", ultimaBusqueda}, {"fallosBusqueda", fallosBusqueda}, {"fotoInicio", fotoInicio}, {"vistaBloqueo", vistaBloqueo}, {"movimiento", movimiento}, {"reloj24", reloj24}, {"ampm", ampm}, {"sonidos", sonidos},
        {"clave", clave}, {"usuario", usuario}, {"uid", uid}, {"nombres", nombres}, {"fijos", fijos}, {"miniaturas", miniaturas}, {"caratulas", caratulas}, {"alfabetico", alfabetico},
        {"enJuegos", enJuegos}, {"ocultos", ocultos}, {"rapido", rapido}, {"rapidoBoton", rapidoBoton}, {"rapidoOrden", rapidoOrden}, {"alfabeticoHb", alfabeticoHb}, {"menos", menos}, {"menosNombre", menosNombre}, {"ultimo", ultimo}, {"hbRuta", hbRuta}, {"hbPrestado", hbPrestado}, {"huellaNro", huellaNro},
        {"listas", listas}, {"fuente", fuente}, {"sonido", sonido}, {"musica", musica}, {"volMusica", volMusica}, {"musicaPista", musicaPista}, {"musicaSeg", musicaSeg}, {"musicaPausa", musicaPausa}, {"verHomebrew", verHomebrew}, {"idioma", idioma}, {"desarrollador", desarrollador}, {"tocarDesbloquea", tocarDesbloquea}, {"tiempoBloqueo", tiempoBloqueo}, {"vistaInicio", vistaInicio}, {"verTiempo", verTiempo}};
    writeLater(kAjustes, j.dump(2, ' ', false, json::error_handler_t::replace));
}

} // namespace bib
