// Ventana de opciones: se usa para cambiar portadas y para las carpetas de videos y musica.
#pragma once
#include <SDL.h>
#include <functional>
#include <string>
#include <vector>
#include "dibujo.h"

class PantallaMenu {
public:
    bool abierta = false, nombrando = false;
    bool cuadrada = false;                       // la vista previa de musica
    std::string titulo, nota, nombre;            // nombre: lo que se esta escribiendo
    std::vector<std::string> opciones;
    int fila = 0;

    void abrir(const std::string& t) {
        abierta = true;
        nombrando = false;
        cuadrada = false;
        titulo = t;
        nota.clear();
        fila = 0;
    }
    void cerrar() { dejarDeNombrar(); abierta = false; }
    void nombrar(const std::string& inicial) {
        nombrando = true;
        nombre = inicial;
        SDL_StartTextInput();
    }
    void dejarDeNombrar() {
        if (nombrando) SDL_StopTextInput();
        nombrando = false;
    }
    void texto(const char* t) {
        if (nombrando && nombre.size() + SDL_strlen(t) <= 80) nombre += t;
    }
    void borrarLetra() {
        while (!nombre.empty()) {
            const unsigned char c = nombre.back();
            nombre.pop_back();
            if ((c & 0xC0) != 0x80) break;
        }
    }
    void mover(int paso) {
        const int n = (int)opciones.size();
        if (n && !nombrando) fila = (fila + paso + n) % n;
    }

    // "vista" es la portada actual (puede no haber); zona registra lo que se puede pulsar
    template <class Zona>
    void dibujar(Dibujo& d, float W, float H, const std::string& ayuda, const std::string& pregunta, SDL_Texture* vista,
                 Zona zona, std::function<void(int)> pulsada) {
        const SDL_Color blanco = {255, 255, 255, 255}, gris = {255, 255, 255, 165};
        d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 242});
        zona(0, 0, W, H, [](int) {});            // nada de lo que queda detras se puede pulsar
        // Si no caben todas, se ven las de alrededor de la elegida
        const int n = (int)opciones.size(), caben = std::max(3, std::min(n, (int)((H - 150) / 50)));
        const int desde = std::max(0, std::min(fila - caben / 2, n - caben));
        const float ancho = 520, alto = 118 + (float)std::min(n, caben) * 50;
        const float total = ancho + (vista ? 270.f : 0.f);
        float x = (W - total) / 2;
        const float y = (H - alto) / 2;
        if (vista) {
            const float alta = cuadrada ? 230.f : 345.f;
            d.imagen(vista, x, H / 2 - alta / 2, 230, alta);
            x += 270;
        }
        d.corrido(titulo, x, y, ancho, 26, blanco, true);
        d.corrido(nota, x, y + 40, ancho, 13, gris);
        float yb = y + 74;
        if (nombrando) {
            d.texto(pregunta, x, yb, 14, gris);
            d.caja(x, yb + 26, ancho, 44, 22, {255, 255, 255, 40});
            std::string s = nombre;
            while (!s.empty() && d.medir(s, 17, false) > ancho - 50) { size_t i = 0; siguienteCodigo(s, i); s.erase(0, i); }
            d.texto(s, x + 20, yb + 36, 17, blanco);
            d.caja(x + 22 + d.medir(s, 17, false), yb + 38, 1.5f, 20, 1, blanco);
            d.texto(ayuda, x, yb + 86, 13, gris);
            return;
        }
        if (n > caben) {
            const float todo = caben * 50 - 10, barra = todo * caben / n;
            d.caja(x + ancho + 12, yb, 4, todo, 2, {255, 255, 255, 24});
            d.caja(x + ancho + 12, yb + (todo - barra) * desde / (n - caben), 4, barra, 2, {255, 255, 255, 120});
        }
        for (int i = desde; i < n && i < desde + caben; ++i, yb += 50) {
            const bool on = i == fila;
            d.caja(x, yb, ancho, 40, 20, {255, 255, 255, (Uint8)(on ? 70 : 30)});
            if (on) d.borde(x, yb, ancho, 40, 20, 2, blanco);
            d.corrido(opciones[i], x + 22, yb + 10, ancho - 44, 15, blanco, true, on);
            zona(x, yb, ancho, 40, [this, i, pulsada](int) { fila = i; pulsada(i); });
        }
        d.texto(ayuda, x, yb + 8, 13, {255, 255, 255, 140});
    }

    static std::string recortado(Dibujo& d, std::string s, float tam, bool bold, float tope) {
        if (d.medir(s, tam, bold) <= tope) return s;
        while (!s.empty() && d.medir(s + "...", tam, bold) > tope) {
            while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + "...";
    }
};
