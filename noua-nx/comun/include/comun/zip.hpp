// noua nx: lee un zip (sin compresión o deflate), lo justo para las actualizaciones. Solo usa zlib.
#pragma once
#include <zlib.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace comun::zip {

struct Archivo { std::string ruta; std::uint32_t modo = 0, crc = 0; std::uint64_t en = 0, comprimido = 0, tam = 0; };

namespace detalle {
inline std::uint32_t u16(const unsigned char* p) { return p[0] | p[1] << 8; }
inline std::uint32_t u32(const unsigned char* p) { return u16(p) | u16(p + 2) << 16; }
}

inline bool listar(std::FILE* f, std::vector<Archivo>& out) {
    using namespace detalle;
    out.clear();
    if (std::fseek(f, 0, SEEK_END)) return false;
    const long fin = std::ftell(f);
    if (fin < 22) return false;
    const long n = std::min(fin, 22L + 65535L);
    std::vector<unsigned char> b(static_cast<std::size_t>(n));
    if (std::fseek(f, fin - n, SEEK_SET) || std::fread(b.data(), 1, b.size(), f) != b.size()) return false;
    long k = n - 22;
    while (k >= 0 && u32(&b[static_cast<std::size_t>(k)]) != 0x06054b50) --k;
    if (k < 0) return false;
    const unsigned char* e = &b[static_cast<std::size_t>(k)];
    const std::uint32_t cuantos = u16(e + 10), tam = u32(e + 12), ini = u32(e + 16);
    if (cuantos > 4000 || static_cast<std::uint64_t>(ini) + tam > static_cast<std::uint64_t>(fin)) return false;
    std::vector<unsigned char> d(tam);
    if (std::fseek(f, static_cast<long>(ini), SEEK_SET) || std::fread(d.data(), 1, d.size(), f) != d.size()) return false;
    std::size_t p = 0;
    for (std::uint32_t i = 0; i < cuantos; ++i) {
        if (p + 46 > d.size() || u32(&d[p]) != 0x02014b50) return false;
        const std::size_t nom = u16(&d[p + 28]), ext = u16(&d[p + 30]), com = u16(&d[p + 32]);
        if (p + 46 + nom + ext + com > d.size()) return false;
        Archivo a;
        if (u16(&d[p + 8]) & 1) return false; // cifrado
        a.modo = u16(&d[p + 10]); a.crc = u32(&d[p + 16]); a.comprimido = u32(&d[p + 20]); a.tam = u32(&d[p + 24]);
        a.ruta.assign(reinterpret_cast<const char*>(&d[p + 46]), nom);
        const std::uint64_t cab = u32(&d[p + 42]);
        unsigned char h[30];
        if (cab + 30 > static_cast<std::uint64_t>(fin) || std::fseek(f, static_cast<long>(cab), SEEK_SET) || std::fread(h, 1, 30, f) != 30 || u32(h) != 0x04034b50) return false;
        a.en = cab + 30 + u16(h + 26) + u16(h + 28);
        if (a.en + a.comprimido > static_cast<std::uint64_t>(fin)) return false;
        out.push_back(std::move(a));
        p += 46 + nom + ext + com;
    }
    return true;
}

// Escribe un archivo del zip en `destino` y comprueba su tamaño y su suma.
inline bool extraer(std::FILE* f, const Archivo& a, const std::string& destino, const std::atomic<bool>* corta = nullptr) {
    if ((a.modo != 0 && a.modo != 8) || std::fseek(f, static_cast<long>(a.en), SEEK_SET)) return false;
    std::FILE* o = std::fopen(destino.c_str(), "wb");
    if (!o) return false;
    std::vector<unsigned char> en(1 << 17), sal(1 << 17);
    std::uint64_t falta = a.comprimido, hecho = 0;
    uLong crc = crc32(0, nullptr, 0);
    bool ok = true, acabo = a.modo == 0;
    z_stream z{};
    if (a.modo == 8 && inflateInit2(&z, -MAX_WBITS) != Z_OK) { std::fclose(o); return false; }
    auto pon = [&](const unsigned char* p, std::size_t n) {
        hecho += n;
        crc = crc32(crc, p, static_cast<uInt>(n));
        return hecho <= a.tam && std::fwrite(p, 1, n, o) == n;
    };
    while (ok && falta && !(a.modo == 8 && acabo)) {
        if (corta && *corta) { ok = false; break; }
        const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(falta, en.size()));
        if (std::fread(en.data(), 1, n, f) != n) { ok = false; break; }
        falta -= n;
        if (a.modo == 0) { ok = pon(en.data(), n); continue; }
        z.next_in = en.data();
        z.avail_in = static_cast<uInt>(n);
        do {
            z.next_out = sal.data();
            z.avail_out = static_cast<uInt>(sal.size());
            const int r = inflate(&z, Z_NO_FLUSH);
            if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) { ok = false; break; }
            ok = pon(sal.data(), sal.size() - z.avail_out);
            if (r == Z_STREAM_END) { acabo = true; break; }
            if (r == Z_BUF_ERROR) break;
        } while (ok && (z.avail_in || !z.avail_out));
    }
    if (a.modo == 8) inflateEnd(&z);
    ok = ok && acabo && hecho == a.tam && crc == a.crc;
    if (std::fclose(o)) ok = false;
    if (!ok) std::remove(destino.c_str());
    return ok;
}

} // namespace comun::zip
