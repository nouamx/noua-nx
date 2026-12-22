#pragma once
// noua nx: todo lo que cada quien pone a mano va en una sola carpeta de la microSD, sdmc:/noua_nx.
//   sonidos/     paquetes de sonidos del menú (una carpeta por paquete)
//   musica/      música de fondo del inicio (.mp3, .ogg, .wav o .flac)
//   wallpapers/  fondos de pantalla
//   imagenes/    imágenes sueltas para elegir desde las opciones de un juego
//     miniaturas/ portadas/ fondos/   la de cada juego, con su nombre o su ID (por ejemplo "Mario Kart 8 Deluxe.png"
//                                     o "0100152000022000.jpg"); un homebrew, con el nombre de su .nro
//   registro/    lo que noua nx anota para encontrar errores
// Lo interno (ajustes, caché, actualizaciones) sigue en config/noua-nx y switch/noua-nx.
// Antes de la 1.8.36 estaban en sdmc:/sonidos, sdmc:/wallpapers y config/noua-nx/mis-imagenes: se mudan solas.
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>

namespace noua::carpetas {

inline constexpr const char* kRaiz = "sdmc:/noua_nx";
inline constexpr const char* kSonidos = "sdmc:/noua_nx/sonidos/";
inline constexpr const char* kMusica = "sdmc:/noua_nx/musica";
inline constexpr const char* kWallpapers = "sdmc:/noua_nx/wallpapers";
inline constexpr const char* kImagenes = "sdmc:/noua_nx/imagenes";
inline constexpr const char* kMiniaturas = "sdmc:/noua_nx/imagenes/miniaturas";
inline constexpr const char* kPortadas = "sdmc:/noua_nx/imagenes/portadas";
inline constexpr const char* kFondos = "sdmc:/noua_nx/imagenes/fondos";
inline constexpr const char* kRegistro = "sdmc:/noua_nx/registro";

// Lo de una carpeta vieja pasa a la nueva: entera si la nueva no existe; si ya existe, archivo por archivo, sin
// pisar nada (lo que ya estaba se queda en la vieja). La vieja se borra solo si quedó vacía.
inline void mudar(const std::string& vieja, const std::string& nueva) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(vieja, ec)) return;
    if (!fs::exists(nueva, ec)) {
        fs::create_directories(fs::path(nueva).parent_path(), ec);
        fs::rename(vieja, nueva, ec);
        if (!ec) return;
        ec.clear();
    }
    fs::create_directories(nueva, ec);
    for (fs::directory_iterator it(vieja, ec), fin; !ec && it != fin; it.increment(ec)) {
        const fs::path a = fs::path(nueva) / it->path().filename();
        std::error_code e2;
        if (fs::exists(a, e2)) {
            if (it->is_directory(e2) && fs::is_directory(a, e2)) mudar(it->path().string(), a.string());
            continue;
        }
        fs::rename(it->path(), a, e2);
    }
    ec.clear();
    if (fs::is_empty(vieja, ec) && !ec) fs::remove(vieja, ec);
}

// Al arrancar: muda lo de antes y deja hechas todas las carpetas, para que se vean al abrir la microSD.
inline void preparar() {
    std::error_code ec;
    mudar("sdmc:/sonidos", "sdmc:/noua_nx/sonidos");
    mudar("sdmc:/wallpapers", kWallpapers);
    mudar("sdmc:/config/noua-nx/mis-imagenes", kImagenes);
    for (const char* c : {kSonidos, kMusica, kWallpapers, kImagenes, kMiniaturas, kPortadas, kFondos, kRegistro})
        std::filesystem::create_directories(c, ec);
}

