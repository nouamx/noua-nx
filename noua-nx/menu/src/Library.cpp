#include "Library.hpp"

#include <switch.h>
#include <comun/control_cache.hpp>
#include <comun/ns_ext.hpp>
#include <comun/time_budget.hpp>
#include <comun/tls_roots.hpp>
#include "HomebrewStore.hpp"
#include <comun/homebrew_playtime.hpp>
#include <iomanip>
#include <sstream>
#include "Red.hpp"
#include <curl/curl.h>
#include <zlib.h>
#include <nlohmann/json.hpp>
#include <nxui/third_party/stb/stb_image.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <map>
#include <set>
#include <memory>
#include <mutex>
#include <thread>
#include <nxui/core/ThreadPool.hpp>
#include <unistd.h>
#include <new>
#include <unordered_map>

namespace bib {
namespace {

constexpr const char* kPropio = "sdmc:/switch/noua-nx/noua-nx.nro"; // el que reactiva noua nx: aquí no hace falta
constexpr const char* kCacheDir = "sdmc:/config/noua-nx/imagenes";
constexpr const char* kSteamGridDb = "https://www.steamgriddb.com/api/v2";

std::string hexId(std::uint64_t id) {
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llX", static_cast<unsigned long long>(id));
    return buf;
}

size_t toString(char* p, size_t size, size_t n, void* user) {
    auto* out = static_cast<std::string*>(user);
    if (out->size() + size * n > (16u << 20)) return 0; // nothing here is that big
    out->append(p, size * n);
    return size * n;
}

thread_local CURL* t_curl = nullptr; // each worker's: its connections stay open

// GET, the body in `out`; the HTTP status (0: no answer).
long get(const std::string& url, std::string& out, const std::vector<std::string>& headers = {}) {
    out.clear();
    if (g_safeStart) return 0;
    if (!t_curl) t_curl = curl_easy_init();
    CURL* c = t_curl;
    if (!c) return 0;
    curl_easy_reset(c); // the open connections stay
    curl_slist* list = nullptr;
    for (const std::string& h : headers) list = curl_slist_append(list, h.c_str());
    // Servers the console's older store refuses (GameTDB's Let's Encrypt chain,
    // nlib.cc's and SteamGridDB's Google Trust Services one): noua-nx's roots.
    if (url.find("gametdb.com") != std::string::npos) comun::tls::preferRoot(url, "isrg-root-x1.pem"); // (it always did)
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "noua-nx");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); // noua nx: al cerrarse, una descarga no hace esperar al juego
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, +[](void*, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int { return g_cutDownloads ? 1 : 0; });
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, list);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, toString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
    long status = 0;
    CURLcode rc = comun::tls::perform(c, url, std::string(kAssets) + "certs/", [&out]() { out.clear(); });
    if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    else comun::tls::noteFailure(url, rc, "sdmc:/config/noua-nx/net.log"); // (for the next bug report)
    curl_slist_free_all(list);
    return status;
}

std::vector<std::uint8_t> readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto length = in.tellg();
    if (length <= 0 || length > (32 << 20)) return {};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), length)) return {};
    return bytes;
}

void writeFile(const std::string& path, const std::string& data) {
    std::error_code ec;
    std::filesystem::create_directories(kCacheDir, ec);
    // Its own .part per thread: two can save the same picture at once.
    const std::string tmp = path + ".part" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()) % 1000);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!out) return;
    }
    std::filesystem::remove(path, ec);
    std::filesystem::rename(tmp, path, ec);
}

bool isPicture(const std::string& body) {
    return body.size() > 64 && ((static_cast<unsigned char>(body[0]) == 0xFF && static_cast<unsigned char>(body[1]) == 0xD8)
                                || body.compare(1, 3, "PNG") == 0);
}

// A picture decodePicture will open (not over 4096 px a side or 4 MP).
bool opensHere(const std::string& body) {
    int w = 0, h = 0, ch = 0;
    return stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(body.data()), static_cast<int>(body.size()), &w, &h, &ch)
        && w > 0 && h > 0 && w <= 4096 && h <= 4096 && static_cast<long long>(w) * h <= 4LL * 1024 * 1024;
}

std::string percentEncode(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            char buf[4];
            std::snprintf(buf, sizeof(buf), "%%%02X", c);
            out += buf;
        }
    }
    return out;
}

std::string nameKey(const std::string& name);

// The game on SteamGridDB, found once per name (pictures ask several times).
// The one named as asked (case, accents, punctuation aside), else its first
// hit: the first alone was another game's for some titles.
// 0: no answer (asked again later), -1: no such game.
long long steamGridDbGame(const std::string& name, const std::string& key) {
    static std::mutex foundMu;
    static std::map<std::string, long long> found;
    {
        std::lock_guard<std::mutex> lk(foundMu);
        auto it = found.find(name);
        if (it != found.end()) return it->second;
    }
    const std::vector<std::string> headers = {"Authorization: Bearer " + key, "Accept: application/json"};
    std::string body;
    if (get(std::string(kSteamGridDb) + "/search/autocomplete/" + percentEncode(name), body, headers) != 200) return 0;
    long long gameId = -1;
    try {
        const auto j = nlohmann::json::parse(body);
        if (j.contains("data") && j["data"].is_array() && !j["data"].empty()) {
            gameId = j["data"][0].value("id", -1LL);
            const std::string want = nameKey(name);
            if (!want.empty()) { // (a name with no Latin letters or digits matches nothing: the first stays)
                for (const auto& g : j["data"])
                    if (g.is_object() && g.value("id", -1LL) > 0 && nameKey(g.value("name", std::string())) == want) {
                        gameId = g.value("id", -1LL);
                        break;
                    }
            }
        }
    } catch (...) {
    }
    std::lock_guard<std::mutex> lk(foundMu);
    found[name] = gameId;
    return gameId;
}

// The pickers' Search: SteamGridDB's first few games for what was typed.
std::vector<long long> steamGridDbSearch(const std::string& query, const std::string& key, size_t n) {
    std::vector<long long> ids;
    const std::vector<std::string> headers = {"Authorization: Bearer " + key, "Accept: application/json"};
    std::string body;
    if (get(std::string(kSteamGridDb) + "/search/autocomplete/" + percentEncode(query), body, headers) != 200) return ids;
    try {
        const auto j = nlohmann::json::parse(body);
        if (j.contains("data") && j["data"].is_array())
            for (const auto& g : j["data"])
                if (ids.size() < n && g.value("id", -1LL) > 0) ids.push_back(g.value("id", -1LL));
    } catch (...) {
    }
    return ids;
}

// Its pictures of `kind` ("grids", "heroes", "icons", "logos"): each one's
// url and thumbnail, best first. answered: the list came.
std::vector<std::pair<std::string, std::string>> steamGridDbAssets(long long gameId, const std::string& key, const char* kind,
                                                                   const std::string& query, size_t max, bool* answered) {
    std::vector<std::pair<std::string, std::string>> out;
    if (gameId < 0 && answered) *answered = true; // no such game there: an answer (0: none came)
    if (gameId <= 0) return out;
    const std::vector<std::string> headers = {"Authorization: Bearer " + key, "Accept: application/json"};
    std::string body;
    if (get(std::string(kSteamGridDb) + "/" + kind + "/game/" + std::to_string(gameId) + "?" + query, body, headers) != 200)
        return out;
    if (answered) *answered = true;
    try {
        const auto j = nlohmann::json::parse(body);
        if (j.contains("data") && j["data"].is_array())
            for (const auto& a : j["data"]) {
                if (a.is_object()) out.emplace_back(a.value("url", std::string()), a.value("thumb", std::string()));
                if (out.size() == max) break;
            }
    } catch (...) {
    }
    return out;
}

// Most points along its edges see-through (a subject may touch them; a
// square with a background, even with round corners, doesn't pass).
bool clearEdges(const unsigned char* px, int w, int h) {
    int seen = 0;
    for (int i = 0; i < 16; ++i) {
        const int x = i * (w - 1) / 15, y = i * (h - 1) / 15;
        for (const auto& [cx, cy] : {std::pair{x, 0}, std::pair{x, h - 1}, std::pair{0, y}, std::pair{w - 1, y}})
            seen += px[(static_cast<size_t>(cy) * w + cx) * 4 + 3] < 40;
    }
    return seen * 10 >= 64 * 6;
}

