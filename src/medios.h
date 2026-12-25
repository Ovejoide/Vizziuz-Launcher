// Videos y musica: carpetas asignadas, colecciones automaticas y apertura con el reproductor de Windows.
// Las rutas y los nombres van en UTF-8.
#pragma once
#include "pistas.h"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

struct Grupo;

struct Medio {                  // un video o una cancion
    std::string ruta, nombre;
    int temporada = 0;          // 0 = sin indicar
    int capitulo = 0;           // 0 = sin numero
    std::string artista;        // de la cancion ("" si no se sabe)
    std::string poster, texto;  // imagen y .txt propios junto al archivo ("" si no hay)
    bool agregado = false;      // video o cancion suelta, elegido uno por uno (se puede quitar)
    std::string album, deGrupo; // solo dentro de una lista: su album y el id de su grupo
    std::shared_ptr<const Grupo> de;   // solo dentro de una carpeta personal: de donde salio, para
    int enDe = 0;                      // conservar su portada y sus datos (y su puesto alli)
    std::string id() const { return "arc:" + ruta; }
};

struct Grupo {
    std::string id, nombre;     // id: "vid:..." o "mus:..."
    int anio = 0;
    std::string artista, genero;   // del album ("" si no se sabe)
    std::string album;             // como lo dicen las etiquetas; "" si el grupo sale de la carpeta
    bool varios = false;           // canciones de artistas distintos
    bool musica = false;
    bool serie = false;         // videos numerados: serie o anime
    std::string poster, texto;  // imagen y descripcion propias ("" si no hay)
    std::vector<Medio> medios;
    int lista = 0;              // 0 = no es una lista; -1 = Favoritas; >0 = una lista propia
    int carpeta = 0;            // > 0 = carpeta personal de videos ("car:N")
    bool suelto() const { return medios.size() == 1 && !serie && !lista && !carpeta; }   // pelicula o cancion
};

struct ListaPropia {           // canciones elegidas por el usuario, en el orden en que las agrego
    int id = 0;
    std::string nombre;
    std::vector<std::string> rutas;
};

struct Pendiente {             // algo dejado a medias: fila "Seguir viendo"
    int grupo = 0, medio = 0;  // puesto en videos y dentro del grupo
    int segundos = -1;         // donde quedo; -1 = el siguiente capitulo, sin empezar
};

class Medios {
public:
    std::vector<std::string> carpetasVideo, carpetasMusica;
    std::vector<std::string> archivosVideo;          // videos sueltos, sin agregar su carpeta
    std::vector<std::string> archivosMusica;         // canciones sueltas
    std::vector<Grupo> videos, musica;
    std::set<std::string> ocultas;                   // canciones quitadas que siguen en una carpeta agregada
    std::vector<ListaPropia> listas;
    std::vector<ListaPropia> carpetas;               // carpetas personales de videos
    std::vector<Grupo> videosBase;                   // lo que hay en disco, sin las carpetas personales
    std::set<std::string> favoritos;                 // ids de grupo o, en musica, tambien de cancion
    std::map<std::string, long long> vistos;         // id de archivo -> ultima vez que se abrio
    std::map<std::string, int> progresos;            // id de archivo -> segundo en que se quedo
    std::set<std::string> terminados;                // vistos completos o marcados a mano
    std::map<std::string, Preferencia> pistas;       // id de grupo -> audio y subtitulos elegidos
    bool porRecientes = false;                       // orden de la pestana de videos
    bool caratulas = true;                           // buscar en internet las de los albumes que no traen
    bool porArtista = false;                         // orden de la pestana de musica
    std::string reproductor;                         // de videos: "" automatico, "sistema" o la ruta del .exe
    std::vector<std::string> reproductoresPropios;   // .exe agregados a mano
    std::string reproductorMusica;                   // "" el predeterminado de Windows, o la ruta del .exe
    std::vector<std::string> propiosMusica;
    bool escaneado = false;                          // se escanea al entrar a la pestana, no al arrancar

