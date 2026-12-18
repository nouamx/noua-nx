// Prueba de comun/activar.hpp: desactivar, activar, otro menú puesto y archivos que faltan.
#include <comun/activar.hpp>
#include <cstdio>
#include <cstdlib>
using namespace comun::activar;
#define ES(x) do { if (!(x)) { std::printf("FALLA %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(int, char** v) {
    namespace fs = std::filesystem;
    const std::string r = v[1], f = r + kPuesto;
    auto pon = [](const std::string& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; };
    auto lee = [](const std::string& p) { std::ifstream i(p, std::ios::binary); return std::string{std::istreambuf_iterator<char>(i), {}}; };
    const std::string N("PFS0\0\0noua-servicio\0x", 21);
    fs::remove_all(r); fs::create_directories(fs::path(f).parent_path());
    ES(activar(r) == Fue::Falta); ES(desactivar(r) == Fue::Ya);
    pon(f, N); ES(activar(r) == Fue::Ya);
    ES(desactivar(r) == Fue::Bien); ES(!fs::exists(f)); ES(lee(f + ".apagado") == N);
    ES(desactivar(r) == Fue::Ya);
    ES(activar(r) == Fue::Bien); ES(lee(f) == N); ES(!fs::exists(f + ".apagado"));
    ES(desactivar(r) == Fue::Bien); pon(f, "otro menu"); // instalaron otro mientras tanto
    ES(activar(r) == Fue::Bien); ES(lee(f) == N); ES(lee(f + ".otro") == "otro menu");
    pon(f + ".apagado", "viejo"); ES(desactivar(r) == Fue::Bien); ES(lee(f + ".apagado") == N); // uno viejo no estorba
    pon(f + ".apagado", "roto"); pon(f, "otro menu"); ES(activar(r) == Fue::Falta); ES(lee(f) == "otro menu");
    std::puts("Activar: todo bien");
}