// Una guía en la carpeta, en el idioma de noua nx ("es", "en" o "pt"); se escribe si no está.
inline void guia(const std::string& idioma) {
    const std::string r = std::string(kRaiz) + "/LEEME.txt";
    std::error_code ec;
    if (std::filesystem::exists(r, ec)) return;
    const char* t = idioma == "en" ?
        "noua nx: everything you add yourself goes in this folder.\n\n"
        "sonidos/     menu sound packs (one folder per pack, with .wav files)\n"
        "musica/      background music for the home screen (.mp3, .ogg, .flac or .wav)\n"
        "wallpapers/  wallpapers (.jpg or .png)\n"
        "imagenes/    loose pictures to choose from a game's options\n"
        "  miniaturas/  portadas/  fondos/\n"
        "             each game's thumbnail, cover and background, named like the game or with its ID,\n"
        "             for example \"Mario Kart 8 Deluxe.png\" or \"0100152000022000.jpg\".\n"
        "             A homebrew: with the name of its .nro. These win over the downloaded ones.\n"
        "registro/    what noua nx writes down to find problems\n"
      : idioma == "pt" ?
        "noua nx: tudo o que você adiciona vai nesta pasta.\n\n"
        "sonidos/     pacotes de sons do menu (uma pasta por pacote, com arquivos .wav)\n"
        "musica/      música de fundo da tela inicial (.mp3, .ogg, .flac ou .wav)\n"
        "wallpapers/  papéis de parede (.jpg ou .png)\n"
        "imagenes/    imagens soltas para escolher nas opções de um jogo\n"
        "  miniaturas/  portadas/  fondos/\n"
        "             a miniatura, a capa e o fundo de cada jogo, com o nome do jogo ou o seu ID,\n"
        "             por exemplo \"Mario Kart 8 Deluxe.png\" ou \"0100152000022000.jpg\".\n"
        "             Um homebrew: com o nome do seu .nro. Estas têm prioridade sobre as baixadas.\n"
        "registro/    o que o noua nx anota para encontrar problemas\n"
      :
        "noua nx: todo lo que pones tú va en esta carpeta.\n\n"
        "sonidos/     paquetes de sonidos del menú (una carpeta por paquete, con archivos .wav)\n"
        "musica/      música de fondo de la pantalla de inicio (.mp3, .ogg, .flac o .wav)\n"
        "wallpapers/  fondos de pantalla (.jpg o .png)\n"
        "imagenes/    imágenes sueltas para elegir desde las opciones de un juego\n"
        "  miniaturas/  portadas/  fondos/\n"
        "             la miniatura, la portada y el fondo de cada juego, con el nombre del juego o su ID,\n"
        "             por ejemplo \"Mario Kart 8 Deluxe.png\" o \"0100152000022000.jpg\".\n"
        "             Un homebrew: con el nombre de su .nro. Estas van antes que las descargadas.\n"
        "registro/    lo que noua nx anota para encontrar errores\n";
    std::ofstream(r, std::ios::binary) << t;
}

// Una ruta guardada en los ajustes que apuntaba a una carpeta vieja.
inline std::string rutaNueva(const std::string& r) {
    for (const auto& [de, a] : {std::pair<const char*, const char*>{"sdmc:/wallpapers", kWallpapers}, {"sdmc:/config/noua-nx/mis-imagenes", kImagenes}})
        if (r.rfind(de, 0) == 0) return a + r.substr(std::string(de).size());
    return r;
}

// Para comparar nombres de archivo con nombres de juegos: minúsculas, sin acentos, sin espacios ni signos.
inline std::string clave(const std::string& n) {
    std::string r;
    for (std::size_t i = 0; i < n.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(n[i]);
        if (c == 0xC3 && i + 1 < n.size()) { // á é í ó ú ü ñ (y sus mayúsculas), en UTF-8
            const unsigned char d = static_cast<unsigned char>(n[++i]) | 0x20;
            const char* m = d == 0xA1 ? "a" : d == 0xA9 ? "e" : d == 0xAD ? "i" : d == 0xB3 ? "o" : d == 0xBA || d == 0xBC ? "u" : d == 0xB1 ? "n" : d == 0xA7 ? "c" : d == 0xA3 || d == 0xA2 || d == 0xA0 ? "a" : d == 0xB5 || d == 0xB4 ? "o" : d == 0xAA ? "e" : "";
            r += m;
            continue;
        }
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r += static_cast<char>(c);
    }
    return r;
}

// La imagen puesta a mano para un juego en una de las carpetas de imagenes/: por su ID (16 cifras hexadecimales),
// por su nombre o, si es un homebrew, por el nombre de su .nro. "" si no hay. Lo que hay en cada carpeta se lee a lo
// más cada 5 s (lo llaman los hilos de las imágenes).
inline std::string manual(const char* carpeta, std::uint64_t id, const std::string& nombre, const std::string& nro) {
    namespace fs = std::filesystem;
    struct Indice { std::map<std::string, std::string> por; std::chrono::steady_clock::time_point leido{}; bool hay = false; };
    static std::mutex mu;
    static std::map<std::string, Indice> todos;
    std::lock_guard<std::mutex> lk(mu);
    Indice& x = todos[carpeta];
    const auto ahora = std::chrono::steady_clock::now();
    if (!x.hay || ahora - x.leido > std::chrono::seconds(5)) {
        x.por.clear();
        x.hay = true;
        x.leido = ahora;
        std::error_code ec;
        for (fs::directory_iterator it(carpeta, ec), fin; !ec && it != fin; it.increment(ec)) {
            std::string ext = it->path().extension().string();
            for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp") continue;
            const std::string k = clave(it->path().stem().string());
            if (!k.empty()) x.por.emplace(k, it->path().string());
        }
    }
    if (x.por.empty()) return {};
    char h[17];
    std::snprintf(h, sizeof h, "%016llx", static_cast<unsigned long long>(id));
    for (const std::string& k : {std::string(h), clave(nombre), nro.empty() ? std::string() : clave(fs::path(nro).stem().string())}) {
        if (k.empty()) continue;
        if (const auto i = x.por.find(k); i != x.por.end()) return i->second;
    }
    return {};
}

} // namespace noua::carpetas
