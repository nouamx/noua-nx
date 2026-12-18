#pragma once
#include <nlohmann/json.hpp>
#include <fstream>

namespace comun::lock_screen {
// El menú guarda "bloqueo" en sus ajustes; si todavía no hay ajustes, está activada.
inline bool enabled() {
    std::ifstream in("sdmc:/config/noua-nx/ajustes.json");
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object()) return true;
    const auto at = j.find("bloqueo");
    return at == j.end() || !at->is_boolean() || at->get<bool>();
}
// El botón de bloqueo primero bloquea con la pantalla encendida y a la segunda la apaga.
inline bool lockFirst() {
    std::ifstream in("sdmc:/config/noua-nx/ajustes.json");
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object()) return false;
    const auto si = [&](const char* k, bool otro) { const auto at = j.find(k); return at == j.end() || !at->is_boolean() ? otro : at->get<bool>(); };
    return si("bloqueo", true) && si("soloBloquea", false);
}
}