// The first picture SteamGridDB has of `kind` for the game that came and isn't
// the notice for one taken down. clear: only one with see-through edges (an
// icon with no background). answered: the list came.
std::string steamGridDbPicture(const Game& game, const std::string& key, const char* kind, const std::string& query,
                               bool clear = false, bool* answered = nullptr, size_t tries = 6) {
    std::string body;
    std::vector<std::string> names; // the name the user gave it first, then its real one
    if (!game.searchAs.empty()) names.push_back(game.searchAs);
    if (names.empty() || nameKey(game.name) != nameKey(names[0])) names.push_back(game.name);
    for (const std::string& name : names)
        for (const auto& [url, thumb] : steamGridDbAssets(steamGridDbGame(name, key), key, kind, query, tries, answered)) {
            if (url.empty() || get(url, body) != 200 || !isPicture(body)) continue;
            int w = 0, h = 0, ch = 0;
            stbi_uc* px = decodePicture(reinterpret_cast<const stbi_uc*>(body.data()), static_cast<int>(body.size()), w, h);
            const bool good = px && (clear ? clearEdges(px, w, h) : !removedNotice(px, w, h));
            stbi_image_free(px);
            if (good) return body;
        }
    return {};
}

// Its name, then the part before a colon or dash ("Minecraft: Nintendo Switch
// Edition" is "Minecraft" on SteamGridDB, with far more pictures).
// The name the user gave it comes first, with its own shorter part.
std::vector<Game> searchNames(const Game& game) {
    std::vector<Game> names;
    std::set<std::string> seen;
    auto add = [&](const std::string& n) {
        if (n.empty() || !seen.insert(nameKey(n).empty() ? n : nameKey(n)).second) return;
        Game g = game;
        g.name = n;
        g.searchAs.clear();
        names.push_back(std::move(g));
    };
    for (const std::string& full : {game.searchAs, game.name}) {
        add(full);
        for (const char* cut : {": ", " - "}) {
            const size_t at = full.find(cut);
            if (at != std::string::npos && at > 2) { add(full.substr(0, at)); break; }
        }
    }
    return names;
}

// A game's name as GameTDB's index has it (tools/make_gametdb_index.py does the
// same): letters and digits, accents folded, lower case, single spaces.
std::string nameKey(const std::string& name) {
    static const char kFold[] = // U+00C0..U+017F
        "aaaaaa ceeeeiiii nooooo  uuuuy  aaaaaa ceeeeiiii nooooo  uuuuy yaaaaaaccccccccdd  eeeeeeeeeegggggggghh  "
        "iiiiiiiii iijjkk llllllll  nnnnnnn  oooooo  rrrrrrsssssssstttt  uuuuuuuuuuuuwwyyyzzzzzzs";
    std::string out;
    for (size_t i = 0; i < name.size();) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        std::uint32_t cp = c;
        size_t len = 1;
        if (c >= 0xF0) { cp = c & 0x07; len = 4; }
        else if (c >= 0xE0) { cp = c & 0x0F; len = 3; }
        else if (c >= 0xC0) { cp = c & 0x1F; len = 2; }
        for (size_t k = 1; k < len && i + k < name.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(name[i + k]) & 0x3F);
        i += len;
        char ch = ' ';
        if (cp < 128 && std::isalnum(static_cast<int>(cp))) ch = static_cast<char>(std::tolower(static_cast<int>(cp)));
        else if (cp >= 0xC0 && cp < 0x180) ch = kFold[cp - 0xC0];
        if (ch == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += ch;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// GameTDB's box covers: the index CI builds (romfs:/gametdb.tsv), then the
// cover in the region that has it first. Only the worker thread asks.
std::string gametdbCover(const Game& game) {
    static std::unordered_map<std::string, std::pair<std::string, char>> index;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        std::ifstream in(std::string(kAssets) + "gametdb.tsv");
        std::string line;
        while (std::getline(in, line)) {
            const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (b == std::string::npos || b + 1 >= line.size()) continue;
            index[line.substr(0, a)] = {line.substr(a + 1, b - a - 1), line[b + 1]};
        }
    }
    auto it = index.find(nameKey(game.name));
    if (it == index.end()) return {};
    const char region = it->second.second;
    const char* const order[3][3] = {{"US", "EN", "JA"}, {"EN", "US", "JA"}, {"JA", "US", "EN"}};
    const int pick = region == 'E' ? 1 : region == 'J' ? 2 : 0;
    static std::atomic<int> unreachable{0}; // no answer at all, several times: rest a minute
    static std::atomic<std::uint64_t> restUntil{0};
    const std::uint64_t nowMs = armTicksToNs(armGetSystemTick()) / 1000000ULL;
    if (nowMs < restUntil) return {};
    if (unreachable >= 3) {
        unreachable = 0;
        restUntil = nowMs + 60000;
        return {};
    }
    std::string body;
    for (const char* r : order[pick]) {
        const long status = get(std::string("https://art.gametdb.com/switch/coverM/") + r + "/" + it->second.first + ".jpg", body);
        if (status == 200 && isPicture(body)) {
            unreachable = 0;
            return body;
        }
        if (status == 0) {
            ++unreachable;
            break;
        }
    }
    return {};
}

// nlib.cc's copy of the game's eShop banner (no key needed).
std::string eshopBanner(const Game& game, int w, int h) {
    std::string body;
    const std::string url = "https://api.nlib.cc/nx/" + hexId(game.id) + "/banner/" + std::to_string(w) + "/" + std::to_string(h);
    if (get(url, body) != 200 || !isPicture(body)) return {};
    return body;
}

} // namespace

// (Halving below maxW made a 660-wide cover 165 wide on a 250-wide card: the blur.)
void shrink(std::vector<std::uint8_t>& rgba, int& w, int& h, int maxW) {
    while (w / 2 >= maxW && h >= 2) {
        const int nw = w / 2, nh = h / 2;
        std::vector<std::uint8_t> out(static_cast<size_t>(nw) * nh * 4);
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x)
                for (int c = 0; c < 4; ++c) {
                    const auto at = [&](int xx, int yy) { return rgba[(static_cast<size_t>(yy) * w + xx) * 4 + c]; };
                    out[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<std::uint8_t>(
                        (at(2 * x, 2 * y) + at(2 * x + 1, 2 * y) + at(2 * x, 2 * y + 1) + at(2 * x + 1, 2 * y + 1)) / 4);
                }
        rgba.swap(out);
        w = nw;
        h = nh;
    }
}

std::vector<Game> listGames() {
    // As HOME reads it (launcher/AppListLoader.cpp): 30 at a time, up to 1024.
    std::vector<Game> games;
    NsApplicationRecord records[30] = {};
    for (s32 offset = 0; offset < 1024;) {
        s32 got = 0;
        if (R_FAILED(nsListApplicationRecord(records, 30, offset, &got)) || got <= 0) break;
        for (s32 i = 0; i < got; ++i) {
            const u64 id = records[i].application_id;
            if (!id || std::any_of(games.begin(), games.end(), [id](const Game& g) { return g.id == id; })) continue;
            Game g;
            g.id = id;
            g.order = static_cast<int>(games.size());
            games.push_back(std::move(g));
        }
        offset += got;
        if (got < 30) break;
    }

    // Game cards, what can start now (HOME's AppListLoader asks the same).
    if (!games.empty()) {
        std::vector<std::uint64_t> ids;
        for (const Game& g : games) ids.push_back(g.id);
        std::vector<comun::ns::ExtApplicationView> views(ids.size());
        if (R_SUCCEEDED(comun::ns::queryApplicationViews(ids.data(), static_cast<int>(ids.size()), views.data())))
            for (size_t i = 0; i < games.size(); ++i) games[i].flags = views[i].flags;
    }

    // A game's name and version are kept from the first time it's seen: read again when its
    // installed version changes (an update came), or the version shown stayed the old one.
    std::map<std::uint64_t, std::uint32_t> versions = readVersions();
    bool versionsChanged = false;
    std::unique_ptr<NsApplicationControlData> control;
    for (Game& g : games) {
        const std::uint32_t installed = installedVersion(g.id);
        const auto known = versions.find(g.id);
        const bool updated = installed && (known == versions.end() || known->second != installed);
        if (updated) {
            versions[g.id] = installed;
            versionsChanged = true;
        }
        comun::control_cache::Meta meta;
        if (updated || !comun::control_cache::readMeta(g.id, meta)) { // not seen by HOME yet, or updated: ask the system, keep it for HOME too
            if (!control) control.reset(new (std::nothrow) NsApplicationControlData);
            u64 size = 0;
            if (control && R_SUCCEEDED(nsGetApplicationControlData(NsApplicationControlSource_Storage, g.id, control.get(),
                                                                   sizeof(NsApplicationControlData), &size)))
                comun::control_cache::writeFromControlData(g.id, *control, size);
            comun::control_cache::readMeta(g.id, meta);
        }
        g.name = meta.name[0] ? meta.name : meta.english_name;
        g.version = meta.display_version;
        g.author = meta.publisher;
        // NRO forwarders' title IDs: 05 then random digits. 0500...: an official app
        // patched to a 05 ID (its 0100... with one digit changed, as YouTube's
        // 05003A400C3DA000 is), a game.
        g.homebrew = (g.id >> 56) == 0x05 && (g.id >> 48) != 0x0500;
        if (g.name.empty()) g.name = hexId(g.id);
    }
    if (versionsChanged) writeVersions(versions);
    // (Play times and last played aren't asked here: pdm takes one slow call per
    // game, and HOME's stats job asks them anyway -- the titles took 9-11 s to read
    // at every start, the screen stalling meanwhile. takeLists keeps the ones it had.)
    return games;
}

