#include "Audio.hpp"
#include "Duracion.hpp"

#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <nxui/core/ThreadPool.hpp>
#include <switch.h>

#include <algorithm>
#include <atomic>
#include <numeric>
#include <random>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>

namespace bib {

namespace {
std::atomic<bool> g_acabo{false}; // la canción terminó (lo dice el hilo del audio)
void SDLCALL acabo() { g_acabo = true; }
std::uint64_t ahoraMs() { return armTicksToNs(armGetSystemTick()) / 1'000'000; }
} // namespace

Audio::Leidos Audio::leer(const Rutas& r) {
    Leidos s;
    for (const auto& [n, rutas] : r)
        for (const std::string& q : rutas) {
            std::ifstream in(q, std::ios::binary | std::ios::ate);
            const std::streamoff tam = in ? static_cast<std::streamoff>(in.tellg()) : 0;
            if (tam < 44 || tam > (3 << 20)) continue; // no está, o no es un sonido corto
            std::vector<unsigned char> b(static_cast<std::size_t>(tam));
            in.seekg(0);
            if (!in.read(reinterpret_cast<char*>(b.data()), tam) || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) continue;
            s.emplace_back(n, std::move(b));
            break;
        }
    return s;
}

void Audio::start(Rutas r) {
    // En otro hilo: abrir el audio detenía la pantalla hasta 80 ms.
    m_job = std::async(std::launch::async, [r = std::move(r)] {
        nxui::moveToWorkerCores();
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
        Abierto a;
        a.s = leer(r);
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) return a;
        Mix_Init(MIX_INIT_OGG | MIX_INIT_MP3 | MIX_INIT_FLAC);
        a.ok = Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 1024) >= 0;
        if (!a.ok) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return a;
    });
}

void Audio::elegir(Rutas r) {
    for (auto& [n, v] : r) m_nuevas[n] = std::move(v);
}

