#pragma once
// Cuánto dura una canción (mp3, ogg, opus, flac o wav), leyendo solo su encabezado y su final.
// SDL_mixer 2.0.4 no lo sabe decir. 0: no se pudo saber.
// Y su título y artista, de sus etiquetas (ID3, Vorbis/Opus, FLAC o LIST INFO del wav).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace bib {

inline double duracionDe(const std::string& ruta) {
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return 0;
    std::fseek(f, 0, SEEK_END);
    const long tam = std::ftell(f);
    auto lee = [&](long desde, long n) {
        std::vector<std::uint8_t> v(static_cast<size_t>(std::max(0L, std::min(n, tam - desde))));
        std::fseek(f, desde, SEEK_SET);
        v.resize(std::fread(v.data(), 1, v.size(), f));
        return v;
    };
    auto le32 = [](const std::uint8_t* p) { return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24; };
    auto be32 = [](const std::uint8_t* p) { return std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 | std::uint32_t(p[2]) << 8 | std::uint32_t(p[3]); };
    double d = 0;
    std::vector<std::uint8_t> h = lee(0, 65536);
    const size_t n = h.size();
    auto empieza = [&](size_t i, const char* s) { const size_t k = std::strlen(s); return i + k <= n && std::memcmp(h.data() + i, s, k) == 0; };
    if (empieza(0, "RIFF") && empieza(8, "WAVE")) { // los trozos: fmt dice cuántos bytes por segundo; data, cuántos hay
        std::uint32_t porSeg = 0;
        for (size_t i = 12; i + 8 <= n;) {
            const std::uint32_t t = le32(&h[i + 4]);
            if (empieza(i, "fmt ") && i + 16 <= n) porSeg = le32(&h[i + 16]);
            if (empieza(i, "data")) { if (porSeg) d = double(std::min<long>(t, tam - long(i) - 8)) / porSeg; break; }
            i += 8 + t + (t & 1);
        }
    } else if (empieza(0, "fLaC") && n >= 26) { // STREAMINFO: 20 bits de frecuencia y 36 de muestras
        const std::uint8_t* s = &h[8];
        const std::uint32_t hz = std::uint32_t(s[10]) << 12 | std::uint32_t(s[11]) << 4 | s[12] >> 4;
        const std::uint64_t m = std::uint64_t(s[13] & 0x0F) << 32 | be32(s + 14);
        if (hz) d = double(m) / hz;
    } else if (empieza(0, "OggS")) { // la frecuencia del primer paquete y la posición (granule) de la última página
        double hz = 0, salta = 0;
        for (size_t i = 0; i + 20 < n && !hz; ++i) {
            if (empieza(i, "\x01vorbis")) hz = le32(&h[i + 12]);
            else if (empieza(i, "OpusHead")) { hz = 48000; salta = h[i + 10] | h[i + 11] << 8; }
        }
        const long desde = std::max(0L, tam - 65536);
        const std::vector<std::uint8_t> c = lee(desde, 65536);
        for (size_t i = c.size() >= 14 ? c.size() - 14 : 0; hz && i-- > 0;)
            if (c[i] == 'O' && c[i + 1] == 'g' && c[i + 2] == 'g' && c[i + 3] == 'S') {
                std::uint64_t g = 0;
                for (int k = 7; k >= 0; --k) g = g << 8 | c[i + 6 + static_cast<size_t>(k)];
                if (g != ~0ull) d = std::max(0.0, (double(g) - salta) / hz);
                break;
            }
    } else { // mp3: tras la etiqueta ID3, el primer cuadro; con encabezado Xing/Info o VBRI, sus cuadros; si no, por la tasa fija
        size_t i = 0;
        if (empieza(0, "ID3") && n >= 10) i = 10 + (size_t(h[6] & 0x7F) << 21 | size_t(h[7] & 0x7F) << 14 | size_t(h[8] & 0x7F) << 7 | size_t(h[9] & 0x7F));
        long base = 0; // dónde empieza h en el archivo
        if (i >= n) { base = long(i); h = lee(base, 65536); i = 0; }
        static const int kTasa1[] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
        static const int kTasa2[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
        static const int kHz[] = {44100, 48000, 32000, 0};
        for (; i + 4 <= h.size(); ++i) {
            const std::uint8_t* p = &h[i];
            if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0) continue;
            const int ver = (p[1] >> 3) & 3, capa = (p[1] >> 1) & 3, ti = p[2] >> 4, hi = (p[2] >> 2) & 3;
            if (ver == 1 || capa != 1 || ti == 0 || ti == 15 || hi == 3) continue; // solo capa III
            const bool uno = ver == 3, mono = (p[3] >> 6) == 3;
            const int hz = kHz[hi] / (uno ? 1 : ver == 2 ? 2 : 4), kbps = (uno ? kTasa1 : kTasa2)[ti], muestras = uno ? 1152 : 576;
            const size_t lado = uno ? (mono ? 17 : 32) : (mono ? 9 : 17), x = i + 4 + lado;
            std::uint32_t cuadros = 0;
            if (x + 12 <= h.size() && (std::memcmp(&h[x], "Xing", 4) == 0 || std::memcmp(&h[x], "Info", 4) == 0) && (be32(&h[x + 4]) & 1)) cuadros = be32(&h[x + 8]);
            else if (i + 36 + 18 <= h.size() && std::memcmp(&h[i + 36], "VBRI", 4) == 0) cuadros = be32(&h[i + 36 + 14]);
            if (cuadros) d = double(cuadros) * muestras / hz;
            else if (kbps) {
                long datos = tam - (long(i) + base);
                if (tam >= 128) { const auto t = lee(tam - 128, 3); if (t.size() == 3 && std::memcmp(t.data(), "TAG", 3) == 0) datos -= 128; }
                d = double(datos) * 8 / (kbps * 1000.0);
            }
            break;
        }
    }
    std::fclose(f);
    return d > 0 && d < 24 * 3600 ? d : 0;
}