bool onlyProfile() {
    s32 n = 0;
    return R_SUCCEEDED(accountGetUserCount(&n)) && n == 1;
}

namespace {
// The seconds the event log lacks for each game, kept a week in `file`: "<id> <seconds>" after the time they were asked.
std::map<std::uint64_t, std::uint64_t> readMissing(const std::string& file, std::uint64_t now) {
    std::map<std::uint64_t, std::uint64_t> out;
    std::ifstream in(file);
    std::uint64_t at = 0, id = 0, s = 0;
    if (!(in >> at) || at > now || now - at > 7 * 86400) return out;
    while (in >> std::hex >> id >> std::dec >> s) out[id] = s;
    return out;
}
} // namespace

bool playTotals(AccountUidLike user, bool everyone, const std::vector<std::uint64_t>& games, std::map<std::uint64_t, PlayTotal>& out,
                const std::atomic<bool>* stop) {
    out.clear();
    AccountUid want{};
    want.uid[0] = user.uid[0];
    want.uid[1] = user.uid[1];
    if (!everyone && !accountUidIsValid(&want)) return false;
    std::map<std::uint64_t, std::uint64_t> asleep;
    // NX Activity Log's reading: a session is a launch up to the exit (or the next launch, if
    // it crashed); it is the profile's if one of its account events is; its play time is the
    // sum of in-focus to out-of-focus (steady clock); it only counts once it has ended. The log
    // is read in small chunks as it comes (no list of events kept), within a time and size cap.
    constexpr s32 kChunk = 2048;
    constexpr std::uint64_t kMaxEvents = 1000000, kMaxNs = 20'000'000'000ULL;
    std::vector<PdmPlayEvent> events(kChunk);
    const std::uint64_t t0 = armGetSystemTick();
    bool open = false, mine = false, saw = false, focused = false;
    std::uint64_t title = 0, focusAt = 0, focusUser = 0, played = 0, sleeping = 0, offset = 0;
    // Asleep isn't play (pdm counts it): the spans the daemon writes in sleep.log come off.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> slept;
    {
        std::ifstream in("sdmc:/config/noua-nx/sleep.log");
        char what = 0;
        unsigned long long at = 0, from = 0;
        while (in >> what >> at) {
            if (what == 'S') from = at;
            else if (what == 'W' && from && at > from) {
                slept.emplace_back(from, at);
                from = 0;
            }
        }
    }
    auto sleptIn = [&slept](std::uint64_t a, std::uint64_t b) {
        std::uint64_t s = 0;
        for (const auto& span : slept)
            if (span.first < b && span.second > a) s += std::min(b, span.second) - std::max(a, span.first);
        return s;
    };
    auto close = [&]() {
        if (open && (mine || everyone) && saw) {
            PlayTotal& t = out[title];
            t.seconds += played;
            asleep[title] += sleeping;
            ++t.launches;
        }
        open = false;
    };
    // A log that can't be read leaves only the console's own totals. perf.log (if it exists: it's the
    // test's switch) gets how many events and how long.
    auto finish = [&](bool ok) {
        if (stop && stop->load()) { out.clear(); return false; }
        if (!ok) { out.clear(); asleep.clear(); }
        char name[80];
        std::snprintf(name, sizeof(name), "sdmc:/config/noua-nx/tiempos-%016llx%016llx.txt", static_cast<unsigned long long>(everyone ? 0 : want.uid[1]),
                      static_cast<unsigned long long>(everyone ? 0 : want.uid[0]));
        const std::uint64_t now = static_cast<std::uint64_t>(std::max<std::time_t>(0, std::time(nullptr)));
        auto missing = ok ? readMissing(name, now) : std::map<std::uint64_t, std::uint64_t>{};
        const bool fresh = missing.empty();
        bool asked = false;
        std::vector<std::uint64_t> never;
        for (const std::uint64_t id : games) {
            if (missing.count(id)) continue;
            if (stop && stop->load()) { out.clear(); return false; }
            PdmPlayStatistics st{};
            const Result rc = everyone ? pdmqryQueryPlayStatisticsByApplicationId(id, false, &st)
                                       : pdmqryQueryPlayStatisticsByApplicationIdAndUserAccountId(id, want, false, &st);
            svcSleepThread(150'000'000ULL); // (the system reads its whole log each time: leave it room)
            if (R_FAILED(rc)) { never.push_back(id); continue; }
            const std::uint64_t total = st.playtime / 1'000'000'000ULL;
            if (total > 20ULL * 366 * 86400) continue;
            const auto seen = out.find(id);
            const std::uint64_t have = seen != out.end() ? seen->second.seconds : 0;
            const std::uint64_t lacks = total > have + 60 ? total - have : 0;
            if (ok && open && title == id) { // open now: what it lacks is this session, not a lost one
                if (lacks) out[id].seconds += lacks;
                continue;
            }
            missing[id] = lacks;
            asked = true;
            if (st.total_launches > (seen != out.end() ? seen->second.launches : 0)) out[id].launches = st.total_launches;
        }
        if (asked) for (const std::uint64_t id : never) missing[id] = 0; // never played: not asked again at every return
        for (const auto& [id, s] : missing) if (s) out[id].seconds += s;
        for (const auto& [id, s] : asleep) if (const auto i = out.find(id); i != out.end()) i->second.seconds -= std::min(i->second.seconds, s);
        if (ok && asked) {
            std::uint64_t at = now;
            if (!fresh) std::ifstream(name) >> at; // (a new game doesn't renew the others' week)
            std::ofstream f(name, std::ios::trunc);
            f << at << '\n';
            for (const auto& [id, s] : missing) f << std::hex << id << std::dec << ' ' << s << '\n';
        }
        ok = !out.empty();
        std::error_code ec;
        if (std::filesystem::exists("sdmc:/config/noua-nx/perf.log", ec)) {
            char line[80];
            std::snprintf(line, sizeof(line), "[stats] events=%llu ms=%llu ok=%d\n", static_cast<unsigned long long>(offset),
                          static_cast<unsigned long long>(armTicksToNs(armGetSystemTick() - t0) / 1000000ULL), ok ? 1 : 0);
            std::ofstream("sdmc:/config/noua-nx/perf.log", std::ios::app) << line;
        }
        return ok;
    };
    s32 count = 0, first = 0, last = 0; // the oldest are dropped: it may not start at 0
    if (R_SUCCEEDED(pdmqryGetAvailablePlayEventRange(&count, &first, &last)) && first > 0) {
        s32 n = 0;
        if (R_SUCCEEDED(pdmqryQueryPlayEvent(first, events.data(), 1, &n)) && n > 0) offset = static_cast<std::uint64_t>(first);
    }
    const std::uint64_t from = offset;
    for (;;) {
        if (offset - from >= kMaxEvents || armTicksToNs(armGetSystemTick() - t0) > kMaxNs || (stop && stop->load())) return finish(false);
        s32 n = 0;
        if (R_FAILED(pdmqryQueryPlayEvent(static_cast<s32>(offset), events.data(), kChunk, &n))) return finish(false);
        if (n <= 0) break;
        offset += static_cast<std::uint64_t>(n);
        for (s32 i = 0; i < n; ++i) {
            const PdmPlayEvent& e = events[(size_t)i];
            if (e.play_event_type == PdmPlayEventType_Account) {
                if (e.event_data.account.type > 1) continue;
                if (!open) continue;
                saw = true;
                // (the words are the wrong way round in the log, as NX Activity Log joins them)
                const std::uint64_t u0 = (std::uint64_t{e.event_data.account.uid[0]} << 32) | e.event_data.account.uid[1];
                const std::uint64_t u1 = (std::uint64_t{e.event_data.account.uid[2]} << 32) | e.event_data.account.uid[3];
                if (u0 == want.uid[0] && u1 == want.uid[1]) mine = true;
            } else if (e.play_event_type == PdmPlayEventType_Applet) {
                if (e.event_data.applet.log_policy != PdmPlayLogPolicy_All) continue;
                const std::uint64_t id = (std::uint64_t{e.event_data.applet.program_id[0]} << 32) | e.event_data.applet.program_id[1];
                if (id == 0) continue;
                switch (e.event_data.applet.event_type) {
                    case PdmAppletEventType_Launch:
                        close(); // (a launch with no exit before it: the one before crashed)
                        open = true;
                        mine = saw = focused = false;
                        title = id;
                        played = sleeping = 0;
                        break;
                    case PdmAppletEventType_Exit:
                    case PdmAppletEventType_Exit5:
                    case PdmAppletEventType_Exit6:
                        if (open) { saw = true; close(); }
                        break;
                    case PdmAppletEventType_InFocus:
                        if (open) { saw = true; focused = true; focusAt = e.timestamp_steady; focusUser = e.timestamp_user; }
                        break;
                    case PdmAppletEventType_OutOfFocus:
                    case PdmAppletEventType_OutOfFocus4:
                        if (open) {
                            saw = true;
                            if (focused && e.timestamp_steady > focusAt) {
                                const std::uint64_t d = e.timestamp_steady - focusAt;
                                const std::uint64_t z = e.timestamp_user > focusUser ? sleptIn(focusUser, e.timestamp_user) : 0;
                                played += d;
                                sleeping += std::min(d, z);
                            }
                            focused = false;
                        }
                        break;
                }
            }
        }
    }
    return finish(true); // (a session still open at the end isn't counted, as there)
}

