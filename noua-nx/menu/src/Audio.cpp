#include "Audio.hpp"

#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <nxui/core/ThreadPool.hpp>
#include <switch.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>

namespace bib {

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
    if (!m_open) return;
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
    if (m_job.valid() && m_job.get().ok) m_open = true;
    if (!m_open) return;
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

} // namespace bib