void Audio::update() {
    if (m_job.valid()) {
        if (m_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        Abierto a = m_job.get();
        if (!a.ok) return;
        if (!m_open) {
            m_open = true;
            Mix_AllocateChannels(8);
            Mix_Volume(-1, MIX_MAX_VOLUME);
            Mix_HookMusicFinished(acabo);
            Mix_VolumeMusic(m_vol * MIX_MAX_VOLUME / 100);
        }
        for (auto& [n, b] : a.s) {
            SDL_RWops* rw = SDL_RWFromConstMem(b.data(), static_cast<int>(b.size()));
            Mix_Chunk* c = rw ? Mix_LoadWAV_RW(rw, 1) : nullptr; // (ya convertido: los bytes se pueden ir)
            if (!c) continue;
            const auto i = std::find_if(m_chunks.begin(), m_chunks.end(), [&](const auto& x) { return x.first == n; });
            if (i == m_chunks.end()) m_chunks.emplace_back(n, c);
            else { Mix_FreeChunk(i->second); i->second = c; } // (si estaba sonando, se calla)
        }
    }
    if (m_etJob.valid() && m_etJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        m_etiq.merge(m_etJob.get());
        ++m_leidas;
        conocer(m_pistas); // (si la lista cambió mientras)
    }
    if (!m_open) return;
    // La música: la siguiente se abre en otro hilo (abrir un mp3 lee la tarjeta) y aquí empieza a sonar.
    if (m_mus.valid() && m_mus.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        Mix_Music* m = m_mus.get();
        if (m && !m_pistas.empty() && !m_callada && Mix_FadeInMusic(m, 0, m_desde > 0 ? 400 : 1500) == 0) {
            if (m_desde > 0 && Mix_SetMusicPosition(m_desde) != 0) m_desde = 0;
            if (m_suena) Mix_FreeMusic(m_suena);
            m_suena = m;
            m_llevaba = 0;
            m_empezo = ahoraMs();
            if (m_pausada) { Mix_PauseMusic(); m_llevaba = 0; m_empezo = 0; }
        } else if (m) {
            Mix_FreeMusic(m);
            if (!m_pistas.empty() && !m_callada) { m_desde = 0; siguiente(); } // no se pudo: la que sigue
        }
    }
    if (g_acabo.exchange(false) && !m_pistas.empty() && !m_callada) { m_desde = 0; siguiente(); }
    if (!m_nuevas.empty()) {
        m_job = std::async(std::launch::async, [r = std::move(m_nuevas)] {
            nxui::moveToWorkerCores();
            svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
            return Abierto{true, leer(r)};
        });
        m_nuevas.clear();
    } else if (!m_prueba.empty()) { play(m_prueba.c_str()); m_prueba.clear(); }
}

void Audio::stop() {
    if (m_etJob.valid()) m_etJob.wait();
    if (m_job.valid() && m_job.get().ok) m_open = true;
    if (m_mus.valid()) if (Mix_Music* m = m_mus.get()) Mix_FreeMusic(m);
    if (!m_open) return;
    Mix_HookMusicFinished(nullptr);
    Mix_HaltMusic();
    if (m_suena) { Mix_FreeMusic(m_suena); m_suena = nullptr; }
    Mix_HaltChannel(-1);
    for (auto& [n, c] : m_chunks) Mix_FreeChunk(c);
    m_chunks.clear();
    Mix_CloseAudio();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    m_open = false;
}

void Audio::setSounds(bool on) { m_on = on; }

void Audio::play(const char* s) {
    if (!m_open || !m_on) return;
    for (auto& [n, c] : m_chunks)
        if (n == s) { Mix_PlayChannel(-1, c, 0); return; }
}

void Audio::musica(std::vector<std::string> pistas, int primera, double desde) {
    if (pistas == m_pistas && m_suena) return;
    m_pistas = std::move(pistas);
    m_callada = false;
    if (m_open) { Mix_HaltMusic(); g_acabo = false; }
    if (m_suena) { Mix_FreeMusic(m_suena); m_suena = nullptr; }
    m_empezo = 0;
    m_llevaba = 0;
    m_orden.resize(m_pistas.size());
    std::iota(m_orden.begin(), m_orden.end(), 0);
    std::shuffle(m_orden.begin(), m_orden.end(), std::mt19937(static_cast<unsigned>(ahoraMs())));
    if (m_pistas.empty()) { m_pista = -1; return; }
    conocer(m_pistas);
    if (primera >= 0 && primera < static_cast<int>(m_pistas.size())) { // la que sonaba va primero
        std::iter_swap(m_orden.begin(), std::find(m_orden.begin(), m_orden.end(), primera));
        m_desde = desde;
    } else m_desde = 0;
    m_pista = -1;
    siguiente();
}

void Audio::siguiente() {
    if (m_pistas.empty() || m_mus.valid()) return;
    const auto en = std::find(m_orden.begin(), m_orden.end(), m_pista);
    abrir(en == m_orden.end() || en + 1 == m_orden.end() ? m_orden.front() : *(en + 1));
}

void Audio::abrir(int pista) {
    m_pista = pista;
    m_dura = 0;
    m_mus = std::async(std::launch::async, [this, ruta = m_pistas[m_pista]] {
        nxui::moveToWorkerCores();
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
        m_dura = duracionDe(ruta);
        return Mix_LoadMUS(ruta.c_str());
    });
}

void Audio::otra() {
    if (m_pistas.empty() || m_mus.valid()) return;
    m_pUsu = false;
    m_pausada = m_pSis; // la nueva ya suena; la de ahora no vuelve a sonar mientras llega
    m_desde = 0;
    siguiente();
}

void Audio::anterior() {
    if (m_pistas.empty() || m_mus.valid()) return;
    m_pUsu = false;
    if (segundos() > 3 && m_suena) { // otra vez desde el principio
        if (m_open) { Mix_RewindMusic(); if (m_pausada && !m_pSis) Mix_ResumeMusic(); }
        m_pausada = m_pSis;
        m_desde = m_llevaba = 0;
        m_empezo = m_pausada ? 0 : ahoraMs();
        return;
    }
    m_pausada = m_pSis;
    m_desde = 0;
    const auto en = std::find(m_orden.begin(), m_orden.end(), m_pista);
    abrir(en == m_orden.end() || en == m_orden.begin() ? m_orden.back() : *(en - 1));
}

void Audio::tocar(int i) {
    if (i < 0 || i >= static_cast<int>(m_pistas.size()) || m_mus.valid()) return;
    m_pUsu = false;
    m_pausada = m_pSis;
    m_desde = 0;
    abrir(i);
}

void Audio::pausa(bool p) {
    m_pUsu = p;
    aplicaPausa();
}

void Audio::conocer(const std::vector<std::string>& pistas) {
    if (pistas == m_conocidas || m_etJob.valid()) return;
    m_conocidas = pistas;
    std::vector<std::string> faltan;
    for (const auto& r : pistas) if (!m_etiq.contains(r)) faltan.push_back(r);
    if (faltan.empty()) return;
    m_etJob = std::async(std::launch::async, [faltan = std::move(faltan)] {
        nxui::moveToWorkerCores();
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3F); // sin prisa: que no estorbe
        std::map<std::string, Etiq> m;
        for (const auto& r : faltan) { const Etiquetas e = etiquetasDe(r); m[r] = {e.titulo, e.artista}; }
        return m;
    });
}

