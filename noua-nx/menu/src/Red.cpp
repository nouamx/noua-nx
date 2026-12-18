#include "Red.hpp"
#include "DebugLog.hpp"
#include <curl/curl.h>
#include <mutex>
#include <switch.h>

namespace red {
namespace {
std::mutex g_mu;
bool g_nifm = false, g_sock = false, g_curl = false;
void soltar() {
    if (g_curl) curl_global_cleanup();
    if (g_sock) socketExit();
    if (g_nifm) nifmExit();
    g_curl = g_sock = g_nifm = false;
}
}
bool abrir() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_curl) return true;
    Result rc = nifmInitialize(NifmServiceType_User);
    g_nifm = R_SUCCEEDED(rc);
    if (g_nifm) {
        SocketInitConfig cfg = *socketGetDefaultInitConfig();
        cfg.num_bsd_sessions = 6; // cada poll() que espera ocupa una
        rc = socketInitialize(&cfg);
        g_sock = R_SUCCEEDED(rc);
    }
    if (g_sock) g_curl = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    if (!g_curl) { DebugLog::log("[red] no abrio rc=0x%X", rc); soltar(); }
    return g_curl;
}
void cerrar() {
    std::lock_guard<std::mutex> lk(g_mu);
    soltar();
}
}
