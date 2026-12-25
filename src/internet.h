// Portadas (SteamGridDB, TMDB; de musica, MusicBrainz y Cover Art Archive) y datos y descripciones (RAWG, TMDB), descargados en segundo plano y guardados
// para usar sin internet. Las portadas que elige el usuario mandan sobre las automaticas.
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
#include "medios.h"

// Lo que hay que averiguar de un juego, serie, pelicula, capitulo o archivo
struct Pedido {
    enum Tipo { JUEGO, SERIE, PELICULA, CAPITULO, ARCHIVO, ALBUM };
    Tipo tipo = JUEGO;
    std::string id, nombre;              // en CAPITULO, el nombre de la serie
    std::string steam;
    std::string artista;                 // en ALBUM
    std::vector<std::string> mas;        // en ALBUM, otras canciones en las que mirar la caratula
    std::string serie;                   // en CAPITULO, id de su serie
    int anio = 0, temporada = 0, capitulo = 0;
    std::string archivo;                 // video o cancion, para la miniatura de Windows
    std::string poster, texto;           // imagen y descripcion propias del usuario
    bool exacto = false;                 // solo vale un titulo identico (videos de una carpeta cualquiera)
};

struct Ficha {
    int matiz = -1;              // color dominante de la portada
    int anio = 0;
    std::string genero, descripcion;   // en capitulos, "genero" lleva el titulo del capitulo
    int portada = 0, datos = 0;  // 0 sin buscar, 1 encontrado, 2 no existe
};

class Internet {
public:
    enum Estado { BIEN, SIN_RED, CLAVE_SGDB, CLAVE_RAWG, CLAVE_TMDB };

    void iniciar(const std::string& carpetaDatos, std::function<void()> avisar);
    void pedir(const std::vector<Juego>& juegos, bool reintentar);   // recarga las claves
    bool recoger(bool* cambiaImagen = nullptr);                      // aplica lo descargado
    void pedirMedio(const Pedido& p);        // videos y musica: solo hace lo que falte
    void idioma(bool es) { espanol = es; }
    void buscarCaratulas(bool si);           // las de los albumes que no traen ninguna
    void parar();
    void abrirClaves() const;

    const Ficha* ficha(const std::string& id) const;
    std::string archivoPortada(const std::string& id) const;         // "" si no hay
    const DetalleVideo* detalle(const std::string& id) const {       // duracion y tamano de un video ya mirado
        const auto it = detalles.find(id);
        return it == detalles.end() ? nullptr : &it->second;
    }
    // Portadas elegidas a mano
    bool ponerPortada(const std::string& id, const std::string& imagen);
    bool tienePortadaPropia(const std::string& id) const;
    bool otraPortada(Pedido p);              // la siguiente en linea; false si falta la clave
    bool buscarComo(Pedido p, const std::string& nombre);   // "" = el nombre original
    void restaurar(Pedido p);                // vuelve a la automatica
    std::string nombreBuscado(const std::string& id) const;
    void borrar(const std::string& id);      // olvida lo descargado (no lo elegido a mano)
    void reintentarNoHallados(bool musica = false);   // videos sin ficha (y albumes sin caratula): se vuelven a buscar
    Pedido pedidoJuego(const Juego& j) const;
    bool hayTmdb() const { return !claves.tmdb.empty(); }
    bool hayClaves() const { return conClaves; }
    int pendientes() const { return faltan; }
    Estado estado() const { return (Estado)ultimo.load(); }

private:
    struct Claves { std::string sgdb, rawg, tmdb; };
    struct Trabajo {
        Pedido p;
        bool portada = false, datos = false;
        int indice = 0;                  // cual de las portadas disponibles
        bool otra = false;               // pedida a mano: no dar por perdida la que hay
        bool libre = false;              // nombre escrito por el usuario: se acepta el primer resultado
        bool es = true;
        bool soloRed = false;            // ALBUM: ya se miro en los archivos y no hay
        int intentos = 0;                // ALBUM: veces que el servicio no contesto
        bool video = false;              // falta saber duracion y tamano
        Claves claves;
    };
    struct Resultado { std::string id; Ficha f; bool imagen = false; DetalleVideo video; };
    struct Ajuste { int indice = 0; std::string nombre; };

    // Lo que ya se averiguo de una serie, para no repetir consultas (solo lo usa el hilo)
    struct Serie { long long id = 0; std::vector<std::pair<int,int>> temporadas; };
    std::map<std::string, Serie> series;
    std::map<std::string, std::string> respuestas;

    std::string dir;
    std::map<std::string, Ficha> fichas;       // solo la usa el hilo principal
    std::map<std::string, DetalleVideo> detalles;   // tambien
    void guardarDetalles() const;
    std::thread hilo;
    std::mutex m;
    std::condition_variable hay;
    std::deque<Trabajo> cola;
    std::vector<Resultado> listos;
    std::set<std::string> enCola;
    std::function<void()> aviso;
    std::atomic<int> faltan{0}, ultimo{BIEN};
    std::atomic<bool> salir{false}, olvidar{false};  // olvidar: volver a probar claves
    bool conClaves = false, espanol = true, caratulas = true;
    Claves claves;                             // las ultimas leidas (hilo principal)
    std::map<std::string, Ajuste> ajustes;
    std::set<std::string> intentados;          // medios ya pedidos en esta sesion

    Claves leerClaves() const;
    std::string rutaPortada(const std::string& id, const char* sufijo = "") const;
    void guardar() const;
    void guardarAjustes() const;
    mutable std::map<std::string, std::string> vistas;   // portada de cada id, para no mirar el disco en cada cuadro
    std::string buscarPortada(const std::string& id) const;
    void encolar(Trabajo t, bool delante);
    void reiniciar(const Pedido& p);
    Trabajo trabajo(const Pedido& p);
    void bajarCaratula(const Trabajo& t, Ficha& f);
    int fallosMusica = 0;                      // seguidos, sin respuesta (solo lo usa el hilo)
    void bajarMedio(const Trabajo& t, Resultado& r, bool& red);
    void miniatura(const Trabajo& t, Resultado& r);
    int tmdb(const std::string& camino, const std::string& parametros, const Trabajo& t, struct Json& j);
    void trabajar();
    bool bajarPortada(const Trabajo& t, Ficha& f);
    bool bajarDatos(const Trabajo& t, Ficha& f);
};
