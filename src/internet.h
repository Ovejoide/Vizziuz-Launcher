// Portadas (SteamGridDB) y datos y descripciones (RAWG), descargados en segundo plano y guardados para usar sin internet.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include "biblioteca.h"

struct Ficha {
    int matiz = -1;              // color dominante de la portada
    int anio = 0;
    std::string genero, descripcion;
    int portada = 0, datos = 0;  // 0 sin buscar, 1 encontrado, 2 no existe
};

class Internet {
public:
    enum Estado { BIEN, SIN_RED, CLAVE_SGDB, CLAVE_RAWG };

    void iniciar(const std::string& carpetaDatos, std::function<void()> avisar);
    void pedir(const std::vector<Juego>& juegos, bool reintentar);   // recarga las claves
    bool recoger();                                                  // aplica lo descargado
    void parar();
    void abrirClaves() const;

    const Ficha* ficha(const std::string& id) const;
    std::string archivoPortada(const std::string& id) const;         // "" si no hay
    bool hayClaves() const { return conClaves; }
    int pendientes() const { return faltan; }
    Estado estado() const { return (Estado)ultimo.load(); }

private:
    struct Claves { std::string sgdb, rawg; };
    struct Trabajo { std::string id, nombre, steam; bool portada, datos; Claves claves; };
    struct Resultado { std::string id; Ficha f; };

    std::string dir;
    std::map<std::string, Ficha> fichas;       // solo la usa el hilo principal
    std::thread hilo;
    std::mutex m;
    std::condition_variable hay;
    std::deque<Trabajo> cola;
    std::vector<Resultado> listos;
    std::set<std::string> enCola;
    std::function<void()> aviso;
    std::atomic<int> faltan{0}, ultimo{BIEN};
    std::atomic<bool> salir{false}, olvidar{false};  // olvidar: volver a probar claves
    bool conClaves = false;

    Claves leerClaves() const;
    std::string rutaPortada(const std::string& id) const;
    void guardar() const;
    void trabajar();
    bool bajarPortada(const Trabajo& t, Ficha& f);
    bool bajarDatos(const Trabajo& t, Ficha& f);
};
