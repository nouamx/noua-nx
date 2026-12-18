#include "AppletLauncher.hpp"
#include "DebugLog.hpp"
#include "ordenes.hpp"
#include <comun/smi_protocol.hpp>
#include <switch.h>
#include <sys/stat.h>
#include <strings.h>
#include "HomebrewStore.hpp"
#include <comun/hekate_rtc.hpp>
#include <algorithm>
#include <filesystem>
#include <cstring>
#include <cerrno>
#include <vector>
#include <iterator>
#include <fstream>
#include <cstdio>

bool AppletLauncher::launchNro(const std::string& path, uint64_t hostTitleId, AccountUid uid, bool applicationOnly) {
    return launchNro(path, hostTitleId, uid, applicationOnly ? NroMode::Application : NroMode::Default);
}

void AppletLauncher::init(Callbacks cbs) {
    m_cb = std::move(cbs);
}

bool AppletLauncher::isAppRunning() const  { return m_appRunning; }
bool AppletLauncher::appHasForeground() const { return m_appHasForeground; }
bool AppletLauncher::isAppSuspended(uint64_t titleId) const {
    return m_suspendedTitleId != 0 && m_suspendedTitleId == titleId;
}
uint64_t AppletLauncher::suspendedTitleId() const { return m_suspendedTitleId; }

void AppletLauncher::setAppRunning(bool v)          { m_appRunning = v; }
void AppletLauncher::setAppHasForeground(bool v)    { m_appHasForeground = v; }
void AppletLauncher::setSuspendedTitleId(uint64_t v){ m_suspendedTitleId = v; }

void AppletLauncher::setStartupStatus(uint64_t suspendedTitleId, bool appRunning) {
    m_suspendedTitleId = suspendedTitleId;
    m_appRunning       = appRunning;
    m_appHasForeground = false;
    if (!appRunning && !suspendedTitleId) restoreHbmenu(); // nothing open: no homebrew session to keep
    DebugLog::log("[launcher] startup status: suspended=0x%016lX running=%d",
                  suspendedTitleId, appRunning);
}

bool AppletLauncher::preparePowerAction() {
    if (!m_cb.beforePowerAction)
        return true;
    if (m_cb.beforePowerAction())
        return true;
    DebugLog::log("[launcher] power action cancelled: SD commit failed");
    return false;
}

