// Ventana de informacion: version, enlaces de GitHub y busqueda de actualizaciones.
#pragma once
#include <SDL.h>
#include <functional>
#include <string>
#include <vector>
#include "actualizar.h"
#include "dibujo.h"

class PantallaInfo {
public:
    using Zona = std::function<void(float, float, float, float, std::function<void(int)>)>;

    bool abierta = false;
    Actualizador* act = nullptr;

    void abrir() {
        abierta = true;
        elegida = act->estado() == Actualizador::HAY_NUEVA ? DESCARGAR : BUSCAR;
    }
    void cerrar() { abierta = false; }

    void mover(int paso) {                     // -1 sube, 1 baja
        const std::vector<int> v = botones();
        const int n = (int)v.size();
        elegida = v[(posicion(v) + paso + n) % n];
    }
    void aceptar() { const std::vector<int> v = botones(); usar(v[posicion(v)]); }

    void dibujar(Dibujo& d, float W, float H, bool es, const std::string& ayuda, const Zona& zona) {
        const SDL_Color blanco = {255, 255, 255, 255}, gris = {255, 255, 255, 165};
        auto centrado = [&](const std::string& s, float y, float tam, SDL_Color c, bool bold) {
            d.texto(s, (W - d.medir(s, tam, bold)) / 2, y, tam, c, bold);
        };
        const std::vector<int> v = botones();
        float y = (H - (232 + v.size() * 52.f)) / 2;
        centrado("Vizziuz Launcher", y, 32, blanco, true);
        centrado(std::string(es ? u8"Versión " : "Version ") + VZ_VERSION + (es ? u8"  ·  creado por Ovejoide" : u8"  ·  made by Ovejoide"),
                 y + 48, 15, gris, false);

        std::string estado;
        SDL_Color tono = gris;
        switch (act->estado()) {
            case Actualizador::BUSCANDO: estado = es ? "Buscando actualizaciones..." : "Checking for updates..."; break;
            case Actualizador::AL_DIA: estado = es ? u8"Tienes la última versión." : "You have the latest version."; break;
            case Actualizador::HAY_NUEVA:
                estado = (es ? u8"Hay una versión nueva: " : "A new version is available: ") + act->version();
                tono = {255, 215, 120, 255};
                break;
            case Actualizador::SIN_PUBLICAR:
                estado = es ? u8"Todavía no hay versiones publicadas." : "No releases have been published yet.";
                break;
            case Actualizador::FALLO:
                estado = es ? u8"No se pudo comprobar. Revisa tu conexión." : "Could not check. Check your connection.";
                break;
            default: break;
        }
        centrado(estado, y + 86, 14, tono, true);

        const int marcada = v[posicion(v)];
        float yb = y + 124;
        for (int b : v) {
            const float x = W / 2 - 180;
            const bool on = b == marcada;
            d.caja(x, yb, 360, 42, 21, {255, 255, 255, (Uint8)(on ? 70 : 34)});
            if (on) d.borde(x, yb, 360, 42, 21, 2, blanco);
            const std::string s = nombre(b, es);
            centrado(s, yb + 10, 16, blanco, true);
            zona(x, yb, 360, 42, [this, b](int) { elegida = b; usar(b); });
            yb += 52;
        }
        centrado(ayuda, yb + 10, 13, {255, 255, 255, 140}, false);
        // TMDB pide este aviso a quien usa sus datos
        centrado(es ? u8"Videos: datos e imágenes de TMDB (themoviedb.org)." : "Videos: data and images from TMDB (themoviedb.org).",
                 yb + 40, 12, gris, false);
        centrado("This product uses the TMDB API but is not endorsed or certified by TMDB.", yb + 58, 11, {255, 255, 255, 120}, false);
        centrado(es ? u8"Música: carátulas de MusicBrainz y Cover Art Archive." : "Music: covers from MusicBrainz and the Cover Art Archive.",
                 yb + 76, 12, gris, false);
    }

private:
    enum Boton { DESCARGAR, BUSCAR, AUTOR, REPO, CERRAR };
    int elegida = BUSCAR;

    std::vector<int> botones() const {
        std::vector<int> v;
        if (act->estado() == Actualizador::HAY_NUEVA) v.push_back(DESCARGAR);
        v.insert(v.end(), {BUSCAR, AUTOR, REPO, CERRAR});
        return v;
    }
    // Si el boton elegido dejo de existir, el primero
    int posicion(const std::vector<int>& v) const {
        for (size_t i = 0; i < v.size(); ++i) if (v[i] == elegida) return (int)i;
        return 0;
    }
    std::string nombre(int b, bool es) const {
        if (b == DESCARGAR) return (es ? "Descargar " : "Download ") + act->version();
        if (b == BUSCAR) return es ? "Buscar actualizaciones" : "Check for updates";
        if (b == AUTOR) return es ? "GitHub de Ovejoide" : "Ovejoide on GitHub";
        if (b == REPO) return es ? "Repositorio del proyecto" : "Project repository";
        return es ? "Cerrar" : "Close";
    }
    void usar(int b) {
        if (b == DESCARGAR) SDL_OpenURL(GITHUB_DESCARGA);
        else if (b == BUSCAR) act->buscar();
        else if (b == AUTOR) SDL_OpenURL(GITHUB_AUTOR);
        else if (b == REPO) SDL_OpenURL(GITHUB_REPO);
        else cerrar();
    }
};
