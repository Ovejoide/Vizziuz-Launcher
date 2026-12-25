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
    void olvidarPortadas();           // alguna imagen cambio en disco

    // Todas las medidas en unidades logicas
    float medir(const std::string& t, float tam, bool bold, float espaciado = 0) const;
    void texto(const std::string& t, float x, float y, float tam, SDL_Color c, bool bold = false, float espaciado = 0);
    // Textos que no caben: se desplazan solos mientras "anima" sea cierto
    bool anima = true;
    void nuevoCuadro();                              // una vez al empezar a dibujar
    Uint32 proximoCambio() const { return cambio; }  // ms hasta que toque volver a dibujar (0 = nada se mueve)
    std::string recortado(std::string t, float ancho, float tam, bool bold) const;
    // Una linea: si no cabe en "ancho" corre en bucle cuando esta activa, y si no termina en "..."
    void corrido(const std::string& t, float x, float y, float ancho, float tam, SDL_Color c,
                 bool bold = false, bool activo = true, bool centro = false);
    // Varias lineas: si hay mas de "visibles" suben de una en una; "x" es el centro si centro es cierto
    void pasando(const std::vector<std::string>& lineas, float x, float y, float alto, int visibles,
                 float tam, SDL_Color c, bool centro = false);

    void caja(float x, float y, float w, float h, float radio, SDL_Color c);
    void borde(float x, float y, float w, float h, float radio, float grosor, SDL_Color c);
    void sombra(float x, float y, float w, float h, Uint8 alfa);
    void estrella(float x, float y, float tam, SDL_Color c, bool llena);
    enum Icono { SEGUIR, PAUSA, SIGUIENTE, ANTERIOR, MEZCLAR, REPETIR, VOLUMEN, BAJAR, PARAR, CERRAR, N_ICONOS };
    void icono(Icono i, float x, float y, float tam, SDL_Color c);
    void fondo(float matiz, float wl, float hl);
    SDL_Texture* portada(const char* nombre, const char* sistema, int matiz, int forma,
                         const std::string& archivo = std::string(), bool cuadrada = false);
    void imagen(SDL_Texture* t, float x, float y, float w, float h, Uint8 alfa = 255, Uint8 luz = 255);
    void escena(SDL_Texture* t, float x, float y, float w, float h, Uint8 luz = 255);   // recorta al centro

private:
    struct Texto { SDL_Texture* tex; int w, h; };
    std::map<std::string, Texto> textosCache;
    std::map<std::string, SDL_Texture*> portadas;
    std::map<std::pair<int,int>, SDL_Texture*> formas;   // (radio, grosor) en pixeles
    SDL_Texture* halo = nullptr;
    SDL_Texture* mancha = nullptr;
    SDL_Texture* iconos[N_ICONOS] = {};
    SDL_Texture* astro[2] = {nullptr, nullptr};   // contorno y rellena

    struct Marcha { Uint32 inicio; bool visto; };      // desde cuando se mueve cada texto largo
    std::map<std::string, Marcha> marchas;
    Uint32 cambio = 0;
    bool fino = false;                                 // el texto en marcha se coloca entre pixeles
    Uint32 marcha(const std::string& clave);           // ms que lleva en pantalla
    void pronto(Uint32 ms) { if (!cambio || ms < cambio) cambio = ms; }
    SDL_Texture* esquina(int radio, int grosor);
    void formaRedonda(float x, float y, float w, float h, float radio, int grosor, SDL_Color c);
};
