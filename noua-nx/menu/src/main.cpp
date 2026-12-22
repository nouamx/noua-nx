// noua nx: el arranque del menú. Derivado del de CardsNX / SwitchU (GPL-3.0).
#include <comun/diagnostic.hpp>
#include <comun/file_log.hpp>
#include <comun/recovery.hpp>
#include <comun/smi_protocol.hpp>
#include <comun/time_budget.hpp>
#include <comun/version.hpp>

#include "AppletLauncher.hpp"
#include "Arranque.hpp"
#include "DebugLog.hpp"
#include "Library.hpp"
#include "NouaActivity.hpp"
#include <nxui/Application.hpp>
#include <nxui/core/GpuDevice.hpp>
#include <nxui/core/Renderer.hpp>

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace diag = comun::diagnostic;

namespace {
constexpr size_t kMenuAppletHeapSize = 224u * 1024u * 1024u;
}

extern "C" {
u32 __nx_applet_type = AppletType_LibraryApplet;
u32 __nx_fs_num_sessions = 1;
size_t __nx_heap_size = kMenuAppletHeapSize;
TimeServiceType __nx_time_service_type = TimeServiceType_Menu;
}

namespace {
constinit Result lastHeapFailure{};
constexpr size_t kHeapLadder[] = {
    416u * 1024u * 1024u,
    400u * 1024u * 1024u,
    384u * 1024u * 1024u,
    368u * 1024u * 1024u,
    352u * 1024u * 1024u,
    320u * 1024u * 1024u,
    288u * 1024u * 1024u,
    256u * 1024u * 1024u,
    kMenuAppletHeapSize,
    // With a title suspended the applet pool can be short (Spotify playing in
    // a game): with no heap at all the menu can't even open its log, and
    // closes itself to a black screen. Peak use is ~50-80 MiB.
    192u * 1024u * 1024u,
    160u * 1024u * 1024u,
    128u * 1024u * 1024u,
    96u * 1024u * 1024u,
};
}

extern "C" size_t g_nouaHeap = 0;

extern "C" void __libnx_initheap(void) {
    extern char* fake_heap_start;
    extern char* fake_heap_end;

    void* address = nullptr;
    size_t granted = 0;
    // 64 MiB of the applet pool stay free (cristowo/SwitchU's fix): a sysmodule
    // in the applet pool, Switify's service, takes its memory from what this
    // limit says is free. With the 416 MiB rung taken, Spotify playing left
    // 124 KiB: every picture was refused (the covers went) and HOME over a game
    // couldn't make its first texture (a black screen, 2026-11-10).
    size_t available = 0;
    u64 total = 0, used = 0;
    const bool measured = R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) &&
        R_SUCCEEDED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0));
    if (measured && total > used) available = static_cast<size_t>(total - used);
    constexpr size_t kHeadroom = 64u * 1024u * 1024u;
    const size_t ceiling = available > kHeadroom ? available - kHeadroom : 0;
    for (size_t requested : kHeapLadder) {
        if (measured && requested > ceiling && requested > kHeapLadder[std::size(kHeapLadder) - 1]) continue;
        const Result rc = svcSetHeapSize(&address, requested);
        if (R_SUCCEEDED(rc)) {
            granted = requested;
            break;
        }
        lastHeapFailure = rc;
    }

    g_nouaHeap = granted;
    fake_heap_start = static_cast<char*>(address);
    fake_heap_end = static_cast<char*>(address) + granted;
}

namespace {

ViDisplay g_menuDisplay{};
ViLayer g_menuLayer{};
NWindow g_menuWindow{};

void initializeMenuWindow() {
    auto step = [](const char* name, auto call) {
        diag::begin("VI", name);
        return diag::end("VI", "END", call());
    };
    Result rc = step("viInitialize BEGIN", [] { return viInitialize(ViServiceType_Default); });
    if (R_SUCCEEDED(rc)) rc = step("viOpenDefaultDisplay BEGIN", [] { return viOpenDefaultDisplay(&g_menuDisplay); });
    if (R_SUCCEEDED(rc)) rc = step("viCreateLayer BEGIN", [] { return viCreateLayer(&g_menuDisplay, &g_menuLayer); });
    if (R_SUCCEEDED(rc)) {
        rc = step("VI preserve aspect BEGIN", [] { return viSetLayerScalingMode(&g_menuLayer, ViScalingMode_PreserveAspectRatio); });
        if (R_FAILED(rc))
            rc = step("VI fit to layer BEGIN", [] { return viSetLayerScalingMode(&g_menuLayer, ViScalingMode_FitToLayer); });
    }
    if (R_SUCCEEDED(rc)) rc = step("nwindowCreateFromLayer BEGIN", [] { return nwindowCreateFromLayer(&g_menuWindow, &g_menuLayer); });
    if (R_FAILED(rc)) {
        diag::stop();
        diagAbortWithResult(rc);
    }
    nxui::GpuDevice::setWindow(&g_menuWindow);
}

} // namespace

