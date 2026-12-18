// noua nx (.nro): vuelve a poner noua nx como menú de inicio. Al abrirlo lo activa; falta reiniciar para verlo.
// Las pantallas ya vienen dibujadas (activador/pantallas, hechas con vista/): RGBA de 1280x720 con zlib.
#include <comun/activar.hpp>
#include <switch.h>
#include <zlib.h>
#include <cstring>

namespace {
enum Pantalla { Activado, YaEstaba, Falta, Fallo, AMano };
constexpr const char* kArchivo[] = {"activado", "ya", "falta", "fallo", "amano"};
constexpr std::size_t kAncho = 1280 * 4, kTam = kAncho * 720;

void mostrar(Framebuffer& fb, int p) {
    std::ifstream in(std::string("romfs:/") + kArchivo[p] + ".z", std::ios::binary);
    const std::string z{std::istreambuf_iterator<char>(in), {}};
    std::string px(kTam, '\0');
    uLongf n = kTam;
    if (uncompress(reinterpret_cast<Bytef*>(px.data()), &n, reinterpret_cast<const Bytef*>(z.data()), z.size()) != Z_OK) return;
    for (int k = 0; k < 2; ++k) { // las dos imágenes que se alternan
        u32 paso = 0;
        u8* d = static_cast<u8*>(framebufferBegin(&fb, &paso));
        for (std::size_t y = 0; y < 720; ++y) std::memcpy(d + y * paso, px.data() + y * kAncho, kAncho);
        framebufferEnd(&fb);
    }
}
bool reiniciar() {
    fsdevCommitDevice("sdmc");
    if (R_SUCCEEDED(spsmInitialize())) {
        const Result rc = spsmShutdown(true);
        spsmExit();
        if (R_SUCCEEDED(rc)) { svcSleepThread(10'000'000'000ULL); return true; }
    }
    if (R_SUCCEEDED(bpcInitialize())) {
        const Result rc = bpcRebootSystem();
        bpcExit();
        if (R_SUCCEEDED(rc)) { svcSleepThread(10'000'000'000ULL); return true; }
    }
    return false;
}
} // namespace

int main(int, char**) {
    using comun::activar::Fue;
    const Fue f = comun::activar::activar("sdmc:");
    fsdevCommitDevice("sdmc");
    int p = f == Fue::Bien ? Activado : f == Fue::Ya ? YaEstaba : f == Fue::Falta ? Falta : Fallo;
    romfsInit();
    Framebuffer fb;
    framebufferCreate(&fb, nwindowGetDefault(), 1280, 720, PIXEL_FORMAT_RGBA_8888, 2);
    framebufferMakeLinear(&fb);
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeAny(&pad);
    hidInitializeTouchScreen();
    mostrar(fb, p);
    bool tocaba = true; // el toque con el que se abrió no cuenta
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 b = padGetButtonsDown(&pad);
        HidTouchScreenState t{};
        const bool toca = hidGetTouchScreenStates(&t, 1) && t.count > 0;
        const bool nuevo = toca && !tocaba;
        tocaba = toca;
        const bool hayReinicio = p == Activado || p == YaEstaba;
        const float x = nuevo ? static_cast<float>(t.touches[0].x) : -1, y = nuevo ? static_cast<float>(t.touches[0].y) : -1;
        const bool izq = y >= 520 && y < 600 && x >= 340 && x < 640, der = y >= 520 && y < 600 && x >= 640 && x < 940; // los dos botones
        if (hayReinicio && ((b & HidNpadButton_A) || izq)) {
            if (reiniciar()) break;
            mostrar(fb, p = AMano);
        } else if ((b & (HidNpadButton_B | HidNpadButton_Plus)) || (hayReinicio ? der : izq || der) || (!hayReinicio && (b & HidNpadButton_A))) break;
        svcSleepThread(16'000'000ULL);
    }
    framebufferClose(&fb);
    romfsExit();
}