namespace {
struct PlayLogTotal {
    std::uint64_t nanoseconds = 0;
    std::uint64_t last = 0;
    std::uint64_t launches = 0;
};
// The homebrew play log, added up: .nro paths, and "title:<id>" for software HOME's daemon counted.
std::map<std::string, PlayLogTotal> readPlayLog() {
    std::map<std::string, PlayLogTotal> totals;
    std::ifstream log(comun::homebrew::kPlayLog);
    std::string line;
    while (std::getline(log, line)) {
        std::istringstream entry(line);
        std::uint64_t duration = 0, last = 0;
        bool launch = false;
        std::string path;
        if (!(entry >> duration >> last >> launch >> std::quoted(path)))
            continue;
        auto& total = totals[path];
        total.nanoseconds += duration;
        total.last = std::max(total.last, last);
        total.launches += launch;
    }
    return totals;
}
} // namespace

std::map<std::uint64_t, LoggedPlay> loggedTitlePlay() {
    std::map<std::uint64_t, LoggedPlay> out;
    for (const auto& [key, t] : readPlayLog()) {
        if (key.rfind("title:", 0) != 0) continue;
        const std::uint64_t id = std::strtoull(key.c_str() + 6, nullptr, 16);
        if (!id) continue;
        out[id] = {t.nanoseconds / 1'000'000'000ULL, t.last, static_cast<std::uint32_t>(t.launches)};
    }
    return out;
}

void loadLastPlayed(std::vector<Game>& games, std::vector<Game>& apps) {
    const auto totals = readPlayLog();
    for (auto* v : {&games, &apps})
        for (Game& g : *v) {
            char id[24];
            std::snprintf(id, sizeof(id), "title:%016llX", static_cast<unsigned long long>(g.id));
            const auto it = totals.find(g.path.empty() ? std::string(id) : g.path);
            if (it == totals.end()) continue;
            g.lastPlayed = std::max(g.lastPlayed, it->second.last);
            if (g.homebrew && g.path.empty()) g.playSeconds = it->second.nanoseconds / 1'000'000'000ULL; // (the console doesn't count these)
        }
}

void loadHomebrewPlaytime(std::vector<Game>& apps) {
    const auto totals = readPlayLog();
    for (Game& app : apps) {
        if (const auto it = totals.find(app.path); it != totals.end()) {
            app.playSeconds = it->second.nanoseconds / 1'000'000'000ULL;
            app.lastPlayed = std::max(app.lastPlayed, it->second.last);
            app.launches = it->second.launches;
        }
    }
}

std::vector<Game> listHomebrew() {
    std::vector<Game> apps;
    for (HomebrewApp& hb : scanHomebrew(kPropio, false)) {
        Game g;
        g.path = std::move(hb.path);
        g.name = hb.name.empty() ? std::filesystem::path(g.path).stem().string() : std::move(hb.name);
        g.author = std::move(hb.author);
        g.version = std::move(hb.version);
        g.homebrew = true;
        g.id = 0xFF00000000000000ULL | (std::hash<std::string>{}(g.path) & 0x00FFFFFFFFFFFFFFULL);
        apps.push_back(std::move(g));
    }
    { // The user's own homebrew menu (sdmc:/hbmenu.nro): from HOME it opens in a game's place, with all the memory.
        HomebrewApp menu;
        std::error_code ec;
        const bool own = readHomebrew("sdmc:/hbmenu.nro", menu, false) && menu.name != "noua-nx-cargador";
        if (own || std::filesystem::exists("sdmc:/hbmenu.nro.noua-original", ec)) { // (put aside while noua-nx's Loader is in)
            Game g;
            g.path = "sdmc:/hbmenu.nro";
            g.name = "Homebrew Menu";
            g.author = own ? menu.author : std::string();
            g.version = own ? menu.version : std::string();
            g.homebrew = true;
            g.id = 0xFF00000000000000ULL | (std::hash<std::string>{}(g.path) & 0x00FFFFFFFFFFFFFFULL);
            apps.push_back(std::move(g));
        }
    }
    auto pin = [](const Game& g) {
        std::string n = g.name;
        for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (n.find("sphaira") != std::string::npos) return 0;
        return 4;
    };
    std::stable_sort(apps.begin(), apps.end(), [&](const Game& a, const Game& b) { return pin(a) < pin(b); });
    loadHomebrewPlaytime(apps);
    return apps;
}

std::uint64_t homebrewHash() { return nroPathsHash(kPropio); }


std::vector<std::uint8_t> gameIcon(const Game& game) {
    return game.path.empty() ? comun::control_cache::readIcon(game.id) : readHomebrewIcon(game.path);
}

bool startNetwork() { return red::abrir(); }
void stopNetwork() { red::cerrar(); }

void threadDone() {
    if (t_curl) curl_easy_cleanup(t_curl);
    t_curl = nullptr;
}

namespace {
constexpr const char* kStartLog = "sdmc:/config/noua-nx/start.log";
std::atomic<bool> g_startLog{false};
} // namespace

void startLogBegin(bool fresh, const std::string& line) {
    std::error_code ec;
    std::filesystem::create_directories("sdmc:/config/noua-nx", ec);
    if (FILE* f = std::fopen(kStartLog, fresh ? "w" : "a")) {
        std::fprintf(f, "%s\n", line.c_str());
        std::fclose(f);
    }
    g_startLog = true;
}

void startStep(const std::string& what) {
    if (!g_startLog) return;
    if (FILE* f = std::fopen(kStartLog, "a")) { // (opened and closed each time: a crash loses nothing)
        std::fprintf(f, "%8.2f s  %s\n", static_cast<double>(armTicksToNs(armGetSystemTick())) / 1e9, what.c_str());
        std::fclose(f);
    }
}

void startLogEnd() {
    startStep("running: this start is fine");
    g_startLog = false;
}

std::string idText(std::uint64_t id) { return hexId(id); }

namespace {
constexpr const char* kLists = "sdmc:/config/noua-nx/lists.json";

nlohmann::json toJson(const std::vector<Game>& list) {
    nlohmann::json a = nlohmann::json::array();
    for (const Game& g : list)
        a.push_back({{"id", g.id}, {"name", g.original.empty() ? g.name : g.original}, {"version", g.version}, {"author", g.author}, {"path", g.path},
                     {"homebrew", g.homebrew}, {"lastPlayed", g.lastPlayed}, {"playSeconds", g.playSeconds},
                     {"launches", g.launches}, {"flags", g.flags}, {"order", g.order}});
    return a;
}

void fromJson(const nlohmann::json& a, std::vector<Game>& out) {
    out.clear();
    if (!a.is_array()) return;
    for (const auto& j : a) {
        Game g;
        g.id = j.value("id", std::uint64_t{0});
        g.name = j.value("name", std::string());
        g.version = j.value("version", std::string());
        g.author = j.value("author", std::string());
        g.path = j.value("path", std::string());
        g.homebrew = j.value("homebrew", false);
        g.lastPlayed = j.value("lastPlayed", std::uint64_t{0});
        g.playSeconds = j.value("playSeconds", std::uint64_t{0});
        g.launches = j.value("launches", std::uint32_t{0});
        g.flags = j.value("flags", std::uint32_t{0});
        g.order = j.value("order", 0);
        if (g.id) out.push_back(std::move(g));
    }
}
} // namespace

bool loadLists(std::vector<Game>& games, std::vector<Game>& homebrew) {
    try {
        std::ifstream in(kLists);
        if (!in) return false;
        const auto j = nlohmann::json::parse(in);
        fromJson(j.value("games", nlohmann::json::array()), games);
        fromJson(j.value("homebrew", nlohmann::json::array()), homebrew);
        return !games.empty() || !homebrew.empty();
    } catch (...) {
        return false;
    }
}

void saveLists(const std::vector<Game>& games, const std::vector<Game>& homebrew) {
    writeLater(kLists, nlohmann::json{{"games", toJson(games)}, {"homebrew", toJson(homebrew)}}.dump());
}

