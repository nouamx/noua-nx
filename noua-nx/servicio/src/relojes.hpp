#pragma once
#include <comun/file_log.hpp>
#include <switch.h>

// Una tienda o un instalador puede pedir el modo turbo (procesador al máximo y gráfica al mínimo) o cambiar los relojes a
// mano, y cerrarse sin devolverlos: todo se traba hasta reiniciar la consola. Al cerrarse un programa se dejan como estaban.
namespace comun::daemon::relojes {

struct Hz { u32 cpu = 0, gpu = 0, mem = 0; };

inline Hz leer() {
    Hz h;
    if (R_FAILED(clkrstInitialize())) return h;
    const struct { PcvModuleId id; u32* a; } q[] = {{PcvModuleId_CpuBus, &h.cpu}, {PcvModuleId_GPU, &h.gpu}, {PcvModuleId_EMC, &h.mem}};
    for (const auto& m : q) {
        ClkrstSession s{};
        if (R_FAILED(clkrstOpenSession(&s, m.id, 3))) continue;
        clkrstGetClockRate(&s, m.a);
        clkrstCloseSession(&s);
    }
    clkrstExit();
    return h;
}

inline void anota(const char* cuando, const Hz& h) {
    FileLog::log("[relojes] %s cpu=%u gpu=%u mem=%u MHz", cuando, h.cpu / 1'000'000, h.gpu / 1'000'000, h.mem / 1'000'000);
}

// La gráfica nunca baja de 300 MHz en uso normal; en turbo se queda en 76.
inline bool lenta(const Hz& h) { return h.gpu != 0 && h.gpu < 250'000'000; }

// Pedir el turbo y quitarlo obliga al sistema a poner otra vez todos los relojes, aunque los hayan cambiado a mano.
inline void normales(const char* cuando) {
    anota(cuando, leer());
    const Result pon = appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad);
    svcSleepThread(20'000'000ULL);
    const Result quita = appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    const Result cancela = hosversionAtLeast(10, 0, 0) ? appletCancelCpuBoostMode() : 0;
    svcSleepThread(20'000'000ULL);
    anota("después", leer());
    FileLog::log("[relojes] turbo rc=0x%X 0x%X 0x%X", pon, quita, cancela);
}

inline void revisa(const char* cuando) {
    const Hz h = leer();
    if (lenta(h)) normales(cuando);
    else anota(cuando, h);
}

} // namespace comun::daemon::relojes
