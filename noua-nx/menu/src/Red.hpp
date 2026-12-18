// noua nx: la red de este proceso (sockets y curl), abierta una sola vez.
#pragma once
namespace red {
bool abrir();   // true si ya se puede usar
void cerrar();
}
