#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bib {

// Escribe en la tarjeta SD desde otro hilo: la pantalla nunca la espera.
void writeLater(const std::string& path, std::string data);
void flushWrites(); // todo escrito (antes de cerrar)

// HOME started noua-nx this many times without it running a moment (see menu/src/main.cpp).
inline constexpr const char* kMenuArrancando = "sdmc:/config/noua-nx/menu_starting";
// After a start that crashed, a safe one: no music, nothing online, plain glass, English, no
// .nro scan, so what breaks on some consoles can't stop HOME. The file keeps the rest of this
// boot's starts safe too (one crash each time back from a game would be worse).
inline constexpr const char* kMenuSeguro = "sdmc:/config/noua-nx/menu_safe";
inline std::atomic<bool> g_cutDownloads{false}; // noua nx se cierra: se cortan las descargas
inline bool g_safeStart = false;
inline bool g_minimo = false; // ni el arranque seguro pudo: solo la lista y los menús
// config/noua-nx/start.log: how far a start got, written at once (a crash loses what
// perf.log still has in memory). Only at a console start and after a crash.
void startLogBegin(bool fresh, const std::string& line);
void startStep(const std::string& what);
void startLogEnd();

// Where noua-nx's own files are (fonts/, icons/, certs/, gametdb.tsv): its
// romfs as an .nro; noua-nx's install as HOME's frontend.
inline constexpr const char* kAssets = "sdmc:/switch/noua-nx/";

// An account's id (AccountUid), without <switch.h> here.
struct AccountUidLike {
    std::uint64_t uid[2] = {0, 0};
};

// One installed game, or a homebrew app: an NRO forwarder (an installed title,
// ID 05...) or a .nro on the SD card (`path`; its `id` is made from the path).
struct Game {
    std::uint64_t id = 0;
    std::string name, version, author;
    std::string original;          // renamed (+ > Rename): its real name, which finds its pictures
    std::string searchAs;          // (forLookup) the name it was renamed to: SteamGridDB is asked with it first
    std::string path;              // a .nro (else it's an installed title)
    std::string action;            // a Nintendo page entry: "eshop", "album", ... (see openSystem)
    bool homebrew = false;
    bool fullCard = false;         // a homebrew app drawn as a game's card (+ > Show as a full card)
    std::uint64_t lastPlayed = 0;  // seconds since 1970 (0: never)
    std::uint64_t playSeconds = 0;
    std::uint32_t launches = 0;
    std::uint32_t flags = 0;       // ns's view flags (game card, can launch, ...); 0 = not known
    int order = 0;                 // the system's order (most recent first)
};

// Pictures are found by a game's real name (GameTDB, the eShop); SteamGridDB is
// asked first with the one the user gave it (searchAs), then with the real one.
inline Game forLookup(Game g) {
    if (!g.original.empty()) { g.searchAs = g.name; g.name = g.original; }
    return g;
}

// Installed games in the system's order, names and versions from HOME's cache
// (sdmc:/config/noua-nx/control_cache) or the system, with play time from pdm.
std::vector<Game> listGames();
// When each was last used, games and homebrew alike (the daemon's log): the Games page sorts them together.
void loadLastPlayed(std::vector<Game>& games, std::vector<Game>& apps);
// The .nro apps in sdmc:/switch (and one folder below), Sphaira, Discord
// (SwitchCord) and the Homebrew Manager first.
void loadHomebrewPlaytime(std::vector<Game>& apps);
// What HOME's daemon counted for software (by title id): seconds, launches and last played, for
// the ones the console's own log leaves out (NRO forwarders).
struct LoggedPlay {
    std::uint64_t seconds = 0, last = 0;
    std::uint32_t launches = 0;
};
std::map<std::uint64_t, LoggedPlay> loggedTitlePlay();
std::vector<Game> listHomebrew();
std::vector<std::uint8_t> gameIcon(const Game& game); // JPEG
// Quick checks (no names or icons read): the .nro files' paths, and how many
// titles are installed. Different from the last full read: something new.
std::uint64_t homebrewHash();

// The network, for the worker threads. Each keeps its connections open between
// pictures; threadDone() lets them go when a worker ends.
bool startNetwork();
void stopNetwork();
void threadDone();

