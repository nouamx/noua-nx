// noua nx: busca una versión nueva, la baja y la deja lista. La instala el servicio al encender
// (comun/ota_instalar.hpp). No usa nada propio de la consola: se prueba también en una computadora.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>

namespace ota {

struct Version {
    std::string nombre, url, sha, notas;
    std::uint64_t tam = 0;
};
struct Lugar {
    std::string raiz;   // "sdmc:"
    std::string certs;  // carpeta con los certificados, "" = los del sistema
    std::atomic<bool>* corta = nullptr;
};

// La computadora de casa que está repartiendo una versión (herramientas/repartir.py): pregunta a toda la
// red y devuelve su dirección. `red` es la dirección de difusión, además de 255.255.255.255. "" = nadie.
std::string computadora(const std::string& red, const std::atomic<bool>* corta = nullptr);
inline constexpr int kPuerto = 48211;
inline constexpr const char* kClave = "/switch/noua-nx/clave-ota.txt"; // por http, el paquete va firmado con ella
inline constexpr const char* kGitHub = "nouamx/noua-nx"; // de donde se actualiza quien no tiene clave: no reparte desde su computadora
// La IP de una computadora, "usuario/repositorio" de GitHub, o una dirección completa. "" = no vale.
std::string direccion(const std::string& fuente);
bool masNueva(const std::string& una, const std::string& otra); // "v1.2.0" > "1.1.9"
// Lo último publicado en la fuente. "" = bien; si no, por qué no.
std::string buscar(const std::string& fuente, const Lugar& l, Version& v);
// La baja (siguiendo donde se quedó), comprueba su huella y la deja lista para el próximo encendido.
std::string bajar(const Version& v, const Lugar& l, std::atomic<int>& porciento);

} // namespace ota