    void iniciar(const std::string& carpetaDatos);
    void escanear();
    bool agregar(bool deMusica, const std::string& carpeta);
    void quitar(bool deMusica, int i);              // solo deja de mirarla: no borra nada
    int agregarArchivos(bool deMusica, const std::vector<std::string>& rutas);   // cuantos nuevos entraron
    void quitarArchivos(bool deMusica, const std::vector<std::string>& rutas);   // salen de la lista; el archivo queda
    void quitarMusica(const std::vector<std::string>& rutas);     // de carpeta o sueltas; el archivo queda
    void mostrarOcultas();                           // vuelven a salir todas las quitadas
    void favorito(const std::string& id);
    bool esFavorito(const Grupo& g) const { return favoritos.count(g.musica && g.suelto() ? g.medios[0].id() : g.id) > 0; }
    void nombrarFavoritas(const std::string& nombre);           // segun el idioma
    int crearLista(const std::string& nombre);                  // devuelve su id
    int ponerEnLista(int id, const std::vector<std::string>& rutas);   // cuantas entraron
    void quitarDeLista(int id, const std::string& ruta);
    void renombrarLista(int id, const std::string& nombre);
    void borrarLista(int id);                                   // las canciones quedan
    // Carpetas personales: un video esta como mucho en una, y entonces solo se ve dentro de ella
    int crearCarpeta(const std::string& nombre);                // devuelve su numero
    void ponerEnCarpeta(int id, const std::string& ruta, bool poner);
    void renombrarCarpeta(int id, const std::string& nombre);
    void borrarCarpeta(int id);                                 // los videos vuelven a su sitio
    const ListaPropia* carpetaDe(const std::string& ruta) const;   // nullptr si no esta en ninguna
    void visto(const std::string& id);
    void progreso(const std::string& id, int segundos, int duracion);   // con el 90% queda como visto
    void marcar(const std::string& id, bool visto);
    void recordarPistas(const std::string& grupo, const Preferencia& p);   // las de orden -2 no cambian
    void ordenar(bool recientes);
    void ordenarMusica(bool artista);
    void buscarCaratulas(bool si);
    void elegirReproductor(bool deMusica, const std::string& r);
    void agregarReproductor(bool deMusica, const std::string& r);
    void quitarReproductor(bool deMusica, int i);    // no borra el programa
    int continuar(const Grupo& g) const;             // capitulo por el que seguir; -1 = sin empezar o todo visto
    long long ultimaVez(const Grupo& g) const;
    std::vector<Pendiente> seguirViendo() const;     // series y peliculas a medias, lo ultimo primero

private:
    std::string archivo, favoritas = "Favoritas";
    void armarListas();                              // las listas van al final de "musica", como un album mas
    void armarCarpetas();                            // rehace "videos" desde "videosBase"
    ListaPropia* carpeta(int id);
    ListaPropia* lista(int id);
    void guardar() const;
};

struct DetalleVideo { int segundos = 0, ancho = 0, alto = 0; };     // 0 = sin saber

bool esVideo(const std::string& ruta);              // por la extension
bool esAudio(const std::string& ruta);
bool archivoEnNube(const std::string& ruta);        // de OneDrive, sin descargar
// Duracion y tamano del video y, si se pide (rgb), un fotograma de mitad del capitulo, no el logo del principio
bool mirarVideo(const std::string& ruta, DetalleVideo& d, std::vector<unsigned char>* rgb, int& w, int& h);
std::string leerTexto(const std::string& ruta);     // una sola linea, maximo ~400 bytes
bool abrirArchivo(const std::string& ruta);         // con el programa predeterminado
std::string elegirCarpeta(void* ventana);           // "" si se cancela
std::string elegirImagen(void* ventana);
std::string elegirPrograma(void* ventana);      // un .exe
std::vector<std::string> elegirArchivosDe(void* ventana, bool musica);   // uno o varios; vacio si se cancela
// Miniatura que genera Windows (fotograma del video o caratula incrustada), en RGB
bool miniaturaSistema(const std::string& ruta, std::vector<unsigned char>& rgb, int& w, int& h);
void prepararHiloMiniaturas();
