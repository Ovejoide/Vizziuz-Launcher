// Biblioteca de juegos: deteccion (Steam, Epic, itch.io, propios), guardado y ejecucion.
// Las rutas y los nombres van en UTF-8.
#pragma once
#include <map>
#include <string>
#include <vector>

struct Juego {
    std::string id;          // estable: "steam:620", "epic:...", "itch:...", "exe:..."
    std::string nombre;
    std::string sistema = "PC";
    std::string tienda;      // Steam, Epic, itch.io o "" (propio)
    std::string carpeta;     // donde viven sus procesos (para contar el tiempo)
    std::string destino;     // direccion de la tienda, ruta del .exe, de la ROM o del WAD
    long long segundos = 0;
    bool favorito = false;
    bool propio = false;
    long long ultima = 0;    // ultima vez que se abrio (segundos desde 1970), 0 = sin fecha
    std::vector<std::string> colecciones;
    int matiz = 0, forma = 0;
};

enum class Doom { LISTO, SIN_WOOF, SIN_BASE };

class Biblioteca {
public:
    std::vector<Juego> juegos;
    std::string idioma = "es";
    bool dsApiladas = false;                           // pantallas de DS una sobre otra
    bool ps1Cruceta = false;                           // stick izquierdo de PS1 como cruceta
    std::vector<std::string> propias;                  // colecciones creadas por el usuario

    static constexpr const char* PENDIENTES = "@pend";  // las dos de serie, con nombre segun el idioma
    static constexpr const char* TERMINADOS = "@fin";
    std::vector<std::string> todasColecciones() const; // las de serie y despues las propias
    static bool en(const Juego& g, const std::string& coleccion);
    void alternar(Juego& g, const std::string& coleccion);
    std::string crearColeccion(const std::string& nombre);  // clave de la coleccion, "" si no vale
    void borrarColeccion(const std::string& coleccion);     // los juegos no se tocan
    void jugado(Juego& g);                                  // anota que se acaba de abrir

    void iniciar(const std::string& carpetaDatos);
    void escanear();                                   // vuelve a detectar todo
    void guardar() const;
    int agregarExe(const std::string& ruta);           // indice del juego, o -1
    void quitar(int i);                                // solo juegos propios
    // Deja listo un juego de Doom: argumentos para Woof! y su carpeta. falta = WAD base que se necesita
    Doom prepararDoom(Juego& g, std::vector<std::string>& argumentos, std::string& falta) const;

private:
    struct Dato {
        long long segundos = 0; bool favorito = false; std::string exe, nombre;
        long long ultima = 0;
        std::vector<std::string> colecciones;
    };
    std::string archivo;
    std::map<std::string, Dato> datos;                 // se conserva aunque el juego se desinstale
    void anadir(Juego g);
    void buscarSteam();
    void buscarEpic();
    void buscarEpicNuevo();
    void buscarItch();
    void buscarRoms();
    void buscarDoom();
    std::string roms;                                  // carpeta roms/, junto al programa
    std::string woof;                                  // carpeta woof/, junto al programa
};

bool ejecutar(const Juego& g, const std::vector<std::string>& argumentos = {});
// Programa abierto directamente (Woof!): 1 sigue abierto, 0 acaba de cerrarse, -1 no se sigue ninguno
int estadoPrograma();
bool hayProcesoEn(const std::string& carpeta);         // algun programa abierto desde esa carpeta
