// Primitivas de dibujo: texto, rectangulos redondeados, sombras y portadas.
#pragma once
#include <SDL.h>
#include <map>
#include <string>
#include <vector>
#include "stb_truetype.h"

uint32_t siguienteCodigo(const std::string& s, size_t& i);
SDL_Color hsl(float h, float s, float l, Uint8 a = 255);

struct Fuente {
    std::vector<unsigned char> datos;
    stbtt_fontinfo info{};
    bool cargar(const std::vector<std::string>& rutas);
    float ancho(const std::string& t, float px, float espaciado = 0) const;
};

class Dibujo {
public:
    SDL_Renderer* r = nullptr;
    float escala = 1;          // pixeles por unidad logica
    Fuente normal, negrita;

    bool iniciar(SDL_Renderer* render);
    void cambiarEscala(float e);
    void liberar();

    // Todas las medidas en unidades logicas
    float medir(const std::string& t, float tam, bool bold, float espaciado = 0) const;
    void texto(const std::string& t, float x, float y, float tam, SDL_Color c, bool bold = false, float espaciado = 0);
    void caja(float x, float y, float w, float h, float radio, SDL_Color c);
    void borde(float x, float y, float w, float h, float radio, float grosor, SDL_Color c);
    void sombra(float x, float y, float w, float h, Uint8 alfa);
    void estrella(float x, float y, float tam, SDL_Color c, bool llena);
    void fondo(float matiz, float wl, float hl);
    SDL_Texture* portada(const char* nombre, const char* sistema, int matiz, int forma,
                         const std::string& archivo = std::string());
    void imagen(SDL_Texture* t, float x, float y, float w, float h, Uint8 alfa = 255, Uint8 luz = 255);

private:
    struct Texto { SDL_Texture* tex; int w, h; };
    std::map<std::string, Texto> textosCache;
    std::map<std::string, SDL_Texture*> portadas;
    std::map<std::pair<int,int>, SDL_Texture*> formas;   // (radio, grosor) en pixeles
    SDL_Texture* halo = nullptr;
    SDL_Texture* mancha = nullptr;
    SDL_Texture* astro[2] = {nullptr, nullptr};   // contorno y rellena

    SDL_Texture* esquina(int radio, int grosor);
    void formaRedonda(float x, float y, float w, float h, float radio, int grosor, SDL_Color c);
};
