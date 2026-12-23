// nouaNX: la pantalla en el Switch (ver NouaActivity.hpp).
#include "Arranque.hpp"
#include "DebugLog.hpp"
#include "Carpetas.hpp"
#include "Idioma.hpp"
#include "NouaActivity.hpp"

#include <malloc.h>
#include <nxui/Application.hpp>
#include <nxui/core/GpuDevice.hpp>
#include <nxui/core/ThreadPool.hpp>
#include <nxui/third_party/stb/stb_image.h>
#include <nxui/widgets/Widget.hpp>
#include <nlohmann/json.hpp>
#include <switch.h>
#include <comun/activar.hpp>
#include <comun/ns_ext.hpp>
#include "BluetoothManager.hpp"
#include "ordenes.hpp"
#include <comun/ota_instalar.hpp>
#include <comun/recovery.hpp>
#include <comun/version.hpp>
#include <comun/smi_protocol.hpp>
#include <comun/time_budget.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace noua {

using bib::Game;
using bib::idText;
using nxui::Color;

namespace {
constexpr const char* kClaveFalta = "Pon imágenes en la carpeta noua_nx/imagenes o tu clave de SteamGridDB en Ajustes";

template <class T> bool listo(std::future<T>& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
void aparte() { // este hilo no estorba al de la pantalla
    nxui::moveToWorkerCores();
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
}
AccountUid uidNx(const bib::AccountUidLike& u) { AccountUid r{}; r.uid[0] = u.uid[0]; r.uid[1] = u.uid[1]; return r; }
std::string uidTexto(const bib::AccountUidLike& u) {
    char b[40];
    std::snprintf(b, sizeof b, "%016llX%016llX", static_cast<unsigned long long>(u.uid[0]), static_cast<unsigned long long>(u.uid[1]));
    return b;
}
bool abrirImagen(const std::vector<std::uint8_t>& d, std::vector<std::uint8_t>& px, int& w, int& h, int maxW, bool propia = false) {
    if (d.empty()) return false;
    unsigned char* p = bib::decodePicture(d.data(), static_cast<int>(d.size()), w, h, propia);
    if (!p) return false;
    px.assign(p, p + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(p);
    bib::scaleDown(px, w, h, maxW);
    return true;
}
// Las capturas que están en la memoria de la consola; las de la microSD están en Nintendo/Album.
constexpr const char* kAlbumSd = "sdmc:/Nintendo/Album";
constexpr const char* kAlbumNand = "albumnand:/";
std::mutex g_albumMu;
bool g_albumHay = false;
bool montarAlbum() {
    std::lock_guard<std::mutex> lk(g_albumMu);
    if (g_albumHay) return true;
    FsFileSystem fs{};
    if (R_FAILED(fsOpenImageDirectoryFileSystem(&fs, FsImageDirectoryId_Nand))) return false;
    if (fsdevMountDevice("albumnand", fs) < 0) return false; // (si falla, él mismo lo cierra)
    return g_albumHay = true;
}
void soltarAlbum() {
    std::lock_guard<std::mutex> lk(g_albumMu);
    if (g_albumHay) fsdevUnmountDevice("albumnand");
    g_albumHay = false;
}
const std::string kSonidos = noua::carpetas::kSonidos; // cada carpeta de aquí es un paquete
struct Suena { const char *id, *archivo, *nombre; };
constexpr Suena kAcciones[] = {{"navigation", "moverse", "Moverse"}, {"tab_transition", "pestana", "Cambiar de pestaña"}, {"activation", "elegir", "Elegir"}, {"confirm", "confirmar", "Confirmar o desbloquear"},
    {"show_modal", "abrir", "Abrir un panel"}, {"hide_modal", "cerrar", "Cerrar un panel"}, {"launch_game", "juego", "Abrir un juego"}, {"toggle_on", "encender", "Encender"}, {"toggle_off", "apagar", "Apagar"}};
constexpr const char* kWallpapers = noua::carpetas::kWallpapers; // aquí pone cada quien sus imágenes
// Cómo venía girada la foto del teléfono (EXIF): 1 derecha, 3 de cabeza, 6 y 8 de lado.
int giroExif(const std::vector<std::uint8_t>& d) {
    std::size_t i = 2;
    if (d.size() < 4 || d[0] != 0xFF || d[1] != 0xD8) return 1;
    while (i + 4 <= d.size() && d[i] == 0xFF && d[i + 1] != 0xDA) {
        const std::size_t n = d[i + 2] << 8 | d[i + 3], b = i + 10, fin = std::min(d.size(), i + 2 + n);
        if (n < 2) return 1;
        if (d[i + 1] != 0xE1 || b + 8 > fin || std::memcmp(&d[i + 4], "Exif", 4) != 0) { i += 2 + n; continue; }
        const bool le = d[b] == 'I';
        auto v = [&](std::size_t p, int k) { std::uint32_t x = 0; if (p + k <= fin) for (int q = 0; q < k; ++q) x |= std::uint32_t(d[p + q]) << 8 * (le ? q : k - 1 - q); return x; };
        const std::size_t t = b + v(b + 4, 4);
        for (std::size_t k = 0, c = t < fin ? v(t, 2) : 0; k < c && t + 2 + k * 12 + 12 <= fin; ++k)
            if (v(t + 2 + k * 12, 2) == 0x0112) return static_cast<int>(v(t + 2 + k * 12 + 8, 2));
        return 1;
    }
    return 1;
}
// Una foto derecha, recortada al centro a 16:9 y no más ancha que maxW.
bool abrirFoto(const std::string& ruta, std::vector<std::uint8_t>& px, int& w, int& h, int maxW) {
    if (ruta.rfind(kAlbumNand, 0) == 0 && !montarAlbum()) return false;
    std::error_code ec;
    const auto tam = std::filesystem::file_size(ruta, ec);
    if (ec || tam == 0 || tam > (32u << 20)) return false;
    std::vector<std::uint8_t> d(tam);
    std::ifstream in(ruta, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(d.data()), static_cast<std::streamsize>(tam))) return false;
    const int giro = giroExif(d);
    const bool lado = giro == 6 || giro == 8;
    int ancho = 0, alto = 0, ch = 0;
    if (!stbi_info_from_memory(d.data(), static_cast<int>(d.size()), &ancho, &alto, &ch) || ancho < 1 || alto < 1) return false;
    // de lado, lo que será el ancho es ahora el alto
    const int tope = lado ? std::max(1, static_cast<int>(static_cast<long long>(maxW) * ancho / alto)) : maxW;
    if (!abrirImagen(d, px, w, h, tope, true)) return false;
    if (giro == 3 || lado) {
        std::vector<std::uint8_t> g(px.size());
        const int W2 = lado ? h : w, H2 = lado ? w : h;
        for (int y = 0; y < H2; ++y)
            for (int x = 0; x < W2; ++x) {
                const int sx = giro == 3 ? w - 1 - x : giro == 6 ? y : w - 1 - y, sy = giro == 3 ? h - 1 - y : giro == 6 ? h - 1 - x : x;
                std::memcpy(&g[(static_cast<std::size_t>(y) * W2 + x) * 4], &px[(static_cast<std::size_t>(sy) * w + sx) * 4], 4);
            }
        px = std::move(g); w = W2; h = H2;
    }
    const int cw = std::min(w, std::max(1, h * 16 / 9)), cH = std::min(h, std::max(1, w * 9 / 16)), x0 = (w - cw) / 2, y0 = (h - cH) / 2;
    if (cw != w || cH != h) {
        std::vector<std::uint8_t> g(static_cast<std::size_t>(cw) * cH * 4);
        for (int y = 0; y < cH; ++y) std::memcpy(&g[static_cast<std::size_t>(y) * cw * 4], &px[(static_cast<std::size_t>(y + y0) * w + x0) * 4], static_cast<std::size_t>(cw) * 4);
        px = std::move(g); w = cw; h = cH;
    }
    for (std::size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    return true;
}
std::string tamano(std::uint64_t b) {
    char t[24];
    const double mb = b / 1048576.0;
    if (mb >= 1024) std::snprintf(t, sizeof t, "%.1f GB", mb / 1024);
    else std::snprintf(t, sizeof t, mb >= 10 ? "%.0f MB" : "%.1f MB", mb);
    return t;
}
// El color que manda en un icono, en tres tonos (para el paisaje de lo que no tiene fondo).
void tonos(const std::vector<std::uint8_t>& px, std::uint32_t t[3]) {
    double r = 0, g = 0, b = 0, n = 0;
    for (std::size_t i = 0; i + 3 < px.size(); i += 4 * 37) {
        const double mx = std::max({px[i], px[i + 1], px[i + 2]}), mn = std::min({px[i], px[i + 1], px[i + 2]});
        const double p = (.08 + (mx - mn) / 255.) * (px[i + 3] / 255.); // pesan más los colores vivos
        r += px[i] * p; g += px[i + 1] * p; b += px[i + 2] * p; n += p;
    }
    if (n < 1e-6) { r = 70; g = 90; b = 140; n = 1; }
    const float c[3] = {static_cast<float>(r / n) / 255.f, static_cast<float>(g / n) / 255.f, static_cast<float>(b / n) / 255.f};
    const float l = std::max(.02f, .3f * c[0] + .59f * c[1] + .11f * c[2]), meta[3] = {.11f, .34f, .66f};
    for (int k = 0; k < 3; ++k) {
        std::uint32_t v = 0;
        for (int i = 0; i < 3; ++i) {
            float x = c[i] * meta[k] / l;
            if (k == 2) x = x * .8f + .14f;
            v = v << 8 | static_cast<std::uint32_t>(std::clamp(x, 0.f, 1.f) * 255.f);
        }
        t[k] = v;
    }
}

class Pintor final : public nxui::Widget {
public:
    explicit Pintor(std::function<void(nxui::Renderer&)> f) : m_f(std::move(f)) { setRect({0.f, 0.f, 1280.f, 720.f}); }
protected:
    void onRender(nxui::Renderer& r) override { m_f(r); }
private:
    std::function<void(nxui::Renderer&)> m_f;
};

constexpr const char* kHbmenu = "sdmc:/hbmenu.nro";
struct Sis { const char* accion; const char* nombre; const char* sub; std::uint32_t c[3]; };
constexpr Sis kSis[] = {
    {"album", "Álbum", "Capturas y videos", {0x18324f, 0x2f6c93, 0x7cc9e8}},
    {"ajustes", "Ajustes", "Configuración de la consola", {0x22262f, 0x4b5566, 0x9fb0c6}},
    {"usuarios", "Usuarios", "Perfiles y amigos", {0x1d3d2c, 0x34784f, 0x8ad693}},
    {"controles", "Controles", "Emparejar y ordenar", {0x4d1a24, 0xa53644, 0xff8484}},
    {"mii", "Editor de Mii", "Crea y cambia tus Mii", {0x2b1a66, 0x5136b5, 0x8e6bff}},
};
} // namespace

// ---------------------------------------------------------------- el lienzo

class LienzoNx final : public Lienzo {
public:
    bool cargar(nxui::GpuDevice& g, nxui::Renderer& r) {
        m_g = &g;
        const std::string d = std::string(bib::kAssets) + "fonts/Inter-";
        const std::pair<int, const char*> f[kFuentes] = {{192, "600"}, {33, "700"}, {30, "600"}, {24, "700"}, {21, "700"}, {20, "700"}, {20, "600"}, {18, "600"}, {16, "500"}, {14, "700"}};
        for (int i = 0; i < kFuentes; ++i)
            if (!m_f[i].load(g, r, d + f[i].second + ".ttf", f[i].first)) return false;
        return true;
    }
    void en(nxui::Renderer& r) { m_r = &r; }
    void cuidar() { // los textos que ya no se ven dejan su memoria
        for (auto& f : m_f)
            if (f.maintenanceRequested()) f.trimCache();
    }

    void fondo(Tex a, Tex b, float mezcla, float par, float velo) override {
        m_r->drawGradientRect({0, 0, 1280, 720}, Color(.13f, .17f, .27f), Color(.05f, .07f, .12f));
        auto uno = [&](Tex t, float al) {
            const auto* x = static_cast<const nxui::Texture*>(t);
            if (!x || !x->valid() || al <= 0) return;
            nxui::Rect s = cubre(*x, 1280.f / 720.f);
            s.x += s.width * (.03f + par); s.y += s.height * .03f; s.width *= .94f; s.height *= .94f;
            m_r->drawTextureSub(x, s, {0, 0, 1280, 720}, Color(1, 1, 1, al));
        };
        if (mezcla < 1) uno(a, 1);
        uno(b, a ? mezcla : 1);
        m_r->drawGradientRect({0, 0, 1280, 720}, Color(0, 0, 0, velo), Color(0, 0, 0, velo));
        m_r->drawGradientRect({0, 0, 1280, 200}, Color(0, 0, 0, .34f), Color(0, 0, 0, 0));
        m_r->drawGradientRect({0, 504, 1280, 216}, Color(0, 0, 0, 0), Color(0, 0, 0, .42f));
    }
    void capturar() override {
        m_r->captureGlass();
    }
    void capa(int n) override { m_r->setGlassLayer(n); }
    void cristal(R r, float rad, float ti, float lu, float al, float bl, float cla, C t, C t2, float liso) override { m_r->drawNouaGlass(nx(r), rad, ti, lu, al, bl, cla, nx(t), nx(t2), liso); }
    void lente(R r, float rad, float zoom, float dobla, float a) override { m_r->drawNouaLens(nx(r), rad, zoom, dobla, a); }
    void recorte(const R* r) override { if (r) m_r->pushClipRect(nx(*r)); else m_r->popClipRect(); }
    void imagen(Tex t, R r, float rad, float a) override {
        const auto* x = static_cast<const nxui::Texture*>(t);
        if (x && x->valid() && r.w > 1 && r.h > 1) m_r->drawTextureSubRounded(x, cubre(*x, r.w / r.h), nx(r), rad, Color(1, 1, 1, a));
    }
    void caja(R r, C c, float rad) override { m_r->drawRoundedRect(nx(r), nx(c), rad); }
    void contorno(R r, C c, float rad, float g) override { m_r->drawRoundedRectOutline(nx(r), nx(c), rad, g); }
    void texto(const std::string& s0, float x, float cy, Fuente f, C c) override {
        if (s0.empty() || c.a <= .004f) return;
        const std::string& s = noua::idioma::ver(s0);
        nxui::GpuDevice::EssentialScope siempre;
        m_f[f].draw(*m_r, s, {std::round(x * 2) / 2, std::round((cy - m_f[f].measure(s).y / 2) * 2) / 2}, nx(c));
    }
    float ancho(const std::string& s, Fuente f) override { return s.empty() ? 0 : m_f[f].measure(noua::idioma::ver(s)).x; }
    void icono(const char* n, float cx, float cy, float t, C c) override {
        auto [it, nuevo] = m_ic.try_emplace(n);
        if (nuevo) {
            nxui::GpuDevice::EssentialScope siempre;
            auto x = std::make_unique<nxui::Texture>();
            if (x->loadFromFile(*m_g, *m_r, std::string(bib::kAssets) + "icons/" + n + ".png", 128)) it->second = std::move(x);
        }
        if (it->second) m_r->drawTexture(it->second.get(), {cx - t / 2, cy - t / 2, t, t}, nx(c));
    }

private:
    static nxui::Rect nx(R r) { return {r.x, r.y, r.w, r.h}; }
    static Color nx(C c) { return {c.r, c.g, c.b, c.a}; }
    static nxui::Rect cubre(const nxui::Texture& t, float ra) {
        const float w = static_cast<float>(t.width()), h = static_cast<float>(t.height());
        if (w / h > ra) return {(w - h * ra) / 2, 0, h * ra, h};
        return {0, (h - w / ra) / 2, w, w / ra};
    }
    nxui::GpuDevice* m_g = nullptr;
    nxui::Renderer* m_r = nullptr;
    nxui::Font m_f[kFuentes];
    std::map<std::string, std::unique_ptr<nxui::Texture>> m_ic;
};

// ---------------------------------------------------------------- arranque y cierre

NouaActivity::NouaActivity(std::uint64_t s, bool a, bool arranque) : m_susp(s), m_corre(a), m_arranque(arranque) {}
NouaActivity::~NouaActivity() = default;

bool NouaActivity::onCreate() {
    auto& gpu = app().gpu();
    auto& ren = app().renderer();
    ren.setBoxWireframeEnabled(false);
    pdmqryInitialize();
    nifmInitialize(NifmServiceType_User);
    m_audctl = R_SUCCEEDED(audctlInitialize()); // los demás audctlInitialize solo cuentan: ya no abren el servicio
    m_lanzador.init({[this] { m_audio.play("hide_modal"); }, [this] { app().requestExit(); },
                     [this] { m_aj.guardar(); bib::flushWrites(); return R_SUCCEEDED(fsdevCommitDevice("sdmc")); }});
    m_lanzador.setStartupStatus(m_susp, m_corre);
    u64 total = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    nxui::GpuDevice::setImageBudget(std::clamp<u64>(total / 4, 64ull << 20, 160ull << 20));
    bib::startStep("nouaNX: arranca");
    marca("pantalla");
    std::error_code ec;
    if (!bib::g_minimo) noua::carpetas::preparar(); // todo lo tuyo, en sdmc:/noua_nx (y lo de antes se muda ahí)
    m_aj.soloLectura = bib::g_minimo;
    if (!bib::g_minimo) {
        const bool primera = !m_aj.cargar();
        if (const std::string f = noua::carpetas::rutaNueva(m_aj.foto); f != m_aj.foto) { m_aj.foto = f; m_aj.guardar(); }
        m_pruebas = std::filesystem::exists(std::string(bib::kAssets) + "pruebas.txt", ec);
        ponerIdioma();
        noua::carpetas::guia(noua::idioma::codigo());
        fondoNoua(primera);
    } else ponerIdioma(); // modo mínimo: el de la consola
    marca("ajustes");
    m_24 = m_aj.reloj24;
    m_clave = m_aj.clave;
    m_ui.quietud = !m_aj.movimiento;
    m_ui.ampm = m_aj.ampm;
    m_ui.tocaDesbloquea = m_aj.tocarDesbloquea;
    m_ui.verticales = m_aj.vistaInicio == 1;
    m_ui.ponHomebrew(m_aj.verHomebrew);
    m_ui.verTiempo = m_aj.verTiempo;

    if (!bib::g_safeStart && R_SUCCEEDED(plInitialize(PlServiceType_User)))
        for (PlSharedFontType t : {PlSharedFontType_Standard, PlSharedFontType_ChineseSimplified, PlSharedFontType_ChineseTraditional,
                                   PlSharedFontType_KO, PlSharedFontType_NintendoExt}) {
            PlFontData f{};
            if (R_SUCCEEDED(plGetSharedFontByType(&f, t))) nxui::Font::addFallback(f.address, f.size);
        }
    m_lienzo = std::make_unique<LienzoNx>();
    if (!m_lienzo->cargar(gpu, ren)) { bib::startStep("nouaNX: falta una tipografía"); return false; }
    marca("letras");

    for (const Sis& s : kSis) {
        Game g;
        g.action = s.accion;
        g.name = s.nombre;
        g.author = s.sub;
        g.id = 0xFE00000000000000ULL | (std::hash<std::string>{}(g.action) & 0x0000FFFFFFFFFFFFULL);
        m_sis.push_back(std::move(g));
    }

    // Quién juega: el elegido la última vez, o el último que abrió algo, o el primero.
    if (m_aj.uid.size() == 32) {
        m_uid.uid[0] = std::strtoull(m_aj.uid.substr(0, 16).c_str(), nullptr, 16);
        m_uid.uid[1] = std::strtoull(m_aj.uid.substr(16).c_str(), nullptr, 16);
    }
    AccountUid ids[8]{}, ultimo{};
    s32 n = 0;
    accountListAllUsers(ids, 8, &n);
    auto existe = [&](const AccountUid& u) { for (s32 i = 0; i < n; ++i) if (ids[i].uid[0] == u.uid[0] && ids[i].uid[1] == u.uid[1]) return accountUidIsValid(&u); return false; };
    if (!existe(uidNx(m_uid))) {
        if (R_SUCCEEDED(accountGetLastOpenedUser(&ultimo)) && existe(ultimo)) { m_uid.uid[0] = ultimo.uid[0]; m_uid.uid[1] = ultimo.uid[1]; }
        else if (n > 0) { m_uid.uid[0] = ids[0].uid[0]; m_uid.uid[1] = ids[0].uid[1]; }
        m_aj.usuario.clear();
    }

    const bool habia = !bib::g_minimo && bib::loadLists(m_juegos, m_apps);
    publicar();
    marca("listas");
    if (!m_susp && !m_corre) { m_aj.hbRuta.clear(); m_aj.hbPrestado.clear(); }
    if (!m_arranque) { // de vuelta de un juego: en su tarjeta
        const std::uint64_t ab = abierto();
        m_volverA = ab ? ab : std::strtoull(m_aj.ultimo.c_str(), nullptr, 16);
        if (m_volverA) ab ? m_ui.volverDeJuego(m_volverA) : m_ui.elegir(m_volverA);
    }
    const long long ahora = static_cast<long long>(std::time(nullptr));
    m_listasEn = !habia ? 0.f : 4.f;
    m_listasOtra = !habia || m_arranque || comun::ota::leer("sdmc:").fase == "instalada" || ahora - m_aj.listas > 1800 || ahora < m_aj.listas;

    u64 px = 0;
    TimeCalendarTime ct{};
    TimeCalendarAdditionalInfo ci{};
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &px)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(px, &ct, &ci))) m_hora = ct.hour;
    ponerTema();
    m_ui.tema(m_aj.color(m_hora), colorPropio(), true);
    verFondo();
    if (m_despierta || (m_arranque && m_aj.bloqueo)) m_ui.bloquear();
    if (const auto e = comun::ota::leer("sdmc:"); e.fase == "lista") { m_ota = Ota::Lista; m_otaV.nombre = e.version; m_otaRapida = !comun::ota::tocaServicio("sdmc:"); }

    m_pintor = std::make_shared<Pintor>([this](nxui::Renderer& r) { dibujar(r); });
    rootBox().addChild(m_pintor);
    for (int i = 0; i < 2; ++i) m_hilos.emplace_back([this, i] { obrero(i); });
    m_hilos.emplace_back([this] { estadoHilo(); });
    m_creada = true;
    marca("listo");
    bib::startStep("nouaNX: lista");
    return true;
}

