// Pregunta a GitHub si hay una version nueva del launcher. No descarga ni instala nada.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include "json.h"
#include "red.h"

#ifndef VZ_VERSION
#define VZ_VERSION "0.0"            // la pone CMake a partir de version.txt
#endif

const char* const GITHUB_AUTOR = "https://github.com/Ovejoide";
const char* const GITHUB_REPO = "https://github.com/Ovejoide/Vizziuz-Launcher";
const char* const GITHUB_DESCARGA = "https://github.com/Ovejoide/Vizziuz-Launcher/releases/latest";

class Actualizador {
public:
    enum Estado { SIN_BUSCAR, BUSCANDO, AL_DIA, HAY_NUEVA, SIN_PUBLICAR, FALLO };

    // En un hilo aparte; si ya hay una busqueda en curso no hace nada
    void buscar() {
        if (estado() == BUSCANDO) return;
        d = std::make_shared<Datos>();
        d->estado = BUSCANDO;
        // El hilo va suelto y solo toca sus propios datos: cerrar el launcher no espera a la red
        std::thread([datos = d] { consultar(*datos); }).detach();
    }
    Estado estado() const { return (Estado)d->estado.load(); }
    std::string version() const { return estado() == HAY_NUEVA ? d->version : std::string(); }

    // "v1.10" es mas nueva que "1.9"
    static bool masNueva(const std::string& remota, const std::string& local) { return partes(remota) > partes(local); }

private:
    struct Datos { std::atomic<int> estado{SIN_BUSCAR}; std::string version; };
    std::shared_ptr<Datos> d = std::make_shared<Datos>();

    static std::array<long, 4> partes(const std::string& s) {
        std::array<long, 4> p{};
        size_t i = s.find_first_of("0123456789");
        for (int k = 0; k < 4 && i < s.size(); ++k) {
            for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) p[k] = std::min(p[k] * 10 + (s[i] - '0'), 1000000L);
            if (i >= s.size() || s[i] != '.') break;
            ++i;
        }
        return p;
    }

    static void consultar(Datos& datos) {
        std::string url = "https://api.github.com/repos/Ovejoide/Vizziuz-Launcher/releases/latest";
#ifndef _WIN32
        if (const char* prueba = std::getenv("VZ_ACTUALIZAR_URL")) url = prueba;     // solo para probar
#endif
        const Respuesta r = http(url, {"Accept: application/vnd.github+json"}, nullptr, "VizziuzLauncher/" VZ_VERSION);
        if (r.estado == 404) { datos.estado = SIN_PUBLICAR; return; }
        const std::string etiqueta = r.estado == 200 ? Json::leer(r.cuerpo)["tag_name"].str : std::string();
        if (etiqueta.find_first_of("0123456789") == std::string::npos) { datos.estado = FALLO; return; }
        if (!masNueva(etiqueta, VZ_VERSION)) { datos.estado = AL_DIA; return; }
        datos.version = etiqueta.substr(etiqueta.find_first_of("0123456789"), 20);
        datos.estado = HAY_NUEVA;                       // despues de la version: es lo que la publica
    }
};
