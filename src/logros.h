// Logros de RetroAchievements con la libreria oficial (rcheevos), siempre en modo softcore.
// La contrasena se usa una sola vez para entrar y no se guarda: queda una ficha en datos/logros.txt.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "rc_client.h"
#include "rc_libretro.h"

class Emulador;

struct Logro { std::string titulo, descripcion, progreso; int puntos = 0; bool hecho = false, compatible = true; };
struct MensajeLogro { std::string titulo, detalle; bool desbloqueo = false; };

class Logros {
public:
    bool es = true;                       // idioma de los avisos

    void iniciar(const std::string& carpetaDatos, std::function<void()> avisar);
    void parar();                         // espera un momento a lo que quede por enviar
    void atender();                       // hilo principal: respuestas del servidor
    void reposo();                        // en pausa o fuera del juego: reintentos

    // Cuenta
    void entrar(const std::string& usuario, std::string& clave);
    void salir();
    bool conectado() const;
    bool entrando() const { return enEntrada; }
    std::string usuario() const;
    int puntos() const;
    const std::string& error() const { return fallo; }

    // Juego abierto
    void cargar(const std::string& sistema, const std::string& rom, const Emulador* emu);
    void cuadro();                        // despues de cada cuadro emulado
    void descargar();
    bool hayJuego() const;                // identificado y con logros
    std::string titulo() const;
    void resumen(int& hechos, int& total, int& puntosHechos, int& puntosTotal) const;
    std::vector<Logro> lista() const;
    std::vector<uint8_t> progreso() const;              // para guardarlo junto al estado
    void restaurar(const std::vector<uint8_t>& datos);  // vacio: empezar de cero

    bool recogerMensaje(MensajeLogro& m);

private:
    struct Pedido {
        std::string url, envio, cuerpo;
        bool post = false;
        rc_client_server_callback_t aviso = nullptr;
        void* dato = nullptr;
        int estado = 0;
    };
    rc_client_t* cliente = nullptr;
    std::string archivo, agente, guardado, ficha, fallo;
    bool enEntrada = false;
    const Emulador* emu = nullptr;
    uint32_t consola = 0;
    uintptr_t generacion = 0;
    rc_libretro_memory_regions_t memoria{};
    bool hayMemoria = false;
    std::deque<MensajeLogro> mensajes;

    std::thread hilo;
    mutable std::mutex m;
    std::condition_variable hay;
    std::deque<Pedido> cola, listos;
    bool trabajando = false, fin = false;
    std::function<void()> despertar;

    void guardarCuenta() const;
    void entrarConFicha();
    void trabajar();
    void avisar(const std::string& titulo, const std::string& detalle = std::string(), bool desbloqueo = false);
    uint32_t leer(uint32_t direccion, uint8_t* destino, uint32_t n);

    static uint32_t cbLeer(uint32_t direccion, uint8_t* destino, uint32_t n, rc_client_t* c);
    static void cbServidor(const rc_api_request_t* r, rc_client_server_callback_t aviso, void* dato, rc_client_t* c);
    static void cbEntrada(int resultado, const char* error, rc_client_t* c, void* dato);
    static void cbCarga(int resultado, const char* error, rc_client_t* c, void* dato);
    static void cbEvento(const rc_client_event_t* e, rc_client_t* c);
};
