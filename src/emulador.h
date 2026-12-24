// Emulacion dentro de la ventana con nucleos libretro (los mismos que usa RetroArch).
#pragma once
#include <SDL.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "libretro.h"
#include "mando.h"
#include "controles.h"
#include "video_gl.h"
#include <map>

class Emulador {
public:
    enum Error { BIEN, SIN_NUCLEO, SIN_JUEGO, SIN_GL };

    Error abrir(SDL_Renderer* r, const std::string& nucleo, const std::string& rom,
                const std::string& carpetaPartidas, const std::string& carpetaBios);
    void cerrar();                        // guarda la partida y descarga el nucleo
    bool abierto() const { return cargado; }
    std::function<void()> trasCuadro;    // tras cada cuadro emulado (logros)
    const retro_memory_map* mapaMemoria() const { return mapaMem.num_descriptors ? &mapaMem : nullptr; }
    void zonaMemoria(unsigned id, uint8_t*& datos, size_t& tam) const {
        datos = cargado ? (uint8_t*)n.get_memory_data(id) : nullptr;
        tam = datos ? n.get_memory_size(id) : 0;
    }

    int avanzar(double segundos);         // ejecuta los cuadros que toquen; devuelve cuantos
    void dibujar(SDL_Renderer* r, int pw, int ph);
    bool dosPantallas() const { return ds; }   // Nintendo DS
    bool pidioSalir() const { return salir; }     // "Salir" dentro del propio juego
    bool apiladas = false;                     // DS: una pantalla sobre otra en vez de lado a lado
    bool espanol = true;                       // idioma del firmware de la DS
    const Mandos* mando = nullptr;
    const Mapa* mapa = nullptr;                // teclas y botones de la consola abierta
    bool esPs1() const { return ps1; }
    uintptr_t marcoGl() const { return gl.marco(); }
    void palancaPs1(bool analogica);           // false: el stick izquierdo actua como cruceta
    void ignorarHastaSoltar() { esperarSuelta = true; }   // que el boton del menu no llegue al juego
    void pausar();                        // al volver no intenta recuperar el tiempo perdido
    void soltarTextura() { if (textura) SDL_DestroyTexture(textura); textura = nullptr; texW = texH = 0; }
    static constexpr int RANURAS = 6;     // guardados de estado por juego
    int ranura = 0;                       // la que usan F5 y F8
    bool guardarEstado();                 // en la ranura actual, con su miniatura
    bool cargarEstado();
    std::string archivoRanura(int i) const;
    std::string fotoRanura(int i) const { return archivoRanura(i) + ".png"; }
    bool capturar(const std::string& archivo);   // la imagen del juego tal como se ve, en PNG
    bool rapido = false;                  // avance rapido: hasta 4 veces
    bool guardarPartida();                // memoria de guardado del cartucho
    bool habiaPartida = false;            // al abrir ya existia una partida guardada
    int revisarPartida();                 // llamar cada segundo: 1 si el juego guardo, -1 si fallo al escribir

    // Llamadas desde el nucleo
    bool entorno(unsigned orden, void* dato);
    void video(const void* px, unsigned w, unsigned h, size_t paso);
    size_t sonido(const int16_t* datos, size_t cuadros);
    int16_t boton(unsigned puerto, unsigned tipo, unsigned indice, unsigned id) const;
    void sondear();                       // tactil de la DS con el mouse
    void pulsar(int mx, int my);          // clic nuevo, en coordenadas de la ventana

private:
    struct Nucleo {
        void (*set_environment)(retro_environment_t);
        void (*set_video_refresh)(retro_video_refresh_t);
        void (*set_audio_sample)(retro_audio_sample_t);
        void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
        void (*set_input_poll)(retro_input_poll_t);
        void (*set_input_state)(retro_input_state_t);
        void (*set_controller_port_device)(unsigned, unsigned);
        void (*init)(void);
        void (*deinit)(void);
        void (*get_system_info)(struct retro_system_info*);
        void (*get_system_av_info)(struct retro_system_av_info*);
        void (*run)(void);
        bool (*load_game)(const struct retro_game_info*);
        void (*unload_game)(void);
        size_t (*serialize_size)(void);
        bool (*serialize)(void*, size_t);
        bool (*unserialize)(const void*, size_t);
        void* (*get_memory_data)(unsigned);
        size_t (*get_memory_size)(unsigned);
    } n{};

    void* biblioteca = nullptr;
    std::vector<retro_memory_descriptor> descriptores;   // copia del mapa que declara el nucleo
    retro_memory_map mapaMem{};
    bool salir = false;
    bool cargado = false;
    VideoGL gl;                           // solo N64
    retro_hw_render_callback hw{};
    bool usaGl = false, sinGl = false, volteado = false, n64 = false, dc = false;
    std::map<std::string, std::string> porDefecto;   // opciones del nucleo y su valor inicial
    bool ps1 = false, analogico = false, esperarSuelta = false, apretabaMando = false;
    float punteroMandoX = 128, punteroMandoY = 96;    // puntero tactil movido con el stick derecho
    Uint32 punteroVisible = 0;
    int cuadrosMando = 0;
    void ponerToque(int x, int y);
    SDL_Surface* foto();                  // dibuja el juego sin adornos y lo copia
    bool sinVideo = false;
    int giro = 0;                         // arcade vertical: cuartos de vuelta en sentido antihorario
    bool ds = false, tocando = false, arrastrando = false, soltarUnCuadro = false;
    int cuadrosMinimos = 0, toqueX = 0, toqueY = 0;
    SDL_Point raton = {0, 0};
    SDL_Point enPantalla(int mx, int my) const;       // de la ventana a los pixeles dibujados
    int16_t punteroX = 0, punteroY = 0;
    void pantallasDs(int pw, int ph, SDL_Rect& arriba, SDL_Rect& abajo) const;
    SDL_Renderer* render = nullptr;
    SDL_Texture* textura = nullptr;
    int texW = 0, texH = 0, imgW = 0, imgH = 0;
    Uint32 formato = SDL_PIXELFORMAT_ARGB1555;
    float proporcion = 4.f / 3;
    static constexpr double MARGEN = .25;  // lejos del limite entre un cuadro y el siguiente
    double fps = 60, pendiente = 0, posicion = 0;
    int16_t previa[2] = {0, 0};
    std::vector<int16_t> mezcla;
    SDL_AudioDeviceID audio = 0;
    int hz = 48000;
    std::vector<uint8_t> datosRom;
    std::string archivoPartida, archivoEstado, archivoReloj, dirPartidas, dirBios;
    std::vector<uint8_t> ultimaPartida;   // para no reescribir sin cambios
    std::string archivoDs;                // DeSmuME escribe su propio .dsv
    std::vector<uint8_t> vistaPartida, avisadaPartida;
    std::vector<uint8_t> contenidoPartida() const;
    bool cambiandoPartida = false;
    int omitirRevisiones = 0;             // cargar un estado cambia la partida sin que el juego guarde
};