void NouaActivity::onDestroy() {
    m_luz.poner(noua::Luz::Apagada); // la luz solo se ve en el inicio y el bloqueo: nunca en un juego ni en un homebrew
    bib::g_cutDownloads = true;
    m_otaCorta = m_fotosCorta = true;
    {
        std::lock_guard<std::mutex> lk(m_mu);
        m_fin = true;
        m_pedidos.clear();
    }
    m_cv.notify_all();
    for (auto& h : m_hilos)
        if (h.joinable()) h.join();
    auto espera = [](auto& f) { if (f.valid()) f.wait(); };
    espera(m_listasJob); espera(m_tiemposJob); espera(m_usuariosJob); espera(m_rapidoJob); espera(m_borraJob); espera(m_el.trabajo); espera(m_guarda); espera(m_otaJob); espera(m_otaLimpia);
    if (m_bt) bluetooth::Finalize();
    bib::g_cutDownloads = false; // (puede seguir otra pantalla en este proceso)
    app().gpu().waitIdle();
    std::error_code ec;
    if (!m_marcado) std::filesystem::remove(bib::kMenuArrancando, ec);
    ordenes::menuClosing();
    if (m_fotosJob.valid()) m_fotosJob.wait();
    if (m_fotoJob.valid()) m_fotoJob.wait();
    nifmExit();
    if (m_audctl) audctlExit();
    pdmqryExit();
    if (m_red) bib::stopNetwork();
    if (m_creada) {
        const auto c = canciones();
        const int p = m_audio.pista();
        m_aj.musicaPista = p >= 0 && p < static_cast<int>(c.size()) ? c[p] : std::string();
        m_aj.musicaSeg = m_audio.segundos();
        m_aj.musicaPausa = m_audio.enPausa();
        m_aj.guardar();
    }
    bib::flushWrites();
    m_audio.stop();
    soltarAlbum();
}

bool NouaActivity::wantsFullRate() const { return m_t < 2 || m_ui.animando(); }

void NouaActivity::onAfterPresent(nxui::Renderer&) {}

// ---------------------------------------------------------------- hilos

void NouaActivity::obrero(int i) {
    aparte();
    if (i == 0) { m_red = !bib::g_safeStart && bib::startNetwork(); m_redLista = true; }
    for (;;) {
        Pedido p;
        {
            std::unique_lock<std::mutex> lk(m_mu);
            // El segundo hilo hace primero lo que no necesita internet (los iconos).
            m_cv.wait(lk, [this] { return m_fin || (!m_pedidos.empty() && !m_dormida && m_llegadas.size() < 6); });
            if (m_fin) break;
            auto it = m_pedidos.begin();
            if (i == 1) { // sin atorarse en una descarga mientras faltan iconos
                for (auto k = m_pedidos.begin(); k != m_pedidos.end(); ++k)
                    if (k->que == Icono) { it = k; break; }
            }
            p = std::move(*it);
            m_pedidos.erase(it);
        }
        Llegada l;
        l.id = p.g.id; l.que = p.que; l.gen = p.gen;
        try { hacer(p, l); } catch (const std::exception&) { l.px.clear(); }
        if (l.que == Icono && l.px.size() >= static_cast<std::size_t>(l.w) * l.h * 4 && l.w > 0) l.hayColor = coloresDe(l.px.data(), l.w, l.h, l.color);
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_fin) break;
        m_llegadas.push_back(std::move(l));
    }
    bib::threadDone();
}

void NouaActivity::hacer(const Pedido& p, Llegada& l) {
    const Game mira = bib::forLookup(p.g);
    if (p.que == Datos) {
        l.ficha.version = p.g.version;
        if (!p.g.path.empty()) {
            std::error_code ec;
            const auto b = std::filesystem::file_size(p.g.path, ec);
            if (!ec) l.ficha.tam = tamano(b);
            l.ficha.lugar = "microSD";
            return;
        }
        NsApplicationOccupiedSize o{};
        if (R_SUCCEEDED(nsCalculateApplicationOccupiedSize(p.g.id, &o))) {
            std::uint64_t mayor = 0;
            for (std::size_t k = 0; k + 8 <= sizeof(o); k += 8) {
                std::uint64_t v = 0;
                std::memcpy(&v, reinterpret_cast<const std::uint8_t*>(&o) + k, 8);
                if (v < (1ull << 40)) mayor = std::max(mayor, v);
            }
            if (mayor) l.ficha.tam = tamano(mayor);
        }
        NsApplicationContentMetaStatus st[32]{};
        s32 n = 0;
        bool c = false, sd = false, ca = false;
        if (R_SUCCEEDED(nsListApplicationContentMetaStatus(p.g.id, 0, st, 32, &n)))
            for (s32 k = 0; k < std::min(n, 32); ++k) {
                c |= st[k].storageID == NcmStorageId_BuiltInUser;
                sd |= st[k].storageID == NcmStorageId_SdCard;
                ca |= st[k].storageID == NcmStorageId_GameCard;
            }
        l.ficha.lugar = c && sd ? "Ambas" : c ? "Consola" : sd ? "microSD" : ca ? "Cartucho" : "";
        return;
    }
    { // la puesta a mano en noua_nx/imagenes va antes que todo
        const char* c = p.que == Icono ? noua::carpetas::kMiniaturas : p.que == Alta ? noua::carpetas::kPortadas : noua::carpetas::kFondos;
        std::string f = noua::carpetas::manual(c, p.g.id, p.g.name, p.g.path);
        if (f.empty() && !p.g.original.empty()) f = noua::carpetas::manual(c, p.g.id, p.g.original, {});
        if (!f.empty()) {
            std::ifstream in(f, std::ios::binary);
            const std::vector<std::uint8_t> d{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
            if (abrirImagen(d, l.px, l.w, l.h, p.que == Icono ? 300 : p.que == Alta ? 500 : 1280, true)) return;
        }
    }
    if (!p.accion.empty()) {
        for (int k = 0; const Sis& s : kSis) {
            ++k;
            if (p.accion != s.accion) continue;
            l.w = p.que == Paisaje ? 640 : 288;
            l.h = p.que == Paisaje ? 360 : 288;
            l.px = paisajeSuave(l.w, l.h, s.c[0], s.c[1], s.c[2], k);
        }
        return;
    }
    const std::string guardada = p.que == Icono ? std::string() : bib::shownPath(p.g.id, std::string(p.que == Alta ? "noua-a" : "noua-f") + (m_clave.empty() ? "" : "k"));
    bib::ArtKind k = bib::ArtKind::Icon;
    if (!guardada.empty() && bib::readShown(guardada, l.px, l.w, l.h, k)) return;
    auto icono = [&](int w) { return abrirImagen(bib::gameIcon(p.g), l.px, l.w, l.h, w); };
    if (p.que == Icono) {
        if (p.propia) {
            const auto d = bib::thumbArt(p.g);
            if (!d.empty() && abrirImagen(d, l.px, l.w, l.h, 300)) return;
        }
        icono(288);
        return;
    }
    while (!m_redLista && !m_fin) svcSleepThread(5'000'000ULL);
    if (p.que == Alta) {
        if (!p.g.homebrew || p.propia) {
            k = bib::ArtKind::Grid; // (la elegida a mano no dice qué es)
            const auto d = bib::cardArt(mira, m_clave, true, k);
            if ((k == bib::ArtKind::Grid || k == bib::ArtKind::Box) && abrirImagen(d, l.px, l.w, l.h, 500)) {
                bib::writeShown(guardada, l.px, l.w, l.h, k);
                return;
            }
        }
        l.px.clear(); // no hay: se queda el icono recortado
        return;
    }
    const auto d = bib::backgroundArt(mira, m_clave, k);
    if (k != bib::ArtKind::Icon && k != bib::ArtKind::Box && abrirImagen(d, l.px, l.w, l.h, 1280) && l.w > l.h) {
        bib::writeShown(guardada, l.px, l.w, l.h, k);
        return;
    }
    l.px.clear();
    std::uint32_t t[3];
    icono(128);
    tonos(l.px, t);
    l.w = 640; l.h = 360;
    l.px = paisajeSuave(l.w, l.h, t[0], t[1], t[2], static_cast<int>(p.g.id % 17));
}

void NouaActivity::estadoHilo() {
    aparte();
    static const char* const dias[3][7] = {{"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"},
                                           {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
                                           {"domingo", "segunda-feira", "terça-feira", "quarta-feira", "quinta-feira", "sexta-feira", "sábado"}};
    static const char* const meses[3][12] = {{"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre"},
                                             {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
                                             {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"}};
    while (!m_fin) {
        if (!m_dormida) {
            Estado e;
            TimeCalendarTime t{};
            TimeCalendarAdditionalInfo in{};
            u64 px = 0;
            char b[64];
            if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &px)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(px, &t, &in))) {
                if (m_24) std::snprintf(b, sizeof b, "%02d:%02d", t.hour, t.minute);
                else std::snprintf(b, sizeof b, "%d:%02d %s", (t.hour + 11) % 12 + 1, t.minute, m_lengua == 0 ? (t.hour < 12 ? "a.m." : "p.m.") : (t.hour < 12 ? "AM" : "PM"));
                e.hora = b;
                m_hora = t.hour;
                m_dia = t.year * 10000 + t.month * 100 + t.day;
                if (in.wday < 7 && t.month >= 1 && t.month <= 12) {
                    const int g = m_lengua;
                    if (g == 1) std::snprintf(b, sizeof b, "%s, %s %d", dias[g][in.wday], meses[g][t.month - 1], t.day);
                    else std::snprintf(b, sizeof b, "%s, %d de %s", dias[g][in.wday], t.day, meses[g][t.month - 1]);
                    e.fecha = b;
                }
            }
            u32 c = 0;
            if (R_SUCCEEDED(psmGetBatteryChargePercentage(&c))) { e.carga = static_cast<int>(c); e.bateria = std::to_string(c) + "%"; }
            PsmChargerType ch = PsmChargerType_Unconnected;
            e.cargando = R_SUCCEEDED(psmGetChargerType(&ch)) && ch != PsmChargerType_Unconnected;
            NifmInternetConnectionType ty{};
            u32 s = 0;
            NifmInternetConnectionStatus st{};
            e.wifi = R_SUCCEEDED(nifmGetInternetConnectionStatus(&ty, &s, &st)) && st == NifmInternetConnectionStatus_Connected;
            e.senal = ty == NifmInternetConnectionType_WiFi ? std::clamp(static_cast<int>(s), 1, 3) : 3;
            std::lock_guard<std::mutex> lk(m_mu);
            m_estNuevo = std::move(e);
            m_estFresco = true;
        }
        for (int k = 0; k < 10 && !m_fin; ++k) svcSleepThread(100'000'000ULL);
    }
}

// ---------------------------------------------------------------- imágenes

const Game* NouaActivity::juego(std::uint64_t id) const {
    for (const auto* v : {&m_juegos, &m_apps, &m_sis})
        for (const Game& g : *v)
            if (g.id == id) return &g;
    return nullptr;
}
std::string NouaActivity::llave(const Game& g) const { return g.path.empty() ? idText(g.id) : g.path; }

NouaActivity::Imagen& NouaActivity::pedir(const Elem& e, Que q) {
    Imagen& im = m_arte[e.id].i[q];
    im.usada = m_t;
    if (!bib::g_minimo && !im.t && !im.pedida && im.fallos < 3 && m_t >= im.reintenta)
        if (const Game* g = juego(e.id)) {
            im.pedida = true;
            Pedido p{*g, q, (q == Icono ? m_aj.miniaturas : m_aj.caratulas).count(llave(*g)) > 0, im.gen, g->action};
            {
                std::lock_guard<std::mutex> lk(m_mu);
                // Lo que se mira ahora va antes que lo que se pidió al pasar.
                if (q == Icono || (q == Alta && m_ui.verticales)) m_pedidos.push_back(std::move(p)); // (en la vista vertical se ven varias carátulas a la vez)
                else {
                    for (auto it = m_pedidos.begin(); it != m_pedidos.end();)
                        if (it->que == q && it->g.id != e.id) { m_arte[it->g.id].i[q].pedida = false; it = m_pedidos.erase(it); }
                        else ++it;
                    m_pedidos.push_front(std::move(p));
                }
            }
            m_cv.notify_all();
        }
    return im;
}
Tex NouaActivity::cuadrada(const Elem& e) {
    const auto& im = pedir(e, Icono);
    if (m_el.id == e.id && m_el.cual == Arte::Miniatura && m_el.vista) return m_el.vista.get();
    return im.t.get();
}
Tex NouaActivity::alta(const Elem& e) {
    const auto& im = pedir(e, Alta);
    if (m_el.id == e.id && m_el.cual == Arte::Caratula && m_el.vista) return m_el.vista.get();
    return im.t ? im.t.get() : pedir(e, Icono).t.get();
}
Tex NouaActivity::soloAlta(const Elem& e) {
    const auto& im = pedir(e, Alta);
    if (m_el.id == e.id && m_el.cual == Arte::Caratula && m_el.vista) return m_el.vista.get();
    return im.t.get();
}
Tex NouaActivity::paisaje(const Elem& e) {
    const auto& im = pedir(e, Paisaje);
    if (m_el.id == e.id && m_el.cual == Arte::Fondo && m_el.vista) return m_el.vista.get();
    return im.t.get();
}
bool NouaActivity::colores(const Elem& e, C out[2]) {
    const auto i = m_arte.find(e.id);
    if (i == m_arte.end() || !i->second.hayColor) return false;
    out[0] = i->second.color[0]; out[1] = i->second.color[1];
    return true;
}
Ficha NouaActivity::ficha(const Elem& e) {
    Artes& a = m_arte[e.id];
    if (!a.fichaPedida)
        if (const Game* g = juego(e.id)) {
            a.fichaPedida = true;
            a.ficha.version = g->version;
            std::lock_guard<std::mutex> lk(m_mu);
            m_pedidos.push_front({*g, Datos, false, 0, {}});
            m_cv.notify_all();
        }
    return a.ficha;
}
Estado NouaActivity::estado() {
    Estado e = m_est;
    if (m_ota == Ota::Bajando) e.descarga = std::clamp(m_otaPor.load(), 0, 99) / 100.f;
    else if (m_ota == Ota::Lista) e.descarga = 1;
    e.nueva = m_ota == Ota::Hay;
    return e;
}

void NouaActivity::soltar(std::unique_ptr<nxui::Texture> t) { if (t) m_adios.emplace_back(m_t + 3.f, std::move(t)); }
void NouaActivity::olvidar(std::uint64_t id, Que q) {
    Imagen& im = m_arte[id].i[q];
    soltar(std::move(im.t));
    im.pedida = false;
    im.fallos = 0;
    ++im.gen;
}
void NouaActivity::recibir() {
    const int tope = m_ui.quieta() ? 2 : 1; // a media animación, una imagen por cuadro
    for (int k = 0; k < tope; ++k) {
        Llegada l;
        {
            std::lock_guard<std::mutex> lk(m_mu);
            if (m_llegadas.empty()) return;
            l = std::move(m_llegadas.front());
            m_llegadas.pop_front();
        }
        m_cv.notify_all();
        app().requestRedraw();
        if (l.que == Datos) { m_arte[l.id].ficha = l.ficha; continue; }
        Imagen& im = m_arte[l.id].i[l.que];
        if (l.gen != im.gen) continue;
        im.pedida = false;
        if (l.que == Icono && !l.px.empty()) { Artes& a = m_arte[l.id]; a.hayColor = l.hayColor; a.color[0] = l.color[0]; a.color[1] = l.color[1]; }
        auto t = std::make_unique<nxui::Texture>();
        ++m_subidas;
        if (!l.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), l.px.data(), l.w, l.h)) {
            soltar(std::move(im.t));
            im.t = std::move(t);
        } else {
            ++im.fallos;
            im.reintenta = m_t + (l.px.empty() ? 20.f : 2.f);
        }
    }
}
void NouaActivity::limpiar() { // se quedan las que se usaron hace poco
    std::erase_if(m_adios, [this](const auto& a) { return m_t > a.first; });
    const std::size_t tope[3] = {90, m_ui.verticales ? 14u : 3u, 5};
    for (int q = 0; q < 3; ++q) {
        std::vector<std::pair<float, Imagen*>> v;
        for (auto& [id, a] : m_arte)
            if (a.i[q].t) v.emplace_back(a.i[q].usada, &a.i[q]);
        if (v.size() <= tope[q]) continue;
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (std::size_t k = 0; k + tope[q] < v.size(); ++k)
            if (m_t - v[k].first > 2.f) soltar(std::move(v[k].second->t));
    }
}

// ---------------------------------------------------------------- listas

void NouaActivity::publicar() {
    auto poner = [this](std::vector<Elem>& r, Game& g, Tipo t, bool enJuegos) {
        const std::string k = llave(g);
        const bool oculto = m_aj.ocultos.count(k) > 0;
        if (oculto && t != Tipo::Homebrew) return;
        if (oculto && !enJuegos) { // el abierto y el que tiene sus opciones en pantalla no se quitan
            ++m_ui.ocultos;
            if (!m_ui.verOcultos && abierto() != g.id && !(m_ui.enOpciones() && m_ui.elegida() == g.id)) return;
        }
        const auto n = m_aj.nombres.find(k);
        if (n != m_aj.nombres.end() && g.original.empty() && n->second != g.name) { g.original = g.name; g.name = n->second; }
        Elem e;
        e.id = g.id;
        e.nombre = g.name;
        e.sub = enJuegos ? "" : g.author; // en Juegos, las horas
        e.accion = g.action;
        e.segundos = g.playSeconds;
        e.ultima = g.lastPlayed;
        e.tipo = t;
        e.fijo = m_aj.fijos.count(k) > 0;
        e.oculto = oculto;
        e.enJuegos = t == Tipo::Homebrew && m_aj.enJuegos.count(k) > 0;
        r.push_back(std::move(e));
    };
    std::stable_sort(m_juegos.begin(), m_juegos.end(), [](const Game& a, const Game& b) { return a.lastPlayed != b.lastPlayed ? a.lastPlayed > b.lastPlayed : a.order < b.order; });
    m_ui.ocultos = 0;
    std::vector<Elem> j, h, s;
    for (Game& g : m_juegos) poner(j, g, Tipo::Juego, true);
    for (Game& g : m_apps) {
        poner(h, g, Tipo::Homebrew, false);
        if (m_aj.enJuegos.count(llave(g))) poner(j, g, Tipo::Homebrew, true);
    }
    for (Game& g : m_sis) poner(s, g, Tipo::Sistema, false);
    auto ordena = [](std::vector<Elem>& v, bool alfabetico) { // los fijos, primero
        std::map<std::uint64_t, std::string> k;
        if (alfabetico) for (const Elem& e : v) k[e.id] = claveOrden(e.nombre);
        std::stable_sort(v.begin(), v.end(), [&](const Elem& a, const Elem& b) { return a.fijo != b.fijo ? a.fijo : alfabetico ? k[a.id] < k[b.id] : a.ultima > b.ultima; });
    };
    ordena(j, m_aj.alfabetico);
    ordena(h, m_aj.alfabeticoHb);
    std::stable_partition(h.begin(), h.end(), [q = m_ui.enOpciones() ? m_ui.elegida() : 0](const Elem& e) { return !e.oculto || e.id == q; }); // los ocultos, al final
    if (!m_ui.ocultos) m_ui.verOcultos = false;
    m_ui.listas(std::move(j), std::move(h), std::move(s));
    app().requestRedraw();
}
void NouaActivity::pedirListas(bool todo) {
    if (m_listasJob.valid()) { m_listasOtra |= todo; m_listasEn = 2; return; }
    const std::uint64_t antes = todo ? 0 : m_aj.huellaNro;
    const bool seguro = bib::g_safeStart;
    m_listasJob = std::async(std::launch::async, [antes, seguro, mias = m_apps] {
        aparte();
        Listas l;
        try {
            for (Game& g : bib::listGames()) (g.homebrew ? l.apps : l.juegos).push_back(std::move(g));
            if (!seguro) {
                l.hash = bib::homebrewHash();
                if (!antes || l.hash != antes) {
                    auto n = bib::listHomebrew();
                    l.apps.insert(l.apps.begin(), std::make_move_iterator(n.begin()), std::make_move_iterator(n.end()));
                    l.ok = true;
                }
            }
        } catch (const std::exception&) {
        }
        if (!l.ok) { // los .nro no cambiaron, sus horas quizá sí
            for (const Game& g : mias) if (!g.path.empty()) l.apps.push_back(g);
            bib::loadHomebrewPlaytime(l.apps);
        }
        bib::loadLastPlayed(l.juegos, l.apps);
        bib::threadDone();
        return l;
    });
}
void NouaActivity::pedirTiempos() {
    if (m_tiemposJob.valid()) return;
    std::vector<std::uint64_t> ids;
    for (const Game& g : m_juegos) ids.push_back(g.id);
    m_tiemposJob = std::async(std::launch::async, [this, u = m_uid, ids = std::move(ids)] {
        aparte();
        std::map<std::uint64_t, bib::PlayTotal> r;
        bib::playTotals(u, bib::onlyProfile(), ids, r, &m_fin);
        bib::threadDone();
        return r;
    });
}
void NouaActivity::pedirUsuarios() {
    if (m_usuariosJob.valid()) return;
    m_usuariosJob = std::async(std::launch::async, [] {
        aparte();
        std::vector<UsuarioPx> r;
        for (bib::User& u : bib::listUsers()) {
            UsuarioPx x;
            abrirImagen(u.picture, x.px, x.w, x.h, 96);
            u.picture.clear();
            x.u = std::move(u);
            r.push_back(std::move(x));
        }
        bib::threadDone();
        return r;
    });
}