extern "C" void __appInit(void) {
    diag::origin = armGetSystemTick();
    noua::arranque::g_t0 = diag::origin;
    diag::component = "menu";
    diag::begin("BOOT", "__appInit BEGIN");
    if (lastHeapFailure)
        diag::log(g_nouaHeap ? diag::Level::Warn : diag::Level::Error, "MEM",
                  g_nouaHeap ? "Heap request rejected before fallback" : "All heap requests rejected",
                  lastHeapFailure);
    Result rc;
    svcOutputDebugString("[noua-menu] __appInit start", 27);

    diag::begin("IPC", "smInitialize BEGIN");
    rc = diag::end("IPC", "smInitialize END", smInitialize());
    if (R_FAILED(rc)) diagAbortWithResult(rc);

    diag::begin("IPC", "fsInitialize BEGIN");
    rc = diag::end("IPC", "fsInitialize END", fsInitialize());
    if (R_FAILED(rc)) diagAbortWithResult(rc);

    diag::begin("IPC", "appletInitialize BEGIN");
    rc = diag::end("IPC", "appletInitialize END", appletInitialize());
    if (R_FAILED(rc)) {
        svcOutputDebugString("[noua-menu] appletInitialize FAIL", 33);
        diagAbortWithResult(rc);
    }
    svcOutputDebugString("[noua-menu] appletInitialize OK", 31);

    diag::begin("IPC", "hidInitialize BEGIN");
    rc = diag::end("IPC", "hidInitialize END", hidInitialize());
    if (R_FAILED(rc)) svcOutputDebugString("[noua-menu] hidInitialize FAIL", 30);

    diag::begin("IPC", "setsysInitialize BEGIN");
    diag::end("IPC", "setsysInitialize END", setsysInitialize());
    diag::begin("IPC", "setInitialize BEGIN");
    diag::end("IPC", "setInitialize END", setInitialize());
    diag::begin("IPC", "plInitialize BEGIN");
    diag::end("IPC", "plInitialize END", plInitialize(PlServiceType_System));
    diag::begin("IPC", "psmInitialize BEGIN");
    diag::end("IPC", "psmInitialize END", psmInitialize());
    diag::begin("IPC", "lblInitialize BEGIN");
    diag::end("IPC", "lblInitialize END", lblInitialize());
    diag::begin("IPC", "splInitialize BEGIN");
    diag::end("IPC", "splInitialize END", splInitialize());
    diag::begin("IPC", "accountInitialize BEGIN");
    diag::end("IPC", "accountInitialize END", accountInitialize(AccountServiceType_System));

    {
        SetSysFirmwareVersion fw = {};
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw)))
            hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro) | BIT(31));
    }
    // Not timeInitialize(): the time service rarely has its 6 sessions free for HOME (comun/time_budget.hpp).
    comun::timebudget::poll();

    diag::begin("FS", "SD mount BEGIN");
    rc = diag::end("FS", "SD mount END", fsdevMountSdmc());
    if (R_FAILED(rc)) {
        svcOutputDebugString("[noua-menu] fsdevMountSdmc FAIL, retry", 38);
        svcSleepThread(100'000'000ULL);
        rc = diag::end("FS", "SD mount END", fsdevMountSdmc());
    }

    if (R_SUCCEEDED(rc)) {
        std::error_code ec;
        std::filesystem::create_directories("sdmc:/config/noua-nx", ec);
        diag::start("sdmc:/config/noua-nx/diagnostic-menu.log",
                    "sdmc:/config/noua-nx/diagnostic-menu.old", &nxui::g_phase, &nxui::g_phaseSerial);
    }
    comun::FileLog::open("menu");
    DebugLog::openFileLog();
    DebugLog::log("[menu] __appInit complete (sd mount: 0x%X)", rc);

    diag::begin("IPC", "nsInitialize BEGIN");
    rc = diag::end("IPC", "nsInitialize END", nsInitialize());
    if (R_FAILED(rc))
        DebugLog::log("[menu] nsInitialize FAILED: 0x%X", rc);
    else
        DebugLog::log("[menu] nsInitialize OK");

    initializeMenuWindow();
    DebugLog::log("[menu] display window initialized");

    svcOutputDebugString("[noua-menu] __appInit done", 26);
}

extern "C" void __appExit(void) {
    DebugLog::closeFileLog();
    comun::FileLog::close();

    nwindowClose(&g_menuWindow);
    viCloseLayer(&g_menuLayer);
    viCloseDisplay(&g_menuDisplay);
    viExit();

    nsExit();
    accountExit();
    splExit();
    lblExit();
    psmExit();
    plExit();

    hidExit();
    appletExit();

    setExit();
    setsysExit();
    timeExit();

    diag::stop();
    fsdevUnmountAll();
    fsExit();
    smExit();
}

static void alCambiarPantalla(AppletHookType tipo, void* app) {
    if (tipo == AppletHookType_OnOperationMode || tipo == AppletHookType_OnResume) static_cast<nxui::Application*>(app)->requestRedraw();
}