std::string Audio::titulo(const std::string& ruta) const {
    if (const auto i = m_etiq.find(ruta); i != m_etiq.end() && !i->second.titulo.empty()) return i->second.titulo;
    std::string n = ruta;
    if (const auto b = n.find_last_of('/'); b != std::string::npos) n.erase(0, b + 1);
    if (const auto p = n.find_last_of('.'); p != std::string::npos && p > 0) n.erase(p);
    return n;
}

std::string Audio::artista(const std::string& ruta) const {
    const auto i = m_etiq.find(ruta);
    return i == m_etiq.end() ? std::string() : i->second.artista;
}

void Audio::seguir() {
    if (!m_callada) return;
    m_callada = false;
    if (m_pistas.empty() || m_mus.valid() || m_pista < 0) return;
    m_desde += m_llevaba;
    m_llevaba = 0;
    m_dura = 0;
    m_mus = std::async(std::launch::async, [this, ruta = m_pistas[m_pista]] {
        nxui::moveToWorkerCores();
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
        m_dura = duracionDe(ruta);
        return Mix_LoadMUS(ruta.c_str());
    });
}

std::string Audio::nombrePista() const {
    if (m_pista < 0 || m_pista >= static_cast<int>(m_pistas.size())) return {};
    return titulo(m_pistas[static_cast<size_t>(m_pista)]);
}

double Audio::segundos() const {
    return m_desde + m_llevaba + (m_empezo ? (ahoraMs() - m_empezo) / 1000.0 : 0);
}

void Audio::volumenMusica(int pct) {
    m_vol = std::clamp(pct, 0, 100);
    if (m_open) Mix_VolumeMusic(m_vol * MIX_MAX_VOLUME / 100);
}

void Audio::pausarMusica(bool pausa) {
    m_pSis = pausa;
    aplicaPausa();
}

void Audio::aplicaPausa() {
    const bool pausa = m_pSis || m_pUsu;
    if (pausa == m_pausada) return;
    m_pausada = pausa;
    if (!m_open || !m_suena) return;
    if (pausa) {
        if (m_empezo) m_llevaba += (ahoraMs() - m_empezo) / 1000.0;
        m_empezo = 0;
        Mix_PauseMusic();
    } else {
        m_empezo = ahoraMs();
        Mix_ResumeMusic();
    }
}

void Audio::callarMusica(int ms) {
    if (m_callada) return;
    m_callada = true;
    if (m_empezo) m_llevaba += (ahoraMs() - m_empezo) / 1000.0; // se queda donde iba, para seguir ahí al volver
    m_empezo = 0;
    if (m_open && m_suena) Mix_FadeOutMusic(ms);
}

} // namespace bib
