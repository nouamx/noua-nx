#include "Ota.hpp"
#include <comun/ota_instalar.hpp>
#include <comun/tls_roots.hpp>
#include <comun/zip.hpp>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#ifdef __SWITCH__
#include <switch.h>
#else
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonHMAC.h>
#endif
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <filesystem>
#include <set>
#include <vector>

namespace ota {
namespace {
constexpr std::uint64_t kMaximo = 200ull << 20;
namespace fs = std::filesystem;

std::string hex(const unsigned char* h, std::size_t n) {
    std::string s;
    for (std::size_t i = 0; i < n; ++i) { char t[3]; std::snprintf(t, sizeof t, "%02x", h[i]); s += t; }
    return s;
}
std::string huella(const std::string& ruta) {
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return {};
    std::vector<unsigned char> b(1 << 18);
    unsigned char h[32];
#ifdef __SWITCH__
    Sha256Context c;
    sha256ContextCreate(&c);
    for (std::size_t n; (n = std::fread(b.data(), 1, b.size(), f)) > 0;) sha256ContextUpdate(&c, b.data(), n);
    sha256ContextGetHash(&c, h);
#else
    CC_SHA256_CTX c;
    CC_SHA256_Init(&c);
    for (std::size_t n; (n = std::fread(b.data(), 1, b.size(), f)) > 0;) CC_SHA256_Update(&c, b.data(), static_cast<CC_LONG>(n));
    CC_SHA256_Final(h, &c);
#endif
    const bool mal = std::ferror(f);
    std::fclose(f);
    if (mal) return {};
    return hex(h, 32);
}

std::string firmar(const std::string& clave, const std::string& texto) {
    unsigned char h[32];
#ifdef __SWITCH__
    hmacSha256CalculateMac(h, clave.data(), clave.size(), texto.data(), texto.size());
#else
    CCHmac(kCCHmacAlgSHA256, clave.data(), clave.size(), texto.data(), texto.size(), h);
#endif
    return hex(h, 32);
}
bool deCasa(const std::string& ip) { // solo redes privadas
    in_addr a{};
    if (inet_pton(AF_INET, ip.c_str(), &a) != 1) return false;
    const std::uint32_t v = ntohl(a.s_addr);
    return v >> 24 == 10 || v >> 24 == 127 || v >> 16 == 0xC0A8 || v >> 20 == 0xAC1 || v >> 16 == 0xA9FE;
}
bool http(const std::string& u) { // sin cifrar: solo con una computadora de la misma red
    return u.rfind("http://", 0) == 0 && deCasa(u.substr(7, u.find_first_of(":/", 7) - 7));
}
bool segura(const std::string& u) { return u.rfind("https://", 0) == 0 || http(u); }

struct Bajada {
    std::FILE* f = nullptr;
    CURL* c = nullptr;
    std::uint64_t tengo = 0, total = 0;
    bool mirado = false;
    std::atomic<int>* por = nullptr;
};
size_t aArchivo(char* p, size_t s, size_t n, void* u) {
    auto& b = *static_cast<Bajada*>(u);
    if (!b.mirado) { // una página de error no es el paquete
        b.mirado = true;
        long st = 0;
        curl_easy_getinfo(b.c, CURLINFO_RESPONSE_CODE, &st);
        if (st != 200 && st != 206) return 0;
    }
    if (b.tengo + s * n > b.total) return 0;
    const size_t w = std::fwrite(p, 1, s * n, b.f);
    b.tengo += w;
    if (b.por) *b.por = static_cast<int>(b.tengo * 100 / std::max<std::uint64_t>(1, b.total));
    return w;
}
size_t aTexto(char* p, size_t s, size_t n, void* u) {
    auto* o = static_cast<std::string*>(u);
    if (o->size() + s * n > (2u << 20)) return 0;
    o->append(p, s * n);
    return s * n;
}
int avance(void* u, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const auto* c = static_cast<const std::atomic<bool>*>(u);
    return c && *c ? 1 : 0;
}
void comun_(CURL* c, const std::string& url, const Lugar& l) {
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, "noua-nx");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L); // (ver destino())
#ifdef __SWITCH__
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, static_cast<long>(http(url) ? CURLPROTO_HTTP : CURLPROTO_HTTPS));
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 12L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 200L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, avance);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, l.corta);
}
CURLcode hacer(CURL* c, const std::string& url, const Lugar& l, const std::function<void()>& otra) {
    return l.certs.empty() ? curl_easy_perform(c) : comun::tls::perform(c, url, l.certs, otra);
}
size_t corta_(char*, size_t s, size_t n, void* u) { // solo interesa a dónde manda
    long st = 0;
    curl_easy_getinfo(static_cast<CURL*>(u), CURLINFO_RESPONSE_CODE, &st);
    return st >= 300 && st < 400 ? s * n : 0;
}
// La consola comprueba cada conexión con un solo certificado raíz, y GitHub manda la descarga a otro
// servidor con otro distinto: se sigue cada salto aparte. "" = no se pudo o no es seguro.
std::string destino(std::string url, const Lugar& l) {
    for (int salto = 0; salto < 6; ++salto) {
        if (!segura(url)) return {};
        CURL* c = curl_easy_init();
        if (!c) return {};
        comun_(c, url, l);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, corta_);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, c);
        const CURLcode rc = hacer(c, url, l, nullptr);
        long st = 0;
        char* otro = nullptr;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &st);
        curl_easy_getinfo(c, CURLINFO_REDIRECT_URL, &otro);
        const std::string va = otro && st >= 300 && st < 400 ? otro : "";
        curl_easy_cleanup(c);
        if (rc != CURLE_OK && !st) return {}; // (cortarla uno mismo da varios errores, pero ya contestó)
        if (va.empty()) return url;
        url = va;
    }
    return {};
}
std::array<long, 4> partes(const std::string& s) {
    std::array<long, 4> r{};
    std::size_t i = 0;
    while (i < s.size() && !std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
    for (int k = 0; k < 4 && i < s.size(); ++k) {
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) r[static_cast<std::size_t>(k)] = std::min(999999L, r[static_cast<std::size_t>(k)] * 10 + (s[i++] - '0'));
        if (i >= s.size() || s[i] != '.') break;
        ++i;
    }
    return r;
}
} // namespace