// The lists as they were last time (sdmc:/config/noua-nx/lists.json): HOME
// shows them at once and reads the real ones on a thread.
bool loadLists(std::vector<Game>& games, std::vector<Game>& homebrew);
void saveLists(const std::vector<Game>& games, const std::vector<Game>& homebrew);

std::string idText(std::uint64_t id); // 16 hex digits
// A .nro's card id: 0xFF.. and its path's hash (as listHomebrew makes them).
inline std::uint64_t nroId(const std::string& path) {
    return 0xFF00000000000000ULL | (std::hash<std::string>{}(path) & 0x00FFFFFFFFFFFFFFULL);
}

// Saves `url` to `path` (made through a .part file); false if it didn't arrive.
bool download(const std::string& url, const std::string& path);

// Pictures, from the SD card cache (sdmc:/config/noua-nx/imagenes) or downloaded:
// the card's box art (SteamGridDB 600x900 with a key, else GameTDB's box cover
// matched by name, else the eShop banner from nlib.cc) and the background
// (SteamGridDB hero or the banner).
enum class ArtKind { Grid, Box, Banner, Icon, Title }; // Icon: a homebrew app's own icon; Title: see titleArt
std::vector<std::uint8_t> cardArt(const Game& game, const std::string& key, bool boxArt, ArtKind& kind);
// The background: SteamGridDB hero, the eShop banner, the box cover, the icon.
std::vector<std::uint8_t> backgroundArt(const Game& game, const std::string& key, ArtKind& kind);
// stb_image's decode (RGBA), refusing pictures too big to hold (over 4096 on a side or 9 MP)
// and letting only two big ones (2 MP and up) decode at once: crashes came from many at once.
// yours: a picture of the user's own, not art: much bigger ones are let through.
unsigned char* decodePicture(const unsigned char* data, int size, int& w, int& h, bool yours = false);
// The HTTP status SteamGridDB answers this key with (200: it works; 401: refused; 0: no answer).
long steamGridDbCheck(const std::string& key);
// The console's clock: automatic (from the internet), or set by hand (HOME only).
bool autoClock();
// The play time and launches of every game: this profile's, or with `everyone` the whole console's (its
// only profile may not be the one it was first played with). Counted from pdm's play-event log, plus what
// that log no longer has (the console's own total for each of `games`, asked rarely: it is slow), less the
// time asleep. Slow: off the screen's thread. false: nothing could be read, or `stop` was set.
struct PlayTotal {
    std::uint64_t seconds = 0;
    std::uint32_t launches = 0;
};
bool playTotals(AccountUidLike user, bool everyone, const std::vector<std::uint64_t>& games, std::map<std::uint64_t, PlayTotal>& out,
                const std::atomic<bool>* stop = nullptr);
bool onlyProfile();
void forgetArt(std::uint64_t id); // the next ask downloads them again
// Covers and backgrounds as they're shown (opened and shrunk), kept compressed in cards/shown/:
// read as they are next time. Opening and shrinking a cover took 0.1 to 1 s at every
// start of HOME (and HOME starts again after every game).
std::string shownPath(std::uint64_t id, const std::string& what);
// A game's cover as a very small picture (a few KB): read for every card at
// once when HOME starts, so no card shows its name instead of its cover.
inline std::string thumbPath(std::uint64_t id) { return shownPath(id, "t"); }
bool readShown(const std::string& path, std::vector<std::uint8_t>& rgba, int& w, int& h, ArtKind& kind);
void writeShown(const std::string& path, const std::vector<std::uint8_t>& rgba, int w, int h, ArtKind kind);
void forgetShown(std::uint64_t id); // its picture changed (chosen, downloaded again, a full card)
// What's installed of a game (its update's version, else its own), and what was seen
// last (config/noua-nx/versions.txt): a change reads its name and version again.
std::uint32_t installedVersion(std::uint64_t id);
std::map<std::uint64_t, std::uint32_t> readVersions();
void writeVersions(const std::map<std::uint64_t, std::uint32_t>& versions);
// + > Title picture: SteamGridDB's icons and logos for the game to choose from
// (no background first), with the one an older noua-nx picked. Slow: a thread.
struct TitleChoice {
    std::string url, file;          // the picture online, or on the SD card (the one before)
    std::vector<std::uint8_t> rgba; // a small copy to show, decoded
    int w = 0, h = 0;
    bool video = false;             // the Album's: a video (marked; its picture is the thumbnail)
    bool clear = false, before = false, own = false; // own: its own icon (the chooser adds it)
    std::string label;              // under it (the pictures chooser's)
};
// Your own pictures: JPG or PNG files put in this folder (up to about 2000 x 2000), first
// in the card, background and title pictures' choosers.
inline constexpr const char* kMyPictures = "sdmc:/noua_nx/imagenes"; // (Carpetas.hpp)
std::vector<TitleChoice> myPictures(size_t max);
// + > Card picture: SteamGridDB's covers (600x900) for the game to choose from.
std::vector<TitleChoice> coverChoices(const Game& game, const std::string& key, size_t max = 15,
                                      const std::string& query = {});
