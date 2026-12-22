#pragma once
// Cuánto dura una canción (mp3, ogg, opus, flac o wav), leyendo solo su encabezado y su final.
// SDL_mixer 2.0.4 no lo sabe decir. 0: no se pudo saber.
#include <algorithm>
#include <cstdint>
#include <cstdio>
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

} // namespace bib