std::string computadora(const std::string& red, const std::atomic<bool>* corta) {
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return {};
    const int si = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &si, sizeof si);
    std::string r;
    for (int vez = 0; vez < 4 && r.empty() && !(corta && *corta); ++vez) {
        for (const std::string& a : {std::string("255.255.255.255"), red}) {
            sockaddr_in d{};
            d.sin_family = AF_INET;
            d.sin_port = htons(kPuerto);
            if (a.empty() || inet_pton(AF_INET, a.c_str(), &d.sin_addr) != 1) continue;
            sendto(s, "noua-nx?", 8, 0, reinterpret_cast<const sockaddr*>(&d), sizeof d);
        }
        pollfd p{s, POLLIN, 0};
        while (r.empty() && poll(&p, 1, 500) > 0) {
            char b[16];
            sockaddr_in de{};
            socklen_t n = sizeof de;
            const auto k = recvfrom(s, b, sizeof b, 0, reinterpret_cast<sockaddr*>(&de), &n);
            if (k < 0) break;
            char ip[16] = {};
            if (k == 8 && !std::memcmp(b, "noua-nx!", 8) && inet_ntop(AF_INET, &de.sin_addr, ip, sizeof ip)) r = direccion(ip);
        }
    }
    close(s);
    return r;
}

std::string direccion(const std::string& f) {
    if (segura(f)) return f;
    if (deCasa(f)) return "http://" + f + ":" + std::to_string(kPuerto) + "/noua-nx.json";
    const auto b = f.find('/');
    if (b == std::string::npos || b == 0 || b + 1 == f.size() || f.find('/', b + 1) != std::string::npos) return {};
    for (unsigned char c : f) if (!std::isalnum(c) && c != '-' && c != '_' && c != '.' && c != '/') return {};
    return "https://api.github.com/repos/" + f + "/releases/latest";
}
bool masNueva(const std::string& a, const std::string& b) { return partes(a) > partes(b); }

