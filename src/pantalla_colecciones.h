// Ventana de colecciones: marcar en cuales esta un juego, crear una nueva y borrar las propias.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "biblioteca.h"
#include "dibujo.h"

inline std::string nombreColeccion(const std::string& clave, bool es) {
    if (clave == Biblioteca::PENDIENTES) return es ? "Pendientes" : "Backlog";
    if (clave == Biblioteca::TERMINADOS) return es ? "Terminados" : "Finished";
    return clave;
}

class PantallaColecciones {
public:
    bool abierta = false, nombrando = false;
    Biblioteca* bib = nullptr;

    void abrir(const std::string& juegoId) {       // "" = solo crear una coleccion
        id = juegoId;
        fila = 0;
        borrando.clear();
        abierta = true;
        nombrando = false;
        if (id.empty()) nombrar();
    }
    void cerrar() {
        if (nombrando) SDL_StopTextInput();
        abierta = nombrando = false;
    }

    void texto(const char* t) {
        if (nombrando && nombre.size() + SDL_strlen(t) <= 40) nombre += t;
    }
    void borrarLetra() {
        while (!nombre.empty()) {
            const unsigned char c = nombre.back();
            nombre.pop_back();
            if ((c & 0xC0) != 0x80) break;
        }
    }

    void mover(int dir) {                           // 3 arriba, 4 abajo
        if (nombrando || dir < 3) return;
        const int n = filas();
        fila = (fila + (dir == 3 ? n - 1 : 1)) % n;
        borrando.clear();
    }

    void aceptar() {
        if (nombrando) {
            const std::string clave = bib->crearColeccion(nombre);
            if (clave.empty()) return;              // falta el nombre
            Juego* g = juego();
            if (g && !Biblioteca::en(*g, clave)) bib->alternar(*g, clave);
            if (!g) { cerrar(); return; }
            SDL_StopTextInput();
            nombrando = false;
            const std::vector<std::string> v = bib->todasColecciones();
            fila = (int)(std::find(v.begin(), v.end(), clave) - v.begin());
            return;
        }
        const std::vector<std::string> v = bib->todasColecciones();
        if (fila < (int)v.size()) { if (Juego* g = juego()) bib->alternar(*g, v[fila]); }
        else if (fila == (int)v.size()) nombrar();
        else cerrar();
        borrando.clear();
    }

    void volver() {
        if (nombrando && juego()) { SDL_StopTextInput(); nombrando = false; }
        else cerrar();
    }

    // Borrar una coleccion propia: hay que pedirlo dos veces seguidas
    void borrar() {
        if (nombrando) return;
        const std::vector<std::string> v = bib->todasColecciones();
        if (fila < 2 || fila >= (int)v.size()) return;
        if (borrando != v[fila]) { borrando = v[fila]; return; }
        bib->borrarColeccion(borrando);
        borrando.clear();
    }