// Downloads it and keeps it as the game's card for good; nullptr: back to the usual one.
// tooBig (if given): it failed because the picture is one HOME can't open, not the connection.
bool chooseCoverArt(const Game& game, const TitleChoice* choice, bool* tooBig = nullptr);
// La miniatura (la imagen cuadrada de la fila): opciones cuadradas, la elegida y sus datos.
std::vector<TitleChoice> thumbChoices(const Game& game, const std::string& key, size_t max = 14);
bool chooseThumbArt(const Game& game, const TitleChoice* choice);
std::vector<std::uint8_t> thumbArt(const Game& game); // la elegida; sin ella, la carátula elegida; vacío = su icono
// + > Background picture: SteamGridDB's heroes to choose; the one chosen is kept (.bgme).
std::vector<TitleChoice> heroChoices(const Game& game, const std::string& key, size_t max = 11,
                                     const std::string& query = {});
bool chooseHeroArt(const Game& game, const TitleChoice* choice, bool* tooBig = nullptr);
// Halves a picture until it's at most maxW wide.
void shrink(std::vector<std::uint8_t>& rgba, int& w, int& h, int maxW);
// Scales it to maxW wide exactly (averaging), when it's wider: backgrounds at the screen's size.
void scaleDown(std::vector<std::uint8_t>& rgba, int& w, int& h, int maxW);
std::vector<std::uint8_t> scaledDown(const std::uint8_t* rgba, int& w, int& h, int maxW); // a smaller copy (w > maxW)
// SteamGridDB swaps a picture taken down (DMCA) for a flat notice: one mostly
// of a single colour. Those are passed over for the next picture it has.
bool removedNotice(const std::uint8_t* rgba, int w, int h);
void forgetPicture(std::uint64_t id, bool background); // that one comes again
bool keptBack(std::uint64_t id, const char* ext);      // the one put aside by forgetArt, back in the cache


// The console's users, their pictures (JPEG) and names.
struct User {
    AccountUidLike uid;
    std::string name;
    std::vector<std::uint8_t> picture;
};
std::vector<User> listUsers();
// Quick Settings (R): the console's switches, as noua-nx's Quick Settings reads them.
struct QuickStatus {
    bool wifi = true, airplane = false, charging = false, bluetooth = true;
    float brightness = -1.f; // 0..1, -1 = not known
    int battery = -1;        // %
    int temperature = -1;    // the chip, degrees C
};
QuickStatus readQuickStatus();
bool setWifi(bool on);         // turning it on also ends Airplane mode
bool setAirplaneMode(bool on);
bool readAirplaneMode(bool& airplane); // false = nifm didn't answer
bool setBluetooth(bool on);
void setBrightness(float level); // 0..1

// Settings > Internet, Controllers, Console: the console's own settings.
struct ConsoleSettings {
    std::string network, ip;             // the Wi-Fi's name, this console's address ("" = none)
    float vibration = 1.f;               // 0..1
    bool proWired = false, autoBrightness = false;
    int handheldSleep = 1, tvSleep = 1;  // the system's plans, 0..5 (5 = never)
    std::string firmware, atmosphere, serial;
};
ConsoleSettings readConsoleSettings();
void writeConsoleSettings(const ConsoleSettings& s); // the switches and the sleep times

} // namespace bib
