// Videos en un reproductor externo: busca los que hay instalados, abre el elegido y, si se deja,
// sigue por que minuto va, avisa al terminar y le manda ordenes (para el mando).
//   VLC: su interfaz local  ·  MPC-BE y MPC-HC: mensajes de su API  ·  mpv: su canal IPC
//   Los demas ("basico"): solo se sabe cuando se cierran.
#pragma once
#include "pistas.h"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum class Control { VLC, MPC, MPV, BASICO, SISTEMA };

struct Programa {
    std::string nombre, ruta;               // ruta del .exe ("" = el predeterminado de Windows)
    Control control = Control::SISTEMA;
    bool propio = false;                    // lo agrego la persona a mano
    bool completo() const { return control == Control::VLC || control == Control::MPC || control == Control::MPV; }
};

// Primero los que se pueden controlar. propios: .exe agregados a mano (portables que no se encuentran solos)
std::vector<Programa> buscarReproductores(const std::vector<std::string>& propios = {});
// Los lanzadores "...Portable.exe" abren otro .exe: este es el que se puede controlar
std::string exeDeVerdad(const std::string& ruta);
std::string programaPredeterminado(const std::string& archivo);   // su .exe; "" si no se sabe

// Musica: los que hay para canciones. Se les pasa una lista, sin seguirlos ni controlarlos
std::vector<Programa> buscarReproductoresMusica(const std::vector<std::string>& propios = {});
// Una o varias canciones, en ese orden. La lista se escribe en "carpeta". Control::SISTEMA = el predeterminado
bool abrirMusica(const Programa& p, const std::vector<std::string>& canciones, const std::string& carpeta);

struct EstadoVideo {
    bool activo = false;          // hay un video que se esta siguiendo
    bool cerrado = false;         // el reproductor ya se cerro
    bool suelto = false;          // se perdio el rastro (paso el video a otra ventana suya)
    bool fin = false;             // aviso que llego al final
    int segundos = 0, duracion = 0;   // duracion 0: no se sabe en que minuto va
    Preferencia elegidas;         // lo que la persona cambio de audio o subtitulos (orden -2: nada)
    bool hastaElFinal() const { return fin || (duracion > 0 && duracion - segundos <= 4); }
};

enum class Orden { PAUSA, ATRAS, ADELANTE, SUBIR, BAJAR, AUDIO, SUBTITULOS, SALTAR };
constexpr int SALTO_OPENING = 85;          // lo que avanza SALTAR si no se sabe donde acaba el opening

class Reproductor {
public:
    ~Reproductor() { soltar(); }
    // false si no arranca. pistas: audio y subtitulos a poner
    bool abrir(const Programa& p, const std::string& ruta, int desde, const Preferencia& pistas = {});
    EstadoVideo estado();
    void mandar(Orden o, int destino = -1);           // destino: a que segundo ir con SALTAR
    void soltar();                                      // deja de seguirlo (no cierra el reproductor)
    void cerrar();                                      // le pide que se cierre
    void pedirSalir();                                  // lo mismo, pero sigue atento para anotar donde quedo
    bool enFrente() const;                              // su ventana es la que se esta usando
    bool aLaVista() const;                              // se ve, aunque la activa sea otra (y no sea un juego)

private:
    std::thread hilo;
    std::mutex m;
    EstadoVideo e;
    std::vector<Orden> cola;                            // ordenes pendientes
    std::atomic<bool> salir{false};
    std::atomic<long> pid{0};
    std::atomic<int> destinoSalto{-1};

    Seguimiento audio, subtitulos;                       // solo los toca el hilo que sigue al video

    bool sacar(std::vector<Orden>& ordenes);
    // Pasa una lectura al seguimiento; devuelve la pista a poner (-2 ninguna)
    int revisarPista(bool deAudio, const std::vector<std::string>& nombres, int activa);
    void anotar(int segundos, int duracion);
    void seguirVlc(void* proceso, int puerto, std::string clave, int puertoPistas);
    void seguirMpv(void* proceso, std::string canal);
    void seguirProceso(void* proceso);
#ifdef _WIN32
public:
    void seguirMpc(std::string exe, std::vector<std::string> args, std::string ruta);
    void mensajeMpc(unsigned comando, const wchar_t* texto, void* ventana);
private:
    std::atomic<bool> lanzado{false}, fallo{false};
    void* ventanaMpc = nullptr;                          // la del reproductor, cuando saluda
    std::vector<std::wstring> listaAudio, listaSub;      // ultimas pedidas al reproductor
#endif
};

// Musica en VLC o MPC-BE, sin ventana ni icono: el launcher muestra que suena y lo maneja. Al cerrarse el launcher, se para
struct EstadoMusica {
    bool activa = false;              // hay un reproductor del launcher con musica
    bool cerrado = false;             // termino la lista o se cerro
    bool sono = false;                // llego a sonar
    bool pausa = false;
    int indice = -1;                  // cual suena, de la lista que se le paso; -1 no se sabe
    int puesto = 0;                   // por donde va, contando desde 1 y en el orden en que suenan
    int siguiente = -1;               // la que viene despues; -1 ninguna
    bool teclas = false;              // las teclas multimedia mandan sobre esta musica
    int repetir = 0;                  // 0 no, 1 todo, 2 la cancion
    int segundos = 0, duracion = 0, volumen = -1;     // volumen en %
};

class ReproductorMusica {
public:
    enum Orden { PAUSA, CALLAR, ANTERIOR, SIGUIENTE, ATRAS, ADELANTE, SUBIR, BAJAR,
                 REPETIR,             // no -> todo -> la cancion
                 MEZCLAR };           // las que faltan; la que suena sigue
    ~ReproductorMusica() { cerrar(); }
    // false si el reproductor elegido (o el predeterminado de Windows) no es VLC ni MPC-BE, o si no arranca
    bool abrir(const Programa& p, const std::vector<std::string>& canciones, const std::string& carpeta);
    EstadoMusica estado();
    void mandar(Orden o);
    void irA(int segundo) { destino = segundo; }
    void ponerVolumen(int porciento) { volumenPedido = porciento; }
    void cerrar();                    // detiene la musica
    // Teclas multimedia del teclado, tambien con un juego delante. Con un video abierto se sueltan: son suyas
    void usarTeclas(bool si);

private:
    std::thread hilo;
    std::mutex m;
    EstadoMusica e;
    std::vector<Orden> cola;
    std::atomic<bool> salir{false};
    std::atomic<long> pid{0};
    std::thread hiloTeclas;
    std::atomic<unsigned long> idTeclas{0};
    bool conTeclas = false;           // lo ultimo pedido con usarTeclas
    void escucharTeclas();
    void* atado = nullptr;            // hace que Windows cierre el reproductor con el launcher, aunque este falle
    std::atomic<int> destino{-1}, volumenPedido{-1};
    std::atomic<int> repetir{0};      // tambien se conserva
    std::atomic<int> volumen{-1};     // el de VLC (256 = 100 %), para conservarlo de un album a otro
    std::atomic<bool> lanzado{false}, fallo{false};
    void seguirMpcBe(std::string exe, std::vector<std::string> canciones);
    void seguir(void* proceso, int puerto, std::string clave, std::vector<std::string> canciones, std::string carpeta);
};
