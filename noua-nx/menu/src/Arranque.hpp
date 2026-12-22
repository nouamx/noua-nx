#pragma once
// Cada arranque se mide, paso por paso, en sdmc:/noua_nx/registro/arranque.txt.
#include <switch.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <future>
#include <string>
#include <vector>

namespace noua::arranque {

inline std::uint64_t g_t0 = 0;         // el primer tick del proceso

inline float ms() { return g_t0 ? static_cast<float>(armTicksToNs(armGetSystemTick() - g_t0)) / 1e6f : 0.f; }

} // namespace noua::arranque