// ---------------------------------------------------------------- abrir y cerrar

std::uint64_t NouaActivity::abierto() {
    const std::uint64_t id = m_lanzador.suspendedTitleId();
    if (id && !m_aj.hbRuta.empty() && idText(id) == m_aj.hbPrestado) return bib::nroId(m_aj.hbRuta);
    return id;
}
std::string NouaActivity::nombreAbierto() {
    const Game* g = juego(abierto());
    return g ? g->name : "el programa abierto";
}
std::string NouaActivity::puedeAbrir(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return "Ya no está en la consola";
    if (!g->path.empty() || !g->action.empty() || !g->flags || (g->flags & comun::ns::AppViewFlag_CanLaunch)) return {};
    using namespace comun::ns;
    if ((g->flags & AppViewFlag_IsGameCard) && !(g->flags & AppViewFlag_IsGameCardInserted)) return "Pon el cartucho para jugar " + g->name;
    if (g->flags & AppViewFlag_NeedsUpdate) return g->name + " necesita actualizarse";
    if (g->flags & AppViewFlag_IsDownloading) return g->name + " todavía se está descargando";
    return g->name + " no se puede abrir ahora";
}

std::uint64_t NouaActivity::anfitrion() const { // el juego cuya memoria se presta a un .nro
    using namespace comun::ns;
    for (bool oficial : {true, false})
        for (const Game& g : m_juegos)
            if (g.path.empty() && (!oficial || (g.id >> 56) == 0x01)
                && (!g.flags || ((g.flags & AppViewFlag_CanLaunch) && !(g.flags & AppViewFlag_IsGameCard))))
                return g.id;
    for (const Game& g : m_juegos) // solo hay cartuchos: el que está puesto
        if (g.path.empty() && (g.flags & AppViewFlag_IsGameCard) && (g.flags & AppViewFlag_IsGameCardInserted) && (g.flags & AppViewFlag_CanLaunch))
            return g.id;
    return 0;
}

void NouaActivity::usado(std::uint64_t id) { // pasa a ser el más reciente
    for (auto* v : {&m_juegos, &m_apps})
        for (Game& x : *v)
            if (x.id == id) x.lastPlayed = static_cast<std::uint64_t>(std::time(nullptr));
    bib::saveLists(m_juegos, m_apps);
}

void NouaActivity::abrirNro(const std::string& ruta, bool applet) {
    const std::uint64_t h = applet ? 0 : anfitrion();
    usado(bib::nroId(ruta));
    if (!applet) { m_aj.hbRuta = ruta; m_aj.hbPrestado = idText(h); }
    m_aj.guardar();
    if (!m_lanzador.launchNro(ruta == kHbmenu ? std::string("hbmenu") : ruta, h, uidNx(m_uid),
                              applet ? AppletLauncher::NroMode::Applet : AppletLauncher::NroMode::Default)) {
        if (!applet) { m_aj.hbRuta.clear(); m_aj.hbPrestado.clear(); }
        m_ui.regresar();
        m_ui.aviso("No se pudo abrir");
    }
}

bool NouaActivity::lanzar(const Elem& e) {
    const Game* pg = juego(e.id);
    if (!pg) return false;
    const Game g = *pg;
    if (!g.action.empty()) {
        if (g.action == "ajustes") { ajustes(); return true; }
        if (g.action == "usuarios") m_lanzador.launchUserPage(uidNx(m_uid));
        else if (g.action == "album") m_lanzador.launchAlbum();
        else if (g.action == "controles") m_lanzador.launchControllerPairing();
        else if (g.action == "mii") m_lanzador.launchMiiEditor();
        return true;
    }
    m_aj.ultimo = idText(g.id);
    if (!g.path.empty()) { abrirNro(g.path, false); return true; }
    usado(g.id);
    m_aj.hbRuta.clear();
    m_aj.hbPrestado.clear();
    m_aj.guardar();
    if (m_lanzador.requestLaunch(g.id, uidNx(m_uid))) { m_lanzador.closeForLaunch(); return true; }
    m_ui.aviso(g.name + " no se abrió. Inténtalo otra vez");
    return false;
}
bool NouaActivity::reanudar() {
    if (m_lanzador.resumeApplication()) return true;
    m_ui.aviso("No se pudo volver al juego");
    return false;
}
void NouaActivity::cerrarJuego(std::function<void()> luego) {
    m_alCerrar = std::move(luego);
    m_lanzador.terminateApplication(); // avisa con ApplicationExited
}
const Game* NouaActivity::elegidoMenos() const {
    for (const auto* v : {&m_juegos, &m_apps, &m_sis})
        for (const Game& g : *v)
            if (llave(g) == m_aj.menos) return &g;
    return nullptr;
}
std::string NouaActivity::nombreMenos() { // (en cada cuadro: sin buscar en las listas)
    if (m_aj.menos.empty()) return "Homebrew";
    const auto n = m_aj.nombres.find(m_aj.menos);
    return n != m_aj.nombres.end() ? n->second : m_aj.menosNombre;
}
void NouaActivity::menos() {
    if (m_ui.enPagina() == 1) { // en Homebrew: ver los ocultos, o dejar de verlos
        if (!m_ui.ocultos) { m_ui.aviso("No hay homebrew ocultos. Se ocultan desde sus opciones, con +"); return; }
        const bool ver = m_ui.verOcultos = !m_ui.verOcultos;
        if (ver) m_antesOcultos = m_ui.elegida();
        sonido(ver ? "toggle_on" : "toggle_off");
        publicar();
        std::uint64_t id = m_antesOcultos;
        if (ver) for (const Elem& e : m_ui.pagina(1)) if (e.oculto) { id = e.id; break; } // van al final: directo al primero
        m_ui.elegir(id, 1); // sin cambiar de pestaña, aunque también esté en Juegos
        return;
    }
    if (m_aj.menos.empty()) return menuHomebrew();
    const Game* g = elegidoMenos();
    if (!g) { m_ui.aviso("No encontré " + nombreMenos() + ". Elige otra cosa en Ajustes > Pantalla de inicio"); return; }
    if (g->path == kHbmenu && abierto() && abierto() != g->id) { hbConJuego(g->path, g->name); return; } // como Sphaira
    Elem e;
    e.id = g->id;
    e.nombre = g->name;
    e.accion = g->action;
    e.tipo = !g->action.empty() ? Tipo::Sistema : !g->path.empty() ? Tipo::Homebrew : Tipo::Juego;
    m_ui.jugar(e); // igual que desde su tarjeta: continúa si ya está abierto y pregunta antes de cerrar otro
}
void NouaActivity::menuHomebrew() { // hbmenu.nro es el menú que cada quien tiene: el de siempre, o Sphaira si lo puso en su lugar
    const Game* g = nullptr;
    for (const Game& x : m_apps)
        if (x.path == kHbmenu) g = &x;
    if (!g) // sin ese archivo, Sphaira si está en la carpeta switch
        for (const Game& x : m_apps)
            if (!g && !x.path.empty() && (x.name.rfind("sphaira", 0) == 0 || x.name.rfind("Sphaira", 0) == 0)) g = &x;
    if (!g) { m_ui.aviso("No encontré hbmenu.nro en la tarjeta SD"); return; }
    sonido("activation");
    const bool hay = abierto() != 0;
    if (hay && abierto() == g->id) { reanudar(); return; }
    if (hay) { hbConJuego(g->path, g->name); return; }
    abrirNro(g->path, false);
}
void NouaActivity::hbConJuego(const std::string& ruta, const std::string& nombre) {
    Fila nada{.nombre = "Cancelar"}, sin{.nombre = "Abrir sin cerrarlo", .sub = "Con poca memoria: algunos homebrew no funcionan"},
         cierra{.nombre = "Cerrar y abrir", .sub = "Con toda la memoria", .roja = true};
    sin.pulsa = [this, ruta] { sonido("activation"); abrirNro(ruta, true); };
    cierra.pulsa = [this, ruta] { cerrarJuego([this, ruta] { sonido("activation"); abrirNro(ruta, false); }); };
    m_ui.preguntar("¿Cerrar " + nombreAbierto() + " para abrir " + nombre + "?", {nada, sin, cierra});
}

// ---------------------------------------------------------------- opciones de una tarjeta

void NouaActivity::nuevaEleccion(const Elem& e, Arte q) {
    if (m_el.trabajo.valid()) m_el.trabajo.wait();
    soltar(std::move(m_el.vista));
    m_el = {};
    m_el.id = e.id;
    m_el.cual = q;
    const Game* g = juego(e.id);
    if (!g) return;
    m_el.trabajo = std::async(std::launch::async, [g = bib::forLookup(*g), clave = m_clave, q] {
        aparte();
        std::vector<bib::TitleChoice> r;
        try {
            r = bib::myPictures(8);
            auto v = q == Arte::Fondo ? bib::heroChoices(g, clave, 11) : q == Arte::Caratula ? bib::coverChoices(g, clave, 15) : bib::thumbChoices(g, clave);
            r.insert(r.end(), std::make_move_iterator(v.begin()), std::make_move_iterator(v.end()));
        } catch (const std::exception&) {
        }
        bib::threadDone();
        return r;
    });
}
void NouaActivity::apariencia(const Elem& e, Arte q, int d) { // d = 0: solo busca qué hay
    if (m_el.id != e.id || m_el.cual != q) {
        if (m_guarda.valid()) { m_ui.aviso("Espera a que se guarde la imagen"); return; }
        aplicarEleccion();
        nuevaEleccion(e, q);
    }
    if (!m_el.lista) { m_el.pide = d ? d : m_el.pide; return; }
    if (!d) return;
    const int n = static_cast<int>(m_el.v.size()) + 1;
    if (n == 1) { m_ui.aviso(m_clave.empty() ? kClaveFalta : "SteamGridDB no tiene otras para este"); return; }
    m_el.i = (m_el.i + d + n) % n;
    m_el.sucia = true;
    m_el.espera = .9f;
    soltar(std::move(m_el.vista));
    if (m_el.i > 0) {
        const auto& c = m_el.v[static_cast<std::size_t>(m_el.i - 1)];
        auto t = std::make_unique<nxui::Texture>();
        if (!c.rgba.empty() && t->loadFromPixels(app().gpu(), app().renderer(), c.rgba.data(), c.w, c.h)) m_el.vista = std::move(t);
    }
}
std::string NouaActivity::aparienciaTexto(const Elem& e, Arte q) {
    if (m_el.id != e.id || m_el.cual != q) {
        const Game* g = juego(e.id);
        return g && q != Arte::Fondo && (q == Arte::Caratula ? m_aj.caratulas : m_aj.miniaturas).count(llave(*g)) ? "Elegida" : "Actual";
    }
    if (!m_el.lista) return "Buscando…";
    return m_el.i ? std::to_string(m_el.i) + " de " + std::to_string(m_el.v.size()) : "Original";
}
void NouaActivity::aplicarEleccion() { // la que se ve pasa a ser la suya
    if (!m_el.sucia || m_guarda.valid()) return;
    const Game* g = juego(m_el.id);
    m_el.sucia = false;
    if (!g) return;
    const bool original = m_el.i == 0;
    const Arte q = m_el.cual;
    bib::TitleChoice c;
    if (!original) { c = m_el.v[static_cast<std::size_t>(m_el.i - 1)]; c.rgba.clear(); }
    if (q != Arte::Fondo) { auto& m = q == Arte::Caratula ? m_aj.caratulas : m_aj.miniaturas; original ? m.erase(llave(*g)) : m.insert(llave(*g)).second; m_aj.guardar(); }
    m_guardaId = g->id;
    m_guardaCual = q;
    m_guarda = std::async(std::launch::async, [g = *g, c, original, q] {
        aparte();
        const auto* p = original ? nullptr : &c;
        bool ok = false;
        try { ok = q == Arte::Fondo ? bib::chooseHeroArt(g, p) : q == Arte::Caratula ? bib::chooseCoverArt(g, p) : bib::chooseThumbArt(g, p); } catch (const std::exception&) {}
        bib::forgetShown(g.id);
        std::error_code ec;
        for (const char* s : {"noua-a", "noua-ak", "noua-f", "noua-fk"}) std::filesystem::remove(bib::shownPath(g.id, s), ec);
        bib::threadDone();
        return ok;
    });
}
void NouaActivity::finOpciones(const Elem&) { aplicarEleccion(); }
void NouaActivity::restablecer(const Elem& e) {
    if (m_guarda.valid()) { m_ui.aviso("Espera a que se guarde la imagen"); return; }
    const Game* g = juego(e.id);
    if (!g) return;
    if (m_el.trabajo.valid()) m_el.trabajo.wait();
    soltar(std::move(m_el.vista));
    m_el = {};
    m_aj.caratulas.erase(llave(*g));
    m_aj.miniaturas.erase(llave(*g));
    m_aj.guardar();
    bib::chooseHeroArt(*g, nullptr);
    bib::chooseCoverArt(*g, nullptr);
    bib::chooseThumbArt(*g, nullptr); // (al último: quitar la carátula le deja una copia)
    for (const Que q : {Icono, Alta, Paisaje}) olvidar(e.id, q);
    m_ui.aviso("Se restauraron las tres imágenes");
}
void NouaActivity::renombrar(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g), real = g->original.empty() ? g->name : g->original;
    m_ui.pedirTexto("Cambiar nombre", "Vacío: vuelve a " + real, g->name, 64, [this, k, real](std::string t) {
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (t.empty() || t == real) m_aj.nombres.erase(k);
        else m_aj.nombres[k] = t;
        for (auto* v : {&m_juegos, &m_apps})
            for (Game& x : *v)
                if (llave(x) == k) {
                    const std::string antes = x.name;
                    x.name = t.empty() || t == real ? real : t;
                    x.original = x.name == real ? "" : real;
                    if (x.name == antes) continue;
                    bib::forgetArt(x.id); // se buscan otra vez con el nombre nuevo (las elegidas a mano se quedan; si no hay, vuelven las de antes)
                    olvidar(x.id, Alta);
                    olvidar(x.id, Paisaje);
                }
        m_aj.guardar();
        publicar();
    });
}
void NouaActivity::fijar(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (!m_aj.fijos.erase(k)) m_aj.fijos.insert(k);
    m_aj.guardar();
    publicar();
}
void NouaActivity::mostrarEnJuegos(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (!m_aj.enJuegos.erase(k)) m_aj.enJuegos.insert(k);
    m_aj.guardar();
    publicar();
}
void NouaActivity::ocultar(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (!m_aj.ocultos.erase(k)) m_aj.ocultos.insert(k);
    m_aj.guardar();
    m_repasa = true; // se va de la lista al cerrar sus opciones
    publicar();
}
void NouaActivity::desbloqueada() { // se suspendió jugando: de vuelta al juego
    m_tocaDiaria = true; // el primer desbloqueo del día busca actualización
    if (!m_despierta) return;
    m_despierta = false;
    if (m_lanzador.suspendedTitleId()) m_ui.boton(Boton::Home);
}
void NouaActivity::borrar(const Elem& e) {
    const Game* pg = juego(e.id);
    if (!pg) return;
    const Game g = *pg;
    if (m_borraJob.valid()) { m_ui.aviso("Todavía se está borrando " + m_borraNombre); return; }
    if (m_lanzador.suspendedTitleId() == g.id) { m_ui.aviso("Cierra " + g.name + " antes de borrarlo"); return; }
    m_borraId = g.id;
    m_borraNombre = g.name;
    m_ui.aviso("Borrando " + g.name + "…");
    m_borraJob = std::async(std::launch::async, [id = g.id, ruta = g.path] {
        aparte();
        if (ruta.empty()) return static_cast<std::uint32_t>(nsDeleteApplicationCompletely(id));
        std::error_code ec;
        return std::filesystem::remove(ruta, ec) && !ec ? 0u : 1u;
    });
}

// ---------------------------------------------------------------- paneles

void NouaActivity::refrescaRapido() {
    if (m_rapidoJob.valid()) return;
    m_toquesJob = m_toques;
    m_rapidoJob = std::async(std::launch::async, [] {
        aparte();
        Rapido r;
        r.q = bib::readQuickStatus();
        if (R_SUCCEEDED(audctlInitialize())) {
            if (R_FAILED(audctlGetActiveOutputTarget(&r.sal))) audctlGetDefaultTarget(&r.sal);
            s32 v = 0, mx = 15;
            audctlGetTargetVolumeMax(&mx);
            r.tope = mx;
            r.vol = R_SUCCEEDED(audctlGetTargetVolume(&v, r.sal)) && mx > 0 ? static_cast<int>(std::lround(v * 100.f / mx)) : -1;
            audctlExit();
        }
        bib::threadDone();
        return r;
    });
}
void NouaActivity::oirVolumen(float dt) { // los botones de la consola lo mueven por su cuenta: la barra los sigue mientras se ve
    const std::string& t = m_ui.panelAbierto();
    if ((t != "Panel rápido" && t != "Pantalla y sonido") || m_rapidoJob.valid()) { m_volEn = 0; return; }
    if ((m_volEn -= dt) > 0) return;
    m_volEn = .12f;
    if (R_FAILED(audctlInitialize())) return;
    AudioTarget sal = m_volSal;
    s32 v = 0, mx = 0;
    if (R_SUCCEEDED(audctlGetActiveOutputTarget(&sal))) m_volSal = sal;
    if (R_SUCCEEDED(audctlGetTargetVolumeMax(&mx)) && mx > 0 && R_SUCCEEDED(audctlGetTargetVolume(&v, m_volSal))) {
        m_volTope = mx;
        const int p = static_cast<int>(std::lround(v * 100.f / mx));
        if (p != m_volumen) { m_volumen = p; app().requestRedraw(); }
    }
    audctlExit();
}
Fila NouaActivity::filaVolumen() { // el de la consola: es el único
    Fila b;
    b.clase = Fila::Barra;
    b.nombre = "Volumen";
    b.num = [this] { return std::max(0, m_volumen); };
    b.cambia = [this](int d) {
        ++m_toques;
        const AudioTarget sal = m_volSal;
        if (R_FAILED(audctlInitialize())) return;
        s32 v = 0, mx = 15;
        audctlGetTargetVolumeMax(&mx);
        if (mx > 0 && R_SUCCEEDED(audctlGetTargetVolume(&v, sal))) {
            v = std::clamp(v + d, 0, mx);
            if (R_SUCCEEDED(audctlSetTargetVolume(sal, v))) m_volumen = static_cast<int>(std::lround(v * 100.f / mx));
        }
        audctlExit();
    };
    b.pon = [this](float q) {
        ++m_toques;
        const AudioTarget sal = m_volSal;
        const s32 tope = m_volTope;
        const s32 v = static_cast<s32>(std::lround(q * tope));
        const int p = tope > 0 ? static_cast<int>(std::lround(v * 100.f / tope)) : m_volumen;
        if (p == m_volumen || R_FAILED(audctlInitialize())) return;
        if (R_SUCCEEDED(audctlSetTargetVolume(sal, v))) m_volumen = p;
        audctlExit();
    };
    return b;
}
namespace {
// Lo que puede ir en el panel rápido. tipo 0: botón, acceso u oculto; 1: barra u oculta; 2: siempre está, botón o acceso.
struct OpRapida { const char* k; const char* nombre; const char* icono; int tipo; };
constexpr OpRapida kRapidas[] = {
    {"brillo", "Brillo", nullptr, 1}, {"volumen", "Volumen", nullptr, 1}, {"wifi", "Wi-Fi", "wifi", 0}, {"avion", "Modo avión", "avion", 0},
    {"sonidos", "Sonidos del menú", "sonido", 0}, {"reiniciar", "Reiniciar", "reinicio", 0}, {"tema", "Tema", "tema", 0}, {"orden", "Orden de la pestaña", "orden", 0}, {"tarjetas", "Tipo de tarjetas", "tarjetas", 0}, {"homebrew", "Pestaña de homebrew", "pestanas", 0},
    {"bluetooth", "Bluetooth", "bluetooth", 0}, {"animaciones", "Animaciones", "animaciones", 0}, {"audifonos", "Audífonos Bluetooth", "audifonos", 0}, {"musica", "Música", "musica", 0},
    {"album", "Álbum", "photo", 0}, {"controles", "Controles", "pad", 0}, {"actualizaciones", "Actualizaciones", "actualizaciones", 0}, {"ajustes", "Ajustes", "gear", 0},
    {"suspender", "Suspender", "suspender", 0}, {"desarrollador", "Modo desarrollador", "codigo", 0}, {"acerca", "Acerca de la consola", "acerca", 2}, {"apagar", "Apagar", "apagar", 2}};
const OpRapida* opRapida(const std::string& k) {
    for (const auto& q : kRapidas)
        if (k == q.k) return &q;
    return nullptr;
}
} // namespace