    template <class Zona>
    void dibujar(Dibujo& d, float W, float H, bool es, bool mando, const std::string& si, const std::string& no,
                 const std::string& quitar, Zona zona) {
        const SDL_Color blanco = {255, 255, 255, 255}, tenue = {255, 255, 255, 150};
        auto centrado = [&](const std::string& s, float y, float tam, SDL_Color c, bool bold) {
            d.texto(s, (W - d.medir(s, tam, bold)) / 2, y, tam, c, bold);
        };
        d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 244});
        zona(0, 0, W, H, [](int) {});               // nada de lo que queda detras se puede pulsar
        Juego* g = juego();
        const float x = W / 2 - 210, ancho = 420;
        if (nombrando) {
            const float y = H / 2 - 90;
            centrado(es ? u8"Nueva colección" : "New collection", y, 28, blanco, true);
            d.caja(x, y + 56, ancho, 44, 22, {255, 255, 255, 40});
            d.borde(x, y + 56, ancho, 44, 22, 1.5f, {255, 255, 255, 170});
            d.texto(nombre, x + 20, y + 68, 16, blanco, true);
            d.caja(x + 22 + d.medir(nombre, 16, true), y + 68, 1.5f, 20, 1, blanco);
            d.caja(W / 2 - 130, y + 120, 120, 38, 19, blanco);
            d.texto(es ? "Crear" : "Create", W / 2 - 70 - d.medir(es ? "Crear" : "Create", 15, true) / 2, y + 128, 15, {17, 17, 17, 255}, true);
            zona(W / 2 - 130, y + 120, 120, 38, [this](int) { aceptar(); });
            d.caja(W / 2 + 10, y + 120, 120, 38, 19, {255, 255, 255, 34});
            d.texto(es ? "Cancelar" : "Cancel", W / 2 + 70 - d.medir(es ? "Cancelar" : "Cancel", 15, true) / 2, y + 128, 15, blanco, true);
            zona(W / 2 + 10, y + 120, 120, 38, [this](int) { volver(); });
            centrado(mando ? (es ? u8"Escribe el nombre con el teclado  ·  " : u8"Type the name on the keyboard  ·  ") + si +
                                 (es ? ": crear  ·  " : ": create  ·  ") + no + (es ? ": volver" : ": back")
                           : std::string(es ? u8"Escribe el nombre  ·  Enter: crear  ·  Esc: volver"
                                            : u8"Type the name  ·  Enter: create  ·  Esc: back"),
                     y + 180, 13, tenue, false);
            return;
        }
        const std::vector<std::string> v = bib->todasColecciones();
        const int n = filas(), visibles = std::min(n, 8);
        fila = std::clamp(fila, 0, n - 1);
        primera = std::clamp(primera, std::max(0, fila - visibles + 1), std::min(fila, n - visibles));
        const float y0 = H / 2 - visibles * 25 + 20;
        centrado(es ? "Colecciones" : "Collections", y0 - 78, 28, blanco, true);
        if (g) centrado(g->nombre.size() > 60 ? g->nombre.substr(0, g->nombre.find_last_of(' ', 60)) + "..." : g->nombre, y0 - 38, 15, tenue, false);
        for (int k = 0; k < visibles; ++k) {
            const int i = primera + k;
            const float y = y0 + k * 50.f;
            const bool on = i == fila;
            d.caja(x, y, ancho, 42, 21, {255, 255, 255, (Uint8)(on ? 70 : 30)});
            if (on) d.borde(x, y, ancho, 42, 21, 2, blanco);
            zona(x, y, ancho, 42, [this, i](int) { fila = i; aceptar(); });
            if (i >= (int)v.size()) {
                const std::string s = i == (int)v.size() ? (es ? u8"+  Nueva colección" : "+  New collection") : (es ? "Listo" : "Done");
                centrado(s, y + 10, 16, blanco, true);
                continue;
            }
            const bool dentro = g && Biblioteca::en(*g, v[i]);
            d.borde(x + 18, y + 12, 18, 18, 5, 1.5f, {255, 255, 255, 190});
            if (dentro) d.caja(x + 22, y + 16, 10, 10, 3, blanco);
            d.texto(nombreColeccion(v[i], es), x + 50, y + 10, 16, blanco, true);
            if (i < 2) continue;
            if (borrando == v[i]) {
                const std::string s = es ? u8"¿Borrar? Pulsa otra vez" : "Delete? Press again";
                d.texto(s, x + ancho - 50 - d.medir(s, 12, true), y + 13, 12, {255, 184, 76, 255}, true);
            }
            d.texto(u8"×", x + ancho - 34, y + 7, 20, tenue, true);
            zona(x + ancho - 44, y, 44, 42, [this, i](int) { if (fila != i) { fila = i; borrando.clear(); } borrar(); });
        }
        const std::string pie = mando ? si + (es ? ": marcar  ·  " : ": tick  ·  ") + quitar + (es ? ": borrar  ·  " : ": delete  ·  ") + no + (es ? ": volver" : ": back")
                                      : std::string(es ? u8"Enter o clic: marcar  ·  Supr: borrar  ·  Esc: volver"
                                                       : u8"Enter or click: tick  ·  Del: delete  ·  Esc: back");
        centrado(pie, y0 + visibles * 50.f + 6, 13, tenue, false);
    }

private:
    std::string id, nombre, borrando;
    int fila = 0, primera = 0;
    int filas() const { return (int)bib->todasColecciones().size() + 2; }     // + nueva + listo
    Juego* juego() const {
        for (Juego& g : bib->juegos) if (g.id == id) return &g;
        return nullptr;
    }
    void nombrar() {
        nombrando = true;
        nombre.clear();
        borrando.clear();
        SDL_StartTextInput();
    }
};
