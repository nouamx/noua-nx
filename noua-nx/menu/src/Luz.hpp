#pragma once
// La luz del botón HOME avisa de las actualizaciones: parpadea si hay una nueva, respira mientras baja y se queda
// fija cuando ya está lista. El resto del tiempo, apagada.
// - Switch Lite: un pin de la placa (GPIO 0x35000065, como Lite-LED+ y JKSV-BACAN) que solo se prende o se apaga; la
//   respiración se hace prendiéndolo y apagándolo cada 2 ms desde un hilo, y solo mientras baja una actualización.
//   Solo se ve en el inicio y el bloqueo: al abrir un juego o un homebrew, o al dormir, se apaga. El pin se toma solo mientras la luz hace algo y nunca se toca el servicio led ni la carga en reposo (ahí es donde
//   Lite-LED+ podía bloquear la consola al conectarla a cargar).
// - Joy-Con derecho y Control Pro: su aro corre el patrón solo; hid:sys se abre y se cierra en cada cambio.
#include <switch.h>
#include <atomic>
#include <cstring>
#include <initializer_list>

namespace noua {

class Luz {
public:
    static u64 ms() { return armTicksToNs(armGetSystemTick()) / 1'000'000; } // el reloj de la luz; la cápsula azul late con el mismo
    enum Modo { Apagada, Nueva, Bajando, Lista };

    ~Luz() { poner(Apagada); }

    void poner(Modo m) {
        if (m == m_modo) return;
        m_modo = m;
        aros(m);
        if (!lite()) return;
        parar();
        if (m == Apagada) { baja(); return; } // también la que pudo quedar prendida de antes
        if (m == Lista) { fija(); return; }
        m_cual = m;
        m_desde = ms();
        m_sigue = true; // en el núcleo 2: en el 0, el de la pantalla, la interrumpía mil veces por segundo
        if (R_FAILED(threadCreate(&m_hilo, hilo, this, nullptr, 0x4000, 0x28, 2))) return;
        if (R_SUCCEEDED(threadStart(&m_hilo))) m_hay = true;
        else threadClose(&m_hilo);
    }

private:
    static constexpr u32 kPin = 0x35000065, kAcceso = 3;
    static constexpr u64 kPeriodo = 2'000'000; // 2 ms
    static constexpr int kMin = 8, kMax = 255;

    static bool lite() {
        static const bool es = [] {
            SetSysProductModel p = SetSysProductModel_Invalid;
            if (R_FAILED(setsysInitialize())) return false;
            const bool r = R_SUCCEEDED(setsysGetProductModel(&p)) && p == SetSysProductModel_Hoag;
            setsysExit();
            return r;
        }();
        return es;
    }

    // Brillo de 0 a 255 a los t ms: una nueva, dos destellos cada 2.5 s; bajando, respira cada 2.4 s.
    static int brillo(Modo m, u64 t) {
        if (m == Nueva) {
            const u64 f = t % 2500;
            return (f < 120 || (f >= 260 && f < 380)) ? kMax : 0;
        }
        const u64 f = t % 2400, sube = f < 1200 ? f : 2400 - f;
        return kMin + static_cast<int>((kMax - kMin) * sube / 1200);
    }

    static void hilo(void* yo) {
        auto* l = static_cast<Luz*>(yo);
        if (R_FAILED(gpioInitialize())) return;
        GpioPadSession pin{};
        if (R_SUCCEEDED(gpioOpenSession2(&pin, kPin, kAcceso))) {
            gpioPadSetDirection(&pin, GpioDirection_Output);
            while (l->m_sigue) {
                const Modo m = l->m_cual;
                const int b = brillo(m, ms()); // con el reloj del sistema, como la cápsula azul
                if (b <= 0) { gpioPadSetValue(&pin, GpioValue_Low); svcSleepThread(20'000'000); continue; } // apagada: sin prisa
                if (b >= kMax) { gpioPadSetValue(&pin, GpioValue_High); svcSleepThread(20'000'000); continue; }
                const u64 on = kPeriodo * static_cast<u64>(b) / kMax;
                gpioPadSetValue(&pin, GpioValue_High);
                svcSleepThread(on);
                gpioPadSetValue(&pin, GpioValue_Low);
                svcSleepThread(kPeriodo - on);
            }
            gpioPadSetValue(&pin, GpioValue_Low);
            gpioPadClose(&pin);
        }
        gpioExit();
    }

    static void baja() {
        if (R_FAILED(gpioInitialize())) return;
        GpioPadSession pin{};
        if (R_SUCCEEDED(gpioOpenSession2(&pin, kPin, kAcceso))) {
            gpioPadSetDirection(&pin, GpioDirection_Output);
            gpioPadSetValue(&pin, GpioValue_Low);
            gpioPadClose(&pin);
        }
        gpioExit();
    }

    void fija() {
        if (R_FAILED(gpioInitialize())) return;
        if (R_SUCCEEDED(gpioOpenSession2(&m_fija, kPin, kAcceso))) {
            gpioPadSetDirection(&m_fija, GpioDirection_Output);
            gpioPadSetValue(&m_fija, GpioValue_High);
            m_hayFija = true;
        } else gpioExit();
    }

    void parar() {
        if (m_hay) {
            m_sigue = false;
            threadWaitForExit(&m_hilo);
            threadClose(&m_hilo);
            m_hay = false;
        }
        if (m_hayFija) {
            gpioPadSetValue(&m_fija, GpioValue_Low);
            gpioPadClose(&m_fija);
            gpioExit();
            m_hayFija = false;
        }
    }

    // Joy-Con derecho y Control Pro: respira con una nueva o bajando, fija si está lista.
    static void aros(Modo m) {
        if (hosversionBefore(7, 0, 0) || R_FAILED(hidsysInitialize())) return;
        HidsysNotificationLedPattern p;
        std::memset(&p, 0, sizeof(p));
        if (m == Lista) {
            p.baseMiniCycleDuration = 0xF;
            p.totalMiniCycles = 0x1;
            p.startIntensity = 0xF;
            p.miniCycles[0] = {0xF, 0x0, 0xF, 0};
        } else if (m != Apagada) {
            p.baseMiniCycleDuration = 0x8;
            p.totalMiniCycles = 0x2;
            p.startIntensity = 0x2;
            p.miniCycles[0] = {0xF, 0xF, 0x0, 0};
            p.miniCycles[1] = {0x2, 0xF, 0x0, 0};
        }
        for (HidNpadIdType id : {HidNpadIdType_Handheld, HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4,
                                 HidNpadIdType_No5, HidNpadIdType_No6, HidNpadIdType_No7, HidNpadIdType_No8}) {
            HidsysUniquePadId pads[2]{};
            s32 n = 0;
            if (R_FAILED(hidsysGetUniquePadsFromNpad(id, pads, 2, &n))) continue;
            for (s32 i = 0; i < n && i < 2; ++i) hidsysSetNotificationLedPattern(&p, pads[i]);
        }
        hidsysExit();
    }

    Modo m_modo = static_cast<Modo>(-1); // aún sin poner: la primera vez siempre se aplica
    std::atomic<Modo> m_cual{Bajando};
    std::atomic<u64> m_desde{0};
    std::atomic<bool> m_sigue{false};
    Thread m_hilo{};
    bool m_hay = false;
    GpioPadSession m_fija{};
    bool m_hayFija = false;
};

} // namespace noua