namespace {
std::mutex g_writeMu;
std::condition_variable g_writeCv;
std::map<std::string, std::string> g_writes; // path -> newest data
bool g_writing = false, g_writerStop = false;
std::thread g_writer;

void writerLoop() {
    nxui::moveToWorkerCores();
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
    std::unique_lock<std::mutex> lk(g_writeMu);
    for (;;) {
        g_writeCv.wait(lk, [] { return g_writerStop || !g_writes.empty(); });
        if (g_writes.empty()) break; // stopping, and nothing left
        auto next = g_writes.begin();
        const std::string path = next->first, data = std::move(next->second);
        g_writes.erase(next);
        g_writing = true;
        lk.unlock();
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        const std::string tmp = path + ".part";
        bool ok;
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out.write(data.data(), static_cast<std::streamsize>(data.size()));
            ok = static_cast<bool>(out);
        }
        if (ok) {
            std::filesystem::remove(path, ec);
            std::filesystem::rename(tmp, path, ec);
        }
        lk.lock();
        g_writing = false;
        g_writeCv.notify_all();
    }
}
} // namespace

void writeLater(const std::string& path, std::string data) {
    std::lock_guard<std::mutex> lk(g_writeMu);
    g_writes[path] = std::move(data);
    if (!g_writer.joinable()) {
        g_writerStop = false;
        g_writer = std::thread(writerLoop);
    }
    g_writeCv.notify_all();
}

void flushWrites() {
    {
        std::lock_guard<std::mutex> lk(g_writeMu);
        if (!g_writer.joinable()) return;
        g_writerStop = true; // it writes what's left, then ends
    }
    g_writeCv.notify_all();
    g_writer.join();
}


namespace {
size_t toFile(char* p, size_t size, size_t n, void* user) {
    return std::fwrite(p, size, n, static_cast<FILE*>(user)) * size;
}
} // namespace

bool download(const std::string& url, const std::string& path) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string part = path + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) return false;
    if (g_safeStart) {
        std::fclose(f);
        return false;
    }
    if (!t_curl) t_curl = curl_easy_init();
    long status = 0;
    if (CURL* c = t_curl) {
        curl_easy_reset(c);
        curl_easy_setopt(c, CURLOPT_URL, url.c_str());
        curl_easy_setopt(c, CURLOPT_USERAGENT, "noua-nx");
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 300L);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, toFile);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
        if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    }
    std::fclose(f);
    if (status != 200 || std::filesystem::file_size(part, ec) < 1024) {
        std::filesystem::remove(part, ec);
        return false;
    }
    std::filesystem::remove(path, ec);
    std::filesystem::rename(part, path, ec);
    return !ec;
}

std::vector<std::uint8_t> cardArt(const Game& game, const std::string& key, bool boxArt, ArtKind& kind) {
    if (!game.action.empty()) { // the Nintendo page
        kind = ArtKind::Icon;
        return std::vector<std::uint8_t>{};
    }
    const std::string base = std::string(kCacheDir) + "/" + hexId(game.id);
    if (game.homebrew && !game.fullCard) { // apps have no box art: their icon makes the card (unless one was chosen)
        if (boxArt && std::filesystem::exists(base + ".coverme")) {
            const auto mine = readFile(base + ".coverme");
            if (opensHere(std::string(mine.begin(), mine.end()))) return mine; // (one saved that can't open: ignored)
        }
        kind = ArtKind::Icon;
        return gameIcon(game);
    }
    const std::string grid = base + ".grid", box = base + ".box", banner = base + ".card";
    kind = ArtKind::Grid;
    // Chosen by hand (+ > Card picture): kept for good.
    if (boxArt && std::filesystem::exists(base + ".coverme")) {
        const auto mine = readFile(base + ".coverme");
        if (opensHere(std::string(mine.begin(), mine.end()))) return mine;
    }
    if (boxArt && std::filesystem::exists(grid)) return readFile(grid);
    if (boxArt && !key.empty()) {
        const std::string got = steamGridDbPicture(game, key, "grids",
            "dimensions=600x900&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false");
        if (!got.empty()) {
            writeFile(grid, got);
            return std::vector<std::uint8_t>(got.begin(), got.end());
        }
        if (keptBack(game.id, ".grid")) return readFile(grid); // taken down since: the one saved
    }
    if (game.homebrew) { // an app as a full card, but SteamGridDB had no cover: its icon after all
        kind = ArtKind::Icon;
        return gameIcon(game);
    }
    kind = ArtKind::Box;
    if (boxArt && std::filesystem::exists(box)) return readFile(box);
    if (boxArt) {
        const std::string got = gametdbCover(game);
        if (!got.empty()) {
            writeFile(box, got);
            return std::vector<std::uint8_t>(got.begin(), got.end());
        }
    }
    kind = ArtKind::Banner;
    if (std::filesystem::exists(banner)) return readFile(banner);
    const std::string got = eshopBanner(game, 640, 360);
    if (!got.empty()) {
        writeFile(banner, got);
        return std::vector<std::uint8_t>(got.begin(), got.end());
    }
    kind = ArtKind::Icon; // nothing online (yet): its icon, on glass
    return gameIcon(game);
}

std::vector<std::uint8_t> backgroundArt(const Game& game, const std::string& key, ArtKind& kind) {
    kind = ArtKind::Icon;
    if (!game.action.empty()) return std::vector<std::uint8_t>{};
    kind = ArtKind::Banner;
    const std::string chosen = std::string(kCacheDir) + "/" + hexId(game.id) + ".bgme"; // chosen by hand (+ > Background)
    if (std::filesystem::exists(chosen)) {
        const auto mine = readFile(chosen);
        if (opensHere(std::string(mine.begin(), mine.end()))) return mine; // (one saved that can't open: the usual one)
    }
    kind = ArtKind::Icon;
    if (game.homebrew) return gameIcon(game); // drawn huge and soft: its colours
    kind = ArtKind::Banner;
    const std::string path = std::string(kCacheDir) + "/" + hexId(game.id) + ".bg";
    if (std::filesystem::exists(path)) return readFile(path);
    std::string got;
    if (!key.empty()) // the usual 1920 wide first: a 3840 one takes long to open, and lags
        got = steamGridDbPicture(game, key, "heroes",
                                 "dimensions=1920x620,1600x650&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false");
    if (!key.empty() && got.empty())
        got = steamGridDbPicture(game, key, "heroes", "types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false");
    if (got.empty() && keptBack(game.id, ".bg")) return readFile(path); // taken down since: the one saved
    if (got.empty()) got = eshopBanner(game, 1280, 720);
    if (!got.empty()) {
        writeFile(path, got);
        return std::vector<std::uint8_t>(got.begin(), got.end());
    }
    // No banner anywhere: its box cover, else its icon.
    kind = ArtKind::Box;
    const std::string box = std::string(kCacheDir) + "/" + hexId(game.id) + ".box";
    if (std::filesystem::exists(box)) return readFile(box);
    got = gametdbCover(game);
    if (!got.empty()) {
        writeFile(box, got);
        return std::vector<std::uint8_t>(got.begin(), got.end());
    }
    kind = ArtKind::Icon;
    return gameIcon(game);
}

unsigned char* decodePicture(const unsigned char* data, int size, int& w, int& h, bool yours) {
    int ch = 0;
    if (!data || size <= 0 || !stbi_info_from_memory(data, size, &w, &h, &ch)) return nullptr;
    const long long pixels = static_cast<long long>(w) * h;
    const int side = yours ? 8192 : 4096;
    if (w <= 0 || h <= 0 || w > side || h > side || pixels > (yours ? 36LL : 9LL) * 1024 * 1024) return nullptr;
    const bool big = pixels >= 2LL * 1024 * 1024;
    static std::mutex mu;
    static std::condition_variable cv;
    static int bigNow = 0;
    if (big) {
        std::unique_lock<std::mutex> lk(mu);
        cv.wait(lk, [] { return bigNow < 1; });
        ++bigNow;
    }
    bool fits = true;
    if (pixels > 9LL * 1024 * 1024) { // a huge one: only with room left for the rest of HOME
        void* room = std::malloc(static_cast<size_t>(pixels) * 7 + (48u << 20)); // (up to 7 bytes a pixel while decoding)
        fits = room != nullptr;
        std::free(room);
    }
    unsigned char* px = fits ? stbi_load_from_memory(data, size, &w, &h, &ch, 4) : nullptr;
    if (big) {
        {
            std::lock_guard<std::mutex> lk(mu);
            --bigNow;
        }
        cv.notify_one();
    }
    return px;
}

long steamGridDbCheck(const std::string& key) {
    std::string body;
    return get(std::string(kSteamGridDb) + "/search/autocomplete/mario", body,
               {"Authorization: Bearer " + key, "Accept: application/json"});
}