// El orden guardado, con lo que falte (algo nuevo de una versión más reciente) donde iría de fábrica.
std::vector<std::string> NouaActivity::ordenRapido() const {
    std::vector<std::string> o;
    for (const auto& k : m_aj.rapidoOrden)
        if (opRapida(k) && std::find(o.begin(), o.end(), k) == o.end()) o.push_back(k);
    std::string antes;
    for (const auto& q : kRapidas) {
        if (!std::strcmp(q.k, "desarrollador") && !m_pruebas) continue; // solo en la versión de prueba
        if (std::find(o.begin(), o.end(), q.k) == o.end()) {
            const auto ant = std::find(o.begin(), o.end(), antes);
            o.insert(antes.empty() || ant == o.end() ? o.begin() : ant + 1, q.k);
        }
        antes = q.k;
    }
    return o;
}

Fila NouaActivity::filaRapida(const std::string& k) {
    auto inter = [](const char* n, std::function<bool()> si, std::function<void()> f) {
        Fila x;
        x.clase = Fila::Interruptor; x.nombre = n; x.si = std::move(si); x.pulsa = std::move(f);
        return x;
    };
    auto accion = [](const char* n, std::function<void()> f) { Fila x; x.nombre = n; x.pulsa = std::move(f); return x; };
    auto abre = [this](std::string a) { return [this, a] { for (const Elem& e : m_ui.pagina(2)) if (e.accion == a) { lanzar(e); return; } }; };
    if (k == "brillo") return filaBrillo();
    if (k == "volumen") return filaVolumen();
    if (k == "wifi") return inter("Wi-Fi", [this] { return m_rapido.wifi && !m_rapido.airplane; }, [this] {
        ++m_toques;
        const bool on = !(m_rapido.wifi && !m_rapido.airplane);
        if (bib::setWifi(on)) { m_rapido.wifi = on; if (on) m_rapido.airplane = false; }
        else m_ui.aviso("El Wi-Fi no cambió");
    });
    if (k == "avion") return inter("Avión", [this] { return m_rapido.airplane; }, [this] {
        ++m_toques;
        if (bib::setAirplaneMode(!m_rapido.airplane)) m_rapido.airplane = !m_rapido.airplane;
        else m_ui.aviso("El modo avión no cambió");
    });
    if (k == "sonidos") return inter("Sonidos", [this] { return m_aj.sonidos; }, [this] {
        m_aj.sonidos = !m_aj.sonidos;
        m_audio.setSounds(m_aj.sonidos);
        m_aj.guardar();
    });
    if (k == "reiniciar") return accion("Reiniciar", [this] { reiniciar(); });
    if (k == "tema") return filaTema([this] { m_ui.boton(Boton::Rr); });
    if (k == "orden") return filaOrden(m_ui.enPagina() == 1); // el de la pestaña que se está viendo
    if (k == "bluetooth") return inter("Bluetooth", [this] { return m_rapido.bluetooth; }, [this] {
        ++m_toques;
        if (bib::setBluetooth(!m_rapido.bluetooth)) m_rapido.bluetooth = !m_rapido.bluetooth;
        else m_ui.aviso("El Bluetooth no cambió");
    });
    if (k == "animaciones") return inter("Animaciones", [this] { return m_aj.movimiento; }, [this] { m_aj.movimiento = !m_aj.movimiento; m_ui.quietud = !m_aj.movimiento; m_aj.guardar(); });
    if (k == "audifonos") return accion("Audífonos Bluetooth", [this] { ajAudifonos(); });
    if (k == "album") return accion("Álbum", abre("album"));
    if (k == "controles") return accion("Controles", abre("controles"));
    if (k == "actualizaciones") return accion("Actualizaciones", [this] { m_actRapido = "Actualizaciones"; ajActualizar(); });
    if (k == "musica") return inter("Música", [this] { return m_aj.musica; }, [this] {
        m_aj.musica = !m_aj.musica;
        m_aj.guardar();
        ponerMusica();
        if (m_aj.musica && canciones().empty()) m_ui.aviso("Pon canciones en la carpeta noua_nx/musica");
        abrirRapido("Música"); // aparece o se va de las notificaciones
    });
    if (k == "tarjetas") {
        Fila f;
        f.clase = Fila::Valor;
        f.nombre = "Tipo de tarjetas";
        f.dice = [this] { return std::string(m_aj.vistaInicio == 1 ? "Verticales" : "Horizontales"); };
        f.cambia = [this](int) { m_aj.vistaInicio = m_aj.vistaInicio == 1 ? 0 : 1; m_aj.guardar(); m_ui.ponVerticales(m_aj.vistaInicio == 1); };
        f.pulsa = [c = f.cambia] { c(1); };
        f.queda = true;
        return f;
    }
    if (k == "homebrew") return inter("Pestaña de homebrew", [this] { return m_aj.verHomebrew; }, [this] { m_aj.verHomebrew = !m_aj.verHomebrew; m_aj.guardar(); m_ui.ponHomebrew(m_aj.verHomebrew); });
    if (k == "ajustes") return accion("Ajustes", [this] { ajustes(); });
    if (k == "desarrollador") return inter("Modo desarrollador", [this] { return m_aj.desarrollador; }, [this] { ponerDesarrollador(!m_aj.desarrollador); });
    if (k == "suspender") return accion("Suspender", [this] { m_lanzador.enterSleep(); });
    if (k == "acerca") return accion("Acerca de la consola", [this] { m_acercaRapido = true; ajAcerca(); });
    Fila f = accion("Apagar", [this] { energia(); });
    f.roja = true;
    return f;
}

std::vector<std::string> NouaActivity::personalizables() const {
    std::vector<std::string> o;
    for (const auto& k : ordenRapido()) if (opRapida(k)->tipo == 0) o.push_back(k);
    return o;
}
void NouaActivity::limitarRapido() { // (de versiones anteriores podían quedar más)
    int botones = 0, accesos = 0;
    bool cambio = false;
    for (const auto& k : personalizables()) {
        if (!m_aj.rapido.contains(k)) continue;
        int& n = m_aj.rapidoBoton.contains(k) ? botones : accesos;
        if (n < 4) { ++n; continue; }
        m_aj.rapido.erase(k);
        cambio = true;
    }
    if (cambio) m_aj.guardar();
}

// Arriba el brillo y el volumen; luego tus botones (hasta 4) y tus accesos (hasta 4), primero los que se encienden y apagan; Acerca de la consola y Apagar;
// y abajo de Apagar, las notificaciones: la canción que suena y cómo va la actualización.
void NouaActivity::rapidoAbierto() { // cada vez que se abre, busca actualización sin avisar (la del día lleva su propia cuenta)
    if (m_ota != Ota::Nada || bib::g_minimo) return;
    otaBuscar(true);
    m_otaAcerca = true;
}
std::vector<Fila> NouaActivity::panelRapido() {
    limitarRapido();
    std::vector<Fila> r;
    r.push_back(filaRapida("brillo"));
    r.push_back(filaRapida("volumen"));
    for (const int vuelta : {0, 1, 2}) // los botones; luego los interruptores; luego los accesos (cada grupo, en tu orden)
        for (const auto& k : personalizables()) {
            const bool botones = vuelta == 0;
            if (!m_aj.rapido.contains(k) || m_aj.rapidoBoton.contains(k) != botones) continue;
            if (k == "orden" && m_ui.enPagina() >= 2) continue;
            Fila f = filaRapida(k);
            if (!botones && (f.clase == Fila::Interruptor) != (vuelta == 1)) continue;
            f.icono = botones ? opRapida(k)->icono : nullptr;
            r.push_back(std::move(f));
        }
    r.push_back(filaRapida("acerca"));
    r.push_back(filaRapida("apagar"));
    std::vector<Fila> av;
    m_cancionPanel = m_aj.musica && m_audio.hayMusica() ? m_audio.nombrePista() : std::string();
    if (!m_cancionPanel.empty()) {
        Fila m;
        m.nombre = m_cancionPanel;
        m.progreso = [this] { const double d = m_audio.duracion(); return d > 0 ? std::clamp(static_cast<float>(m_audio.segundos() / d), 0.f, 1.f) : 0.f; };
        m.dice = [this] {
            auto mmss = [](double t) { const int s = std::max(0, static_cast<int>(t)); char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return std::string(b); };
            const double d = m_audio.duracion();
            return d > 0 ? mmss(std::min(m_audio.segundos(), d)) + " / " + mmss(d) : mmss(m_audio.segundos());
        };
        m.pulsa = [this] { abrirMusica([this] { abrirRapido(m_cancionPanel); }); }; // A: el reproductor
        m.queda = true;
        av.push_back(std::move(m));
    }
    if (m_ota == Ota::Hay) { // la encontró: A lleva a descargarla
        Fila d;
        d.nombre = "nouaNX " + m_otaV.nombre;
        d.sub = "Versión nueva";
        d.pulsa = [this, n = d.nombre] { m_actRapido = n; ajActualizar(); };
        d.azul = camino(); // el camino azul empieza aquí y acaba en "Descargar e instalar"
        av.push_back(std::move(d));
    }
    if (m_ota == Ota::Bajando || m_ota == Ota::Lista) { // cómo va la descarga
        Fila d;
        d.nombre = "nouaNX " + m_otaV.nombre;
        d.pulsa = [this, n = d.nombre] { m_actRapido = n; ajActualizar(); };
        d.azul = camino();
        d.progreso = [this] { return m_ota == Ota::Lista ? 1.f : m_ota == Ota::Bajando ? std::clamp(m_otaPor.load(), 0, 99) / 100.f : -1.f; };
        d.llena = true;
        av.push_back(std::move(d));
    }
    if (!av.empty()) {
        Fila g;
        g.clase = Fila::Dato;
        g.grupo = true;
        g.nombre = "Notificaciones";
        r.push_back(std::move(g));
        for (auto& f : av) r.push_back(std::move(f));
    }
    return r;
}

std::vector<Fila> NouaActivity::panelUsuarios() {
    std::vector<Fila> r;
    for (const Persona& p : m_personas) {
        Fila f;
        f.nombre = p.nombre;
        f.foto = p.foto.get();
        f.redonda = true;
        f.activa = p.uid.uid[0] == m_uid.uid[0] && p.uid.uid[1] == m_uid.uid[1];
        if (f.activa) f.sub = "Usuario activo";
        else f.pulsa = [this, uid = p.uid, n = p.nombre] { ponerUsuario(uid, n); m_ui.aviso("Ahora juega " + n); };
        r.push_back(std::move(f));
    }
    Fila a;
    a.separa = true;
    a.nombre = "Agregar usuario";
    a.pulsa = [this] {
        m_lanzador.launchUserCreator();
    };
    r.push_back(a);
    Fila p;
    p.nombre = "Administrar perfiles";
    p.pulsa = [this] {
        m_lanzador.launchUserPage(uidNx(m_uid));
    };
    r.push_back(p);
    return r;
}
void NouaActivity::ponerUsuario(bib::AccountUidLike uid, const std::string& n) {
    m_uid = uid;
    m_aj.usuario = n;
    m_aj.uid = uidTexto(uid);
    m_aj.guardar();
    for (Game& g : m_juegos) g.playSeconds = 0; // las horas son de cada quien
    publicar();
    m_t = std::max(m_t, 2.f);
    pedirTiempos();
}

// ---------------------------------------------------------------- ajustes

namespace {
// Cuánto espera la pantalla de bloqueo sin que la toquen para suspender la consola (0: nunca)
constexpr struct { const char* n; float s; } kTiempoBloqueo[7] = {{"15 s", 15}, {"30 s", 30}, {"1 min", 60}, {"2 min", 120}, {"5 min", 300}, {"10 min", 600}, {"Nunca", 0}};
struct Filas { // para armar un panel sin repetir
    std::vector<Fila> r;
    Fila& accion(std::string n, std::function<void()> f, std::string sub = "") { Fila x; x.nombre = std::move(n); x.sub = std::move(sub); x.pulsa = std::move(f); r.push_back(std::move(x)); return r.back(); }
    void dato(std::string n, std::function<std::string()> v) { Fila x; x.clase = Fila::Dato; x.nombre = std::move(n); x.dice = std::move(v); r.push_back(std::move(x)); }
    void dato(std::string n, std::string v) { dato(std::move(n), [v = std::move(v)] { return v; }); }
    Fila& inter(std::string n, std::function<bool()> si, std::function<void()> f) { Fila x; x.clase = Fila::Interruptor; x.nombre = std::move(n); x.si = std::move(si); x.pulsa = std::move(f); r.push_back(std::move(x)); return r.back(); }
    void grupo(std::string n) { dato(std::move(n), ""); r.back().grupo = true; }
    void valor(std::string n, std::function<std::string()> v, std::function<void(int)> f) { Fila x; x.clase = Fila::Valor; x.nombre = std::move(n); x.dice = std::move(v); x.cambia = std::move(f); r.push_back(std::move(x)); }
    void barra(std::string n, std::function<int()> v, std::function<void(int)> f) { Fila x; x.clase = Fila::Barra; x.nombre = std::move(n); x.num = std::move(v); x.cambia = std::move(f); r.push_back(std::move(x)); }
};
int gira(int v, int d, int lo, int hi) { v += d; return v > hi ? lo : v < lo ? hi : v; }
std::string dos(int v) { char b[16]; std::snprintf(b, sizeof b, "%02d", v); return b; }
} // namespace

void NouaActivity::ponerTema() { m_ui.tema(m_aj.color(m_hora), colorPropio()); }
C NouaActivity::colorPropio() const { return deHsv(m_aj.matiz / 360.f, m_aj.saturacion / 100.f, m_aj.brillo / 100.f); }
Fila NouaActivity::filaTema(std::function<void()> atras) {
    Fila f;
    f.clase = Fila::Valor;
    f.nombre = "Tema";
    f.dice = [this] { return std::string(noua::tono(m_aj.tema).nombre); };
    f.pulsa = [this, atras] { elegirTema(atras); };
    return f;
}
void NouaActivity::elegirTema(std::function<void()> atras) {
    using namespace noua;
    std::vector<Fila> r;
    for (const int t : {kTransparente, kClaro, kOscuro, kAutomatico, kTransOscuro, kAdaptativo, kPersonalizado}) {
        Fila f;
        f.nombre = tono(t).nombre;
        f.tono = t;
        f.queda = true;
        f.activa = m_aj.tema == t;
        f.pulsa = [this, t, atras] {
            m_aj.tema = t;
            ponerTema();
            m_aj.guardar();
            if (t == kAutomatico) m_ui.aviso("Claro desde las 8 a. m. y oscuro desde las 8 p. m.");
            if (t == kTransOscuro) m_ui.aviso("Transparente desde las 8 a. m. y oscuro desde las 8 p. m.");
            if (t == kPersonalizado) ajColor([this, atras] { elegirTema(atras); });
            else elegirTema(atras);
        };
        if (t == kAutomatico) f.sub = "Claro de día, oscuro de noche";
        if (t == kTransOscuro) f.sub = "De noche cambia a oscuro";
        if (t == kAdaptativo) f.sub = "Toma el color del juego";
        if (t == kPersonalizado) f.sub = "Elige tu color";
        r.push_back(std::move(f));
    }
    m_ui.abrirPanel("Color del tema", std::move(r), false, atras);
}
void NouaActivity::ajColor(std::function<void()> atras) {
    using namespace noua;
    auto aplica = [this] { ponerTema(); m_aj.guardar(); };
    Filas f;
    Fila m;
    m.clase = Fila::Dato;
    m.tono = kPersonalizado;
    m.nombre = "Tu color";
    m.dice = [this] {
        const C c = colorPropio();
        char b[16];
        std::snprintf(b, sizeof b, "#%02X%02X%02X", static_cast<int>(std::lround(c.r * 255)), static_cast<int>(std::lround(c.g * 255)), static_cast<int>(std::lround(c.b * 255)));
        return std::string(b);
    };
    f.r.push_back(m);
    auto barra = [&](const char* n, int* v, int tope, int paso, std::function<C(float)> pinta) {
        Fila b;
        b.clase = Fila::Barra;
        b.nombre = n;
        b.num = [v, tope] { return static_cast<int>(std::lround(*v * 100.f / tope)); };
        if (tope == 100) b.dice = [v] { return std::to_string(*v) + "%"; };
        b.cambia = [v, tope, paso, aplica](int d) { // el matiz da la vuelta
            *v = tope == 100 ? std::clamp(*v + d * paso, 0, tope) : (*v + d * paso + tope + 1) % (tope + 1);
            aplica();
        };
        b.pon = [v, tope, aplica](float q) { *v = std::clamp(static_cast<int>(std::lround(q * tope)), 0, tope); aplica(); };
        b.pinta = std::move(pinta);
        f.r.push_back(std::move(b));
    };
    barra("Color", &m_aj.matiz, 359, 3, [](float q) { return deHsv(q * .997f, .9f, 1); });
    barra("Intensidad", &m_aj.saturacion, 100, 2, [this](float q) { return deHsv(m_aj.matiz / 360.f, q, std::max(.35f, m_aj.brillo / 100.f)); });
    barra("Brillo", &m_aj.brillo, 100, 2, [this](float q) { return deHsv(m_aj.matiz / 360.f, m_aj.saturacion / 100.f, q); });
    m_ui.abrirPanel("Tema personalizado", std::move(f.r), false, atras);
}
Fila NouaActivity::filaBrillo() {
    Fila b;
    b.clase = Fila::Barra;
    b.nombre = "Brillo";
    b.num = [this] { return static_cast<int>(std::lround(std::max(0.f, m_rapido.brightness) * 100)); };
    b.cambia = [this](int d) {
        if (m_rapido.brightness < 0) return;
        ++m_toques;
        m_rapido.brightness = std::clamp(m_rapido.brightness + d * .05f, .05f, 1.f);
        bib::setBrightness(m_rapido.brightness);
    };
    b.pon = [this](float q) {
        const float v = std::clamp(std::round(q * 100) / 100, .05f, 1.f);
        if (m_rapido.brightness < 0 || std::fabs(v - m_rapido.brightness) < .005f) return;
        ++m_toques;
        bib::setBrightness(m_rapido.brightness = v);
    };
    return b;
}
Fila NouaActivity::filaOrden(bool homebrew) {
    Fila f;
    f.clase = Fila::Valor;
    f.nombre = homebrew ? "Orden de homebrew" : "Orden de los juegos";
    bool& cual = homebrew ? m_aj.alfabeticoHb : m_aj.alfabetico;
    f.dice = [&cual] { return std::string(cual ? "Alfabético" : "Recientes"); };
    f.cambia = [this, &cual](int) { cual = !cual; m_aj.guardar(); publicar(); };
    return f;
}
void NouaActivity::reiniciar() {
    Fila s{.nombre = "Reiniciar el sistema"}, h{.nombre = "Reiniciar en hekate"}, n{.nombre = "Cancelar"};
    s.pulsa = [this] { m_lanzador.reboot(); };
    h.pulsa = [this] { if (!m_lanzador.rebootToHekate()) m_ui.aviso("No se pudo entrar a hekate"); };
    m_ui.preguntar(abierto() ? "Reiniciar. Se cierra " + nombreAbierto() + " y se pierde lo que no hayas guardado." : "Reiniciar", {s, h, n});
}