std::string buscar(const std::string& fuente, const Lugar& l, Version& v) {
    std::string url = direccion(fuente);
    if (url.empty()) return "Falta elegir de dónde se descargan las actualizaciones";
    url = destino(url, l);
    if (url.empty()) return "No hay conexión con el servidor de actualizaciones";
    CURL* c = curl_easy_init();
    if (!c) return "No hay conexión a internet";
    std::string cuerpo;
    comun_(c, url, l);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 40L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, aTexto);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &cuerpo);
    long st = 0;
    const CURLcode rc = hacer(c, url, l, [&] { cuerpo.clear(); });
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &st);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK) return "No hay conexión con el servidor de actualizaciones";
    if (st == 404) return "Todavía no hay ninguna versión publicada";
    if (st == 403 || st == 429) return "El servidor pide esperar un rato. Inténtalo más tarde";
    if (st != 200) return "El servidor de actualizaciones respondió " + std::to_string(st);
    const auto j = nlohmann::json::parse(cuerpo, nullptr, false);
    if (!j.is_object()) return "La respuesta del servidor no se entiende";
    try {
        v = {};
        v.nombre = j.value("tag_name", std::string());
        if (j.contains("body") && j["body"].is_string()) v.notas = j["body"].get<std::string>();
        if (j.contains("assets") && j["assets"].is_array())
            for (const auto& a : j["assets"]) {
                const std::string n = a.value("name", std::string());
                if (n.rfind("noua-nx", 0) != 0 || n.size() < 4 || n.compare(n.size() - 4, 4, ".zip")) continue;
                v.url = a.value("browser_download_url", std::string());
                v.tam = a.value("size", std::uint64_t{0});
                if (a.contains("digest") && a["digest"].is_string()) v.sha = a["digest"].get<std::string>();
                break;
            }
    } catch (const std::exception&) {
        return "La respuesta del servidor no se entiende";
    }
    const std::string firma = j.contains("firma") && j["firma"].is_string() ? j["firma"].get<std::string>() : "";
    if (v.sha.rfind("sha256:", 0) == 0) v.sha = v.sha.substr(7);
    std::transform(v.sha.begin(), v.sha.end(), v.sha.begin(), [](unsigned char x) { return static_cast<char>(std::tolower(x)); });
    if (v.nombre.empty() || v.nombre.size() > 40 || !segura(v.url) || !v.tam || v.tam > kMaximo) return "La versión publicada no trae el paquete de noua nx";
    if (v.sha.size() != 64) return "La versión publicada no trae su huella de seguridad";
    if (http(url)) { // sin https, quien la mandó lo prueba con la clave que vino en el paquete instalado
        std::string clave;
        std::ifstream in(l.raiz + kClave);
        std::getline(in, clave);
        while (!clave.empty() && (clave.back() == '\r' || clave.back() == ' ')) clave.pop_back();
        if (clave.size() < 32) return "Falta la clave de actualización en la tarjeta SD";
        if (firma != firmar(clave, v.nombre + "\n" + std::to_string(v.tam) + "\n" + v.sha)) return "Esa actualización no viene de tu computadora";
    }
    return {};
}

