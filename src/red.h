// Peticiones por internet (WinHTTP en Windows).
#pragma once
#include <string>
#include <vector>

struct Respuesta { int estado = 0; std::string cuerpo; };     // estado 0 = sin conexion

// Con "envio" es un POST. El agente identifica al programa ante el servidor.
Respuesta http(const std::string& url, const std::vector<std::string>& cabeceras, const std::string* envio = nullptr,
               const char* agente = "VizziuzLauncher/0.4");