void NouaActivity::desactivar() { // vuelve el menú de Nintendo; noua-nx.nro lo reactiva
    if (!std::filesystem::exists("sdmc:/switch/noua-nx/noua-nx.nro")) { m_ui.aviso("Falta noua-nx.nro para poder volver. Actualiza nouaNX primero"); return; }
    if (!std::filesystem::exists("sdmc:/hbmenu.nro") && !std::filesystem::exists("sdmc:/hbmenu.nro.noua-original")) { m_ui.aviso("Falta hbmenu.nro en la tarjeta SD: sin él no podrías volver a nouaNX"); return; }
    if (comun::ota::leer("sdmc:").fase == "lista") { m_ui.aviso("Termina primero de instalar la actualización"); return; }
    Fila no{.nombre = "Cancelar"}, si{.nombre = "Desactivar y reiniciar", .roja = true};
    si.pulsa = [this] {
        AppletLauncher::restoreHbmenu(); // el Álbum abre el menú homebrew de siempre
        if (comun::activar::desactivar("sdmc:") != comun::activar::Fue::Bien) { m_ui.aviso("No se pudo desactivar. Todo sigue igual"); return; }
        m_lanzador.reboot();
    };
    m_ui.preguntar("¿Desactivar nouaNX? La consola se reinicia con el menú de Nintendo." + std::string(abierto() ? " Se cierra " + nombreAbierto() + "." : "")
        + " Para volver, abre nouaNX desde el menú homebrew.", {no, si});
}

void NouaActivity::ajustes() {
    m_mueve.clear();
    m_cs = bib::readConsoleSettings();
    Filas f;
    f.grupo("nouaNX"); // cómo se ve y cómo se usa el menú
    f.accion("Apariencia", [this] { ajPantalla(); });
    f.accion("Panel rápido", [this] { ajRapido(); });
    f.accion("Juegos y homebrew", [this] { ajJuegos(); });
    f.grupo("Consola"); // lo de la Switch
    f.accion("Internet y Bluetooth", [this] { ajRed(); });
    f.accion("Pantalla y sonido", [this] { ajSonido(); });
    f.accion("Controles", [this] { ajControles(); });
    f.accion("Energía", [this] { ajEnergia(); });
    f.grupo("General");
    f.accion("Usuarios", [this] { m_ui.abrirPanel("Usuarios", panelUsuarios(), true); });
    f.accion("Acerca de la consola", [this] { m_acercaRapido = false; ajAcerca(); }); // también actualizaciones y fecha y hora
    m_ui.abrirAjustes(std::move(f.r));
}

void NouaActivity::verFondo() {
    m_ui.vista = static_cast<noua::Bloqueo>(m_aj.vistaBloqueo);
    m_ui.fotoInicio = m_aj.fotoInicio && !m_aj.foto.empty() && !bib::g_minimo;
    const bool falta = !m_foto && !m_aj.foto.empty() && !bib::g_minimo && (m_aj.fotoInicio || m_ui.vista == noua::Bloqueo::Foto);
    if (!falta || m_fotoJob.valid()) return;
    m_fotoNueva = false;
    m_fotoJob = std::async(std::launch::async, [de = m_aj.foto] {
        aparte();
        Cruda c;
        bib::ArtKind k;
        try {
            if (bib::readShown(bib::kFondo, c.px, c.w, c.h, k)) return c;
            if (abrirFoto(de, c.px, c.w, c.h, 1280)) bib::writeShown(bib::kFondo, c.px, c.w, c.h, bib::ArtKind::Banner);
            else c.px.clear();
        } catch (const std::exception&) { c.px.clear(); }
        return c;
    });
}
// El wallpaper de nouaNX pasa una vez a la carpeta wallpapers; si es la primera vez que arranca, también es el fondo.
// Se copia a mano y se comprueba: si quedó vacío, o es el de la 1.8.18 (que no abría), se pone otra vez.
void NouaActivity::fondoNoua(bool primera) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string de = std::string(bib::kAssets) + "wallpapers/noua.jpg", a = std::string(kWallpapers) + "/noua.jpg";
    const auto tam = fs::file_size(de, ec);
    if (ec || tam == 0) return;
    const bool hay = fs::exists(a, ec);
    const auto tiene = hay ? fs::file_size(a, ec) : 0;
    const bool vieja = hay && (ec || tiene == 0 || tiene == 758967);
    if (m_aj.fondoNoua && !vieja) return; // ya está, o el usuario lo borró o lo cambió
    if (!hay || vieja) {
        {
            std::ifstream in(de, std::ios::binary);
            std::ofstream out(a, std::ios::binary | std::ios::trunc);
            out << in.rdbuf();
        }
        ec.clear();
        if (fs::file_size(a, ec) != tam || ec) { fs::remove(a, ec); return; }
    }
    m_aj.fondoNoua = true;
    if (primera) {
        m_aj.foto = a;
        m_aj.fotoInicio = true;
        m_aj.vistaBloqueo = static_cast<int>(noua::Bloqueo::Foto);
        fs::remove(bib::kFondo, ec); // que no salga una foto de antes
    }
    m_aj.guardar();
}
void NouaActivity::usarFoto(bool inicio) { // ya hay una elegida: solo decir dónde va
    if (inicio) {
        m_aj.fotoInicio = true;
        if (m_aj.vistaBloqueo == static_cast<int>(noua::Bloqueo::Color)) m_aj.vistaBloqueo = static_cast<int>(noua::Bloqueo::Foto); // que el bloqueo muestre la misma
    } else m_aj.vistaBloqueo = static_cast<int>(noua::Bloqueo::Foto);
    m_aj.guardar();
    verFondo();
}
void NouaActivity::ponerFoto(const std::string& ruta, bool inicio) {
    if (m_fotoJob.valid()) return m_ui.aviso("Espera a que termine la foto anterior");
    m_ui.aviso("Preparando la foto…");
    m_fotoNueva = true;
    m_fotoInicio = inicio;
    m_fotoJob = std::async(std::launch::async, [ruta] {
        aparte();
        Cruda c;
        c.ruta = ruta;
        try {
            if (abrirFoto(ruta, c.px, c.w, c.h, 1280)) bib::writeShown(bib::kFondo, c.px, c.w, c.h, bib::ArtKind::Banner);
            else c.px.clear();
        } catch (const std::exception&) { c.px.clear(); }
        return c;
    });
}
void NouaActivity::ajFotos(bool inicio) {
    m_fotosPara = inicio;
    if (m_fotosVistas && m_ui.panel() != "Elegir foto") { // se volvió a abrir antes de soltar lo anterior
        m_fotosCorta = true;
        if (m_fotosJob.valid()) m_fotosJob.get();
        for (Foto& x : m_fotos) soltar(std::move(x.t));
        m_fotos.clear();
        m_fotosVistas = false;
    }
    if (!m_fotosVistas) { // primero los nombres y luego, una por una, sus miniaturas
        if (m_fotosJob.valid()) m_fotosJob.wait();
        m_fotosVistas = true;
        m_fotosCorta = false;
        m_fotosListas = false;
        m_fotosNuevas.clear(); m_fotosPx.clear();
        m_fotosJob = std::async(std::launch::async, [this] {
            aparte();
            namespace fs = std::filesystem;
            std::error_code ec;
            auto sirve = [](const fs::path& p) { // (las que empiezan con punto las deja la Mac y no son imágenes)
                std::string x = p.extension().string();
                for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return p.filename().string()[0] != '.' && (x == ".jpg" || x == ".jpeg" || x == ".png");
            };
            std::vector<Foto> v;
            for (fs::recursive_directory_iterator it(kWallpapers, ec), fin; !ec && it != fin && !m_fotosCorta; it.increment(ec))
                if (sirve(it->path())) v.push_back({it->path().string(), it->path().stem().string(), false, nullptr});
            std::sort(v.begin(), v.end(), [](const Foto& a, const Foto& b) { return a.nombre < b.nombre; });
            if (v.size() > 120) v.resize(120);
            std::vector<std::string> cap;
            const bool nand = montarAlbum();
            for (const char* raiz : {kAlbumSd, kAlbumNand}) {
                if (raiz == kAlbumNand && !nand) continue;
                ec.clear();
                for (fs::recursive_directory_iterator it(raiz, ec), fin; !ec && it != fin && !m_fotosCorta; it.increment(ec))
                    if (sirve(it->path())) cap.push_back(it->path().string());
            }
            std::sort(cap.begin(), cap.end(), [](const std::string& a, const std::string& b) { return a.substr(a.rfind('/') + 1) > b.substr(b.rfind('/') + 1); }); // empiezan por su fecha
            if (cap.size() > 80) cap.resize(80);
            static const char* const mes[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
            for (const std::string& c : cap) { // 2026121518420000-….jpg
                const std::string n = c.substr(c.rfind('/') + 1);
                std::string bonito = n;
                if (n.size() > 12 && std::all_of(n.begin(), n.begin() + 12, [](char q) { return q >= '0' && q <= '9'; })) {
                    const int m = std::atoi(n.substr(4, 2).c_str());
                    if (m >= 1 && m <= 12) bonito = std::to_string(std::atoi(n.substr(6, 2).c_str())) + " " + mes[m - 1] + " " + n.substr(0, 4) + ", " + n.substr(8, 2) + ":" + n.substr(10, 2);
                }
                v.push_back({c, bonito, true, nullptr});
            }
            std::vector<std::string> rutas;
            for (const Foto& x : v) rutas.push_back(x.ruta);
            { std::lock_guard<std::mutex> lk(m_mu); m_fotosNuevas = std::move(v); m_fotosListas = true; }
            for (const std::string& q : rutas) {
                if (m_fotosCorta) return;
                Cruda c;
                c.ruta = q;
                try { if (!abrirFoto(q, c.px, c.w, c.h, 192)) continue; } catch (const std::exception&) { continue; }
                std::lock_guard<std::mutex> lk(m_mu);
                m_fotosPx.push_back(std::move(c));
            }
        });
    }
    Filas f;
    bool buscando;
    { std::lock_guard<std::mutex> lk(m_mu); buscando = !m_fotosListas || !m_fotosNuevas.empty(); }
    f.grupo("Carpeta noua_nx/wallpapers de la microSD");
    if (m_fotos.empty() || m_fotos.front().captura) f.dato(buscando ? "Buscando…" : "Vacía: agrega JPG o PNG", "");
    bool capturas = false;
    for (const Foto& x : m_fotos) {
        if (x.captura && !capturas) { capturas = true; f.grupo("Capturas del Álbum"); }
        Fila& q = f.accion(x.nombre, [this, r = x.ruta, inicio] { ponerFoto(r, inicio); });
        q.queda = true;
        q.ancha = true;
        q.foto = x.t.get();
        q.activa = x.ruta == m_aj.foto;
    }
    m_ui.abrirPanel("Elegir foto", std::move(f.r), false, [this, inicio] { inicio ? ajInicio() : ajBloqueo(); });
}
void NouaActivity::pasoFotos() { // en cada cuadro
    if (listo(m_fotoJob)) {
        Cruda c = m_fotoJob.get();
        auto t = std::make_unique<nxui::Texture>();
        const bool bien = !c.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), c.px.data(), c.w, c.h);
        if (bien) { soltar(std::move(m_foto)); m_foto = std::move(t); }
        if (m_fotoNueva) {
            if (bien) {
                m_aj.foto = c.ruta;
                usarFoto(m_fotoInicio);
                m_ui.aviso(m_fotoInicio ? "Tu foto ya es el fondo de pantalla" : "Tu foto ya sale en el bloqueo");
            } else m_ui.aviso("No se pudo abrir esa imagen");
        } else if (!bien) { m_ui.fotoInicio = false; } // se borró: la imagen de cada juego
        if (m_ui.panel() == "Elegir foto") ajFotos(m_fotosPara);
        app().requestRedraw();
    }
    if (!m_fotosVistas) return;
    if (m_ui.panel() != "Elegir foto") { // se cerró: ya no hacen falta
        m_fotosCorta = true;
        if (m_fotosJob.valid() && !listo(m_fotosJob)) return;
        if (m_fotosJob.valid()) m_fotosJob.get();
        for (Foto& x : m_fotos) soltar(std::move(x.t));
        m_fotos.clear();
        m_fotosPx.clear(); m_fotosNuevas.clear();
        m_fotosVistas = false;
        return;
    }
    bool cambio = false;
    Cruda c;
    {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_fotosListas && m_fotos.empty() && !m_fotosNuevas.empty()) { m_fotos = std::move(m_fotosNuevas); m_fotosNuevas.clear(); cambio = true; }
        else if (m_fotosListas && m_fotos.empty() && !m_fotosCorta) { cambio = true; m_fotosCorta = true; } // no hay ninguna
        if (!m_fotosPx.empty()) { c = std::move(m_fotosPx.front()); m_fotosPx.pop_front(); }
    }
    if (!c.px.empty())
        for (Foto& x : m_fotos)
            if (x.ruta == c.ruta) {
                auto t = std::make_unique<nxui::Texture>();
                if (t->loadFromPixels(app().gpu(), app().renderer(), c.px.data(), c.w, c.h)) { x.t = std::move(t); cambio = true; }
                break;
            }
    if (cambio) { ajFotos(m_fotosPara); app().requestRedraw(); }
}