void AppletLauncher::launchAlbum() {
    DebugLog::log("[launcher] requesting Album launch via daemon");
    Result rc = ordenes::sendSimple(comun::smi::SystemMessage::LaunchAlbum);
    DebugLog::log("[launcher] Album rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::launchMiiEditor() {
    DebugLog::log("[launcher] requesting Mii Editor launch via daemon");
    Result rc = ordenes::sendSimple(comun::smi::SystemMessage::LaunchMiiEditor);
    DebugLog::log("[launcher] Mii Editor rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::launchControllerPairing() {
    DebugLog::log("[launcher] requesting Controller pairing via daemon");
    Result rc = ordenes::sendSimple(comun::smi::SystemMessage::LaunchControllers);
    DebugLog::log("[launcher] Controller pairing rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::launchControllerRemapping() {
    DebugLog::log("[launcher] requesting controller remapping via daemon");
    Result rc = ordenes::sendSimple(
        comun::smi::SystemMessage::LaunchControllerRemapping);
    DebugLog::log("[launcher] controller remapping rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::launchNetConnect() {
    DebugLog::log("[launcher] requesting NetConnect launch via daemon");
    Result rc = ordenes::sendSimple(comun::smi::SystemMessage::LaunchNetConnect);
    DebugLog::log("[launcher] NetConnect rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::launchUserPage(AccountUid uid) {
    DebugLog::log("[launcher] requesting User Page launch via daemon");
    Result rc = ordenes::launchUserPage(uid);
    DebugLog::log("[launcher] User Page rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::launchUserCreator() {
    DebugLog::log("[launcher] requesting system user creator via daemon");
    Result rc = ordenes::sendSimple(
        comun::smi::SystemMessage::LaunchUserCreator);
    DebugLog::log("[launcher] user creator rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
}

void AppletLauncher::enterSleep() {
    if (!preparePowerAction()) return;
    DebugLog::log("[launcher] requesting sleep");
    ordenes::enterSleep();
}

void AppletLauncher::shutdown() {
    if (!preparePowerAction()) return;
    DebugLog::log("[launcher] requesting shutdown");
    ordenes::shutdown();
}

void AppletLauncher::reboot() {
    if (!preparePowerAction()) return;
    DebugLog::log("[launcher] requesting reboot");
    ordenes::reboot();
}

void AppletLauncher::installUpdate() {
    if (!preparePowerAction()) return;
    const Result rc = ordenes::sendSimple(comun::smi::SystemMessage::InstallUpdate);
    DebugLog::log("[launcher] install update rc=0x%X", rc);
    if (R_SUCCEEDED(rc) && m_cb.requestExit) m_cb.requestExit();
}

bool AppletLauncher::requestLaunch(uint64_t titleId, AccountUid uid) {
    DebugLog::log("[launcher] tid=%016lX", titleId);
    const Result rc = ordenes::launchApplication(titleId, uid);
    if (R_FAILED(rc))
        DebugLog::log("[launcher] FAIL: 0x%X", rc);
    else
        DebugLog::log("[launcher] command sent; the daemon starts it after the menu closes");
    return R_SUCCEEDED(rc);
}

void AppletLauncher::closeForLaunch() {
    if (m_cb.requestExit) m_cb.requestExit();
}

bool AppletLauncher::resumeApplication() {
    if (m_suspendedTitleId == 0) {
        DebugLog::log("[launcher] no app suspended!");
        return false;
    }
    comun::FileLog::log("[launcher] resume: sending command");
    const Result rc = ordenes::resumeApplication();
    comun::FileLog::log("[launcher] resume: command returned 0x%X", rc);
    if (R_FAILED(rc) || !m_cb.requestExit) return false;
    m_cb.requestExit();
    return true;
}

void AppletLauncher::terminateApplication() {
    if (m_suspendedTitleId == 0) {
        DebugLog::log("[launcher] no app suspended, nothing to terminate");
        return;
    }
    DebugLog::log("[launcher] requesting terminate 0x%016lX", (uint64_t)m_suspendedTitleId);
    const Result rc = ordenes::terminateApplication();
    if (R_FAILED(rc))
        DebugLog::log("[launcher] terminate command FAIL: 0x%X", rc);
}

void AppletLauncher::checkRunningApplication() {
}

// ponytail: the daemon has no eShop/News/Web/Friends messages yet; homebrew build only.
namespace {
constexpr const char* kHbmenu = "sdmc:/hbmenu.nro";
constexpr const char* kHbmenuOriginal = "sdmc:/hbmenu.nro.noua-original";
constexpr const char* kLoaderNext = "sdmc:/config/noua-nx/hbl_next.txt";

bool nroNamed(const char* path, const char* name) {
    HomebrewApp app;
    return readHomebrew(path, app) && strcasecmp(app.name.c_str(), name) == 0;
}

bool writeLine(const char* path, const std::string& line) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream file(path, std::ios::trunc);
    file << line << '\n';
    file.close();
    return file.good();
}
} // namespace

// Atmosphere's homebrew loader (over the Album applet) always starts
// sdmc:/hbmenu.nro, also after every app exits. noua-nx puts its own tiny
// Loader there, which hands over to the requested .nro or to Sphaira.
// The Loader is compiled into the menu (CI generates loader_nro.inc from the
// built noua-nx-cargador.nro), so it can't go missing; the copies in
// switch/noua-nx/bin/ are only a fallback for builds without it.
#include "generado/cargador.inc" // const unsigned char kLoaderNroData[]

namespace {
std::string g_loaderError;

std::vector<std::uint8_t> loaderBytes() {
    return std::vector<std::uint8_t>(std::begin(kLoaderNroData), std::end(kLoaderNroData));
}

bool matchesLoader(const char* path, const std::vector<std::uint8_t>& loader) {
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) != loader.size() || ec) return false;
    std::ifstream in(path, std::ios::binary);
    char chunk[4096];
    for (size_t offset = 0; offset < loader.size();) {
        const auto length = std::min(sizeof(chunk), loader.size() - offset);
        if (!in.read(chunk, length) || std::memcmp(chunk, loader.data() + offset, length)) return false;
        offset += length;
    }
    return true;
}
} // namespace

const std::string& AppletLauncher::loaderError() { return g_loaderError; }

bool AppletLauncher::installLoader() {
    g_loaderError.clear();
    const std::vector<std::uint8_t> loader = loaderBytes();
    if (loader.empty()) {
        g_loaderError = "Falta el cargador.";
        return false;
    }
    std::error_code ec;
    if (std::filesystem::exists(kHbmenu, ec)) {
        if (matchesLoader(kHbmenu, loader)) return true; // already installed
        if (!nroNamed(kHbmenu, "noua-nx-cargador")) {
            // Keep the user's own hbmenu (newest one wins) for the Loader's fallback.
            std::filesystem::remove(kHbmenuOriginal, ec);
            ec.clear();
            std::filesystem::rename(kHbmenu, kHbmenuOriginal, ec);
            if (ec) DebugLog::log("[launcher] keeping hbmenu.nro failed ec=%d", ec.value());
        }
    }
    // Write through a temporary file so a cut-off write never leaves a broken hbmenu.
    const std::string tmp = std::string(kHbmenu) + ".noua-tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) {
        g_loaderError = "Couldn't create sdmc:/hbmenu.nro (" + std::string(std::strerror(errno)) + ").";
        return false;
    }
    const bool written = std::fwrite(loader.data(), 1, loader.size(), f) == loader.size();
    std::fclose(f);
    ec.clear();
    if (written) {
        std::filesystem::remove(kHbmenu, ec);
        ec.clear();
        std::filesystem::rename(tmp, kHbmenu, ec);
    }
    if (!written || ec || !matchesLoader(kHbmenu, loader)) {
        g_loaderError = "Couldn't write sdmc:/hbmenu.nro (" +
            (ec ? ec.message() : std::string(written ? "verify failed" : std::strerror(errno))) + ").";
        std::filesystem::remove(tmp, ec);
        return false;
    }
    DebugLog::log("[launcher] noua-nx Loader installed as hbmenu.nro (%zu bytes)", loader.size());
    return true;
}

void AppletLauncher::restoreHbmenu() {
    std::error_code ec;
    if (!std::filesystem::exists(kHbmenuOriginal, ec) || !nroNamed(kHbmenu, "noua-nx-cargador")) return;
    std::filesystem::remove(kHbmenu, ec);
    ec.clear();
    std::filesystem::rename(kHbmenuOriginal, kHbmenu, ec);
    DebugLog::log("[launcher] the user's hbmenu.nro is back (ec=%d)", ec.value());
}

namespace {
constexpr const char* kHblAppletDir = "sdmc:/switch/noua-nx/bin/hbl-applet";
constexpr const char* kHblDir = "sdmc:/switch/noua-nx/bin/hbl";
constexpr const char* kHblNsp = "sdmc:/atmosphere/hbl.nsp";
}

// ECS supplies raw code, so match both the process type and the physical
// memory pool to the game or Album that will host hbloader.
static bool configureHblHost(std::vector<char>& npdm, bool applet) {
    auto read = [&](size_t off) {
        u32 value;
        std::memcpy(&value, npdm.data() + off, sizeof(value));
        return value;
    };
    if (npdm.size() < 0x80 || read(0) != 0x4154454D) return false;
    const size_t aci = read(0x70), acid = read(0x78);
    if (aci + 0x38 > npdm.size() || acid + 0x238 > npdm.size() ||
        read(aci) != 0x30494341 || read(acid + 0x200) != 0x44494341) return false;
    auto setType = [&](size_t base, size_t descriptor) {
        size_t start = base + read(descriptor), bytes = read(descriptor + 4);
        if (start > npdm.size() || bytes > npdm.size() - start || bytes % 4) return false;
        for (size_t off = start; off < start + bytes; off += 4) {
            if ((read(off) & 0x3FFF) != 0x1FFF) continue;
            const u32 cap = ((applet ? 2u : 1u) << 14) | 0x1FFF;
            std::memcpy(npdm.data() + off, &cap, sizeof(cap));
            return true;
        }
        return false;
    };
    if (!setType(aci, aci + 0x30) || !setType(acid, acid + 0x230)) return false;
    const u32 flags = (read(acid + 0x20C) & ~0x3Cu) | (applet ? 4u : 0u);
    std::memcpy(npdm.data() + acid + 0x20C, &flags, sizeof(flags));
    return true;
}

bool AppletLauncher::prepareHbl() {
    std::error_code ec;
    const std::string mainPath = std::string(kHblDir) + "/main";
    const std::string npdmPath = std::string(kHblDir) + "/main.npdm";
    const std::string stampPath = std::string(kHblDir) + "/source-size";
    if (!std::filesystem::exists(kHblNsp, ec)) return false;
    // "-app": stamp of npdms patched to application type (older ones get redone).
    const std::string size = std::to_string(std::filesystem::file_size(kHblNsp, ec)) + "-app-pool-v2-and-applet";
    {
        std::ifstream stamp(stampPath);
        std::string seen;
        if (std::getline(stamp, seen) && seen == size
            && std::filesystem::exists(mainPath, ec) && std::filesystem::exists(npdmPath, ec)
            && std::filesystem::exists(std::string(kHblAppletDir) + "/main", ec)
            && std::filesystem::exists(std::string(kHblAppletDir) + "/main.npdm", ec))
            return true;
    }
    // PFS0: header, file entries {u64 offset, u64 size, u32 name, u32 pad},
    // string table, then the file data.
    std::ifstream in(kHblNsp, std::ios::binary);
    std::vector<char> nsp{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    struct Header { u32 magic, count, strings, reserved; };
    struct Entry { u64 offset, size; u32 name, reserved; };
    if (nsp.size() < sizeof(Header)) return false;
    Header h;
    std::memcpy(&h, nsp.data(), sizeof(h));
    const std::size_t entriesEnd = sizeof(Header) + std::size_t(h.count) * sizeof(Entry);
    if (h.magic != 0x30534650 /* PFS0 */ || h.count > 16 || entriesEnd + h.strings > nsp.size()) return false;
    const std::size_t dataStart = entriesEnd + h.strings;
    std::filesystem::create_directories(kHblDir, ec);
    std::filesystem::create_directories(kHblAppletDir, ec);
    bool gotMain = false, gotNpdm = false;
    for (u32 i = 0; i < h.count; ++i) {
        Entry e;
        std::memcpy(&e, nsp.data() + sizeof(Header) + i * sizeof(Entry), sizeof(e));
        if (e.name >= h.strings || dataStart + e.offset + e.size > nsp.size()) return false;
        const char* name = nsp.data() + entriesEnd + e.name;
        const char* stringsEnd = nsp.data() + entriesEnd + h.strings;
        const std::string n(name, std::find(name, stringsEnd, '\0'));
        if (n != "main" && n != "main.npdm") continue;
        std::vector<char> data(nsp.begin() + dataStart + e.offset,
                               nsp.begin() + dataStart + e.offset + e.size);
        if (n == "main.npdm" && !configureHblHost(data, true)) return false;
        std::ofstream appletFile(std::string(kHblAppletDir) + "/" + n, std::ios::binary | std::ios::trunc);
        appletFile.write(data.data(), static_cast<std::streamsize>(data.size()));
        appletFile.close();
        if (!appletFile) return false;
        if (n == "main.npdm" && !configureHblHost(data, false)) return false;
        std::ofstream appFile(std::string(kHblDir) + "/" + n, std::ios::binary | std::ios::trunc);
        appFile.write(data.data(), static_cast<std::streamsize>(data.size()));
        appFile.close();
        if (!appFile) return false;
        (n == "main" ? gotMain : gotNpdm) = true;
    }
    if (gotMain && gotNpdm) std::ofstream(stampPath) << size;
    DebugLog::log("[launcher] hbl unpacked main=%d npdm=%d", gotMain, gotNpdm);
    return gotMain && gotNpdm;
}

// Prefer application mode unless the caller or settings select an applet.
static bool startHomebrew(uint64_t hostTitleId, AccountUid uid,
                          const AppletLauncher::Callbacks& cb, AppletLauncher::NroMode mode) {
    const bool applicationOnly = mode == AppletLauncher::NroMode::Application;
    std::error_code ec;
    // A fresh session: the Loader ends the process when it's started again in the
    // one it recorded here (the homebrew was closed). See projects/loader.
    std::filesystem::remove("sdmc:/config/noua-nx/hbl_chained.txt", ec);
    // Tells the daemon whether an applet fallback is allowed.
    constexpr const char* kApplicationOnly = "sdmc:/config/noua-nx/homebrew_application_only";
    if (applicationOnly) {
        if (FILE* f = std::fopen(kApplicationOnly, "w")) std::fclose(f);
    } else {
        std::filesystem::remove(kApplicationOnly, ec);
    }
    // Settings > noua-nx "Sphaira as an application" off. No game to borrow
    // (hostTitleId 0): the daemon finds one itself.
    const bool appletOnly = mode == AppletLauncher::NroMode::Applet || (!applicationOnly
        && std::filesystem::exists("sdmc:/switch/noua-nx/homebrew_applet_mode", ec));
    if (!appletOnly && std::filesystem::exists(std::string(kHblDir) + "/main", ec)) {
        const Result rc = ordenes::launchHomebrewApp(uid, hostTitleId);
        DebugLog::log("[launcher] homebrew as application via %016lX rc=0x%X", hostTitleId, rc);
        if (R_SUCCEEDED(rc)) {
            if (cb.requestExit) cb.requestExit();
            return true;
        }
    }
    if (applicationOnly) {
        std::filesystem::remove(kApplicationOnly, ec);
        DebugLog::log("[launcher] application mode unavailable (host=%016lX); not using the Album",
                      static_cast<unsigned long>(hostTitleId));
        return false;
    }
    const Result rc = ordenes::sendSimple(comun::smi::SystemMessage::LaunchHomebrewApplet);
    if (R_FAILED(rc)) return false;
    if (cb.requestExit) cb.requestExit();
    return true;
}

bool AppletLauncher::launchSphaira(uint64_t hostTitleId, AccountUid uid) {
    return launchNro("sphaira", hostTitleId, uid);
}

bool AppletLauncher::launchNro(const std::string& path, uint64_t hostTitleId, AccountUid uid,
                               NroMode mode) {
    if (!prepareHbl()) {
        g_loaderError = "Couldn't prepare Atmosphère's homebrew loader.";
        return false;
    }
    if (!installLoader()) return false;
    if (writeLine(kLoaderNext, path) && startHomebrew(hostTitleId, uid, m_cb, mode))
        return true;
    std::remove(kLoaderNext);
    restoreHbmenu();
    return false;
}

Result AppletLauncher::createMii() { launchMiiEditor(); return 0; }
// The daemon runs the friends applet (MyPage) on the requested screen.
Result AppletLauncher::openFriendScreen(FriendScreen screen, AccountUid uid) {
    const uint32_t type = screen == FriendScreen::AddFriend
        ? FriendsLaArgType_ShowMethodsOfSendingFriendRequest
        : FriendsLaArgType_ShowReceivedFriendRequestList;
    Result rc = ordenes::launchFriendsScreen(uid, type);
    DebugLog::log("[launcher] friends screen rc=0x%X", rc);
    if (R_SUCCEEDED(rc)) {
        if (m_cb.playSfxModalHide) m_cb.playSfxModalHide();
        if (m_cb.requestExit)      m_cb.requestExit();
    }
    return rc;
}
// noua-nx: restarting into hekate. Atmosphère boots a payload it's handed
// (bpc:ams) instead of the system on the next restart: hekate's own copy in
// bootloader/, else Atmosphère's reboot payload (usually hekate too).
std::string AppletLauncher::hekatePayload() {
    for (const char* path : {"sdmc:/bootloader/update.bin", "sdmc:/atmosphere/reboot_payload.bin"}) {
        struct stat st{};
        if (stat(path, &st) == 0 && st.st_size > 0 && st.st_size <= 0x24000) return path;
    }
    return {};
}

bool AppletLauncher::rebootToHekate() {
    // Newer models (no payload reboots): hekate's menu is asked for through
    // the power chip's clock, then the console restarts as usual (the modchip
    // starts hekate). This is how Ultrahand does it too.
    if (!canRebootToPayload()) {
        const bool asked = comun::hekate_rtc::requestMenuOnNextBoot();
        DebugLog::log("[launcher] hekate via the RTC: %s", asked ? "asked" : "FAILED");
        if (!asked) return false;
        if (!preparePowerAction()) return false;
        return R_SUCCEEDED(ordenes::reboot());
    }
    static constexpr size_t kPayloadMax = 0x24000; // what fits in IRAM
    alignas(0x1000) static u8 payload[kPayloadMax];
    const std::string path = hekatePayload();
    if (path.empty()) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::memset(payload, 0, sizeof(payload));
    const size_t got = std::fread(payload, 1, sizeof(payload), f);
    std::fclose(f);
    if (got == 0) return false;
    // hekate's boot storage (0x94 boot_cfg, 0x95 autoboot): Force AutoBoot with
    // entry 0 opens its menu instead of the ini's autoboot straight back into
    // Atmosphère. Only when that storage is empty, as a hekate binary ships it
    // (anything there is some other payload's code).
    if (got > 0x98 && !payload[0x94] && !payload[0x95] && !payload[0x96] && !payload[0x97]) {
        payload[0x94] = 0x01;
        payload[0x95] = 0x00;
    }
    // Atmosphère's own port (not in libnx): command 65001 takes the payload.
    Handle port = 0;
    Result rc = svcConnectToNamedPort(&port, "bpc:ams");
    if (R_SUCCEEDED(rc)) {
        Service bpcAms;
        serviceCreate(&bpcAms, port);
        rc = serviceDispatch(&bpcAms, 65001,
            .buffer_attrs = { SfBufferAttr_In | SfBufferAttr_HipcMapAlias },
            .buffers = { { payload, sizeof(payload) } },
        );
        serviceClose(&bpcAms);
    }
    DebugLog::log("[launcher] hekate payload %s (%u bytes) rc=0x%X", path.c_str(), (unsigned)got, rc);
    if (R_FAILED(rc)) return false;
    // The payload is only used for reboots Atmosphère sees from am, fatal or
    // hbl: the daemon (the system applet) asks am; the .nro build is hbl itself.
    if (!preparePowerAction()) return false;
    rc = ordenes::rebootToPayload();
    DebugLog::log("[launcher] reboot to payload rc=0x%X", rc);
    return R_SUCCEEDED(rc);
}

bool AppletLauncher::canRebootToPayload() {
    SetSysProductModel model = SetSysProductModel_Invalid;
    if (R_SUCCEEDED(setsysInitialize())) {
        setsysGetProductModel(&model);
        setsysExit();
    }
    return model == SetSysProductModel_Nx || model == SetSysProductModel_Invalid; // unknown: try
}