// Automatic time is the time service's (IStaticService 100). Changing it, and the
// clock, goes through the daemon (Settings > Console): HOME's own changes didn't stick.
bool autoClock() {
    comun::timebudget::FullScope time;
    u8 on = 0;
    if (R_SUCCEEDED(serviceDispatchOut(timeGetServiceSession(), 100, on))) return on != 0;
    bool flag = false;
    if (R_SUCCEEDED(setsysInitialize())) {
        setsysIsUserSystemClockAutomaticCorrectionEnabled(&flag);
        setsysExit();
    }
    return flag;
}

// What's installed of a game: its update's version, else its own (0 when it can't tell).
std::uint32_t installedVersion(std::uint64_t id) {
    NsApplicationContentMetaStatus list[16] = {};
    s32 n = 0;
    std::uint32_t v = 0;
    if (R_SUCCEEDED(nsListApplicationContentMetaStatus(id, 0, list, 16, &n)))
        for (s32 i = 0; i < n && i < 16; ++i)
            if (list[i].meta_type == NcmContentMetaType_Application || list[i].meta_type == NcmContentMetaType_Patch)
                v = std::max(v, list[i].version);
    return v;
}

namespace {
constexpr const char* kVersionsPath = "sdmc:/config/noua-nx/versions.txt"; // "<title id> <installed version>"
} // namespace

std::map<std::uint64_t, std::uint32_t> readVersions() {
    std::map<std::uint64_t, std::uint32_t> out;
    std::ifstream in(kVersionsPath);
    unsigned long long id = 0;
    unsigned long v = 0;
    std::string line;
    while (std::getline(in, line))
        if (std::sscanf(line.c_str(), "%llx %lu", &id, &v) == 2) out[id] = static_cast<std::uint32_t>(v);
    return out;
}

void writeVersions(const std::map<std::uint64_t, std::uint32_t>& versions) {
    std::error_code ec;
    std::filesystem::create_directories("sdmc:/config/noua-nx", ec);
    std::ofstream out(kVersionsPath, std::ios::trunc);
    char buf[40];
    for (const auto& [id, v] : versions) {
        std::snprintf(buf, sizeof(buf), "%016llX %lu\n", static_cast<unsigned long long>(id), static_cast<unsigned long>(v));
        out << buf;
    }
}


// "Download them again" puts the old ones aside (kept/): if the new one can't
// be had -- taken down for DMCA since -- the old one comes back (keptBack).
std::string shownPath(std::uint64_t id, const std::string& what) {
    return std::string(kCacheDir) + "/shown/" + hexId(id) + "." + what;
}

// Kept as each pixel less the one on its left (neighbours are alike: small numbers),
// deflated: smaller than the files they came from, and opened in a few ms (opening
// and shrinking a cover's own file took 0.1 s or more).
bool readShown(const std::string& path, std::vector<std::uint8_t>& rgba, int& w, int& h, ArtKind& kind) {
    const std::vector<std::uint8_t> data = readFile(path);
    std::int32_t head[4] = {};
    if (data.size() <= sizeof(head)) return false;
    std::memcpy(head, data.data(), sizeof(head));
    if (head[0] != 0x32584E43 || head[1] <= 0 || head[2] <= 0 || head[1] > 4096 || head[2] > 4096) return false; // "CNX2"
    uLongf bytes = static_cast<uLongf>(head[1]) * static_cast<uLongf>(head[2]) * 4u;
    if (bytes > (16u << 20)) return false;
    rgba.resize(bytes);
    if (uncompress(rgba.data(), &bytes, data.data() + sizeof(head), static_cast<uLong>(data.size() - sizeof(head))) != Z_OK
        || bytes != rgba.size()) {
        rgba.clear();
        return false;
    }
    const size_t row = static_cast<size_t>(head[1]) * 4u;
    for (size_t y = 0; y < static_cast<size_t>(head[2]); ++y) {
        std::uint8_t* p = rgba.data() + y * row;
        for (size_t i = 4; i < row; ++i) p[i] = static_cast<std::uint8_t>(p[i] + p[i - 4]);
    }
    w = head[1];
    h = head[2];
    kind = static_cast<ArtKind>(head[3]);
    return true;
}

void writeShown(const std::string& path, const std::vector<std::uint8_t>& rgba, int w, int h, ArtKind kind) {
    static std::once_flag made;
    std::call_once(made, [] {
        std::error_code ec;
        std::filesystem::create_directories(std::string(kCacheDir) + "/shown", ec);
    });
    const size_t row = static_cast<size_t>(w) * 4u;
    if (w <= 0 || h <= 0 || rgba.size() != row * static_cast<size_t>(h)) return;
    std::vector<std::uint8_t> diff(rgba.size());
    for (size_t y = 0; y < static_cast<size_t>(h); ++y) {
        const std::uint8_t* p = rgba.data() + y * row;
        std::uint8_t* d = diff.data() + y * row;
        for (size_t i = 0; i < row; ++i) d[i] = static_cast<std::uint8_t>(i < 4 ? p[i] : p[i] - p[i - 4]);
    }
    const std::int32_t head[4] = {0x32584E43, w, h, static_cast<std::int32_t>(kind)};
    uLongf size = compressBound(static_cast<uLong>(diff.size()));
    std::string data(sizeof(head) + size, '\0');
    std::memcpy(data.data(), head, sizeof(head));
    if (compress2(reinterpret_cast<Bytef*>(data.data() + sizeof(head)), &size, diff.data(), static_cast<uLong>(diff.size()), 1)
        != Z_OK)
        return;
    data.resize(sizeof(head) + size);
    writeLater(path, std::move(data));
}

void forgetShown(std::uint64_t id) {
    const std::string start = hexId(id) + ".";
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(std::string(kCacheDir) + "/shown", ec))
        if (e.path().filename().string().rfind(start, 0) == 0) std::filesystem::remove(e.path(), ec);
}

void forgetArt(std::uint64_t id) {
    forgetShown(id);
    std::error_code ec;
    const std::string kept = std::string(kCacheDir) + "/kept";
    std::filesystem::create_directories(kept, ec);
    for (const char* ext : {".grid", ".box", ".card", ".bg", ".title2"}) {
        const std::string path = std::string(kCacheDir) + "/" + hexId(id) + ext;
        if (!std::filesystem::exists(path, ec) || std::filesystem::file_size(path, ec) == 0) continue;
        const std::string aside = kept + "/" + hexId(id) + ext;
        std::filesystem::remove(aside, ec);
        std::filesystem::rename(path, aside, ec);
    }
}

bool keptBack(std::uint64_t id, const char* ext) {
    std::error_code ec;
    const std::string aside = std::string(kCacheDir) + "/kept/" + hexId(id) + ext;
    if (!std::filesystem::exists(aside, ec)) return false;
    const std::string path = std::string(kCacheDir) + "/" + hexId(id) + ext;
    std::filesystem::remove(path, ec);
    std::filesystem::rename(aside, path, ec);
    return !ec;
}

static std::vector<long long> pickerGames(const Game& game, const std::string& key, const std::string& query) {
    if (!query.empty() && query[0] == '#') return {std::atoll(query.c_str() + 1)}; // one of the Search's games
    if (!query.empty()) return steamGridDbSearch(query, key, 3);
    std::vector<long long> ids;
    for (const Game& g : searchNames(game)) ids.push_back(steamGridDbGame(g.name, key));
    return ids;
}


static std::vector<TitleChoice> gridChoices(const Game& game, const std::string& key, size_t max, const std::string& query, const char* sizes) {
    std::vector<TitleChoice> out;
    if (key.empty()) return out;
    std::set<std::string> seen;
    std::string body;
    // Every tall size SteamGridDB has (600x900 alone left few to choose from).
    for (const long long gameId : pickerGames(game, key, query))
        for (const auto& [url, thumb] : steamGridDbAssets(gameId, key, "grids",
                 std::string("dimensions=") + sizes + "&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false", 20, nullptr)) {
            if (out.size() >= max || url.empty() || !seen.insert(url).second) continue;
            if ((thumb.empty() || get(thumb, body) != 200 || !isPicture(body)) && (get(url, body) != 200 || !isPicture(body)))
                continue;
            int w = 0, h = 0, ch = 0;
            stbi_uc* px = decodePicture(reinterpret_cast<const stbi_uc*>(body.data()), static_cast<int>(body.size()), w, h);
            if (!px) continue;
            const bool removed = removedNotice(px, w, h); // (a taken-down one's notice)
            TitleChoice c;
            c.url = url;
            c.rgba.assign(px, px + static_cast<size_t>(w) * h * 4);
            stbi_image_free(px);
            if (removed) continue;
            shrink(c.rgba, w, h, 160);
            c.w = w;
            c.h = h;
            out.push_back(std::move(c));
        }
    return out;
}