struct Etiquetas { std::string titulo, artista; };

namespace detalle {
inline void utf8(std::string& o, std::uint32_t c) {
    if (c < 0x80) o += char(c);
    else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    else { o += char(0xF0 | c >> 18); o += char(0x80 | ((c >> 12) & 0x3F)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
}
inline std::string limpia(std::string s) { // sin espacios a los lados ni caracteres de control
    s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; }), s.end());
    const auto a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
inline std::string latin1(const std::uint8_t* p, size_t n) {
    std::string o;
    for (size_t i = 0; i < n && p[i]; ++i) utf8(o, p[i]);
    return o;
}
inline std::string texto(const std::uint8_t* p, size_t n) { // utf-8 si lo es; si no, latin-1
    size_t k = 0;
    while (k < n && p[k]) ++k;
    for (size_t i = 0; i < k;) {
        const std::uint8_t c = p[i];
        const size_t m = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!m || i + m > k) return latin1(p, k);
        for (size_t j = 1; j < m; ++j) if ((p[i + j] & 0xC0) != 0x80) return latin1(p, k);
        i += m;
    }
    return std::string(reinterpret_cast<const char*>(p), k);
}
inline std::string id3Texto(const std::uint8_t* p, size_t n) { // el primer byte dice cómo está escrito
    if (!n) return {};
    const std::uint8_t e = p[0];
    ++p; --n;
    if (e == 0) return latin1(p, n);
    if (e == 3) return texto(p, n);
    bool be = e == 2;
    if (e == 1 && n >= 2) { be = p[0] == 0xFE; p += 2; n -= 2; }
    std::string o;
    for (size_t i = 0; i + 1 < n; i += 2) {
        std::uint32_t c = be ? (p[i] << 8 | p[i + 1]) : (p[i + 1] << 8 | p[i]);
        if (!c) break;
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) {
            const std::uint32_t d = be ? (p[i + 2] << 8 | p[i + 3]) : (p[i + 3] << 8 | p[i + 2]);
            c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
            i += 2;
        }
        utf8(o, c);
    }
    return o;
}
inline void vorbis(const std::uint8_t* p, size_t n, Etiquetas& e) { // vendedor y luego "CLAVE=valor"
    auto le32 = [&](size_t i) { return i + 4 <= n ? std::uint32_t(p[i]) | std::uint32_t(p[i + 1]) << 8 | std::uint32_t(p[i + 2]) << 16 | std::uint32_t(p[i + 3]) << 24 : 0u; };
    size_t i = 4 + size_t(le32(0));
    const std::uint32_t c = le32(i);
    i += 4;
    for (std::uint32_t k = 0; k < c && i + 4 <= n; ++k) {
        const size_t l = le32(i);
        i += 4;
        if (l > n - i) break;
        const std::string s(reinterpret_cast<const char*>(p + i), l);
        i += l;
        const auto q = s.find('=');
        if (q == std::string::npos) continue;
        std::string clave = s.substr(0, q);
        for (char& ch : clave) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        const std::string v = texto(reinterpret_cast<const std::uint8_t*>(s.data() + q + 1), s.size() - q - 1);
        if (clave == "TITLE" && e.titulo.empty()) e.titulo = v;
        if (clave == "ARTIST" && e.artista.empty()) e.artista = v;
    }
}
} // namespace detalle