static comun::smi::MenuStartMode readStartMode() {
    LibAppletArgs args{};
    AppletStorage stor{};
    if (R_SUCCEEDED(appletPopInData(&stor))) {
        s64 sz = 0;
        appletStorageGetSize(&stor, &sz);
        if (sz >= (s64)sizeof(LibAppletArgs)) {
            appletStorageRead(&stor, 0, &args, sizeof(args));
        }
        appletStorageClose(&stor);
    }
    return static_cast<comun::smi::MenuStartMode>(args.LaVersion);
}

static comun::smi::SystemStatus readSystemStatus() {
    comun::smi::SystemStatus status{};
    AppletStorage stor{};
    if (R_SUCCEEDED(appletPopInData(&stor))) {
        s64 sz = 0;
        appletStorageGetSize(&stor, &sz);
        // An older daemon (right after an update, before a restart) sends less.
        if (sz >= 56)
            appletStorageRead(&stor, 0, &status, std::min<size_t>((size_t)sz, sizeof(status)));
        appletStorageClose(&stor);
    }
    return status;
}
int main(int, char**) {
    std::srand(static_cast<unsigned>(std::time(nullptr)));
    char linea[140];
    const u32 fw = hosversionGet();
    std::snprintf(linea, sizeof linea, "noua nx %s HOS=%u.%u.%u heap=%zu MiB", comun::kVersion, (fw >> 16) & 255, (fw >> 8) & 255, fw & 255, g_nouaHeap >> 20);
    diag::log(diag::Level::Info, "BOOT", linea);
    DebugLog::log("[menu] %s", linea);

    const auto modo = readStartMode();
    const auto estado = readSystemStatus();
    const bool alEncender = modo == comun::smi::MenuStartMode::StartupBoot;
    std::error_code ec;

    // Un arranque que falla va seguido de uno seguro, y si también falla, de uno mínimo (sin
    // imágenes, red, sonido ni ajustes): nunca una pantalla negra que parpadea para siempre.
    // La cuenta se borra en cuanto el menú lleva un momento funcionando.
    int van = 0, seguro = 0;
    if (alEncender) std::filesystem::remove(bib::kMenuSeguro, ec);
    else std::ifstream(bib::kMenuArrancando) >> van;
    std::ifstream(bib::kMenuSeguro) >> seguro; // 1 o 2: lo que sí funcionó desde que se encendió
    van = std::clamp(van, 0, 9);
    std::ofstream(bib::kMenuArrancando) << van + 1;
    bib::g_minimo = van >= 2 || seguro >= 2 || comun::recovery::enabled();
    bib::g_safeStart = bib::g_minimo || van > 0 || seguro > 0;
    if (alEncender || van > 0)
        bib::startLogBegin(alEncender, "=== arranque " + std::to_string(van + 1) + (bib::g_minimo ? " (minimo)" : bib::g_safeStart ? " (seguro)" : " (normal)") + ", modo " + std::to_string(static_cast<u32>(modo)) + " ===");

    // Solo al encender: volver de un juego tiene que ser rápido.
    if (alEncender && !bib::g_minimo) {
        AppletLauncher::restoreHbmenu(); // (el cargador solo se pone para abrir un homebrew)
        AppletLauncher::prepareHbl();
    }


    nxui::Renderer::setShaderBasePath(std::string(bib::kAssets) + "shaders/");
    nxui::Application::setDiagnosticSink([](const char* fase, bool entrada) {
        if (entrada) diag::log(std::strncmp(fase, "A pressed", 9) == 0 ? diag::Level::Debug : diag::Level::Trace, "INPUT", fase);
        else diag::begin("UI", fase);
    });
    nxui::GpuDevice::setLogSink([](const char* m) {
        diag::log(diag::Level::Warn, "GPU", m);
        DebugLog::log("%s", m);
    });

    // (el audio se abre después del primer cuadro: ver Audio::start)
    if (SDL_Init(0) < 0) DebugLog::log("[menu] SDL_Init: %s", SDL_GetError());
    if (TTF_Init() < 0) DebugLog::log("[menu] TTF_Init: %s", TTF_GetError());
    {
        nxui::Application app;
        auto inicio = std::make_unique<noua::NouaActivity>(estado.suspended_app_id, estado.app_running, alEncender);
        inicio->setWakeStart(modo == comun::smi::MenuStartMode::WakeUp);
        app.setActivity(std::move(inicio));
        try {
            if (app.initialize()) {
                AppletHookCookie hook{};
                appletHook(&hook, alCambiarPantalla, &app);
                app.run();
                appletUnhook(&hook);
            } else {
                diag::log(diag::Level::Error, "UI", "Application initialization failed");
                bib::startStep("app.initialize fallo");
            }
        } catch (const std::exception& e) { // (para el registro: el proceso termina igual)
            diag::log(diag::Level::Error, "UI", "Unhandled exception");
            bib::startStep(std::string("excepcion: ") + e.what());
            throw;
        }
        app.shutdown();
    }
    TTF_Quit();
    SDL_Quit();
    DebugLog::log("[menu] exit");
    return 0;
}