std::string bajar(const Version& v, const Lugar& l, std::atomic<int>& por) {
    std::error_code ec;
    const std::string base = l.raiz + comun::ota::kCarpeta, zip = base + "/paquete.zip", parte = zip + ".part", deQuien = base + "/paquete.txt";
    const std::string fase = comun::ota::leer(l.raiz).fase;
    if (fase == "lista") return {};
    if (fase == "instalada" || fase == "cambiando") return "Reinicia la consola antes de actualizar otra vez";
    por = 0;
    fs::create_directories(base, ec);
    const auto libre = fs::space(base, ec);
    if (!ec && libre.available < v.tam * 4) return "No hay espacio suficiente en la tarjeta SD";
    { // lo que quedó de otra versión no sirve
        std::string s;
        if (std::ifstream in(deQuien); in) std::getline(in, s);
        if (s != v.sha) { fs::remove(parte, ec); std::ofstream(deQuien, std::ios::trunc) << v.sha << '\n'; }
    }
    for (int vez = 0; vez < 3; ++vez) {
        ec.clear();
        std::uint64_t tengo = fs::file_size(parte, ec);
        if (ec) tengo = 0;
        if (tengo > v.tam) { fs::remove(parte, ec); tengo = 0; }
        if (tengo == v.tam) break;
        const std::string url = destino(v.url, l); // (la dirección final caduca: se pide cada vez)
        if (l.corta && *l.corta) return "La descarga se detuvo";
        if (url.empty()) continue;
        Bajada b;
        b.f = std::fopen(parte.c_str(), tengo ? "ab" : "wb");
        b.c = curl_easy_init();
        if (!b.f || !b.c) { if (b.f) std::fclose(b.f); if (b.c) curl_easy_cleanup(b.c); return "No se pudo escribir en la tarjeta SD"; }
        b.tengo = tengo; b.total = v.tam; b.por = &por;
        comun_(b.c, url, l);
        if (tengo) curl_easy_setopt(b.c, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(tengo));
        curl_easy_setopt(b.c, CURLOPT_WRITEFUNCTION, aArchivo);
        curl_easy_setopt(b.c, CURLOPT_WRITEDATA, &b);
        const CURLcode rc = hacer(b.c, url, l, nullptr);
        curl_easy_cleanup(b.c);
        std::fclose(b.f);
        if (rc == CURLE_RANGE_ERROR) fs::remove(parte, ec); // el servidor no sabe seguir: desde el principio
        if (l.corta && *l.corta) return "La descarga se detuvo";
    }
    ec.clear();
    if (fs::file_size(parte, ec) != v.tam || ec) return "La descarga se cortó. Al intentarlo otra vez sigue donde se quedó";
    if (huella(parte) != v.sha) { fs::remove(parte, ec); return "El paquete llegó dañado. Inténtalo otra vez"; }
    por = 100;

    const std::string nuevo = base + "/nuevo";
    comun::ota::borrar(nuevo);
    std::FILE* f = std::fopen(parte.c_str(), "rb");
    if (!f) return "No se pudo leer el paquete";
    std::vector<comun::zip::Archivo> as;
    std::set<std::string> puestos;
    std::uint64_t suma = 0;
    bool ok = comun::zip::listar(f, as);
    for (const auto& a : as) {
        if (!ok) break;
        if (!comun::ota::rutaPermitida(a.ruta)) continue; // carpetas, instrucciones, lo que no es de noua nx
        const std::string d = nuevo + "/" + a.ruta;
        ec.clear();
        fs::create_directories(fs::path(d).parent_path(), ec);
        ok = (suma += a.tam) <= kMaximo * 2 && puestos.insert(a.ruta).second && comun::zip::extraer(f, a, d, l.corta);
    }
    std::fclose(f);
    if (l.corta && *l.corta) { comun::ota::borrar(nuevo); return "La descarga se detuvo"; }
    for (const char* hace : {comun::ota::kServicio, "switch/noua-nx/bin/menu/main", "switch/noua-nx/bin/menu/main.npdm"}) ok = ok && puestos.count(hace);
    if (ok) {
        std::ofstream o(base + "/archivos.txt", std::ios::trunc);
        for (const auto& r : puestos) o << r << '\n';
        ok = static_cast<bool>(o.flush());
    }
    ok = ok && comun::ota::escribir(l.raiz, {"lista", v.nombre, 0});
    if (!ok) { comun::ota::borrar(nuevo); return "No se pudo preparar la actualización"; }
    fs::remove(parte, ec);
    fs::remove(deQuien, ec);
    return {};
}

} // namespace ota