std::vector<TitleChoice> coverChoices(const Game& game, const std::string& key, size_t max, const std::string& query) {
    return gridChoices(game, key, max, query, "600x900,342x482,660x930");
}

std::vector<TitleChoice> thumbChoices(const Game& game, const std::string& key, size_t max) {
    auto r = gridChoices(game, key, max, "", "512x512,1024x1024");
    if (r.size() < 4) { // pocas cuadradas: también las carátulas, recortadas
        auto v = gridChoices(game, key, max - r.size(), "", "600x900,342x482,660x930");
        r.insert(r.end(), std::make_move_iterator(v.begin()), std::make_move_iterator(v.end()));
    }
    return r;
}

std::vector<TitleChoice> heroChoices(const Game& game, const std::string& key, size_t max, const std::string& query) {
    std::vector<TitleChoice> out;
    if (key.empty()) return out;
    std::set<std::string> seen;
    std::string body;
    // (the sizes backgroundArt asks first: a 3840x1240 one is over what decodePicture opens)
    for (const long long gameId : pickerGames(game, key, query))
        for (const auto& [url, thumb] : steamGridDbAssets(gameId, key, "heroes",
                 "dimensions=1920x620,1600x650&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false", 20, nullptr)) {
            if (out.size() >= max || url.empty() || thumb.empty() || !seen.insert(url).second) continue;
            if (get(thumb, body) != 200 || !isPicture(body)) continue; // (the small copy: a hero itself is huge)
            int w = 0, h = 0;
            unsigned char* px = decodePicture(reinterpret_cast<const unsigned char*>(body.data()), static_cast<int>(body.size()), w, h);
            if (!px) continue;
            const bool removed = removedNotice(px, w, h);
            TitleChoice c;
            c.url = url;
            c.rgba.assign(px, px + static_cast<size_t>(w) * h * 4);
            stbi_image_free(px);
            if (removed) continue;
            scaleDown(c.rgba, w, h, 320);
            c.w = w;
            c.h = h;
            out.push_back(std::move(c));
        }
    return out;
}

std::vector<TitleChoice> myPictures(size_t max) {
    std::error_code ec;
    std::filesystem::create_directories(kMyPictures, ec); // (so it's there to be found)
    std::vector<std::string> files;
    for (const auto& e : std::filesystem::directory_iterator(kMyPictures, ec)) {
        std::string ext = e.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".jpg" || ext == ".jpeg" || ext == ".png") files.push_back(e.path().string());
    }
    std::sort(files.begin(), files.end());
    std::vector<TitleChoice> out;
    for (const std::string& file : files) {
        if (out.size() >= max) break;
        const std::vector<std::uint8_t> data = readFile(file);
        int w = 0, h = 0;
        stbi_uc* px = data.empty() ? nullptr : decodePicture(data.data(), static_cast<int>(data.size()), w, h);
        if (!px) continue; // (too big, or not a picture)
        TitleChoice c;
        c.file = file;
        c.rgba.assign(px, px + static_cast<size_t>(w) * h * 4);
        stbi_image_free(px);
        shrink(c.rgba, w, h, 160);
        c.w = w;
        c.h = h;
        out.push_back(std::move(c));
    }
    return out;
}

// The chosen picture's bytes: yours from the SD card, else downloaded. Only one
// HOME can open: a 3840x1240 hero shows small in the picker, but saved it never
// loaded, and the card kept the previous game's background.
static bool chosenBytes(const TitleChoice& choice, std::string& data, bool* tooBig) {
    if (choice.file.empty()) {
        if (get(choice.url, data) != 200 || !isPicture(data)) return false;
    } else {
        const std::vector<std::uint8_t> bytes = readFile(choice.file);
        data.assign(bytes.begin(), bytes.end());
        if (!isPicture(data)) return false;
    }
    int w = 0, h = 0;
    stbi_uc* px = decodePicture(reinterpret_cast<const stbi_uc*>(data.data()), static_cast<int>(data.size()), w, h);
    stbi_image_free(px);
    if (!px && tooBig) *tooBig = true;
    return px != nullptr;
}

bool chooseHeroArt(const Game& game, const TitleChoice* choice, bool* tooBig) {
    forgetShown(game.id);
    const std::string path = std::string(kCacheDir) + "/" + hexId(game.id) + ".bgme";
    std::error_code ec;
    if (!choice) {
        std::filesystem::remove(path, ec);
        return true;
    }
    std::string data;
    if (!chosenBytes(*choice, data, tooBig)) return false;
    writeFile(path, data);
    return true;
}

bool chooseCoverArt(const Game& game, const TitleChoice* choice, bool* tooBig) {
    forgetShown(game.id);
    const std::string path = std::string(kCacheDir) + "/" + hexId(game.id) + ".coverme";
    const std::string mini = std::string(kCacheDir) + "/" + hexId(game.id) + ".iconme";
    if (std::error_code e2; std::filesystem::exists(path, e2) && !std::filesystem::exists(mini, e2)) std::filesystem::copy_file(path, mini, e2); // la miniatura que la usaba no cambia
    if (!choice) {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        return true;
    }
    std::string data;
    if (!chosenBytes(*choice, data, tooBig)) return false;
    writeFile(path, data);
    return true;
}


bool chooseThumbArt(const Game& game, const TitleChoice* choice) {
    const std::string path = std::string(kCacheDir) + "/" + hexId(game.id) + ".iconme";
    std::error_code ec;
    if (!choice) {
        std::filesystem::remove(path, ec);
        return true;
    }
    std::string data;
    if (!chosenBytes(*choice, data, nullptr)) return false;
    writeFile(path, data);
    return true;
}
std::vector<std::uint8_t> thumbArt(const Game& game) {
    for (const char* ext : {".iconme", ".coverme"}) {
        const auto mine = readFile(std::string(kCacheDir) + "/" + hexId(game.id) + ext);
        if (!mine.empty() && opensHere(std::string(mine.begin(), mine.end()))) return mine;
    }
    return {};
}

std::vector<std::uint8_t> scaledDown(const std::uint8_t* rgba, int& w, int& h, int maxW) {
    const int nw = maxW, nh = std::max(1, static_cast<int>(static_cast<long long>(h) * maxW / w));
    std::vector<std::uint8_t> out(static_cast<size_t>(nw) * nh * 4);
    for (int y = 0; y < nh; ++y) {
        const int y0 = y * h / nh, y1 = std::max(y0 + 1, (y + 1) * h / nh);
        for (int x = 0; x < nw; ++x) {
            const int x0 = x * w / nw, x1 = std::max(x0 + 1, (x + 1) * w / nw);
            unsigned sum[4] = {0, 0, 0, 0};
            for (int sy = y0; sy < y1; ++sy)
                for (int sx = x0; sx < x1; ++sx) {
                    const std::uint8_t* p = &rgba[(static_cast<size_t>(sy) * w + sx) * 4];
                    for (int c = 0; c < 4; ++c) sum[c] += p[c];
                }
            const unsigned n = static_cast<unsigned>((y1 - y0) * (x1 - x0));
            std::uint8_t* o = &out[(static_cast<size_t>(y) * nw + x) * 4];
            for (int c = 0; c < 4; ++c) o[c] = static_cast<std::uint8_t>(sum[c] / n);
        }
    }
    w = nw;
    h = nh;
    return out;
}

void scaleDown(std::vector<std::uint8_t>& rgba, int& w, int& h, int maxW) {
    if (w <= maxW || w <= 0 || h <= 0) return;
    rgba = scaledDown(rgba.data(), w, h, maxW);
}

void forgetPicture(std::uint64_t id, bool background) {
    std::error_code ec;
    std::filesystem::remove(std::string(kCacheDir) + "/" + hexId(id) + (background ? ".bg" : ".grid"), ec);
}

// Over 80% of it within a few steps of one colour: art has more going on.
bool removedNotice(const std::uint8_t* rgba, int w, int h) {
    if (!rgba || w < 16 || h < 16) return false;
    constexpr int kSteps = 48;
    static thread_local std::vector<std::uint16_t> bins(1u << 15);
    std::fill(bins.begin(), bins.end(), 0);
    auto at = [&](int i, int j) { return rgba + (static_cast<size_t>(j * h / kSteps) * w + i * w / kSteps) * 4; };
    int best = 0;
    for (int j = 0; j < kSteps; ++j)
        for (int i = 0; i < kSteps; ++i) {
            const std::uint8_t* p = at(i, j);
            const int bin = (p[0] >> 3) << 10 | (p[1] >> 3) << 5 | p[2] >> 3;
            if (++bins[(size_t)bin] > bins[(size_t)best]) best = bin;
        }
    const int r = (best >> 10 & 31) * 8 + 4, g = (best >> 5 & 31) * 8 + 4, b = (best & 31) * 8 + 4;
    int near = 0;
    for (int j = 0; j < kSteps; ++j)
        for (int i = 0; i < kSteps; ++i) {
            const std::uint8_t* p = at(i, j);
            near += std::abs(p[0] - r) <= 10 && std::abs(p[1] - g) <= 10 && std::abs(p[2] - b) <= 10;
        }
    return near * 10 > kSteps * kSteps * 8;
}


