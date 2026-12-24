// Elegir en que ranura guardar o cargar, con la miniatura y la fecha de cada una.
#pragma once
#include <SDL.h>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include "dibujo.h"
#include "emulador.h"
#include "stb_image.h"

class PantallaRanuras {
public:
    using Zona = std::function<void(float, float, float, float, std::function<void(int)>)>;
    static constexpr int COLUMNAS = 3;

    bool abierta = false, paraGuardar = false;
    int elegida = 0;

    // Fecha del estado ("23/12  17:05"), o vacio si la ranura esta libre
    static std::string fecha(const std::string& archivo) {
        namespace fs = std::filesystem;
        std::error_code ec;
        const auto t = fs::last_write_time(fs::u8path(archivo), ec);
        if (ec) return "";
        const auto reloj = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        const std::time_t s = std::chrono::system_clock::to_time_t(reloj);
        char texto[32] = "";
        if (const std::tm* h = std::localtime(&s)) std::strftime(texto, sizeof texto, "%d/%m  %H:%M", h);
        return texto;
    }

    void abrir(SDL_Renderer* r, const Emulador& emu, bool guardar) {
        cerrar();
        paraGuardar = guardar;
        elegida = emu.ranura;
        for (int i = 0; i < Emulador::RANURAS; ++i) {
            cuando[i] = fecha(emu.archivoRanura(i));
            if (cuando[i].empty()) continue;
            std::ifstream f(std::filesystem::u8path(emu.fotoRanura(i)), std::ios::binary);
            const std::string b{std::istreambuf_iterator<char>(f), {}};
            if (b.empty()) continue;
            int w = 0, h = 0, n = 0;
            unsigned char* im = stbi_load_from_memory((const unsigned char*)b.data(), (int)b.size(), &w, &h, &n, 4);
            if (!im) continue;
            foto[i] = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
            if (foto[i]) {
                SDL_UpdateTexture(foto[i], nullptr, im, w * 4);
                SDL_SetTextureScaleMode(foto[i], SDL_ScaleModeLinear);
                ancho[i] = w;
                alto[i] = h;
            }
            stbi_image_free(im);
        }
        abierta = true;
    }

    void cerrar() {
        for (int i = 0; i < Emulador::RANURAS; ++i) {
            if (foto[i]) SDL_DestroyTexture(foto[i]);
            foto[i] = nullptr;
            cuando[i].clear();
        }
        abierta = false;
    }

    bool ocupada(int i) const { return !cuando[i].empty(); }

    void mover(int dir) {          // 1 izquierda, 2 derecha, 3 arriba, 4 abajo
        const int n = Emulador::RANURAS;
        const int paso = dir == 1 ? n - 1 : dir == 2 ? 1 : dir == 3 ? n - COLUMNAS : COLUMNAS;
        elegida = (elegida + paso) % n;
    }

    void dibujar(Dibujo& d, float W, float H, bool es, const std::string& ayuda, const Zona& zona,
                 const std::function<void(int)>& elegir) {
        const SDL_Color blanco = {255, 255, 255, 255}, gris = {255, 255, 255, 150};
        auto centrado = [&](const std::string& s, float cx, float y, float tam, SDL_Color c, bool bold) {
            d.texto(s, cx - d.medir(s, tam, bold) / 2, y, tam, c, bold);
        };
        const float cw = 264, ch = 222, hueco = 18;
        const float x0 = (W - COLUMNAS * cw - (COLUMNAS - 1) * hueco) / 2, y0 = H / 2 - ch - hueco / 2 + 12;
        centrado(paraGuardar ? (es ? "Guardar estado" : "Save state") : (es ? "Cargar estado" : "Load state"),
                 W / 2, y0 - 52, 28, blanco, true);
        for (int i = 0; i < Emulador::RANURAS; ++i) {
            const float x = x0 + (i % COLUMNAS) * (cw + hueco), y = y0 + (i / COLUMNAS) * (ch + hueco);
            d.caja(x, y, cw, ch, 14, {255, 255, 255, (Uint8)(i == elegida ? 60 : 24)});
            if (i == elegida) d.borde(x, y, cw, ch, 14, 2.5f, blanco);
            const float mw = 240, mh = 180, mx = x + 12, my = y + 10;
            d.caja(mx, my, mw, mh, 6, {0, 0, 0, 170});
            if (foto[i]) {                       // entera, sin deformar
                const float k = std::min(mw / ancho[i], mh / alto[i]), w = ancho[i] * k, h = alto[i] * k;
                d.imagen(foto[i], mx + (mw - w) / 2, my + (mh - h) / 2, w, h);
            } else {
                centrado(ocupada(i) ? (es ? "Sin miniatura" : "No picture") : (es ? u8"Vacía" : "Empty"),
                         mx + mw / 2, my + mh / 2 - 9, 15, gris, false);
            }
            d.texto((es ? "Ranura " : "Slot ") + std::to_string(i + 1), x + 14, y + 196, 14, blanco, true);
            d.texto(cuando[i], x + cw - 14 - d.medir(cuando[i], 13, false), y + 197, 13, gris);
            zona(x, y, cw, ch, [elegir, i](int) { elegir(i); });
        }
        centrado(ayuda, W / 2, y0 + 2 * ch + hueco + 14, 13, gris, false);
    }

private:
    SDL_Texture* foto[Emulador::RANURAS] = {};
    int ancho[Emulador::RANURAS] = {}, alto[Emulador::RANURAS] = {};
    std::string cuando[Emulador::RANURAS];
};