inline Etiquetas etiquetasDe(const std::string& ruta) {
    using namespace detalle;
    Etiquetas e;
    std::FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return e;
    std::fseek(f, 0, SEEK_END);
    const long tam = std::ftell(f);
    auto lee = [&](long desde, long n) {
        std::vector<std::uint8_t> v(static_cast<size_t>(std::max(0L, std::min(n, tam - desde))));
        std::fseek(f, desde, SEEK_SET);
        v.resize(std::fread(v.data(), 1, v.size(), f));
        return v;
    };
    auto be32 = [](const std::uint8_t* p) { return std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 | std::uint32_t(p[2]) << 8 | std::uint32_t(p[3]); };
    auto le32 = [](const std::uint8_t* p) { return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[3]) << 24; };
    const std::vector<std::uint8_t> h = lee(0, 12);
    auto es = [&](const char* s) { return h.size() >= std::strlen(s) && std::memcmp(h.data(), s, std::strlen(s)) == 0; };
    if (es("ID3") && h.size() >= 10) {
        const int ver = h[3];
        const size_t largo = size_t(h[6] & 0x7F) << 21 | size_t(h[7] & 0x7F) << 14 | size_t(h[8] & 0x7F) << 7 | size_t(h[9] & 0x7F);
        const std::vector<std::uint8_t> t = lee(10, long(std::min<size_t>(largo, 1 << 20)));
        size_t i = 0;
        if (ver >= 3 && (h[5] & 0x40) && t.size() >= 4) i = ver == 4 ? (size_t(t[0] & 0x7F) << 21 | size_t(t[1] & 0x7F) << 14 | size_t(t[2] & 0x7F) << 7 | size_t(t[3] & 0x7F)) : 4 + be32(t.data());
        const size_t cab = ver == 2 ? 6 : 10;
        while (i + cab <= t.size() && t[i]) {
            const std::string id(reinterpret_cast<const char*>(&t[i]), ver == 2 ? 3 : 4);
            size_t l = ver == 2 ? (size_t(t[i + 3]) << 16 | size_t(t[i + 4]) << 8 | t[i + 5])
                     : ver == 4 ? (size_t(t[i + 4] & 0x7F) << 21 | size_t(t[i + 5] & 0x7F) << 14 | size_t(t[i + 6] & 0x7F) << 7 | size_t(t[i + 7] & 0x7F))
                     : be32(&t[i + 4]);
            i += cab;
            if (l > t.size() - i) break;
            if (id == "TIT2" || id == "TT2") e.titulo = id3Texto(&t[i], l);
            if (id == "TPE1" || id == "TP1") e.artista = id3Texto(&t[i], l);
            i += l;
        }
    } else if (es("fLaC")) {
        for (long i = 4; i + 4 <= tam;) {
            const std::vector<std::uint8_t> b = lee(i, 4);
            if (b.size() < 4) break;
            const long l = long(b[1]) << 16 | long(b[2]) << 8 | b[3];
            if ((b[0] & 0x7F) == 4) { const auto c = lee(i + 4, std::min(l, 1L << 20)); vorbis(c.data(), c.size(), e); break; }
            if (b[0] & 0x80) break;
            i += 4 + l;
        }
    } else if (es("OggS")) { // los paquetes van seguidos en los cuerpos de las páginas
        const std::vector<std::uint8_t> c = lee(0, 1 << 18);
        std::vector<std::uint8_t> cuerpo;
        for (size_t i = 0; i + 27 <= c.size() && std::memcmp(&c[i], "OggS", 4) == 0;) {
            const size_t ns = c[i + 26];
            if (i + 27 + ns > c.size()) break;
            size_t l = 0;
            for (size_t k = 0; k < ns; ++k) l += c[i + 27 + k];
            const size_t d = i + 27 + ns;
            cuerpo.insert(cuerpo.end(), c.begin() + long(d), c.begin() + long(std::min(c.size(), d + l)));
            i = d + l;
        }
        for (size_t i = 0; i + 8 <= cuerpo.size(); ++i)
            if (std::memcmp(&cuerpo[i], "\x03vorbis", 7) == 0) { vorbis(&cuerpo[i + 7], cuerpo.size() - i - 7, e); break; }
            else if (std::memcmp(&cuerpo[i], "OpusTags", 8) == 0) { vorbis(&cuerpo[i + 8], cuerpo.size() - i - 8, e); break; }
    } else if (es("RIFF") && h.size() >= 12 && std::memcmp(&h[8], "WAVE", 4) == 0) {
        for (long i = 12; i + 8 <= tam;) {
            const std::vector<std::uint8_t> b = lee(i, 12);
            if (b.size() < 8) break;
            const long l = le32(&b[4]);
            if (b.size() >= 12 && std::memcmp(b.data(), "LIST", 4) == 0 && std::memcmp(&b[8], "INFO", 4) == 0) {
                const auto c = lee(i + 12, std::min(l - 4, 1L << 16));
                for (size_t k = 0; k + 8 <= c.size();) {
                    const size_t m = le32(&c[k + 4]);
                    if (m > c.size() - k - 8) break;
                    if (std::memcmp(&c[k], "INAM", 4) == 0) e.titulo = texto(&c[k + 8], m);
                    if (std::memcmp(&c[k], "IART", 4) == 0) e.artista = texto(&c[k + 8], m);
                    k += 8 + m + (m & 1);
                }
                break;
            }
            i += 8 + l + (l & 1);
        }
    }
    if (e.titulo.empty() && e.artista.empty() && tam >= 128) { // ID3 v1, al final
        const auto t = lee(tam - 128, 128);
        if (t.size() == 128 && std::memcmp(t.data(), "TAG", 3) == 0) { e.titulo = latin1(&t[3], 30); e.artista = latin1(&t[33], 30); }
    }
    std::fclose(f);
    e.titulo = limpia(e.titulo);
    e.artista = limpia(e.artista);
    return e;
}

} // namespace bib
