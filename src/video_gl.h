// Contexto OpenGL aparte para los nucleos que dibujan con la tarjeta de video (N64). El nucleo
// pinta en un marco fuera de pantalla y de ahi se copia la imagen a la ventana del launcher.
#pragma once
#include "libretro.h"
#include <SDL.h>
#include <cstdint>
#include <vector>

class VideoGL {
public:
    ~VideoGL() { destruir(); }
    bool crear(const retro_hw_render_callback& pedido);   // false si la tarjeta no da la version pedida
    void destruir();
    void activar();                                       // antes de llamar al nucleo
    bool tamano(int ancho, int alto);                     // tamano maximo de la imagen
    unsigned marco() const { return fbo; }
    const uint32_t* leer(int ancho, int alto);            // XRGB8888, filas en el orden de OpenGL

private:
    SDL_Window* ventana = nullptr;
    SDL_GLContext contexto = nullptr;
    unsigned fbo = 0, color = 0, fondo = 0;
    int maxW = 0, maxH = 0;
    bool conStencil = false;
    std::vector<uint32_t> pixeles;
};