void NouaActivity::ajInicio() {
    Filas f;
    f.grupo("Fondo de pantalla");
    Fila& a = f.accion("Imagen de cada juego", [this] { m_aj.fotoInicio = false; m_aj.guardar(); verFondo(); ajInicio(); });
    a.queda = true; a.activa = !m_aj.fotoInicio;
    Fila& b = f.accion("Tu foto", [this] { if (m_aj.foto.empty()) return ajFotos(true); usarFoto(true); ajInicio(); });
    b.queda = true; b.activa = m_aj.fotoInicio;
    if (!m_aj.foto.empty()) f.accion("Cambiar foto", [this] { ajFotos(true); }).queda = true;
    f.grupo("Vista");
    for (int v = 0; v < 2; ++v) {
        Fila& x = f.accion(v ? "Tarjetas verticales" : "Tarjetas horizontales", [this, v] {
            m_aj.vistaInicio = v;
            m_aj.guardar();
            m_ui.ponVerticales(v == 1);
            ajInicio();
        }, v ? "Con su carátula, el nombre, el tiempo y el botón abajo" : "Una tarjeta grande y las demás cuadradas");
        x.queda = true;
        x.activa = m_aj.vistaInicio == v;
    }
    f.inter("Mostrar pestaña de homebrew", [this] { return m_aj.verHomebrew; }, [this] { m_aj.verHomebrew = !m_aj.verHomebrew; m_aj.guardar(); m_ui.ponHomebrew(m_aj.verHomebrew); });
    f.inter("Mostrar el tiempo de juego", [this] { return m_aj.verTiempo; }, [this] { m_ui.verTiempo = m_aj.verTiempo = !m_aj.verTiempo; m_aj.guardar(); });
    m_ui.abrirPanel("Pantalla de inicio", std::move(f.r), false, [this] { ajPantalla(); });
}
// Cómo se acomodan los juegos y los homebrew, sus imágenes y el botón −.
void NouaActivity::ajJuegos() {
    Filas f;
    f.grupo("Orden");
    f.r.push_back(filaOrden(false));
    f.r.push_back(filaOrden(true));
    f.grupo("Imágenes y botones");
    f.accion("Carátulas", [this] { ajCaratulas(); });
    f.accion("Botón −", [this] { ajMenos(); });
    m_ui.abrirPanel("Juegos y homebrew", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ajMenos() {
    Filas f;
    f.grupo("En Juegos y Sistema");
    f.dato("Abre", [this] { return nombreMenos(); });
    auto pon = [this](std::string k, std::string n) { m_aj.menos = std::move(k); m_aj.menosNombre = std::move(n); m_aj.guardar(); ajMenos(); };
    Fila& s = f.accion("Menú de homebrew", [pon] { pon("", ""); });
    s.queda = true; s.separa = true; s.activa = m_aj.menos.empty();
    const char* const t[3] = {"Elegir un juego", "Elegir un homebrew", "Elegir algo de Sistema"};
    for (int p = 0; p < 3; ++p)
        if (!m_ui.pagina(p).empty() || (p == 1 && m_ui.ocultos)) { Fila& x = f.accion(t[p], [this, p] { ajMenosDe(p); }); x.queda = true; }
    m_ui.abrirPanel("Botón −", std::move(f.r), false, [this] { ajJuegos(); });
}
void NouaActivity::ajMenosDe(int pagina) {
    Filas f;
    std::set<std::uint64_t> ya;
    auto una = [&](const Game& g, const std::string& nombre) {
        const std::string k = llave(g);
        if (!ya.insert(g.id).second) return;
        Fila& x = f.accion(nombre, [this, k, nombre] { m_aj.menos = k; m_aj.menosNombre = nombre; m_aj.guardar(); ajMenos(); });
        x.queda = true;
        x.activa = m_aj.menos == k;
    };
    for (const Elem& e : m_ui.pagina(pagina))
        if (const Game* g = juego(e.id)) una(*g, e.nombre);
    if (pagina == 1) // los ocultos también se pueden elegir
        for (const Game& g : m_apps)
            if (m_aj.ocultos.contains(llave(g))) una(g, g.name);
    static const char* const t[3] = {"Un juego para −", "Un homebrew para −", "Algo de Sistema para −"};
    m_ui.abrirPanel(t[pagina], std::move(f.r), false, [this] { ajMenos(); });
}

// Tu panel rápido: cada opción como botón, acceso (o barra) u oculta, en el orden que quieras.
// A toma una opción para moverla con ↑ ↓ (o tocando otra), y A otra vez la deja.
void NouaActivity::ajRapido() {
    limitarRapido();
    const std::vector<std::string> orden = personalizables(); // el brillo, el volumen, Acerca y Apagar van siempre
    Filas f;
    f.grupo("Hasta 4 botones y 4 accesos");
    int elegida = -1;
    for (size_t n = 0; n < orden.size(); ++n) {
        const std::string k = orden[n];
        const OpRapida& q = *opRapida(k);
        Fila x;
        x.clase = Fila::Valor;
        x.nombre = q.nombre;
        x.agarra = true;
        x.queda = true;
        x.callada = true;
        x.dice = [this, k] {
            if (!m_aj.rapido.contains(k)) return std::string("Oculto");
            return std::string(m_aj.rapidoBoton.contains(k) ? "Botón" : "Acceso");
        };
        x.cambia = [this, k](int d) { // acceso → botón → oculto, y de vuelta; sin pasar de 4 botones ni de 4 accesos
            if (m_mueve.size()) return;
            const int ahora = !m_aj.rapido.contains(k) ? 2 : m_aj.rapidoBoton.contains(k) ? 1 : 0;
            auto lleno = [this, &k](int e) {
                if (e == 2) return false;
                int n = 0;
                for (const auto& o : personalizables()) n += o != k && m_aj.rapido.contains(o) && m_aj.rapidoBoton.contains(o) == (e == 1);
                return n >= 4;
            };
            int sig = ahora;
            std::string ya;
            for (int v = 0; v < 3; ++v) {
                sig = (sig + (d < 0 ? -1 : 1) + 3) % 3;
                if (!lleno(sig)) break;
                if (ya.empty()) ya = sig == 1 ? "Ya hay 4 botones" : "Ya hay 4 accesos";
            }
            if (!ya.empty()) m_ui.aviso(ya);
            if (sig == 2) m_aj.rapido.erase(k); else m_aj.rapido.insert(k);
            if (sig == 1) m_aj.rapidoBoton.insert(k); else m_aj.rapidoBoton.erase(k);
            m_aj.guardar();
            m_audio.play("navigation");
        };
        x.pulsa = [this, k] {
            if (m_mueve.empty()) { m_mueve = k; m_audio.play("activation"); }
            else if (m_mueve != k) { moverRapida(m_mueve, k); m_mueve.clear(); m_audio.play("confirm"); }
            else { m_mueve.clear(); m_audio.play("confirm"); }
            ajRapido();
        };
        if (k == m_mueve) { x.activa = true; x.sub = "Muévela con ↑ ↓ y déjala con A"; elegida = static_cast<int>(n) + 1; }
        f.r.push_back(std::move(x));
    }
    f.accion("Dejar como venía", [this] {
        const bib::Ajustes d;
        m_aj.rapido = d.rapido; m_aj.rapidoBoton = d.rapidoBoton; m_aj.rapidoOrden.clear();
        m_mueve.clear();
        m_aj.guardar();
        ajRapido();
    }).queda = true;
    f.r.back().separa = true;
    m_ui.abrirPanel("Tu panel rápido", std::move(f.r), false, [this] { m_mueve.clear(); ajustes(); });
    if (elegida >= 0) m_ui.elegirFila(elegida);
    m_ui.alTeclear(m_mueve.empty() ? std::function<bool(Boton)>() : [this](Boton b) {
        const auto o = personalizables();
        const auto it = std::find(o.begin(), o.end(), m_mueve);
        if (it == o.end()) return false;
        const size_t n = static_cast<size_t>(it - o.begin());
        if (b == Boton::Arr || b == Boton::Aba) {
            const bool baja = b == Boton::Aba;
            if ((baja && n + 1 < o.size()) || (!baja && n > 0)) { moverRapida(m_mueve, o[baja ? n + 1 : n - 1]); m_audio.play("navigation"); }
            ajRapido();
            return true;
        }
        if (b == Boton::B) { m_mueve.clear(); m_audio.play("confirm"); ajRapido(); return true; }
        return b == Boton::Izq || b == Boton::Der;
    });
}
// La opción k pasa al lugar de a (las demás se recorren).
void NouaActivity::moverRapida(const std::string& k, const std::string& a) {
    auto o = ordenRapido();
    const auto de = std::find(o.begin(), o.end(), k), en = std::find(o.begin(), o.end(), a);
    if (de == o.end() || en == o.end() || de == en) return;
    const size_t i = static_cast<size_t>(de - o.begin()), j = static_cast<size_t>(en - o.begin());
    o.erase(o.begin() + static_cast<std::ptrdiff_t>(i));
    o.insert(o.begin() + static_cast<std::ptrdiff_t>(j), k);
    m_aj.rapidoOrden = o;
    m_aj.guardar();
}

void NouaActivity::ajRed() {
    ++m_toques;
    m_rapido = bib::readQuickStatus();
    Filas f;
    f.grupo("Internet");
    f.inter("Wi-Fi", [this] { return m_rapido.wifi && !m_rapido.airplane; }, [this] {
        const bool on = !(m_rapido.wifi && !m_rapido.airplane);
        if (bib::setWifi(on)) { m_rapido.wifi = on; if (on) m_rapido.airplane = false; }
        else m_ui.aviso("El Wi-Fi no cambió");
    });
    f.inter("Modo avión", [this] { return m_rapido.airplane; }, [this] {
        if (bib::setAirplaneMode(!m_rapido.airplane)) m_rapido.airplane = !m_rapido.airplane;
        else m_ui.aviso("El modo avión no cambió");
    });
    f.accion("Elegir red", [this] { m_lanzador.launchNetConnect(); });
    f.dato("Red", m_cs.network.empty() ? "Sin conexión" : m_cs.network);
    if (!m_cs.ip.empty()) f.dato("Dirección IP", m_cs.ip);
    f.grupo("Bluetooth");
    f.inter("Bluetooth", [this] { return m_rapido.bluetooth; }, [this] {
        if (bib::setBluetooth(!m_rapido.bluetooth)) m_rapido.bluetooth = !m_rapido.bluetooth;
        else m_ui.aviso("El Bluetooth no cambió");
    });
    f.accion("Audífonos Bluetooth", [this] { ajAudifonos(); });
    m_ui.abrirPanel("Internet y Bluetooth", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ajAudifonos() {
    if (!m_bt) { bluetooth::Initialize(); m_bt = true; }
    Filas f;
    const auto con = bluetooth::GetConnectedAudioDevice();
    const bool hay = bluetooth::IsDeviceValid(con);
    const auto mios = bluetooth::ListPairedAudioDevices();
    for (const auto& d : mios) {
        const bool si = hay && bluetooth::AddressesEqual(d.addr, con.addr);
        Fila& x = f.accion(bluetooth::DeviceName(d), [this, d, si] {
            Fila c{.nombre = si ? "Desconectar" : "Conectar"}, o{.nombre = "Olvidar", .roja = true}, n{.nombre = "Cancelar"};
            if (si) c.roja = true;
            c.pulsa = [this, d, si] {
                const Result rc = si ? bluetooth::DisconnectAudioDevice(d) : bluetooth::ConnectAudioDevice(d);
                m_ui.aviso(R_FAILED(rc) ? "No se pudo" : si ? "Desconectado" : "Conectando…");
            };
            o.pulsa = [this, d] { bluetooth::UnpairAudioDevice(d); ajAudifonos(); };
            m_ui.preguntar(bluetooth::DeviceName(d), {c, o, n});
        }, si ? "Conectado" : "Guardado");
        x.queda = true;
    }
    const bool busca = bluetooth::IsDiscovering();
    if (busca)
        for (const auto& d : bluetooth::ListDiscoveredAudioDevices()) {
            if (std::any_of(mios.begin(), mios.end(), [&](const auto& m) { return bluetooth::AddressesEqual(m.addr, d.addr); })) continue;
            f.accion(bluetooth::DeviceName(d), [this, d] { m_ui.aviso(R_FAILED(bluetooth::ConnectAudioDevice(d)) ? "No se pudo conectar" : "Conectando…"); }, "Nuevo").queda = true;
        }
    Fila& b = f.accion(busca ? "Detener la búsqueda" : "Buscar audífonos", [this] {
        if (bluetooth::IsDiscovering()) bluetooth::StopDiscovery();
        else { bluetooth::StartDiscovery(); m_ui.aviso("Pon tus audífonos en modo de emparejar"); }
        ajAudifonos();
    });
    b.queda = true;
    if (busca) b.roja = true;
    b.separa = f.r.size() > 1;
    m_ui.abrirPanel("Audífonos Bluetooth", std::move(f.r), false, [this] { ajRed(); });
}

void NouaActivity::ajPantalla() {
    Filas f;
    f.r.push_back(filaTema([this] { ajPantalla(); }));
    f.inter("Animaciones", [this] { return m_aj.movimiento; }, [this] { m_aj.movimiento = !m_aj.movimiento; m_ui.quietud = !m_aj.movimiento; m_aj.guardar(); });
    if (dev()) f.valor("Idioma", [this] {
        return m_aj.idioma == "es" ? std::string("Español") : m_aj.idioma == "en" ? std::string("English") : m_aj.idioma == "pt" ? std::string("Português") : std::string("El de la consola");
    }, [this](int d) {
        static const char* const v[] = {"", "es", "en", "pt"};
        int i = 0;
        for (int k = 0; k < 4; ++k) if (m_aj.idioma == v[k]) i = k;
        m_aj.idioma = v[(i + d + 4) % 4];
        m_aj.guardar();
        ponerIdioma();
    });
    f.inter("Luz del botón HOME", [this] { return m_aj.luzHome; }, [this] {
        m_aj.luzHome = !m_aj.luzHome;
        m_aj.guardar();
        m_ui.aviso(m_aj.luzHome ? "La luz de HOME avisará de las actualizaciones" : "La luz de HOME se queda apagada");
    });
    f.grupo("Pantallas");
    f.accion("Pantalla de inicio", [this] { ajInicio(); }, m_aj.fotoInicio ? "Fondo: tu foto" : "Fondo: imagen de cada juego");
    f.accion("Pantalla de bloqueo", [this] { ajBloqueo(); }, m_aj.bloqueo ? "Activada" : "Desactivada");
    m_ui.abrirPanel("Apariencia", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ajBloqueo() {
    Filas f;
    f.inter("Usar pantalla de bloqueo", [this] { return m_aj.bloqueo; }, [this] { m_aj.bloqueo = !m_aj.bloqueo; m_aj.guardar(); ajBloqueo(); });
    if (!m_aj.reloj24) // con el de 24 horas no hay nada que mostrar
        f.inter("Mostrar a.m. y p.m.", [this] { return m_aj.ampm; }, [this] { m_ui.ampm = m_aj.ampm = !m_aj.ampm; m_aj.guardar(); });
    if (m_aj.bloqueo) {
        f.grupo("Al presionar el botón de bloqueo");
        for (const bool solo : {false, true}) {
            Fila& x = f.accion(solo ? "Bloquear sin apagar" : "Apagar la pantalla", [this, solo] { m_aj.soloBloquea = solo; m_aj.guardar(); ajBloqueo(); }, solo ? "Otra vez para apagarla" : "");
            x.queda = true;
            x.activa = m_aj.soloBloquea == solo;
        }
        f.grupo("En la pantalla de bloqueo");
        f.valor("Tiempo de bloqueo", [this] { return std::string(kTiempoBloqueo[std::clamp(m_aj.tiempoBloqueo, 0, 6)].n); },
                [this](int d) { m_aj.tiempoBloqueo = gira(m_aj.tiempoBloqueo, d, 0, 6); m_aj.guardar(); m_quieta = 0; });
        f.inter("Desbloquear al tocar", [this] { return m_aj.tocarDesbloquea; }, [this] { m_ui.tocaDesbloquea = m_aj.tocarDesbloquea = !m_aj.tocarDesbloquea; m_aj.guardar(); });
    }
    static const char* const n[4] = {"Juego actual", "Pantalla de inicio", "Color del tema", "Tu foto"};
    f.grupo("Fondo");
    for (int i = 0; i < 4; ++i) {
        Fila& x = f.accion(n[i], [this, i] {
            if (i == 3 && m_aj.foto.empty()) return ajFotos(false);
            m_aj.vistaBloqueo = i;
            m_aj.guardar();
            verFondo();
            ajBloqueo();
        });
        x.queda = true;
        x.activa = m_aj.vistaBloqueo == i;
    }
    if (!m_aj.foto.empty()) f.accion("Cambiar foto", [this] { ajFotos(false); }).queda = true;
    f.accion("Ver cómo queda", [this] { m_ui.bloquear(true); }).separa = true;
    m_ui.abrirPanel("Pantalla de bloqueo", std::move(f.r), false, [this] { ajPantalla(); });
}

void NouaActivity::ajSonido() {
    refrescaRapido();
    Filas f;
    f.grupo("Pantalla");
    f.r.push_back(filaBrillo());
    f.inter("Brillo automático", [this] { return m_cs.autoBrightness; }, [this] { m_cs.autoBrightness = !m_cs.autoBrightness; bib::writeConsoleSettings(m_cs); });
    f.grupo("Sonido");
    f.r.push_back(filaVolumen());
    auto aplica = [this] { m_audio.setSounds(m_aj.sonidos); m_aj.guardar(); };
    f.inter("Sonidos del menú", [this] { return m_aj.sonidos; }, [this, aplica] { m_aj.sonidos = !m_aj.sonidos; aplica(); });
    f.accion("Elegir sonidos", [this] { buscarPaquetes(); ajPaquetes(); }).queda = true;
    f.grupo("Música de fondo");
    {
        const std::size_t n = canciones().size();
        Fila& m = f.inter("Música de fondo", [this] { return m_aj.musica; }, [this] { m_aj.musica = !m_aj.musica; m_aj.guardar(); ponerMusica(); });
        m.sub = n == 0 ? "Pon canciones en la carpeta noua_nx/musica" : n == 1 ? "1 canción en noua_nx/musica" : std::to_string(n) + " canciones en noua_nx/musica";
    }
    f.barra("Volumen de la música", [this] { return m_aj.volMusica; }, [this](int d) { m_aj.volMusica = std::clamp(m_aj.volMusica + d * 5, 0, 100); m_audio.volumenMusica(m_aj.volMusica); m_aj.guardar(); });
    f.accion("Lista de canciones", [this] { abrirMusica([this] { ajSonido(); }); }).queda = true;
    m_ui.abrirPanel("Pantalla y sonido", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ponerIdioma() { // el elegido en Apariencia, o el de la consola
    std::string c = dev() ? m_aj.idioma : std::string(); // la versión pública siempre toma el de la consola
    if (c.empty()) {
        u64 lc = 0;
        if (R_SUCCEEDED(setInitialize())) {
            setGetSystemLanguage(&lc);
            setExit();
        }
        char b[9]{};
        std::memcpy(b, &lc, 8);
        c = noua::idioma::deConsola(b);
    }
    noua::idioma::poner(c, std::string(bib::kAssets) + "idiomas/");
    m_lengua = noua::idioma::codigo() == "en" ? 1 : noua::idioma::codigo() == "pt" ? 2 : 0;
}
std::vector<std::string> NouaActivity::canciones() const {
    std::vector<std::string> v;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(noua::carpetas::kMusica, ec), fin; !ec && it != fin; it.increment(ec)) {
        std::string x = it->path().extension().string();
        for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (x == ".mp3" || x == ".ogg" || x == ".flac" || x == ".wav" || x == ".opus") v.push_back(it->path().string());
        if (v.size() >= 500) break;
    }
    std::sort(v.begin(), v.end());
    return v;
}
void NouaActivity::ponerMusica() {
    if (!m_aj.musica) { m_audio.musica({}, -1, 0); return; }
    const auto c = canciones();
    const auto i = std::find(c.begin(), c.end(), m_aj.musicaPista);
    m_audio.musica(c, i == c.end() ? -1 : static_cast<int>(i - c.begin()), m_aj.musicaSeg);
    m_aj.musicaSeg = 0; // (solo la primera vez: después, cada canción desde el principio)
    if (m_aj.musicaPausa) { m_audio.pausa(true); m_aj.musicaPausa = false; } // (igual: la pausa de antes de abrir un juego)
}

std::string NouaActivity::firmaMusica() const {
    return std::to_string(m_aj.musica) + "|" + std::to_string(m_audio.pista()) + "|" + std::to_string(m_audio.enPausa()) + "|" + std::to_string(m_audio.leidas()) + "|" + std::to_string(m_audio.pistas().size());
}

// El reproductor: arriba la canción, su artista y cuánto va; los botones; la lista; y fijos abajo, el volumen y la música
void NouaActivity::abrirMusica(std::function<void()> atras) {
    if (atras) m_musicaAtras = std::move(atras);
    const bool nuevo = m_ui.panel() != "Música";
    const auto c = canciones();
    m_audio.conocer(c);
    m_firmaMusica = firmaMusica();
    const auto& ps = m_audio.pistas();
    const int p = m_audio.pista();
    const std::string ruta = m_aj.musica && p >= 0 && p < static_cast<int>(ps.size()) ? ps[static_cast<size_t>(p)] : std::string();
    auto enciende = [this] { // sin música, cualquier botón la enciende
        if (m_aj.musica) return false;
        m_aj.musica = true;
        m_aj.guardar();
        m_audio.pausa(false);
        ponerMusica();
        return true;
    };
    std::vector<Fila> r;
    Fila h;
    h.clase = Fila::Dato;
    h.cabeza = h.arriba = true; // la canción, su barra y los botones quedan arriba: la lista se desliza abajo
    if (!ruta.empty()) {
        h.nombre = m_audio.titulo(ruta);
        h.sub = m_audio.artista(ruta);
        h.progreso = [this] { const double d = m_audio.duracion(); return d > 0 ? std::clamp(static_cast<float>(m_audio.segundos() / d), 0.f, 1.f) : 0.f; };
        h.dice = [this] {
            auto mmss = [](double t) { const int s = std::max(0, static_cast<int>(t)); char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return std::string(b); };
            const double d = m_audio.duracion();
            return d > 0 ? mmss(std::min(m_audio.segundos(), d)) + " / " + mmss(d) : mmss(m_audio.segundos());
        };
    } else {
        h.nombre = c.empty() ? "Sin canciones" : m_aj.musica ? "Música" : "Música apagada";
        h.sub = c.empty() ? "Pon canciones en la carpeta noua_nx/musica" : m_aj.musica ? "" : "Elige una canción o enciéndela abajo";
    }
    r.push_back(std::move(h));
    auto boton = [&](const char* n, const char* ic, std::function<void()> f) {
        Fila b;
        b.nombre = n;
        b.icono = ic;
        b.queda = b.arriba = true;
        b.pulsa = [this, f = std::move(f), enciende] { if (!enciende()) f(); abrirMusica(); };
        r.push_back(std::move(b));
    };
    const int juega = static_cast<int>(r.size()) + 1;
    boton("Anterior", "anterior", [this] { m_audio.anterior(); });
    const bool pausada = m_audio.enPausa() || ruta.empty();
    boton(pausada ? "Reproducir" : "Pausa", pausada ? "play" : "pausa", [this] { m_audio.pausa(!m_audio.enPausa()); });
    boton("Siguiente", "siguiente", [this] { m_audio.otra(); });
    if (!c.empty()) {
        Fila g;
        g.clase = Fila::Dato;
        g.grupo = true;
        g.nombre = "Canciones";
        g.arriba = true;
        r.push_back(std::move(g));
    }
    for (size_t i = 0; i < c.size(); ++i) {
        Fila s;
        s.nombre = m_audio.titulo(c[i]);
        s.activa = c[i] == ruta;
        s.queda = true;
        s.pulsa = [this, q = c[i]] {
            if (!m_aj.musica) { m_aj.musicaPista = q; m_aj.musicaSeg = 0; m_aj.musica = true; m_aj.guardar(); m_audio.pausa(false); ponerMusica(); } // empieza por esa
            else {
                const auto& v = m_audio.pistas();
                const auto k = std::find(v.begin(), v.end(), q);
                if (k != v.end()) m_audio.tocar(static_cast<int>(k - v.begin()));
            }
            abrirMusica();
        };
        r.push_back(std::move(s));
    }
    Fila v;
    v.clase = Fila::Barra;
    v.nombre = "Volumen";
    v.fija = v.separa = true;
    v.num = [this] { return m_aj.volMusica; };
    v.cambia = [this](int d) { m_aj.volMusica = std::clamp(m_aj.volMusica + d * 5, 0, 100); m_audio.volumenMusica(m_aj.volMusica); m_aj.guardar(); };
    r.push_back(std::move(v));
    Fila m;
    m.clase = Fila::Interruptor;
    m.nombre = "Música";
    m.fija = true;
    m.queda = true;
    m.si = [this] { return m_aj.musica; };
    m.pulsa = [this] {
        m_aj.musica = !m_aj.musica;
        m_aj.guardar();
        if (m_aj.musica) m_audio.pausa(false);
        ponerMusica();
        if (m_aj.musica && canciones().empty()) m_ui.aviso("Pon canciones en la carpeta noua_nx/musica");
        abrirMusica();
    };
    r.push_back(std::move(m));
    m_ui.abrirPanel("Música", std::move(r), false, m_musicaAtras);
    if (nuevo) m_ui.elegirFila(juega); // entra en reproducir/pausa
}
std::string NouaActivity::paquete(const std::string& a) const {
    const auto i = m_aj.sonido.find(a);
    return i == m_aj.sonido.end() || i->second.empty() || (i->second == "wiiu" && !dev()) ? "seco" : i->second;
}
bib::Audio::Rutas NouaActivity::rutasSonido(const std::string& solo) const {
    bib::Audio::Rutas r;
    const std::string base = std::string(bib::kAssets) + "sonidos/";
    for (const Suena& a : kAcciones) {
        if (!solo.empty() && solo != a.id) continue;
        const std::string p = paquete(a.id);
        auto& v = r[a.id];
        if (p.rfind("sd:", 0) == 0) v = {kSonidos + p.substr(3) + "/" + a.archivo + ".wav", kSonidos + p.substr(3) + "/" + a.id + ".wav"};
        else v = {base + p + "/" + a.id + ".wav"};
        v.push_back(base + "seco/" + a.id + ".wav"); // si a ese paquete le falta
    }
    return r;
}
void NouaActivity::buscarPaquetes() {
    m_paquetes = {{"vidrio", "Vidrio"}, {"seco", "Seco"}};
    std::error_code ec;
    if (dev() && std::filesystem::is_directory(std::string(bib::kAssets) + "sonidos/wiiu", ec)) m_paquetes.emplace_back("wiiu", "Wii U"); // no viene en el paquete público: es de Nintendo
    std::vector<std::string> v;
    for (std::filesystem::directory_iterator it(kSonidos, ec), fin; !ec && it != fin; it.increment(ec)) {
        std::error_code e;
        const std::string n = it->path().filename().string();
        if (!n.empty() && n[0] != '.' && it->is_directory(e)) v.push_back(n);
    }
    std::sort(v.begin(), v.end());
    if (v.size() > 12) v.resize(12);
    for (const std::string& n : v) m_paquetes.emplace_back("sd:" + n, n);
}
void NouaActivity::ajPaquetes() {
    Filas f;
    f.grupo("Paquete completo");
    for (const auto& [k, n] : m_paquetes) {
        Fila& x = f.accion(n, [this, k = k] {
            for (const Suena& a : kAcciones) m_aj.sonido[a.id] = k;
            m_aj.guardar();
            m_audio.elegir(rutasSonido());
            m_audio.probar("confirm");
            ajPaquetes();
        });
        x.queda = x.callada = true;
        x.activa = std::all_of(std::begin(kAcciones), std::end(kAcciones), [&, k = k](const Suena& a) { return paquete(a.id) == k; });
    }
    f.grupo("Uno por uno");
    for (const Suena& a : kAcciones) {
        f.valor(a.nombre, [this, id = std::string(a.id)] {
            const std::string p = paquete(id);
            for (const auto& [k, n] : m_paquetes) if (k == p) return n;
            return p.rfind("sd:", 0) == 0 ? p.substr(3) : p;
        }, [this, id = std::string(a.id)](int d) {
            const std::string p = paquete(id);
            int i = 0;
            for (std::size_t q = 0; q < m_paquetes.size(); ++q) if (m_paquetes[q].first == p) i = static_cast<int>(q);
            m_aj.sonido[id] = m_paquetes[static_cast<std::size_t>(gira(i, d, 0, static_cast<int>(m_paquetes.size()) - 1))].first;
            m_aj.guardar();
            m_audio.elegir(rutasSonido(id));
            m_audio.probar(id);
            ajPaquetes();
        });
        f.r.back().callada = true;
    }
    m_ui.abrirPanel("Sonidos del menú", std::move(f.r), false, [this] { ajSonido(); });
}

void NouaActivity::ajControles() {
    Filas f;
    f.accion("Emparejar y ordenar", [this] { m_lanzador.launchControllerPairing(); });
    f.accion("Cambiar los botones", [this] { m_lanzador.launchControllerRemapping(); });
    f.barra("Vibración", [this] { return static_cast<int>(std::lround(m_cs.vibration * 100)); },
            [this](int d) { m_cs.vibration = std::clamp(m_cs.vibration + d * .1f, 0.f, 1.f); bib::writeConsoleSettings(m_cs); });
    f.inter("Control Pro por cable", [this] { return m_cs.proWired; }, [this] { m_cs.proWired = !m_cs.proWired; bib::writeConsoleSettings(m_cs); });
    m_ui.abrirPanel("Controles", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::pedirClave() {
    m_ui.pedirTexto("Clave de SteamGridDB", "Da carátulas y fondos. Se obtiene gratis en steamgriddb.com", m_clave, 64, [this](std::string k) {
        std::erase_if(k, [](char c) { return c == ' '; });
        m_aj.clave = k;
        m_aj.guardar();
        {
            std::lock_guard<std::mutex> lk(m_mu);
            m_pedidos.clear();
            m_clave = k;
        }
        for (auto& [id, a] : m_arte)
            for (int q = 0; q < 3; ++q) if (q != Icono) olvidar(id, static_cast<Que>(q)); else a.i[q].pedida = false;
    });
}
void NouaActivity::ajCaratulas() {
    Filas f;
    f.accion("Clave de SteamGridDB", [this] { pedirClave(); }, m_clave.empty() ? "Sin clave" : "Guardada").queda = true;
    f.accion("Descargar todo otra vez", [this] {
        for (const auto* v : {&m_juegos, &m_apps})
            for (const Game& g : *v) {
                bib::forgetArt(g.id);
                olvidar(g.id, Alta);
                olvidar(g.id, Paisaje);
            }
        m_ui.aviso("Las imágenes se bajan conforme las mires");
    }, "Conserva las que elegiste");
    m_ui.abrirPanel("Carátulas", std::move(f.r), false, [this] { ajJuegos(); });
}

void NouaActivity::ajFecha() {
    if (m_ui.panel() != "Fecha y hora") {
        m_fecha.sola = bib::autoClock();
        u64 px = 0;
        TimeCalendarTime t{};
        TimeCalendarAdditionalInfo in{};
        if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &px)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(px, &t, &in))) {
            m_fecha.anio = t.year; m_fecha.mes = t.month; m_fecha.dia = t.day; m_fecha.hora = t.hour; m_fecha.minuto = t.minute;
        }
    }
    auto dias = [this] { static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; const int a = m_fecha.anio; return m_fecha.mes == 2 && ((a % 4 == 0 && a % 100) || a % 400 == 0) ? 29 : n[m_fecha.mes - 1]; };
    Filas f;
    f.inter("Reloj de 24 horas", [this] { return m_aj.reloj24; }, [this] { m_aj.reloj24 = !m_aj.reloj24; m_24 = m_aj.reloj24; m_aj.guardar(); });
    f.inter("Poner sola por internet", [this] { return m_fecha.sola; }, [this] {
        if (R_SUCCEEDED(ordenes::setInternetTimeSync(!m_fecha.sola))) m_fecha.sola = !m_fecha.sola;
        else m_ui.aviso("No se pudo cambiar");
        ajFecha();
    });
    if (!m_fecha.sola) {
        f.valor("Día", [this] { return std::to_string(m_fecha.dia); }, [this, dias](int d) { m_fecha.dia = gira(m_fecha.dia, d, 1, dias()); });
        f.valor("Mes", [this] { return std::to_string(m_fecha.mes); }, [this, dias](int d) { m_fecha.mes = gira(m_fecha.mes, d, 1, 12); m_fecha.dia = std::min(m_fecha.dia, dias()); });
        f.valor("Año", [this] { return std::to_string(m_fecha.anio); }, [this, dias](int d) { m_fecha.anio = gira(m_fecha.anio, d, 2020, 2060); m_fecha.dia = std::min(m_fecha.dia, dias()); });
        f.valor("Hora", [this] { return dos(m_fecha.hora); }, [this](int d) { m_fecha.hora = gira(m_fecha.hora, d, 0, 23); });
        f.valor("Minuto", [this] { return dos(m_fecha.minuto); }, [this](int d) { m_fecha.minuto = gira(m_fecha.minuto, d, 0, 59); });
        f.accion("Guardar", [this] {
            comun::smi::ManualDateTimeArgs a{};
            a.year = static_cast<u32>(m_fecha.anio); a.month = static_cast<u32>(m_fecha.mes); a.day = static_cast<u32>(m_fecha.dia);
            a.hour = static_cast<u32>(m_fecha.hora); a.minute = static_cast<u32>(m_fecha.minuto);
            m_ui.aviso(R_SUCCEEDED(ordenes::setManualDateTime(a)) ? "Fecha y hora guardadas" : "No se pudieron guardar la fecha y la hora");
        });
    }
    m_ui.abrirPanel("Fecha y hora", std::move(f.r), false, [this] { ajAcerca(false); });
}

void NouaActivity::energia() { // el botón rojo del panel rápido
    Fila s{.nombre = "Reiniciar la consola"}, h{.nombre = "Reiniciar en hekate"}, a{.nombre = "Apagar", .roja = true};
    s.pulsa = [this] { m_lanzador.reboot(); };
    h.pulsa = [this] { if (!m_lanzador.rebootToHekate()) m_ui.aviso("No se pudo entrar a hekate"); };
    a.pulsa = [this] { m_lanzador.shutdown(); };
    m_ui.preguntar(abierto() ? "Se cierra " + nombreAbierto() + " y se pierde lo que no hayas guardado." : "Apagar", {s, h, a});
}
void NouaActivity::apagar() {
    Fila si{.nombre = "Apagar", .roja = true}, no{.nombre = "Cancelar"};
    si.pulsa = [this] { m_lanzador.shutdown(); };
    m_ui.preguntar(abierto() ? "¿Apagar la consola? Se cierra " + nombreAbierto() + " y se pierde lo que no hayas guardado." : "¿Apagar la consola?", {no, si});
}
void NouaActivity::ajEnergia() {
    static const char* const plan[] = {"1 min", "3 min", "5 min", "10 min", "30 min", "Nunca"};
    Filas f;
    f.valor("Suspender sola", [this] { return std::string(plan[std::clamp(m_cs.handheldSleep, 0, 5)]); },
            [this](int d) { m_cs.handheldSleep = gira(m_cs.handheldSleep, d, 0, 5); bib::writeConsoleSettings(m_cs); ordenes::applyIdlePolicy(); });
    f.accion("Suspender", [this] { m_lanzador.enterSleep(); }).separa = true;
    f.accion("Reiniciar", [this] { reiniciar(); });
    f.accion("Apagar", [this] { apagar(); }).roja = true;
    m_ui.abrirPanel("Energía", std::move(f.r), false, [this] { ajustes(); });
}

static size_t enUso() { return static_cast<size_t>(mallinfo().uordblks) >> 20; } // lo pedido de verdad, no lo apartado
void NouaActivity::medir() { // una vez por segundo, y solo mientras se ve
    const std::uint64_t ya = armGetSystemTick(), ns = armTicksToNs(ya - m_medT);
    if (ns < 1'000'000'000ULL) return;
    m_medFps = std::to_string(std::lround((app().presentedFrames() - m_medC) * 1e9 / ns));
    m_medMem = std::to_string(enUso()) + " MB";
    m_medT = ya; m_medC = app().presentedFrames();
}
void NouaActivity::ajAcerca(bool entra) {
    if (entra) {
        m_cs = bib::readConsoleSettings(); // se puede llegar sin pasar por Ajustes
    }
    Filas f;
    const bool nueva = m_ota == Ota::Hay || m_ota == Ota::Bajando || m_ota == Ota::Lista;
    const std::string estado = nueva ? "Hay una versión nueva: " + m_otaV.nombre
        : m_ota == Ota::Buscando ? "Buscando…"
        : !m_otaMsg.empty() ? m_otaMsg
        : "nouaNX " + std::string(comun::kVersion);
    f.accion("Actualizaciones", [this] { m_actRapido.clear(); ajActualizar(); }, estado);
    f.accion("Fecha y hora", [this] { ajFecha(); }, m_est.fecha.empty() ? m_est.hora : m_est.fecha + ", " + m_est.hora);
    f.grupo("Consola");
    f.dato("Sistema", m_cs.firmware);
    if (!m_cs.atmosphere.empty()) f.dato("Atmosphère", m_cs.atmosphere);
    f.dato("N.º de serie", m_cs.serial.empty() ? "—" : m_cs.serial);
    f.dato("Dirección IP", m_cs.ip.empty() ? "Sin conexión" : m_cs.ip);
    f.grupo("nouaNX");
    f.dato("Versión", comun::kVersion);
    m_medT = armGetSystemTick(); m_medC = app().presentedFrames();
    m_medFps = "…";
    m_medMem = std::to_string(enUso()) + " MB";
    f.dato("RAM", [this] { medir(); return m_medMem; });
    f.dato("Carátulas", [this] { return std::to_string(app().gpu().imageMemoryUsed() >> 20) + " MB"; });
    f.dato("FPS", [this] { medir(); return m_medFps; });
    Fila& d = f.accion("Desactivar nouaNX", [this] { desactivar(); });
    d.roja = d.separa = true;
    m_ui.abrirPanel("Acerca de la consola", std::move(f.r), false, [this] { if (m_acercaRapido) abrirRapido("Acerca de la consola"); else ajustes(); }); // vuelve a donde se vino
}

// ---------------------------------------------------------------- actualizaciones

void NouaActivity::otaBuscar(bool callada) {
    if (m_otaJob.valid() || bib::g_safeStart) return;
    m_ota = Ota::Buscando;
    m_otaCorta = false;
    m_otaCallada = callada;
    m_otaAcerca = false; // la de Acerca lo pone después
    m_otaMsg.clear();
    m_otaJob = std::async(std::launch::async, [this, f = otaFuente()]() mutable {
        aparte();
        while (!m_redLista && !m_otaCorta) svcSleepThread(20'000'000ULL);
        if (!m_red) return std::string("No hay conexión a internet");
        if (f.empty()) {
            u32 ip = 0, masc = 0, gw = 0, d1 = 0, d2 = 0; // en orden de red
            std::string red;
            if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&ip, &masc, &gw, &d1, &d2)) && ip) {
                const u32 b = ip | ~masc;
                red = std::to_string(b & 255) + "." + std::to_string(b >> 8 & 255) + "." + std::to_string(b >> 16 & 255) + "." + std::to_string(b >> 24);
            }
            f = ota::computadora(red, &m_otaCorta);
            if (f.empty()) return std::string("No encontré tu computadora. Debe estar en la misma red y con la actualización abierta");
        }
        try { return ota::buscar(f, {"sdmc:", std::string(bib::kAssets) + "certs/", &m_otaCorta}, m_otaV); } catch (const std::exception&) { return std::string("No se pudo buscar"); }
    });
}
std::string NouaActivity::otaFuente() const { // sin la clave, ninguna computadora puede mandarle nada: GitHub
    std::error_code ec;
    if (!dev()) return ota::kGitHub; // la versión pública (o la de prueba sin el modo desarrollador): siempre del repositorio oficial
    return m_aj.fuente.empty() && !std::filesystem::exists(std::string("sdmc:") + ota::kClave, ec) ? ota::kGitHub : m_aj.fuente;
}
void NouaActivity::ponerDesarrollador(bool si) { // apagado: como la ve quien la baja de GitHub
    m_aj.desarrollador = si;
    m_aj.guardar();
    ponerIdioma();
    buscarPaquetes();
    m_audio.elegir(rutasSonido());
    if (m_ota == Ota::Hay && !m_otaJob.valid()) m_ota = Ota::Nada; // la encontró en otro lado: que se busque de nuevo
    m_ui.aviso(si ? "Modo desarrollador activado" : "Modo desarrollador desactivado: así la ve un usuario normal");
}
void NouaActivity::otaBajar() {
    if (m_otaJob.valid()) return;
    m_ota = Ota::Bajando;
    m_otaPor = 0;
    m_otaCorta = false;
    m_otaJob = std::async(std::launch::async, [this, v = m_otaV] {
        aparte();
        try { return ota::bajar(v, {"sdmc:", std::string(bib::kAssets) + "certs/", &m_otaCorta}, m_otaPor); } catch (const std::exception&) { return std::string("No se pudo preparar la actualización"); }
    });
}
void NouaActivity::otaPaso() {
    m_luz.poner(!m_aj.luzHome ? noua::Luz::Apagada : m_ota == Ota::Hay ? noua::Luz::Nueva : m_ota == Ota::Bajando ? noua::Luz::Bajando : m_ota == Ota::Lista ? noua::Luz::Lista : noua::Luz::Apagada);
    if (m_ota == Ota::Bajando && m_otaVisto != m_otaPor) { m_otaVisto = m_otaPor; app().requestRedraw(); }
    if (!listo(m_otaJob)) return;
    const std::string mal = m_otaJob.get();
    const bool viendo = m_ui.panel() == "Actualizaciones", enAcerca = m_ui.panel() == "Acerca de la consola";
    if (m_ota == Ota::Buscando) {
        const bool nueva = mal.empty() && ota::masNueva(m_otaV.nombre, comun::kVersion);
        m_ota = nueva ? Ota::Hay : Ota::Nada;
        m_otaMsg = !mal.empty() ? mal : nueva ? "" : "Tienes la versión más reciente";
        const bool enRapido = m_ui.panel() == "Panel rápido";
        if (nueva && enRapido && !m_ui.ocupada()) { // sale en sus notificaciones
            const int i = m_ui.filaElegida();
            m_ui.abrirPanel("Panel rápido", panelRapido(), false);
            m_ui.elegirFila(i);
        } else if (nueva && !viendo && !enAcerca) m_ui.aviso("Hay una versión nueva de nouaNX en Acerca de la consola");
        else if (!nueva && !m_otaCallada) m_ui.aviso(m_otaMsg);
        if (m_otaCallada && !m_otaAcerca) { // la búsqueda del día: si falla, otra vez en 10 minutos, hasta 3 veces; luego, solo a mano
            m_aj.fallosBusqueda = mal.empty() ? 0 : m_aj.fallosBusqueda + 1;
            m_aj.guardar();
            m_otaOtraVez = m_t + 600;
        }
    } else if (m_ota == Ota::Bajando) {
        m_ota = mal.empty() ? Ota::Lista : Ota::Hay;
        m_otaMsg = mal;
        m_otaRapida = mal.empty() && !comun::ota::tocaServicio("sdmc:");
        m_ui.aviso(!mal.empty() ? mal : m_otaRapida ? "Actualización lista para instalar" : "Actualización lista. Se instala al reiniciar la consola");
    }
    if (viendo) ajActualizar();
    if (enAcerca) ajAcerca(false); // el resultado, bajo Actualizaciones
    app().requestRedraw();
}
void NouaActivity::ajActualizar() {
    Filas f;
    f.dato("Instalada", comun::kVersion);
    if (m_ota == Ota::Hay || m_ota == Ota::Bajando || m_ota == Ota::Lista) f.dato("Nueva", m_otaV.nombre);
    switch (m_ota) {
        case Ota::Nada: f.accion("Buscar actualización", [this] { otaBuscar(false); ajActualizar(); }).queda = true; break;
        case Ota::Buscando: f.dato("Buscando…", ""); break;
        case Ota::Hay: { Fila& b = f.accion("Descargar e instalar", [this] { otaBajar(); ajActualizar(); }, tamano(m_otaV.tam)); b.queda = true; b.azul = camino(); break; }
        case Ota::Bajando: {
            Fila d;
            d.clase = Fila::Dato;
            d.nombre = "Descargando";
            d.progreso = [this] { return std::clamp(m_otaPor.load(), 0, 99) / 100.f; };
            d.llena = true;
            f.r.push_back(std::move(d));
            f.accion("Detener", [this] { m_otaCorta = true; }).queda = true;
            f.r.back().roja = true;
            break;
        }
        case Ota::Lista:
            if (m_otaRapida) f.accion("Instalar ahora", [this] { m_luz.poner(noua::Luz::Apagada); m_lanzador.installUpdate(); }, "Solo se reinicia nouaNX");
            else f.accion("Reiniciar para instalar", [this] { m_luz.poner(noua::Luz::Apagada); m_lanzador.reboot(); }, "Esta versión necesita reiniciar la consola");
            f.r.back().azul = camino(); // el final del camino
            break;
    }
    if (dev()) { // de dónde se descarga: solo con el modo desarrollador
        Fila& o = f.accion("Descargar desde", [this] {
            m_ui.pedirTexto("Descargar desde", "Vacío: tu computadora. También su IP, o usuario/repositorio de GitHub", m_aj.fuente, 60, [this](std::string t) {
                std::erase_if(t, [](char c) { return c == ' '; });
                if (!t.empty() && ota::direccion(t).empty()) { m_ui.aviso("Escríbelo como 192.168.1.20 o usuario/repositorio"); return; }
                m_aj.fuente = t;
                m_aj.guardar();
                if (m_ota == Ota::Hay) m_ota = Ota::Nada;
                ajActualizar();
            });
        }, m_aj.fuente.empty() ? otaFuente().empty() ? "Tu computadora" : "GitHub" : m_aj.fuente);
        o.queda = true;
        o.separa = true;
    }
    if ((m_ota == Ota::Hay || m_ota == Ota::Bajando || m_ota == Ota::Lista) && !m_otaV.notas.empty()) { // las novedades, abajo
        Fila g;
        g.clase = Fila::Dato;
        g.grupo = true;
        g.nombre = "Novedades";
        g.separa = true;
        f.r.push_back(std::move(g));
        for (Fila& d : filasNotas(m_otaV.notas)) f.r.push_back(std::move(d));
    }
    m_ui.abrirPanel("Actualizaciones", std::move(f.r), false, [this] { if (!m_actRapido.empty()) abrirRapido(m_actRapido); else ajAcerca(false); });
}

// ---------------------------------------------------------------- cada cuadro

void NouaActivity::bombear() {
    AppletStorage st;
    while (R_SUCCEEDED(appletPopInteractiveInData(&st))) {
        comun::smi::DaemonNotification n{};
        s64 tam = 0;
        appletStorageGetSize(&st, &tam);
        if (tam >= static_cast<s64>(sizeof n)) appletStorageRead(&st, 0, &n, sizeof n);
        appletStorageClose(&st);
        if (n.magic != comun::smi::kNotifyMagic) continue;
        app().requestRedraw();
        using M = comun::smi::MenuMessage;
        switch (n.msg) {
            case M::HomeRequest:
                if (m_dormida || m_ui.ocupada()) break;
                if (!m_ui.cerrarTodo()) m_ui.boton(Boton::Home);
                break;
            case M::ApplicationExited: {
                m_lanzador.setAppRunning(false);
                m_lanzador.setAppHasForeground(false);
                m_lanzador.setSuspendedTitleId(0);
                m_aj.hbRuta.clear();
                m_aj.hbPrestado.clear();
                m_repasa = true;
                m_ui.refrescar();
                auto f = std::move(m_alCerrar);
                m_alCerrar = nullptr;
                if (f) f();
                break;
            }
            case M::ApplicationSuspended:
                m_lanzador.setAppRunning(true);
                m_lanzador.setAppHasForeground(false);
                m_lanzador.setSuspendedTitleId(n.app_id);
                m_ui.refrescar();
                break;
            case M::AppRecordsChanged: m_listasEn = 1; break;
            case M::AppViewFlagsUpdate:
                for (Game& g : m_juegos)
                    if (g.id == n.app_id) g.flags = n.payload;
                break;
            case M::SleepSequence:
                m_dormida = true;
                m_quieta = 0;
                m_luz.poner(noua::Luz::Apagada);
                if (m_aj.bloqueo) { // así despierta ya bloqueada: se dibujan dos cuadros del bloqueo antes de dormir
                    m_ui.bloquear();  // (el servicio espera un momento); si no, al despertar se veía el inicio
                    m_dormirEn = 3;
                    app().requestRedraw();
                } else app().setSleeping(true);
                break;
            case M::LockRequest: // el botón de bloqueo, si primero solo bloquea
                if (m_dormida) break;
                if (m_despertoEn && armTicksToNs(armGetSystemTick() - m_despertoEn) < 1'500'000'000ULL) break; // el mismo botón que la despertó
                if (m_ui.bloqueada()) { m_lanzador.enterSleep(); break; }
                m_ui.bloquear(true);
                ordenes::sendSimple(comun::smi::SystemMessage::LockFramePresented);
                break;
            case M::WakeUp:
                m_dormida = false;
                m_dormirEn = 0;
                m_despertoEn = armGetSystemTick();
                if (!m_aj.bloqueo) m_tocaDiaria = true; // sin bloqueo, despertar cuenta como desbloquear
                m_quieta = 0; // el tiempo dormida no cuenta como quieta: si no, al despertar ya bloqueada se volvía a suspender
                m_cv.notify_all();
                app().setSleeping(false);
                app().requestRedraw();
                if (m_aj.bloqueo) m_ui.bloquear();
                m_listasEn = std::max(m_listasEn, 2.f);
                break;
            case M::OperationFailed: {
                char b[64];
                std::snprintf(b, sizeof b, "No se pudo hacer eso (0x%X)", n.payload);
                m_alCerrar = nullptr;
                m_ui.regresar();
                m_ui.aviso(b);
                break;
            }
            default: break;
        }
    }
}

void NouaActivity::entradas(float dt) {
    auto& in = app().input();
    using B = nxui::Button;
    in.mergeRightStick();
    static const struct { B a, b; Boton n; } dir[] = {{B::DLeft, B::LStickL, Boton::Izq}, {B::DRight, B::LStickR, Boton::Der}, {B::DUp, B::LStickU, Boton::Arr}, {B::DDown, B::LStickD, Boton::Aba}};
    int held = -1;
    for (int i = 0; i < 4; ++i) {
        if (in.isDown(dir[i].a) || in.isDown(dir[i].b)) { m_ui.boton(dir[i].n); m_repiteB = i; m_repite = .38f; }
        if (in.isHeld(dir[i].a) || in.isHeld(dir[i].b)) { if (i == m_repiteB) held = i; }
    }
    if (held < 0) m_repiteB = -1;
    else if ((m_repite -= dt) <= 0) { m_repite = m_ui.enGama() && held < 2 ? .035f : .11f; m_ui.boton(dir[held].n); }
    const bool rInicio = m_ui.rAbreRapido(); // antes de los botones: si R cierra el panel, no debe volver a abrirlo al soltarla
    static const struct { B b; Boton n; } bot[] = {{B::A, Boton::A}, {B::B, Boton::B}, {B::X, Boton::X}, {B::Y, Boton::Y}, {B::Plus, Boton::Mas}, {B::Minus, Boton::Menos}, {B::L, Boton::L}, {B::R, Boton::Rr}, {B::ZL, Boton::ZL}, {B::ZR, Boton::ZR}};
    for (const auto& x : bot)
        if (in.isDown(x.b) && !(x.b == B::R && rInicio)) { m_ui.boton(x.n); break; } // R en el inicio: abajo decide
    // R en el inicio: un toque abre el panel rápido (al soltarla); mantenida, abre Ajustes sin pasar por el panel
    if (in.isDown(B::R) && rInicio) { m_rMantiene = true; m_rLleva = 0; }
    if (m_rMantiene) {
        if (!m_ui.rAbreRapido()) m_rMantiene = false; // otra cosa tomó la pantalla
        else if (!in.isHeld(B::R)) { m_rMantiene = false; m_ui.boton(Boton::Rr); }
        else if ((m_rLleva += dt) >= .45f) { m_rMantiene = false; sonido("activation"); ajustes(); }
    }
    if (m_ui.escribiendo() && in.isHeld(B::B)) { // borrar seguido
        if (in.isDown(B::B)) m_borra = .45f;
        else if ((m_borra -= dt) <= 0) { m_borra = .07f; if (m_ui.hayTexto()) m_ui.boton(Boton::B); }
    }
    if (in.touchDown()) m_ui.dedoBaja(in.touchX(), in.touchY());
    else if (in.isTouching()) m_ui.dedoMueve(in.touchX(), in.touchY(), dt);
    if (in.touchUp()) m_ui.dedoSube();
}

// Mientras se ve nouaNX, ella lleva los tiempos: fuera del bloqueo, el de "Suspender sola" de la consola, que al cumplirse
// bloquea (con la pantalla encendida); en el bloqueo, el tiempo de bloqueo, que suspende. Con un juego delante manda la consola.
void NouaActivity::tiempoDeBloqueo() {
    const bool ve = app().renderEnabled() && !bib::g_minimo && !m_dormida, bl = m_ui.bloqueada();
    if (ve != m_sinAutoSuspender) {
        m_sinAutoSuspender = ve;
        m_quieta = 0;
        const Result rc = appletSetAutoSleepDisabled(ve);
        DebugLog::log("[bloqueo] suspensión de la consola %s rc=0x%X", ve ? "apagada" : "de vuelta", rc);
    }
    if (bl != m_quietaBloq) { m_quietaBloq = bl; m_quieta = 0; } // al bloquear empieza a contar el tiempo de bloqueo
    const std::uint64_t ya = armGetSystemTick();
    if (!ve || !m_quieta || app().input().hasUserActivity() || app().input().anyHeld()) { m_quieta = ya; return; }
    static constexpr float kPlan[6] = {60, 180, 300, 600, 1800, 0}; // los de la consola; 0: nunca
    const float lim = bl ? kTiempoBloqueo[std::clamp(m_aj.tiempoBloqueo, 0, 6)].s : kPlan[std::clamp(m_cs.handheldSleep, 0, 5)];
    if (lim <= 0 || armTicksToNs(ya - m_quieta) < static_cast<std::uint64_t>(lim * 1e9)) return;
    m_quieta = ya;
    if (bl || !m_aj.bloqueo) { // sin pantalla de bloqueo, "Suspender sola" suspende como siempre
        DebugLog::log("[bloqueo] %.0f s sin tocarla: a suspender", lim);
        m_lanzador.enterSleep();
        return;
    }
    DebugLog::log("[bloqueo] %.0f s sin tocarla: a la pantalla de bloqueo", lim);
    m_ui.bloquear(true);
}

void NouaActivity::onUpdate(float dt) {
    m_cuadro0 = armGetSystemTick();
    m_subidas = 0;
    if (m_dormirEn > 0) { if (--m_dormirEn == 0) app().setSleeping(true); else app().requestRedraw(); }
    dt = std::min(dt, 1.f / 30.f);
    comun::timebudget::poll();
    medir(dt);
    if (!m_marcado && m_t > 3.f) { // arrancó bien: HOME no tiene que protegerse
        m_marcado = true;
        std::error_code ec;
        std::filesystem::remove(bib::kMenuArrancando, ec);
        bib::startLogEnd();
        if (const auto e = comun::ota::leer("sdmc:"); e.fase == "instalada" || e.fase == "deshecha") {
            m_ui.aviso(e.fase == "instalada" ? "nouaNX se actualizó a " + e.version : "La versión " + e.version + " no se pudo instalar. Sigue la anterior");
            m_otaLimpia = std::async(std::launch::async, [] { aparte(); comun::ota::confirmar("sdmc:"); });
        } else if (e.fase.empty()) { // un respaldo que se quedó a medio borrar estorbaría a la siguiente actualización
            m_otaLimpia = std::async(std::launch::async, [] { aparte(); comun::ota::borrar(std::string("sdmc:") + comun::ota::kCarpeta + "/respaldo"); });
        }
        if (bib::g_safeStart && (bib::g_minimo || !std::filesystem::exists(bib::kMenuSeguro, ec))) {
            if (!comun::recovery::enabled()) std::ofstream(bib::kMenuSeguro, std::ios::trunc) << (bib::g_minimo ? 2 : 1); // así siguen los demás arranques
            m_ui.aviso(bib::g_minimo ? "nouaNX arrancó en modo mínimo, sin imágenes ni ajustes, hasta reiniciar" : "nouaNX arrancó en modo seguro, sin internet, hasta reiniciar");
        }
    }
    bombear();
    if (m_dormida) return;
    tiempoDeBloqueo();
    const float antes = m_t;
    m_t += dt;
    auto cruza = [&](float s) { return antes < s && m_t >= s; };
    if (!m_audioOn && m_t > .3f) {
        m_audioOn = true;
        if (!bib::g_safeStart) m_audio.start(rutasSonido());
        m_audio.setSounds(m_aj.sonidos);
        m_audio.volumenMusica(m_aj.volMusica);
        if (!bib::g_safeStart && !bib::g_minimo) ponerMusica();
    }
    if (m_audioOn) {
        if (m_ui.ocupada()) m_audio.callarMusica(700); // se abre un juego: la música se apaga con la animación
        else if (app().renderEnabled()) m_audio.seguir(); // (no se abrió: sigue donde iba)
        m_audio.pausarMusica(!app().renderEnabled());
        m_audio.update();
        if (m_ui.panel() == "Música" && !m_ui.ocupada() && firmaMusica() != m_firmaMusica) abrirMusica(); // otra canción, o llegaron sus etiquetas
        if (m_ui.panel() == "Panel rápido" && !m_ui.ocupada()) { // pasó a otra canción: el panel la dice
            const std::string c = m_aj.musica && m_audio.hayMusica() ? m_audio.nombrePista() : std::string();
            if (c != m_cancionPanel) {
                const int i = m_ui.filaElegida();
                refrescaRapido();
                m_ui.abrirPanel("Panel rápido", panelRapido(), false);
                m_ui.elegirFila(i);
            }
        }
    }
    if (cruza(.4f)) { pedirUsuarios(); refrescaRapido(); }
    if (cruza(6.f)) pedirTiempos();
    // Una vez al día: en el primer desbloqueo de ese día (sin bloqueo: al abrirse o despertar). Si falla, hasta 3 intentos.
    if (!m_aj.bloqueo && cruza(1.f)) m_tocaDiaria = true;
    if (m_t > 9.f && !bib::g_safeStart && !bib::g_minimo && m_ota == Ota::Nada && m_dia > 0) {
        const bool nuevoDia = m_tocaDiaria && m_dia != m_aj.ultimaBusqueda;
        m_tocaDiaria = false;
        const bool reintento = !nuevoDia && m_aj.fallosBusqueda > 0 && m_aj.fallosBusqueda < 3 && m_t >= m_otaOtraVez;
        if (nuevoDia || reintento) {
            if (nuevoDia) { m_aj.ultimaBusqueda = m_dia; m_aj.fallosBusqueda = 0; }
            m_aj.guardar();
            m_otaOtraVez = m_t + 600; // mientras busca no se repite
            otaBuscar(true);
        }
    }
    otaPaso();
    ponerTema();
    if (m_ui.escribiendo()) app().requestRedraw(); // el cursor
    if (m_bt && m_ui.panel() == "Audífonos Bluetooth" && (bluetooth::HasPairedChanges() | bluetooth::HasConnectedChanges() | bluetooth::HasDiscoveredChanges())) ajAudifonos();
    if (m_bt && bluetooth::IsDiscovering() && m_ui.panel() != "Audífonos Bluetooth") bluetooth::StopDiscovery();
    if (m_ui.verOcultos && m_ui.enPagina() != 1) { m_ui.verOcultos = false; m_repasa = true; } // al salir de Homebrew se vuelven a ocultar
    pasoFotos();
    if (m_repasa && !m_ui.enOpciones()) { m_repasa = false; publicar(); }
    // Lo que llega de la SD rehace las tarjetas: espera a que acabe la animación (desbloquear, abrir, deslizar), hasta 3 s.
    m_calma = m_ui.quieta() ? 0 : m_calma + dt;
    const bool calma = m_calma == 0 || m_calma > 3.f;
    if (m_listasEn >= 0 && calma && (m_listasEn -= dt) < 0) { const bool t = m_listasOtra; m_listasOtra = false; pedirListas(t); }

    {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_estFresco) {
            m_estFresco = false;
            if (m_estNuevo.hora != m_est.hora || m_estNuevo.bateria != m_est.bateria || m_estNuevo.wifi != m_est.wifi || m_estNuevo.senal != m_est.senal
                || m_estNuevo.carga != m_est.carga || m_estNuevo.cargando != m_est.cargando || m_estNuevo.fecha != m_est.fecha) {
                m_est = m_estNuevo;
                app().requestRedraw();
            }
        }
    }
    if (listo(m_rapidoJob)) {
        const Rapido r = m_rapidoJob.get();
        if (m_toques == m_toquesJob) ponerRapido(r);
        app().requestRedraw();
    }
    if (calma && listo(m_listasJob)) {
        Listas l = m_listasJob.get();
        std::map<std::uint64_t, std::uint64_t> seg;
        for (const auto& g : m_juegos) seg[g.id] = g.playSeconds;
        for (Game& g : l.juegos) if (const auto s = seg.find(g.id); s != seg.end()) g.playSeconds = s->second;
        std::map<std::uint64_t, std::uint64_t> uso; // el sistema no dice cuándo se usó cada uno: se conserva lo que ya se sabía
        for (const auto* v : {&m_juegos, &m_apps}) for (const Game& g : *v) uso[g.id] = g.lastPlayed;
        for (auto* v : {&l.juegos, &l.apps})
            for (Game& g : *v) if (const auto u = uso.find(g.id); u != uso.end()) g.lastPlayed = std::max(g.lastPlayed, u->second);
        for (auto* v : {&l.juegos, &l.apps}) // un nombre cambiado se vuelve a poner en publicar()
            for (Game& g : *v) if (!g.original.empty()) { g.name = g.original; g.original.clear(); }
        m_juegos = std::move(l.juegos);
        m_apps = std::move(l.apps);
        if (l.hash) m_aj.huellaNro = l.hash;
        m_aj.listas = static_cast<long long>(std::time(nullptr));
        publicar();
        bib::saveLists(m_juegos, m_apps);
        m_aj.guardar();
        pedirTiempos();
    }
    if (calma && listo(m_tiemposJob)) {
        const auto t = m_tiemposJob.get();
        if (!t.empty()) {
            for (Game& g : m_juegos) if (const auto i = t.find(g.id); i != t.end()) g.playSeconds = i->second.seconds;
            publicar();
            bib::saveLists(m_juegos, m_apps);
        }
    }
    if (calma && listo(m_usuariosJob)) {
        for (Persona& p : m_personas) soltar(std::move(p.foto));
        m_personas.clear();
        for (UsuarioPx& u : m_usuariosJob.get()) {
            Persona p{u.u.uid, u.u.name, nullptr};
            auto t = std::make_unique<nxui::Texture>();
            nxui::GpuDevice::EssentialScope siempre;
            if (!u.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), u.px.data(), u.w, u.h)) p.foto = std::move(t);
            if (u.u.uid.uid[0] == m_uid.uid[0] && u.u.uid.uid[1] == m_uid.uid[1] && m_aj.usuario != u.u.name) { m_aj.usuario = u.u.name; m_aj.guardar(); }
            m_personas.push_back(std::move(p));
        }
        app().requestRedraw();
    }
    if (listo(m_borraJob)) {
        const std::uint32_t rc = m_borraJob.get();
        if (rc) m_ui.aviso(m_borraNombre + " no se pudo borrar");
        else {
            for (auto* v : {&m_juegos, &m_apps}) std::erase_if(*v, [this](const Game& g) { return g.id == m_borraId; });
            publicar();
            bib::saveLists(m_juegos, m_apps);
            m_ui.aviso(m_borraNombre + " se borró");
        }
    }
    if (listo(m_el.trabajo)) {
        m_el.v = m_el.trabajo.get();
        m_el.lista = true;
        if (m_el.pide && m_ui.enOpciones()) // ya habían pulsado una flecha
            if (const Elem* e = m_ui.actual(); e && e->id == m_el.id) apariencia(*e, m_el.cual, m_el.pide);
        m_el.pide = 0;
        app().requestRedraw();
    }
    if (m_el.sucia && (m_el.espera -= dt) <= 0) aplicarEleccion();
    if (listo(m_guarda)) {
        const bool ok = m_guarda.get();
        if (!ok) m_ui.aviso("No se pudo guardar esa imagen");
        const bool sigue = m_el.id == m_guardaId && m_el.cual == m_guardaCual && m_el.sucia; // ya va por otra
        if (!sigue) {
            olvidar(m_guardaId, que(m_guardaCual));
        }
    }
    if (!m_ui.enOpciones() && m_el.id && !m_guarda.valid() && !m_el.sucia && !m_el.trabajo.valid()) {
        const Imagen& im = m_arte[m_el.id].i[que(m_el.cual)];
        if (!im.pedida) { soltar(std::move(m_el.vista)); m_el = {}; } // ya está la definitiva
    }
    recibir();
    if (cruza(std::floor(m_t))) limpiar();
    entradas(dt);
    oirVolumen(dt);
    m_ui.paso(dt);
    if (m_ui.animando()) app().requestRedraw();
}

void NouaActivity::dibujar(nxui::Renderer& r) {
    const std::uint64_t d0 = armGetSystemTick();
    m_lienzo->en(r);
    m_ui.dibujar(*m_lienzo);
    m_lienzo->cuidar();
    if (!m_primerCuadro) { m_primerCuadro = true; marca("primer cuadro"); }
    const std::uint64_t d1 = armGetSystemTick();
    if (m_cuadro0 && d0 >= m_cuadro0) lento(armTicksToNs(d0 - m_cuadro0) / 1e6f, armTicksToNs(d1 - d0) / 1e6f);
    m_cuadro0 = 0;
}
// ---------------------------------------------------------------- arranque rápido

void NouaActivity::marca(const char* que) {
    char b[64];
    std::snprintf(b, sizeof b, " %s=%.0f", que, noua::arranque::ms());
    m_medidas += b;
}

bool NouaActivity::sinPendientes() {
    std::lock_guard<std::mutex> lk(m_mu);
    return m_pedidos.empty() && m_llegadas.empty();
}

// Hasta que las imágenes llegaron y nada se mueve; entonces se anota el arranque (los últimos 80).
void NouaActivity::medir(float) {
    if (m_medido || !m_primerCuadro) return;
    if (m_imagenesEn < 0 && sinPendientes()) { m_imagenesEn = noua::arranque::ms(); marca("imagenes"); }
    if (m_imagenesEn >= 0 && m_quietaEn < 0 && m_ui.quieta()) { m_quietaEn = noua::arranque::ms(); marca("quieta"); }
    if (m_quietaEn < 0 && m_t < 15) return;
    m_medido = true;
    if (bib::g_minimo) return;
    std::remove("sdmc:/config/noua-nx/inicio.foto"); // la imagen del inicio de la 1.8.38 ya no se usa
    const std::string r = std::string(noua::carpetas::kRegistro) + "/arranque.txt";
    std::string todo;
    if (FILE* f = std::fopen(r.c_str(), "rb")) {
        char b[4096];
        for (std::size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) todo.append(b, n);
        std::fclose(f);
    }
    std::size_t lineas = 0;
    for (std::size_t i = todo.size(); i-- > 0;)
        if (todo[i] == '\n' && ++lineas > 80) { todo.erase(0, i + 1); break; }
    const std::time_t ahora = std::time(nullptr);
    char fecha[32] = "";
    if (const std::tm* t = std::localtime(&ahora)) std::strftime(fecha, sizeof fecha, "%Y-%m-%d %H:%M", t);
    char cab[160];
    std::snprintf(cab, sizeof cab, "%s %s %s (en ms desde que arrancó el proceso, %.2f s tras encender):", fecha, comun::kVersion,
                  m_arranque ? "al encender" : m_despierta ? "al despertar" : "de vuelta", static_cast<double>(armTicksToNs(noua::arranque::g_t0)) / 1e9);
    todo += cab + m_medidas + "\n";
    bib::writeLater(r, todo);
}

// Un cuadro que tardó más de 25 ms en el hilo de la pantalla se anota con lo que pasaba (sdmc:/noua_nx/registro/lentos.txt),
// para encontrar los tirones que no se ven en el simulador.
void NouaActivity::lento(float msUpd, float msDib) {
    if (msUpd + msDib < 25 || m_t < 1) return;
    char b[200];
    const bool hb = abierto() && !m_aj.hbRuta.empty(); // un homebrew con toda la memoria, en pausa
    std::snprintf(b, sizeof b, "%s t=%.1f: %.0f ms (actualizar %.0f, dibujar %.0f) panel=\"%s\" bloqueada=%d quieta=%d subidas=%d abierto=%s\n",
                  comun::kVersion, m_t, msUpd + msDib, msUpd, msDib, m_ui.panelAbierto().c_str(), m_ui.bloqueada() ? 1 : 0, m_ui.quieta() ? 1 : 0, m_subidas,
                  abierto() ? (hb ? "homebrew" : "juego") : "nada");
    // Un homebrew en pausa que no se detiene sigue usando el procesador y traba el menú: se avisa una vez cómo cerrarlo.
    if (abierto() && !m_avisoLento) {
        if (m_t - m_lentoDesde > 4) { m_lentoDesde = m_t; m_lentoN = 0; }
        if (++m_lentoN >= 45) {
            m_avisoLento = true;
            m_ui.aviso(nombreAbierto() + " sigue trabajando en segundo plano y hace lento el menú. Ciérralo con X");
        }
    }
    m_lentos.emplace_back(b);
    if (m_lentos.size() > 300) m_lentos.erase(m_lentos.begin(), m_lentos.begin() + 100);
    if (m_t < m_lentosEn) return;
    m_lentosEn = m_t + 3; // se escribe aparte, a lo más cada 3 s
    std::string todo;
    for (const auto& l : m_lentos) todo += l;
    bib::writeLater(std::string(noua::carpetas::kRegistro) + "/lentos.txt", todo);
}

} // namespace noua
