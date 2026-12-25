// Ventana de casillas: meter videos en carpetas propias o canciones en listas.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "dibujo.h"

class PantallaElegir {
public:
    struct Fila { std::string texto, detalle; bool marcada = false; };

    bool abierta = false;

    // nueva: rotulo de la fila que crea una carpeta o lista ("" = no la hay)
    void abrir(const std::string& titulo_, const std::string& nota_, const std::string& nueva_,
               std::vector<Fila> filas_, std::function<void(int, bool)> marcar_, std::function<void()> crear_) {
        titulo = titulo_;
        nota = nota_;
        nueva = nueva_;
        filas = std::move(filas_);
        marcar = std::move(marcar_);
        crear = std::move(crear_);
        fila = primera = 0;
        abierta = true;
    }
    void cerrar() { abierta = false; filas.clear(); }

    void mover(int paso) {
        const int n = total();
        if (std::abs(paso) == 1) fila = (fila + paso + n) % n;
        else fila = std::clamp(fila + paso, 0, n - 1);      // de pagina en pagina
    }

    // Una casilla exclusiva desmarca las demas (un video solo esta en una carpeta)
    bool exclusiva = false;
    void aceptar() {
        if (fila < (int)filas.size()) {
            const bool poner = !filas[fila].marcada;
            if (poner && exclusiva) for (Fila& f : filas) f.marcada = false;
            filas[fila].marcada = poner;
            marcar(fila, poner);
        } else if (!nueva.empty() && fila == (int)filas.size()) { const auto f = crear; cerrar(); f(); }
        else cerrar();
    }

    template <class Zona>
    void dibujar(Dibujo& d, float W, float H, const std::string& pie, const std::string& listo, Zona zona) {
        const SDL_Color blanco = {255, 255, 255, 255}, tenue = {255, 255, 255, 150};
        d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 244});
        zona(0, 0, W, H, [](int) {});               // nada de lo que queda detras se puede pulsar
        const float ancho = 620, x = W / 2 - ancho / 2;
        const int n = total(), visibles = std::min(n, 9);
        fila = std::clamp(fila, 0, n - 1);
        primera = std::clamp(primera, std::max(0, fila - visibles + 1), std::min(fila, n - visibles));
        const float y0 = H / 2 - visibles * 24 + 26;
        d.corrido(titulo, x, y0 - 82, ancho, 28, blanco, true, true, true);
        d.corrido(nota, x, y0 - 40, ancho, 14, tenue, false, true, true);
        for (int k = 0; k < visibles; ++k) {
            const int i = primera + k;
            const float y = y0 + k * 48.f;
            const bool on = i == fila;
            d.caja(x, y, ancho, 40, 20, {255, 255, 255, (Uint8)(on ? 70 : 30)});
            if (on) d.borde(x, y, ancho, 40, 20, 2, blanco);
            zona(x, y, ancho, 40, [this, i](int) { fila = i; aceptar(); });
            if (i >= (int)filas.size()) {
                const std::string& s = !nueva.empty() && i == (int)filas.size() ? nueva : listo;
                d.texto(s, (W - d.medir(s, 15, true)) / 2, y + 10, 15, blanco, true);
                continue;
            }
            const Fila& f = filas[i];
            d.borde(x + 18, y + 11, 18, 18, 5, 1.5f, {255, 255, 255, 190});
            if (f.marcada) d.caja(x + 22, y + 15, 10, 10, 3, blanco);
            const float wd = f.detalle.empty() ? 0 : std::min(200.f, d.medir(f.detalle, 12, false) + 1);
            d.corrido(f.texto, x + 50, y + 10, ancho - 70 - (wd ? wd + 14 : 0), 15, blanco, true, on);
            if (wd) d.corrido(f.detalle, x + ancho - 18 - wd, y + 12, wd, 12, tenue);
        }
        float yf = y0 + visibles * 48.f + 4;
        if (n > visibles) {
            const std::string s = std::to_string(fila + 1) + " / " + std::to_string(n);
            d.texto(s, (W - d.medir(s, 12, false)) / 2, yf, 12, tenue);
            yf += 20;
        }
        d.texto(pie, (W - d.medir(pie, 13, false)) / 2, yf, 13, tenue);
    }

private:
    std::string titulo, nota, nueva;
    std::vector<Fila> filas;
    std::function<void(int, bool)> marcar;
    std::function<void()> crear;
    int fila = 0, primera = 0;
    int total() const { return (int)filas.size() + (nueva.empty() ? 1 : 2); }
};
