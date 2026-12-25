// "Saltar opening": averigua en segundo plano donde suena el opening de cada capitulo
// y pone un boton encima del reproductor mientras dura.
#pragma once
#include "opening.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct PedidoOpening {
    std::string ruta;
    std::vector<std::string> otros;      // capitulos de la misma serie, los mas cercanos primero
};

class Openings {
public:
    enum Estado { BUSCANDO, HAY, NO_HAY };
    ~Openings() { parar(); }
    void iniciar(const std::string& carpetaDatos);
    void pedir(std::vector<PedidoOpening> pedidos);              // reemplaza lo que estaba en espera
    Estado estado(const std::string& ruta, op::Rango& r);
    void parar();

private:
    std::thread hilo;
    std::mutex m;
    std::condition_variable hayTrabajo;
    std::deque<PedidoOpening> cola;
    std::map<std::string, op::Rango> hechos;                     // fin 0: no se reconocio
    std::atomic<bool> salir{false};
    std::string archivo;                                         // donde se recuerdan

    struct Oido { op::Huella h; int segundos = 0; };
    std::map<std::string, Oido> oidos;                           // solo del hilo de trabajo

    void trabajar();
    op::Rango resolver(const PedidoOpening& p);
    const op::Huella& oir(const std::string& ruta, int segundos);
};

// Boton que flota sobre el reproductor sin quitarle el foco
class BotonFlotante {
public:
    ~BotonFlotante();
    void mostrar(bool es);               // abajo a la derecha de la ventana que se esta usando
    void ocultar();
    bool pulsado();                      // true una vez por clic

private:
    bool visible = false;
#ifdef _WIN32
    void* ventana = nullptr;
    int x = 0, y = 0;
#endif
};