namespace {
// nifm:s's general service: wireless communication on/off is Airplane mode
// (commands 16 set / 17 get), as noua-nx's Quick Settings does it.
struct NifmSystem {
    Service root{}, general{};
    bool open() {
        if (R_FAILED(smGetService(&root, "nifm:s")) || R_FAILED(serviceConvertToDomain(&root))) return false;
        const u64 reserved = 0;
        serviceAssumeDomain(&root);
        return R_SUCCEEDED(serviceDispatchIn(&root, 5, reserved, .in_send_pid = true, .out_num_objects = 1,
                                             .out_objects = &general));
    }
    ~NifmSystem() {
        serviceClose(&general);
        serviceClose(&root);
    }
};
} // namespace

QuickStatus readQuickStatus() {
    QuickStatus q;
    if (R_SUCCEEDED(setsysInitialize())) {
        bool on = true;
        if (R_SUCCEEDED(setsysGetWirelessLanEnableFlag(&on))) q.wifi = on;
        if (R_SUCCEEDED(setsysGetBluetoothEnableFlag(&on))) q.bluetooth = on;
        setsysExit();
    }
    {
        NifmSystem nifm;
        u8 wireless = 1;
        if (nifm.open()) {
            serviceAssumeDomain(&nifm.general);
            if (R_SUCCEEDED(serviceDispatchOut(&nifm.general, 17, wireless))) q.airplane = (wireless & 1) == 0;
        }
    }
    if (R_SUCCEEDED(lblInitialize())) {
        float level = 0.f;
        if (R_SUCCEEDED(lblGetCurrentBrightnessSetting(&level))) q.brightness = std::clamp(level, 0.f, 1.f);
        lblExit();
    }
    u32 charge = 0;
    if (R_SUCCEEDED(psmGetBatteryChargePercentage(&charge))) q.battery = static_cast<int>(charge);
    PsmChargerType charger = PsmChargerType_Unconnected;
    if (R_SUCCEEDED(psmGetChargerType(&charger))) q.charging = charger != PsmChargerType_Unconnected;
    return q;
}

ConsoleSettings readConsoleSettings() {
    ConsoleSettings s;
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
        u32 ip = 0;
        if (R_SUCCEEDED(nifmGetCurrentIpAddress(&ip)) && ip) {
            char buf[20];
            std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", ip & 0xFF, (ip >> 8) & 0xFF, (ip >> 16) & 0xFF, ip >> 24);
            s.ip = buf;
        }
        NifmNetworkProfileData profile{};
        if (R_SUCCEEDED(nifmGetCurrentNetworkProfile(&profile))) {
            char ssid[33] = {};
            std::memcpy(ssid, profile.wireless_setting_data.ssid, 32);
            s.network = ssid;
        }
        nifmExit();
    }
    if (R_SUCCEEDED(setsysInitialize())) {
        setsysGetVibrationMasterVolume(&s.vibration);
        setsysGetUsbFullKeyEnableFlag(&s.proWired);
        SetSysSleepSettings sleep{};
        if (R_SUCCEEDED(setsysGetSleepSettings(&sleep))) {
            s.handheldSleep = std::clamp(static_cast<int>(sleep.handheld_sleep_plan), 0, 5);
            s.tvSleep = std::clamp(static_cast<int>(sleep.console_sleep_plan), 0, 5);
        }
        SetSysFirmwareVersion fw{};
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) s.firmware = fw.display_version;
        SetSysSerialNumber sn{};
        if (R_SUCCEEDED(setsysGetSerialNumber(&sn))) s.serial.assign(sn.number, std::find(sn.number, sn.number + sizeof(sn.number), '\0'));
        setsysExit();
    }
    if (R_SUCCEEDED(lblInitialize())) {
        bool on = false;
        if (R_SUCCEEDED(lblIsAutoBrightnessControlEnabled(&on))) s.autoBrightness = on;
        lblExit();
    }
    if (R_SUCCEEDED(splInitialize())) {
        u64 v = 0;
        if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65000), &v))) { // Atmosphere's version
            char buf[24];
            std::snprintf(buf, sizeof(buf), "%u.%u.%u", unsigned(v >> 56 & 0xFF), unsigned(v >> 48 & 0xFF),
                          unsigned(v >> 40 & 0xFF));
            s.atmosphere = buf;
        }
        splExit();
    }
    return s;
}


void writeConsoleSettings(const ConsoleSettings& s) {
    if (R_SUCCEEDED(setsysInitialize())) {
        setsysSetVibrationMasterVolume(std::clamp(s.vibration, 0.f, 1.f));
        setsysSetUsbFullKeyEnableFlag(s.proWired);
        SetSysSleepSettings sleep{};
        if (R_SUCCEEDED(setsysGetSleepSettings(&sleep))) {
            sleep.handheld_sleep_plan = std::clamp(s.handheldSleep, 0, 5);
            sleep.console_sleep_plan = std::clamp(s.tvSleep, 0, 5);
            setsysSetSleepSettings(&sleep);
        }
        setsysExit();
    }
    if (R_SUCCEEDED(lblInitialize())) {
        if (s.autoBrightness) lblEnableAutoBrightnessControl();
        else lblDisableAutoBrightnessControl();
        lblExit();
    }
}

bool setBluetooth(bool on) {
    if (R_FAILED(setsysInitialize())) return false;
    const bool ok = R_SUCCEEDED(setsysSetBluetoothEnableFlag(on));
    setsysExit();
    // The flag alone waits for a restart: the radio itself changes now.
    if (ok && hosversionAtLeast(13, 0, 0) && R_SUCCEEDED(btmsysInitialize())) {
        // btm's DisableRadio is the system's Airplane mode switch (it drags nifm along): put nifm's
        // state back, so Bluetooth off leaves Airplane mode and Wi-Fi as they were.
        bool wasAirplane = true; // not read = not touched
        const bool known = !on && readAirplaneMode(wasAirplane);
        const Result rc = on ? btmsysEnableRadio() : btmsysDisableRadio();
        btmsysExit();
        (void)rc;
        if (known && !wasAirplane) setAirplaneMode(false);
    }
    return ok;
}

bool readAirplaneMode(bool& airplane) {
    NifmSystem nifm;
    u8 wireless = 1;
    if (!nifm.open()) return false;
    serviceAssumeDomain(&nifm.general);
    if (R_FAILED(serviceDispatchOut(&nifm.general, 17, wireless))) return false;
    airplane = (wireless & 1) == 0;
    return true;
}

bool setAirplaneMode(bool on) {
    NifmSystem nifm;
    if (!nifm.open()) return false;
    const u8 wireless = on ? 0 : 1;
    serviceAssumeDomain(&nifm.general);
    return R_SUCCEEDED(serviceDispatchIn(&nifm.general, 16, wireless));
}

bool setWifi(bool on) {
    if (on) setAirplaneMode(false);
    bool ok = false;
    if (R_SUCCEEDED(setsysInitialize())) {
        ok = R_SUCCEEDED(setsysSetWirelessLanEnableFlag(on));
        setsysExit();
    }
    return ok;
}

void setBrightness(float level) {
    if (R_SUCCEEDED(lblInitialize())) {
        lblSetCurrentBrightnessSetting(std::clamp(level, 0.05f, 1.f));
        lblExit();
    }
}

std::vector<User> listUsers() {
    std::vector<User> out;
    AccountUid uids[8] = {};
    s32 count = 0;
    if (R_FAILED(accountListAllUsers(uids, 8, &count))) return out;
    for (s32 i = 0; i < count; ++i) {
        User u;
        u.uid.uid[0] = uids[i].uid[0];
        u.uid.uid[1] = uids[i].uid[1];
        AccountProfile profile{};
        if (R_SUCCEEDED(accountGetProfile(&profile, uids[i]))) {
            AccountProfileBase base{};
            AccountUserData data{};
            if (R_SUCCEEDED(accountProfileGet(&profile, &data, &base))) u.name = base.nickname;
            u32 size = 0;
            if (R_SUCCEEDED(accountProfileGetImageSize(&profile, &size)) && size > 0 && size < (1u << 20)) {
                u.picture.resize(size);
                u32 got = 0;
                if (R_FAILED(accountProfileLoadImage(&profile, u.picture.data(), size, &got))) u.picture.clear();
                else u.picture.resize(got);
            }
            accountProfileClose(&profile);
        }
        if (u.name.empty()) u.name = "Usuario " + std::to_string(i + 1);
        out.push_back(std::move(u));
    }
    return out;
}

} // namespace bib
