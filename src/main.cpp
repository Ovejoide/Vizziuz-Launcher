// Vizziuz Launcher - etapa 7: emulacion (NES, SNES, GB, GBC, GBA, PS1, DS, N64) con nucleos libretro
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#endif
#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <random>
#include <string>
#include <tuple>
#include <vector>
#include "biblioteca.h"
#include "datos.h"
#include "dibujo.h"
#include "emulador.h"
#include "internet.h"
#include "medios.h"
#include "pantalla_menu.h"
#include "pantalla_teclado.h"
#include "pantalla_info.h"
#include "pantalla_colecciones.h"
#include "pantalla_logros.h"
#include "pantalla_controles.h"
#include "pantalla_elegir.h"
#include "pantalla_ranuras.h"
#include "reproductor.h"
#include "saltar.h"

namespace {

const SDL_Color BLANCO = {255, 255, 255, 255};
#ifdef _WIN32
const char* const EXTENSION = ".dll";
#else
const char* const EXTENSION = ".so";
#endif
SDL_Color alfa(SDL_Color c, Uint8 a) { c.a = a; return c; }

struct Zona { SDL_FRect r; std::function<void(int clics)> accion; };

// Minusculas y sin tildes, para que "guardian" encuentre "Guardián"
std::string plano(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        uint32_t c = siguienteCodigo(s, i);
        if (c < 128) { o += (char)SDL_tolower((int)c); continue; }
        if (c >= 0xC0 && c <= 0xDE) c += 32;
        if (c >= 0xE0 && c <= 0xE5) o += 'a';
        else if (c >= 0xE8 && c <= 0xEB) o += 'e';
        else if (c >= 0xEC && c <= 0xEF) o += 'i';
        else if (c == 0xF1) o += 'n';
        else if (c >= 0xF2 && c <= 0xF6) o += 'o';
        else if (c >= 0xF9 && c <= 0xFC) o += 'u';
        else o += '?';
    }
    return o;
}

struct App {
    SDL_Window* ventana = nullptr;
    Dibujo d;
    Biblioteca bib;
    Internet red;
    Medios med;
    PantallaMenu menu;
    enum { MENU_NADA, MENU_PORTADA, MENU_CARPETAS, MENU_REPRODUCTOR, MENU_LISTA, MENU_RENOMBRAR, MENU_OPCIONES, MENU_A_CARPETA, MENU_NOMBRE_CARPETA, MENU_CARPETA };
    int menuDe = MENU_NADA;
    std::string grupo;                    // serie o album abierto en Videos o Musica ("" = todos)
    Pedido portadaDe;                     // lo que se esta editando
    std::vector<int> accionesPortada;
    int porQuitar = -1;                   // carpeta que espera la segunda pulsacion
    std::string porQuitarMedio;           // video suelto que espera la segunda pulsacion
    Uint32 porQuitarHasta = 0;
    // Video abierto en un reproductor y la cuenta para el siguiente capitulo
    Reproductor rep;
    std::string vPista;                   // a quien se le recuerdan audio y subtitulos
    std::string vGrupo, vArchivo;         // lo que se esta viendo ("" = nada)
    ReproductorMusica rmus;               // musica en VLC o MPC-BE
    std::vector<Medio> suenan;            // las canciones que se le pasaron, en orden
    int suena = -1;                       // la que suena, dentro de "suenan"
    bool enPantallaMusica = false;
    bool avisoVideo = false;              // pantalla "Reproduciendo" encima del launcher
    Programa vProg;                       // con que reproductor se abrio
    std::string vRuta;                    // el archivo que se esta viendo
    Openings openings;
    BotonFlotante botonOp;
    Uint32 noBotonHasta = 0;              // tras saltar, mientras el reproductor llega
    Uint32 vInicio = 0;                   // y cuando
    std::vector<Programa> programas;      // reproductores encontrados en el equipo
    std::vector<int> enMenu;              // cuales de ellos salen en el menu
    int porQuitarPrograma = -1;           // agregado a mano que espera la segunda pulsacion
    bool programasListos = false, escuchaFondo = false;
    std::vector<Programa> programasMus;   // lo mismo, para la musica
    bool musListos = false, menuMusica = false;   // menuMusica: el menu de reproductores es el de musica
    int dirFondo = 0;                     // stick o cruceta mientras el video esta delante
    int vGuardado = 0;                    // ultimo segundo anotado
    struct Siguiente { bool abierta = false; std::string grupo, archivo; Uint32 fin = 0; int opcion = 0; } sig;
    int temporadaSel = 0;                 // la que se ve dentro de una serie con varias
    std::map<std::string, std::string> textos_;   // descripciones propias ya leidas
    std::map<std::string, std::vector<std::string>> lineas_;   // textos ya partidos en lineas
    struct DatoArchivo { long long bytes = -1; bool nube = false; };
    std::map<std::string, DatoArchivo> pesos_;
    Emulador emu;
    Mandos mandos;
    std::set<int> ejesFuera;              // gatillos y sticks que ahora pasan del umbral
    Controles ctl;
    PantallaControles pc;
    PantallaRanuras ranuras;
    PantallaColecciones pcol;
    PantallaElegir casillas;              // marcar los videos que van en una carpeta personal
    std::string paraCarpeta;              // video que se va a guardar en una carpeta
    int carpetaMenu = 0;                  // carpeta que se esta editando o renombrando
    Logros ra;
    PantallaLogros pl;
    Actualizador act;
    PantallaInfo info;
    int actDibujado = Actualizador::SIN_BUSCAR;   // para repintar cuando llega la respuesta
    MensajeLogro rotulo;                  // aviso de logros que se esta mostrando
    Uint32 rotuloHasta = 0;
    std::string coleccion;                // la abierta en la pestana de colecciones ("" = las carpetas)
    std::vector<std::string> carpetas;    // colecciones visibles cuando no hay ninguna abierta
    bool rapidoFijo = false;              // avance rapido sin mantener la tecla
    bool bloqueoStick = false;            // tras asignar un stick, hasta que vuelva al centro
    bool conMando = false;                // lo ultimo que se uso: decide que ayuda mostrar
    int opcion = 0;                       // boton elegido en el menu de pausa
    int direccionHeld = 0, ultimoBoton = -1;
    Uint32 repetirEn = 0, ultimoBotonT = 0;
    std::string carpetaApp, mensaje;
    Uint32 mensajeHasta = 0;
    std::string avisoPartida;             // insignia de guardado y carga, arriba a la derecha
    Uint32 avisoHasta = 0;
    bool avisoBien = true;
    double desdeRevision = 0;
    bool enPausa = false;
    double segundosEmu = 0, desdeGuardado = 0;
    // Sesion de juego en curso
    std::string jugandoId;
    bool visto = false, minimizado = false;
    Uint32 noLanzarHasta = 0;      // tras cerrar Doom, para que la misma pulsacion no lo vuelva a abrir
    Uint32 inicio = 0, ultimaRevision = 0, ultimoVisto = 0;
    long long sinGuardar = 0;
    std::vector<int> lista;          // indices filtrados
    std::vector<Zona> zonas;         // areas clicables del ultimo cuadro
    int sistema = 0, sel = 0;
    bool es = true, escribiendo = false, lanzando = false, activo = true;
    std::string busqueda;
    float pos = 0, matiz = 145;      // animacion del carrusel y del fondo
    float W = 1280, H = 720;         // tamano logico
    Uint32 ultimaRueda = 0;

    const Textos& t() const { return textos(es); }

    std::string nombreSistema(int i) const {
        std::string k = SISTEMAS[i];
        if (k == "all") return t().todos;
        if (k == "fav") return t().favoritos;
        if (k == "rec") return es ? "Recientes" : "Recent";
        if (k == "col") return es ? "Colecciones" : "Collections";
        if (k == "vid") return "Videos";
        if (k == "mus") return es ? u8"Música" : "Music";
        return k;
    }
    std::string tiempo(long long segundos) const {
        long long m = segundos / 60;
        if (!segundos) return t().sinJugar;
        if (m < 60) return std::to_string(std::max(1LL, m)) + " min";
        return std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
    }

    bool enCarpetas() const { return std::string(SISTEMAS[sistema]) == "col" && coleccion.empty(); }
    // En la vista de carpetas la ultima es "Nueva coleccion"
    // En la vista de videos o musica la ultima es "Agregar carpeta"
    int total() const {
        if (enCarpetas()) return (int)carpetas.size() + 1;
        if (enMedios() && grupo.empty() && !buscandoMusica()) return (int)lista.size() + 1;
        return (int)(lista.size() + favs.size());
    }
    std::vector<int> juegosDe(const std::string& clave) const {
        std::vector<int> v;
        for (int i = 0; i < (int)bib.juegos.size(); ++i) if (Biblioteca::en(bib.juegos[i], clave)) v.push_back(i);
        return v;
    }

    // --- Favoritos y el buscador de Todos: detras de los juegos ("lista") van colecciones, videos y musica ("favs") ---
    enum { F_COLECCION, F_GRUPO, F_VIDEO, F_LISTA, F_ALBUM, F_CANCION };
    struct Fav { int tipo; std::string id; int g = 0, m = 0; };      // g y m: puesto en med.videos o med.musica, y dentro
    std::vector<Fav> favs;
    bool desdeFav = false;                   // lo abierto se abrio desde Favoritos o el buscador: al volver, alli
    std::string favVenia, favBusqueda;
    int favPestana = 0;
    bool enFavoritos() const { return std::string(SISTEMAS[sistema]) == "fav"; }
    bool buscandoTodo() const { return std::string(SISTEMAS[sistema]) == "all" && !busqueda.empty(); }
    bool conFavs() const { return enFavoritos() || buscandoTodo(); }
    static std::string nombreArchivo(const std::string& ruta) {      // "" en los juegos de tiendas, que no tienen
        if (ruta.find("://") != std::string::npos) return "";
        const size_t barra = ruta.find_last_of("/\\");
        return barra == std::string::npos ? "" : ruta.substr(barra + 1);
    }
    // Lo que se marca con la estrella: de un capitulo, su serie
    std::string marcaDe(const Fav& f) const {
        if (f.tipo == F_VIDEO && grupoFav(f).serie) return grupoFav(f).id;
        return f.tipo == F_ALBUM && grupoFav(f).suelto() ? grupoFav(f).medios[0].id() : f.id;
    }
    const Fav* favSel() const {
        const int i = sel - (int)lista.size();
        return conFavs() && i >= 0 && i < (int)favs.size() ? &favs[i] : nullptr;
    }
    const Grupo& grupoFav(const Fav& f) const { return (f.tipo >= F_LISTA ? med.musica : med.videos)[f.g]; }
    std::string nombreFav(const Fav& f) const {
        if (f.tipo == F_COLECCION) return nombreColeccion(f.id.substr(4), es);
        const Grupo& g = grupoFav(f);
        return f.tipo == F_VIDEO || f.tipo == F_CANCION ? nombreMedio(g.medios[f.m]) : g.nombre;
    }
    void armarFavs(const std::string& q) {
        bool hay = false;
        for (const std::string& id : med.favoritos) hay = hay || id.compare(0, 4, "col:") != 0;
        if (hay && !med.escaneado) { textos_.clear(); med.escanear(); }
        std::vector<Fav> v;
        for (const std::string& c : bib.todasColecciones()) if (med.favoritos.count("col:" + c)) v.push_back({F_COLECCION, "col:" + c});
        if (hay) {
            for (const bool serie : {true, false})
                for (int i = 0; i < (int)med.videos.size(); ++i)
                    if (med.videos[i].serie == serie && med.esFavorito(med.videos[i])) v.push_back({F_GRUPO, med.videos[i].id, i});
            for (int i = 0; i < (int)med.videos.size(); ++i) {
                const Grupo& g = med.videos[i];
                for (int k = 0; !g.serie && !g.suelto() && k < (int)g.medios.size(); ++k)
                    if (med.favoritos.count(g.medios[k].id())) v.push_back({F_VIDEO, g.medios[k].id(), i, k});
            }
            for (int i = 0; i < (int)med.musica.size(); ++i)
                if (med.musica[i].lista > 0 && med.favoritos.count(med.musica[i].id)) v.push_back({F_LISTA, med.musica[i].id, i});
            for (int i = 0; i < (int)med.musica.size(); ++i)
                if (!med.musica[i].lista && !med.musica[i].suelto() && med.favoritos.count(med.musica[i].id)) v.push_back({F_ALBUM, med.musica[i].id, i});
            for (int i = 0; i < (int)med.musica.size(); ++i)
                for (int k = 0; !med.musica[i].lista && k < (int)med.musica[i].medios.size(); ++k)
                    if (med.favoritos.count(med.musica[i].medios[k].id())) v.push_back({F_CANCION, med.musica[i].medios[k].id(), i, k});
        }
        for (const Fav& f : v) if (plano(nombreFav(f)).find(q) != std::string::npos) favs.push_back(f);
    }
    // Todo lo del launcher que coincida, por su titulo o por el nombre del archivo
    void buscarTodo(const std::string& q) {
        const bool hay = !med.carpetasVideo.empty() || !med.carpetasMusica.empty() || !med.archivosVideo.empty() || !med.archivosMusica.empty() || !med.listas.empty();
        if (hay && !med.escaneado) { textos_.clear(); med.escanear(); }
        const auto tiene = [&q](const std::string& t_) { return plano(t_).find(q) != std::string::npos; };
        const auto porArchivo = [&](const Medio& a) { return tiene(nombreArchivo(a.ruta)); };
        for (const std::string& c : bib.todasColecciones()) if (tiene(nombreColeccion(c, es))) favs.push_back({F_COLECCION, "col:" + c});
        if (!hay) return;
        std::vector<Fav> dentro;             // capitulos y videos de carpetas, al final de los videos
        for (const bool serie : {true, false})
            for (int i = 0; i < (int)med.videos.size(); ++i) {
                const Grupo& g = med.videos[i];
                if (g.serie != serie) continue;
                const bool suya = tiene(g.nombre) || (g.suelto() && porArchivo(g.medios[0]));
                if (suya) favs.push_back({F_GRUPO, g.id, i});
                // Si ya sale la serie, sus archivos se llaman igual: solo los que coincidan por su propio titulo
                for (int k = 0; !g.suelto() && k < (int)g.medios.size(); ++k)
                    if (tiene(g.medios[k].nombre) || (!suya && porArchivo(g.medios[k]))) dentro.push_back({F_VIDEO, g.medios[k].id(), i, k});
            }
        favs.insert(favs.end(), dentro.begin(), dentro.end());
        for (int i = 0; i < (int)med.musica.size(); ++i)
            if (med.musica[i].lista > 0 && tiene(med.musica[i].nombre)) favs.push_back({F_LISTA, med.musica[i].id, i});
        std::vector<Fav> canciones_;
        for (int i = 0; i < (int)med.musica.size(); ++i) {
            const Grupo& g = med.musica[i];
            if (g.lista) continue;
            const bool suyo = !g.suelto() && (tiene(g.nombre) || tiene(g.artista));
            if (suyo) favs.push_back({F_ALBUM, g.id, i});
            for (int k = 0; k < (int)g.medios.size(); ++k)
                if (tiene(g.medios[k].nombre) || (!suyo && (tiene(g.medios[k].artista) || porArchivo(g.medios[k])))) canciones_.push_back({F_CANCION, g.medios[k].id(), i, k});
        }
        favs.insert(favs.end(), canciones_.begin(), canciones_.end());
        if (favs.size() > 400) favs.resize(400);
    }
    void refrescarFavs() {                   // sin mover lo elegido
        const int puesto = sel;
        filtrar();
        pos = (float)(sel = std::clamp(puesto, 0, std::max(0, total() - 1)));
    }
    void irA(const char* cual) { for (int i = 0; i < N_SISTEMAS; ++i) if (std::string(SISTEMAS[i]) == cual) { cambiarSistema(i); return; } }
    void abrirFav(const Fav f) {             // copia: cambiar de pestana rehace la lista
        dejarDeEscribir();
        if (f.tipo == F_CANCION && !enFavoritos()) { tocarAlbum(grupoFav(f), f.m); return; }      // desde ella, el resto de su album
        if (f.tipo == F_CANCION) {           // desde ella, las demas canciones favoritas
            std::vector<const Medio*> v;
            bool ya = false;
            for (const Fav& o : favs) {
                ya = ya || o.id == f.id;
                if (ya && o.tipo == F_CANCION) v.push_back(&grupoFav(o).medios[o.m]);
            }
            tocar(v, false, nombreFav(f));
            return;
        }
        if (f.tipo == F_VIDEO) { reproducir(grupoFav(f), f.m); return; }
        if (f.tipo == F_GRUPO && grupoFav(f).suelto()) { reproducir(grupoFav(f), 0); return; }
        const std::string escrito = busqueda;
        const int pestana = sistema;
        busqueda.clear();
        soloListas = soloAlbumes = false;
        irA(f.tipo == F_COLECCION ? "col" : f.tipo == F_GRUPO ? "vid" : "mus");
        if (f.tipo == F_COLECCION) {
            coleccion = f.id.substr(4);
            filtrar();
        } else {
            for (int i = 0; i < (int)lista.size(); ++i) if (grupos()[lista[i]].id == f.id) sel = i;
            abrirGrupo();
        }
        desdeFav = true;
        favVenia = f.id;
        favBusqueda = escrito;
        favPestana = pestana;
    }
    void volverAFavoritos() {
        const std::string venia = favVenia;
        busqueda = favBusqueda;
        cambiarSistema(favPestana);
        for (int i = 0; i < (int)favs.size(); ++i) if (favs[i].id == venia) sel = (int)lista.size() + i;
        pos = (float)sel;
    }

    void filtrar(int mantener = -1) {
        lista.clear();
        favs.clear();
        carpetas.clear();
        std::string k = SISTEMAS[sistema], q = plano(busqueda);
        if (enMedios()) { filtrarMedios(q); return; }
        if (enCarpetas()) {
            for (const std::string& c : bib.todasColecciones())
                if (plano(nombreColeccion(c, es)).find(q) != std::string::npos) carpetas.push_back(c);
            sel = std::clamp(sel, 0, total() - 1);
            pos = (float)sel;
            return;
        }
        for (int i = 0; i < (int)bib.juegos.size(); ++i) {
            const Juego& g = bib.juegos[i];
            bool entra = k == "all" || (k == "fav" ? g.favorito : k == "rec" ? g.ultima > 0 || g.segundos > 0
                         : k == "col" ? Biblioteca::en(g, coleccion) : k == g.sistema);
            if (entra && (plano(g.nombre).find(q) != std::string::npos || (k == "all" && plano(nombreArchivo(g.destino)).find(q) != std::string::npos))) lista.push_back(i);
        }
        if (k == "rec") {          // el ultimo abierto primero; los jugados antes de anotar la fecha, al final
            std::stable_sort(lista.begin(), lista.end(), [this](int a, int b) { return bib.juegos[a].ultima > bib.juegos[b].ultima; });
            if (lista.size() > 20) lista.resize(20);
        }
        if (k == "fav") armarFavs(q);
        else if (buscandoTodo()) buscarTodo(q);
        auto it = std::find(lista.begin(), lista.end(), mantener);
        sel = it != lista.end() ? (int)(it - lista.begin()) : 0;
        pos = (float)sel;
    }

    Juego* actual() { return enMedios() || enCarpetas() || sel >= (int)lista.size() ? nullptr : &bib.juegos[lista[sel]]; }
    int indiceActual() { return actual() ? (int)(actual() - bib.juegos.data()) : -1; }
    void elegir(int i) { enSeguir = false; if (total()) sel = std::clamp(i, 0, total() - 1); }
    // Las consolas sin juegos no salen en las pestanas
    bool visible(int i) const {
        if (i == sistema || i < 6) return true;   // todos, favoritos, recientes, colecciones, videos y musica
        for (const Juego& g : bib.juegos) if (g.sistema == SISTEMAS[i]) return true;
        return false;
    }
    void pasarSistema(int paso) {
        int i = sistema;
        do i = (i + paso + N_SISTEMAS) % N_SISTEMAS; while (!visible(i));
        cambiarSistema(i);
    }
    void cambiarSistema(int i) {
        enSeguir = desdeFav = barraLibre = false;
        sistema = (i + N_SISTEMAS) % N_SISTEMAS;
        coleccion.clear();
        grupo.clear();
        sel = 0;
        filtrar();
    }
    void abrirCarpeta() {
        if (sel >= (int)carpetas.size()) { dejarDeEscribir(); pcol.abrir(""); return; }
        coleccion = carpetas[sel];
        busqueda.clear();
        filtrar();
    }
    // La coleccion elegida en la vista de carpetas, si la creo la persona (Pendientes y Terminados no se borran)
    std::string coleccionPropiaSel() const {
        if (!enCarpetas() || sel >= (int)carpetas.size()) return "";
        const std::string& c = carpetas[sel];
        return c == Biblioteca::PENDIENTES || c == Biblioteca::TERMINADOS ? "" : c;
    }
    bool confirmandoColeccion() const {
        const std::string c = coleccionPropiaSel();
        return !c.empty() && porQuitarMedio == "col:" + c && SDL_GetTicks() < porQuitarHasta;
    }
    void eliminarColeccion() {
        const std::string c = coleccionPropiaSel();
        if (c.empty()) {
            if (enCarpetas() && sel < (int)carpetas.size())
                notificar(es ? "Pendientes y Terminados vienen con el launcher y no se eliminan" : "Backlog and Finished come with the launcher and cannot be deleted", 3500);
            return;
        }
        if (!confirmandoColeccion()) {
            porQuitarMedio = "col:" + c;
            porQuitarHasta = SDL_GetTicks() + 4000;
            notificar(es ? u8"Pulsa otra vez para eliminar la colección. Los juegos no se borran."
                         : "Press again to delete the collection. The games are kept.", 4000);
            return;
        }
        porQuitarMedio.clear();
        const int puesto = sel;
        bib.borrarColeccion(c);
        if (med.favoritos.count("col:" + c)) med.favorito("col:" + c);
        filtrar();
        pos = (float)(sel = std::clamp(puesto, 0, std::max(0, (int)carpetas.size() - 1)));
        notificar(es ? u8"Colección eliminada" : "Collection deleted", 2500);
    }
    void volverACarpetas() {
        if (desdeFav) { volverAFavoritos(); return; }
        const std::string venia = coleccion;
        coleccion.clear();
        busqueda.clear();
        filtrar();
        const auto it = std::find(carpetas.begin(), carpetas.end(), venia);
        if (it != carpetas.end()) sel = (int)(it - carpetas.begin());
        pos = (float)sel;
    }
    void abrirColecciones() {             // la ventana para el juego elegido
        const Juego* g = actual();
        if (!g) return;
        dejarDeEscribir();
        pcol.abrir(g->id);
    }
    // Tras cerrar la ventana, la lista puede haber cambiado
    void cerradaColecciones() {
        const int mantener = indiceActual(), donde = sel;
        const std::vector<std::string> todas = bib.todasColecciones();
        if (!coleccion.empty() && std::find(todas.begin(), todas.end(), coleccion) == todas.end()) coleccion.clear();
        sel = donde;
        filtrar(mantener);
        if (!enCarpetas() && (mantener < 0 || indiceActual() != mantener) && !lista.empty())
            pos = (float)(sel = std::min(donde, (int)lista.size() - 1));
    }
    // En musica se marca la cancion elegida o, con un album elegido, el album
    void favoritoMusica() {
        const Grupo* g = grupoSel();
        const Medio* a = medioSel();
        if (!g || (!a && g->lista < 0)) return;
        if (!a && g->suelto()) a = &g->medios[0];
        const std::string id = a ? a->id() : g->id, donde = g->id;
        const bool cancion = a != nullptr;
        med.favorito(id);
        avisarFavorito(id);
        (void)cancion;
        quedarse(donde);
    }
    // Vuelve a filtrar sin perder de vista ese album, que puede haber cambiado de puesto
    void quedarse(const std::string& id) {
        const bool dentro = !grupo.empty();
        filtrar();
        if (buscandoMusica() || !grupo.empty()) return;
        if (dentro) sel = 0;                             // la lista en la que estaba ya no existe
        for (int i = 0; i < (int)lista.size(); ++i) if (grupos()[lista[i]].id == id) sel = i;
        pos = (float)sel;
    }
    void avisarFavorito(const std::string& id) {
        notificar(med.favoritos.count(id) ? (es ? "Agregado a Favoritos" : "Added to Favorites")
                                          : (es ? "Quitado de Favoritos" : "Removed from Favorites"), 2500);
    }
    void favorito() {
        if (enMusica()) { favoritoMusica(); return; }
        if (const Fav* f = favSel()) {
            const std::string id = marcaDe(*f);
            med.favorito(id);
            avisarFavorito(id);
            refrescarFavs();
            return;
        }
        if (enCarpetas()) {
            if (sel >= (int)carpetas.size()) return;
            const std::string id = "col:" + carpetas[sel];
            med.favorito(id);
            avisarFavorito(id);
            return;
        }
        if (enMedios()) {                       // solo series, peliculas y albumes
            const Grupo* g = grupoSel();
            if (!g) return;
            if (!grupo.empty()) {               // dentro de una serie se marca la serie; en una carpeta de videos, el video
                const Medio* a = medioSel();
                if (!a) return;
                const std::string id = g->serie ? g->id : a->id();
                med.favorito(id);
                avisarFavorito(id);
                return;
            }
            const std::string id = g->id;
            med.favorito(id);
            avisarFavorito(id);
            filtrar();
            for (int i = 0; i < (int)lista.size(); ++i) if (grupos()[lista[i]].id == id) sel = i;
            pos = (float)sel;
            return;
        }
        if (Juego* g = actual()) { g->favorito = !g->favorito; bib.guardar(); filtrar((int)(g - bib.juegos.data())); }
    }
    void lanzar() {
        if (const Fav* f = favSel()) { abrirFav(*f); return; }
        if (enCarpetas()) { abrirCarpeta(); return; }
        if (enMedios()) { lanzarMedio(); return; }
        Juego* g = actual();
        if (!g || SDL_GetTicks() < noLanzarHasta) return;
        dejarDeEscribir();
        if (!jugandoId.empty()) terminarSesion();
        std::vector<std::string> argumentos;
        if (g->sistema == "DOOM") {
            std::string falta;
            const Doom r = bib.prepararDoom(*g, argumentos, falta);
            if (r != Doom::LISTO) {
                const std::string msg = r == Doom::SIN_WOOF ? std::string(t().sinWoof) : poner(t().sinBase, "{wad}", falta);
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Vizziuz Launcher", msg.c_str(), ventana);
                return;
            }
        } else if (g->sistema != "PC") { emular(*g); return; }
        if (!ejecutar(*g, argumentos)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Vizziuz Launcher", t().fallo, ventana);
            return;
        }
        bib.jugado(*g);
        jugandoId = g->id;
        lanzando = true;
        visto = minimizado = false;
        inicio = ultimaRevision = SDL_GetTicks();
        sinGuardar = 0;
    }

    void abrirInfo() {
        dejarDeEscribir();
        info.abrir();
        direccionHeld = 0;
    }

    void abrirCuenta() {
        dejarDeEscribir();
        ra.es = es;
        pl.abrirCuenta();
        direccionHeld = 0;
    }

    void abrirControles() {
        std::string s;
        if (emu.abierto()) { if (const Juego* g = enSesion()) s = g->sistema; }
        else {
            dejarDeEscribir();
            if (actual() && consola(actual()->sistema)) s = actual()->sistema;
            else s = enMedios() ? "MED" : SISTEMAS[sistema];
        }
        pc.abrir(s, emu.abierto());
        direccionHeld = 0;
    }

    // --- Fila "Seguir viendo": arriba de las portadas de Videos. Lo elegido en ella es tambien
    //     lo elegido abajo, asi la ficha y sus botones son los de siempre ---
    bool enSeguir = false;
    std::vector<Pendiente> pendientes() const {
        if (std::string(SISTEMAS[sistema]) != "vid" || !grupo.empty() || !busqueda.empty()) return {};
        return med.seguirViendo();
    }
    int puestoSeguir(const std::vector<Pendiente>& v) const {       // el elegido dentro de la fila, o -1
        const Grupo* g = grupoSel();
        for (int i = 0; g && i < (int)v.size(); ++i)
            if (&med.videos[v[i].grupo] == g) return i;
        return -1;
    }
    void irSeguir(int i) {
        const std::vector<Pendiente> v = pendientes();
        if (v.empty()) { enSeguir = false; return; }
        i = std::clamp(i, 0, (int)v.size() - 1);
        for (int k = 0; k < (int)lista.size(); ++k)
            if (lista[k] == v[i].grupo) { sel = k; enSeguir = true; }
    }
    void entrarSeguir() { irSeguir(std::max(0, puestoSeguir(pendientes()))); }
    bool enLaFila() const { return enSeguir && puestoSeguir(pendientes()) >= 0; }
    void moverSeguir(int paso) { irSeguir(puestoSeguir(pendientes()) + paso); }
    void seguirElegido() {
        const std::vector<Pendiente> v = pendientes();
        const int i = puestoSeguir(v);
        enSeguir = false;
        if (i >= 0) reproducir(med.videos[v[i].grupo], v[i].medio);
    }
    void filaSeguir(const std::vector<Pendiente>& v) {
        const float w = 256, h = 62, sep = 12, y = 164;
        const int n = (int)v.size(), caben = std::max(1, (int)((W - 72 + sep) / (w + sep)));
        const int elegido = enSeguir ? puestoSeguir(v) : -1;
        const int desde = std::clamp(elegido - caben + 2, 0, std::max(0, n - caben));
        const char* rotulo = es ? "SEGUIR VIENDO" : "CONTINUE WATCHING";
        d.texto(rotulo, 36, 144, 12, alfa(BLANCO, elegido >= 0 ? 235 : 150), true, 2);
        for (int i = desde; i < n && i < desde + caben; ++i) {
            const Pendiente& p = v[i];
            const Grupo& g = med.videos[p.grupo];
            const Medio& a = g.medios[p.medio];
            const float x = 36 + (i - desde) * (w + sep), xt = x + 50, wt = w - 60;
            red.pedirMedio(pedidoMedio(g, a));                       // para saber cuanto dura
            d.caja(x, y, w, h, 8, i == elegido ? SDL_Color{255, 255, 255, 46} : SDL_Color{0, 0, 0, 90});
            if (i == elegido) d.borde(x - 2, y - 2, w + 4, h + 4, 9, 2, BLANCO);
            d.imagen(g.carpeta ? portadaMedio(g, a) : portadaGrupo(g), x + 6, y + 4, 36, 54, 255);
            d.corrido(g.carpeta ? a.nombre : g.nombre, xt, y + 7, wt, 13, BLANCO, true, i == elegido);
            const DetalleVideo* dv = red.detalle(a.id());
            const bool conDuracion = dv && dv->segundos > 0;
            std::string s;
            if (g.suelto() || g.carpeta)
                s = conDuracion ? (es ? "Quedan " : "Left: ") + duracion(std::max(0, dv->segundos - p.segundos))
                                : (es ? "En " : "At ") + reloj(p.segundos);
            else {
                const std::string cual = a.capitulo ? (a.temporada ? "T" + std::to_string(a.temporada) + u8" · " : std::string()) +
                                                          (es ? "Cap. " : "Ep. ") + std::to_string(a.capitulo)
                                                    : a.nombre;
                s = p.segundos >= 0 ? cual + u8"  ·  " + reloj(p.segundos) : (es ? "Sigue: " : "Next: ") + cual;
            }
            d.corrido(s, xt, y + 26, wt, 12, alfa(BLANCO, 180), false, i == elegido);
            if (conDuracion) d.caja(xt, y + h - 12, wt, 4, 2, {0, 0, 0, 160});     // sin duracion no hay barra
            if (p.segundos > 0 && conDuracion)
                d.caja(xt, y + h - 12, std::max(4.f, wt * std::min(1.f, p.segundos / (float)dv->segundos)), 4, 2, {255, 205, 90, 255});
            zona(x, y, w, h, [this, i](int clics) { irSeguir(i); if (clics >= 2) seguirElegido(); });
        }
        float xf = 36 + d.medir(rotulo, 12, true) + 2 * (float)SDL_strlen(rotulo) + 14;
        auto flecha = [&](const char* s, int destino) {              // si no caben todas
            d.caja(xf, 142, 22, 18, 9, {255, 255, 255, 30});
            d.texto(s, xf + 8, 141, 14, BLANCO, true);
            zona(xf, 140, 22, 22, [this, destino](int) { irSeguir(destino); });
            xf += 28;
        };
        if (n > caben) {
            flecha(u8"\u2039", std::max(0, (elegido < 0 ? 0 : elegido) - 1));
            flecha(u8"\u203a", std::min(n - 1, (elegido < 0 ? caben - 1 : elegido) + 1));
        }
    }

    // --- Videos y musica ---
    bool enMedios() const { const std::string k = SISTEMAS[sistema]; return k == "vid" || k == "mus"; }
    bool enMusica() const { return std::string(SISTEMAS[sistema]) == "mus"; }
    const std::vector<Grupo>& grupos() const { return enMusica() ? med.musica : med.videos; }
    const Grupo* abierto() const {
        if (!grupo.empty()) for (const Grupo& g : grupos()) if (g.id == grupo) return &g;
        return nullptr;
    }
    // La tarjeta elegida: una serie o pelicula (afuera) o un archivo (adentro)
    const Grupo* grupoSel() const {
        if (!enMedios()) return nullptr;
        if (!grupo.empty()) return abierto();
        return sel < (int)lista.size() ? &grupos()[lista[sel]] : nullptr;
    }
    // Al buscar en Musica salen albumes y canciones: "lista" dice de que album es cada fila y
    // "canciones" cual de sus canciones (-1 = el album entero)
    std::vector<int> canciones;
    std::string buscado;
    int cabenFilas = 10;
    bool buscandoMusica() const { return enMusica() && grupo.empty() && !busqueda.empty(); }
    bool enLista() const { return enMusica() && (!grupo.empty() || !busqueda.empty()); }
    int cancionSel() const {                 // su puesto dentro del album, o -1
        if (!enMusica() || sel >= (int)lista.size()) return -1;
        if (!grupo.empty()) return lista[sel];
        return buscandoMusica() && sel < (int)canciones.size() ? canciones[sel] : -1;
    }
    const Medio* medioSel() const {
        if (buscandoMusica()) {
            const int i = cancionSel();
            return i >= 0 ? &grupos()[lista[sel]].medios[i] : nullptr;
        }
        const Grupo* g = abierto();
        return enMedios() && g && sel < (int)lista.size() ? &g->medios[lista[sel]] : nullptr;
    }

    // La pelicula elegida en la fila de afuera: un video solo, que no es parte de una serie
    const Medio* peliculaSel() const {
        const Grupo* g = grupo.empty() ? grupoSel() : nullptr;
        return g && !g->musica && g->suelto() ? &g->medios[0] : nullptr;
    }

    // Vista de Musica con solo las listas: Favoritas y las propias. La ultima tarjeta crea una nueva
    bool soloListas = false, soloAlbumes = false;
    bool enMisListas() const { return enMusica() && soloListas && grupo.empty() && busqueda.empty(); }
    bool enMisAlbumes() const { return enMusica() && soloAlbumes && grupo.empty() && busqueda.empty(); }
    int vistaMusica() const { return soloListas ? 1 : soloAlbumes ? 2 : 0; }     // todo, listas, albumes
    void verMusica(int cual) {
        soloListas = cual == 1;
        soloAlbumes = cual == 2;
        grupo.clear();
        busqueda.clear();
        sel = 0;
        filtrar();
    }
    void verListas(bool si) { verMusica(si ? 1 : 0); }
    std::string verSiguiente() const {
        return vistaMusica() == 0 ? (es ? "Ver solo mis listas" : "Show only my playlists")
             : vistaMusica() == 1 ? (es ? u8"Ver solo álbumes" : "Show only albums") : (es ? u8"Ver toda la música" : "Show all music");
    }
    std::string artistaDe(const Grupo& g) const { return g.varios ? (es ? "Varios artistas" : "Various artists") : g.artista; }
    void filtrarMedios(const std::string& q) {
        if (!med.escaneado) { textos_.clear(); med.escanear(); }
        red.buscarCaratulas(med.caratulas);
        med.nombrarFavoritas(es ? "Favoritas" : "Favorites");
        const Grupo* g = abierto();
        canciones.clear();
        if (!g && enMusica() && !q.empty()) {
            grupo.clear();
            std::vector<std::pair<int, int>> sueltas, delArtista;      // por titulo y, detras, por artista
            for (int i = 0; i < (int)med.musica.size(); ++i) {
                const Grupo& a = med.musica[i];
                if (!a.suelto() && (plano(a.nombre).find(q) != std::string::npos || plano(artistaDe(a)).find(q) != std::string::npos)) { lista.push_back(i); canciones.push_back(-1); }
                if (a.lista) continue;                   // sus canciones ya salen por su album
                for (int k = 0; k < (int)a.medios.size(); ++k)
                    if (plano(a.medios[k].nombre).find(q) != std::string::npos) sueltas.push_back({i, k});
                    else if (plano(a.medios[k].artista).find(q) != std::string::npos) delArtista.push_back({i, k});
            }
            sueltas.insert(sueltas.end(), delArtista.begin(), delArtista.end());
            for (const auto& s : sueltas) { lista.push_back(s.first); canciones.push_back(s.second); }
            if (q != buscado) sel = 0;
            buscado = q;
        } else if (g) {
            const std::vector<int> temporadas = temporadasDe(*g);
            if (temporadas.size() > 1 && std::find(temporadas.begin(), temporadas.end(), temporadaSel) == temporadas.end())
                temporadaSel = temporadas.front();
            for (int i = 0; i < (int)g->medios.size(); ++i) {
                const Medio& a = g->medios[i];
                if (temporadas.size() > 1 && q.empty() && a.temporada != temporadaSel) continue;   // al buscar, en todas
                if (plano(a.nombre + " " + (g->musica ? a.artista : std::to_string(a.capitulo))).find(q) != std::string::npos) lista.push_back(i);
            }
        } else {
            grupo.clear();
            const std::vector<Grupo>& v = grupos();
            for (int i = 0; i < (int)v.size(); ++i) {
                bool sale = plano(v[i].nombre).find(q) != std::string::npos;
                if (!sale && v[i].carpeta)               // lo guardado en una carpeta se sigue encontrando por su nombre
                    for (const Medio& a : v[i].medios)
                        if (plano(a.nombre).find(q) != std::string::npos) { sale = true; break; }
                if (sale && (!enMisListas() || v[i].lista) && (!enMisAlbumes() || (!v[i].lista && !v[i].suelto()))) lista.push_back(i);
            }
            if (!enMusica() && !q.empty() && q != buscado) { sel = 0; buscado = q; }
            if (!enMusica() && med.porRecientes)
                std::stable_sort(lista.begin(), lista.end(), [this, &v](int a, int b) { return med.ultimaVez(v[a]) > med.ultimaVez(v[b]); });
            if (enMusica() && med.porArtista) {          // por artista y, de cada uno, por ano; sin artista, al final
                std::vector<std::tuple<int, std::string, int>> clave;
                for (const Grupo& a : v) clave.push_back({a.varios ? 1 : a.artista.empty() ? 2 : 0, plano(a.artista), a.anio});
                std::stable_sort(lista.begin(), lista.end(), [&clave](int a, int b) { return clave[a] < clave[b]; });
            }
            // Los favoritos primero
            std::stable_partition(lista.begin(), lista.end(), [this, &v](int i) { return med.esFavorito(v[i]); });
            // Y antes que nada, las listas
            std::stable_partition(lista.begin(), lista.end(), [&v](int i) { return v[i].lista != 0; });
        }
        sel = std::clamp(sel, 0, std::max(0, total() - 1));
        pos = (float)sel;
    }

    static std::vector<int> temporadasDe(const Grupo& g) {
        std::vector<int> v;
        for (const Medio& a : g.medios) if (std::find(v.begin(), v.end(), a.temporada) == v.end()) v.push_back(a.temporada);
        return v;
    }
    void abrirGrupo() {
        const Grupo* g = grupoSel();
        if (!g) return;
        int donde = g->serie ? med.continuar(*g) : -1;
        if (donde < 0) {                  // series sin empezar al principio; lo demas, en lo ultimo abierto
            long long ultima = 0;
            for (int i = 0; !g->serie && i < (int)g->medios.size(); ++i) {
                const auto it = med.vistos.find(g->medios[i].id());
                if (it != med.vistos.end() && it->second > ultima) { ultima = it->second; donde = i; }
            }
        }
        mostrar(g->id, std::max(0, donde));
    }
    // Deja a la vista ese capitulo dentro de su serie
    void mostrar(const std::string& id, int indice) {
        grupo = id;
        busqueda.clear();
        sel = 0;
        const Grupo* g = abierto();
        if (g && indice < (int)g->medios.size()) temporadaSel = g->medios[indice].temporada;
        filtrar();
        const auto it = std::find(lista.begin(), lista.end(), indice);
        if (it != lista.end()) sel = (int)(it - lista.begin());
        pos = (float)sel;
    }
    void cambiarTemporada(int paso) {
        const Grupo* g = abierto();
        if (!g) return;
        const std::vector<int> t = temporadasDe(*g);
        const int i = (int)(std::find(t.begin(), t.end(), temporadaSel) - t.begin());
        const int j = std::clamp(i + paso, 0, (int)t.size() - 1);
        if (j == i) return;
        temporadaSel = t[j];
        sel = 0;
        filtrar();
    }
    bool conTemporadas() const {
        const Grupo* g = enCapitulos() ? abierto() : nullptr;
        return g && busqueda.empty() && temporadasDe(*g).size() > 1;
    }

    void volverAGrupos() {
        if (desdeFav) { volverAFavoritos(); return; }
        const std::string venia = grupo;
        grupo.clear();
        busqueda.clear();
        sel = 0;
        filtrar();
        for (int i = 0; i < (int)lista.size(); ++i) if (grupos()[lista[i]].id == venia) sel = i;
        pos = (float)sel;
    }
    void abrirMedio(const Medio& a) {
        if (SDL_GetTicks() < noLanzarHasta) return;
        noLanzarHasta = SDL_GetTicks() + 1200;          // un doble clic no abre dos reproductores
        if (!abrirArchivo(a.ruta)) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Vizziuz Launcher",
                                     es ? u8"No se pudo abrir el archivo." : "The file could not be opened.", ventana);
            return;
        }
        med.visto(a.id());
        notificar(es ? "Abriendo con tu reproductor" : "Opening with your player", 2500);
    }
    void lanzarMedio() {
        dejarDeEscribir();
        if (medioSel()) {
            const Grupo* g = grupoSel();
            if (!g->musica) reproducir(*g, lista[sel]);
            else tocarAlbum(*g, cancionSel());            // desde esa cancion hasta el final
            return;
        }
        const Grupo* g = grupoSel();
        if (!g) { if (enMisListas()) nuevaLista(); else if (grupo.empty() && !buscandoMusica()) agregarCarpeta(); return; }
        if (!grupo.empty()) { if (g->carpeta) casillasContenido(g->carpeta); return; }     // carpeta vacia
        if (!g->suelto()) abrirGrupo();
        else if (g->musica) tocarAlbum(*g);
        else reproducir(*g, 0);
    }
    // --- Musica: se le pasa la lista al reproductor elegido. Si es VLC o MPC-BE, ademas se maneja desde el launcher ---
    void tocar(std::vector<const Medio*> canciones, bool aleatorio, const std::string& que) {
        if (SDL_GetTicks() < noLanzarHasta || canciones.empty()) return;
        if (aleatorio) std::shuffle(canciones.begin(), canciones.end(), std::mt19937(std::random_device{}()));
        Programa p{"Windows", "", Control::SISTEMA};
        for (const Programa& q : reproductoresMusica()) if (q.ruta == med.reproductorMusica) p = q;
        std::vector<std::string> rutas;
        for (const Medio* a : canciones) rutas.push_back(a->ruta);
        if (rmus.abrir(p, rutas, carpetaApp + "datos")) {        // con VLC o MPC-BE, el launcher la maneja
            noLanzarHasta = SDL_GetTicks() + 1200;
            suenan.clear();
            for (const Medio* a : canciones) suenan.push_back(*a);
            suena = -1;
            enPantallaMusica = true;
            direccionHeld = 0;
            return;
        }
        if (rmus.estado().activa) { rmus.cerrar(); suenan.clear(); }
        if (!abrirMusica(p, rutas, carpetaApp + "datos")) {
            musListos = false;            // quizas se desinstalo: se vuelve a buscar
            abrirMedio(*canciones[0]);
            if (canciones.size() > 1)
                notificar(es ? u8"Este reproductor solo abrió una canción. Elige otro en Reproductor"
                             : "This player only opened one song. Pick another one in Player", 5000);
            return;
        }
        noLanzarHasta = SDL_GetTicks() + 1200;
        med.visto(canciones[0]->id());
        notificar((aleatorio ? (es ? "En aleatorio: " : "Shuffling: ") : (es ? "Reproduciendo: " : "Playing: ")) + que, 3000);
    }
    void tocarAlbum(const Grupo& g, int desde = 0, bool aleatorio = false) {
        std::vector<const Medio*> v;
        for (int i = std::max(0, desde); i < (int)g.medios.size(); ++i) v.push_back(&g.medios[i]);
        tocar(v, aleatorio, desde > 0 ? g.nombre + u8"  ·  " + nombreMedio(g.medios[desde]) : g.nombre);
    }
    void tocarElegido(bool aleatorio) {
        dejarDeEscribir();
        if (const Grupo* g = enMusica() ? grupoSel() : nullptr; g && g->medios.empty())
            notificar(es ? u8"Esta lista está vacía" : "This playlist is empty", 2500);
        if (const Grupo* g = enMusica() ? grupoSel() : nullptr) tocarAlbum(*g, 0, aleatorio);
    }
    void tocarTodo() {
        dejarDeEscribir();
        if (!enMusica()) return;
        std::vector<const Medio*> v;
        for (const Grupo& g : med.musica) if (!g.lista) for (const Medio& a : g.medios) v.push_back(&a);
        tocar(v, true, es ? u8"toda la música" : "all music");
    }
    const std::vector<Programa>& reproductoresMusica() {
        if (!musListos) { programasMus = buscarReproductoresMusica(med.propiosMusica); musListos = true; }
        return programasMus;
    }
    // Los del menu abierto, segun sea el de videos o el de musica
    const std::vector<Programa>& delMenu() { return menuMusica ? reproductoresMusica() : reproductores(); }
    const std::vector<std::string>& propiosMenu() const { return menuMusica ? med.propiosMusica : med.reproductoresPropios; }
    void olvidarBusqueda() { (menuMusica ? musListos : programasListos) = false; }
    std::string conQue(const std::string& nombre) const {
        return (menuMusica ? (es ? u8"Música con: " : "Music with: ") : (es ? "Videos con: " : "Videos with: ")) + nombre;
    }
    static bool mismaRuta(const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
        return true;
    }
    const std::vector<Programa>& reproductores() {
        if (!programasListos) { programas = buscarReproductores(med.reproductoresPropios); programasListos = true; }
        return programas;
    }
    // Automatico: el predeterminado de Windows si se puede controlar; si no, VLC, MPC-BE, MPC-HC o mpv
    Programa automatico(const std::string& archivo) {
        const std::string pred = programaPredeterminado(archivo);
        for (const Programa& p : reproductores()) if (p.completo() && mismaRuta(p.ruta, pred)) return p;
        for (const Programa& p : reproductores()) if (p.completo()) return p;
        return {es ? "Windows" : "Windows", "", Control::SISTEMA};
    }
    Programa elegido(const std::string& archivo) {
        if (med.reproductor == "sistema") return {"Windows", "", Control::SISTEMA};
        for (const Programa& p : reproductores()) if (p.ruta == med.reproductor) return p;
        return automatico(archivo);                      // sin elegir, o el elegido ya no esta
    }
    // Los videos van en el reproductor elegido; si se deja, dice en que minuto quedo y cuando termina
    void reproducir(const Grupo& g, int i, bool desdeCero = false) {
        if (SDL_GetTicks() < noLanzarHasta || i < 0 || i >= (int)g.medios.size()) return;
        const Medio& a = g.medios[i];
        anotarVideo();                    // el que estuviera abierto se guarda y se cierra
        rep.cerrar();
        botonOp.ocultar();
        sig.abierta = false;
        vGrupo.clear();
        avisoVideo = false;
        const Programa p = elegido(a.ruta);
        rmus.mandar(ReproductorMusica::CALLAR);      // la musica se pausa para ver el video
        enPantallaMusica = false;
        const auto pr = med.progresos.find(a.id());
        const int desde = desdeCero || pr == med.progresos.end() || !p.completo() ? 0 : std::max(0, pr->second - 3);
        vPista = a.de ? a.de->id : g.id;
        const auto pi = med.pistas.find(vPista);     // audio y subtitulos de esta serie
        if (p.control == Control::SISTEMA || !rep.abrir(p, a.ruta, desde, pi == med.pistas.end() ? Preferencia{} : pi->second)) {
            programasListos = false;      // quizas se desinstalo: se vuelve a buscar
            abrirMedio(a);
            if (med.reproductor.empty() && p.control == Control::SISTEMA)
                notificar(es ? u8"Instala VLC, MPC-BE o mpv para continuar donde lo dejaste y pasar de capítulo"
                             : "Install VLC, MPC-BE or mpv to resume and to move to the next episode", 6000);
            return;
        }
        if (!p.completo()) red.pedirMedio(pedidoMedio(g, a));        // para saber cuanto dura
        noLanzarHasta = SDL_GetTicks() + 1200;
        med.visto(a.id());
        vGrupo = g.id;
        vArchivo = a.id();
        vProg = p;
        vRuta = a.ruta;
        if (p.completo()) buscarOpening(g, i);
        noBotonHasta = 0;
        vInicio = SDL_GetTicks();
        vGuardado = desde;
        avisoVideo = true;
        direccionHeld = 0;
    }
    // Este capitulo y, ya de paso, el siguiente
    void buscarOpening(const Grupo& g, int i) {
        if (g.medios[i].de) { buscarOpening(*g.medios[i].de, g.medios[i].enDe); return; }    // en su serie
        std::vector<PedidoOpening> pedidos;
        const int n = (int)g.medios.size();
        for (int k = i; k < n && k <= i + 1; ++k) {
            PedidoOpening p{g.medios[k].ruta, {}};
            for (int d = 1; g.serie && d < n && (int)p.otros.size() < 12; ++d) {
                if (k + d < n) p.otros.push_back(g.medios[k + d].ruta);
                if (k - d >= 0) p.otros.push_back(g.medios[k - d].ruta);
            }
            pedidos.push_back(std::move(p));
        }
        openings.pedir(std::move(pedidos));
    }
    // El boton sale solo mientras suena el opening y con el video delante
    void revisarBoton(const EstadoVideo& e) {
        op::Rango r;
        const bool sale = vProg.completo() && openings.estado(vRuta, r) == Openings::HAY && e.duracion > 0 &&
                          e.segundos >= r.inicio && e.segundos < r.fin - 3 && SDL_GetTicks() >= noBotonHasta && rep.enFrente();
        if (!sale) { botonOp.ocultar(); return; }
        botonOp.mostrar(es);
        if (botonOp.pulsado()) saltarOpening();
    }
    void saltarOpening() {
        op::Rango r;
        if (openings.estado(vRuta, r) != Openings::HAY) { rep.mandar(Orden::SALTAR); return; }   // sin detectar: 85 s
        const EstadoVideo e = rep.estado();
        if (e.segundos < r.inicio - 2 || e.segundos >= r.fin - 3) return;
        rep.mandar(Orden::SALTAR, r.fin);
        botonOp.ocultar();
        noBotonHasta = SDL_GetTicks() + 2500;
    }
    void abrirReproductores() {
        dejarDeEscribir();
        menuMusica = enMusica();
        olvidarBusqueda();                               // se busca de nuevo cada vez que se abre
        menuDe = MENU_REPRODUCTOR;
        menu.abrir(menuMusica ? (es ? u8"Reproductor de música" : "Music player") : (es ? "Reproductor de video" : "Video player"));
        porQuitarPrograma = -1;
        opcionesReproductor();
        menu.fila = 0;
        for (int i = 0; i < (int)menu.opciones.size(); ++i)          // empieza en el que se usa
            if (menu.opciones[i].find(es ? "(en uso)" : "(in use)") != std::string::npos) menu.fila = i;
        direccionHeld = 0;
    }
    void opcionesReproductor() {
        const std::vector<Programa>& todos = delMenu();
        const std::string& elegido_ = menuMusica ? med.reproductorMusica : med.reproductor;
        if (menuMusica) {
            menu.nota = es ? u8"Recibe el álbum completo o la mezcla como una lista." : "It gets the whole album or the shuffle as a playlist.";
            menu.opciones = {es ? "Predeterminado de Windows" : "Windows default"};
        } else {
        menu.nota = es ? u8"Completo: guarda el minuto y acepta mando. Básico: solo abre."
                       : "Full: resumes and takes the gamepad. Basic: only opens.";
        const Programa solo = automatico("video.mp4");
        menu.opciones = {(es ? u8"Automático  ·  " : "Automatic  ·  ") + solo.nombre};
        }
        // Los agregados a mano salen siempre; los demas, los que quepan en la ventana
        int caben = std::min(8, 9 - (int)propiosMenu().size());
        for (const Programa& p : todos) if (p.propio) --caben;
        enMenu.clear();
        int enUso = elegido_ == "sistema" ? -1 : 0;
        for (int i = 0; i < (int)todos.size(); ++i) {
            const Programa& p = todos[i];
            if (!p.propio && caben-- <= 0) continue;
            enMenu.push_back(i);
            menu.opciones.push_back(p.nombre + (p.propio ? (es ? " (agregado)" : " (added)") : "") +
                                    (menuMusica ? "" : p.completo() ? (es ? u8"  ·  Completo" : u8"  ·  Full")
                                                                    : (es ? u8"  ·  Básico" : u8"  ·  Basic")));
            if (p.ruta == elegido_) enUso = (int)enMenu.size();
        }
        if (!menuMusica) menu.opciones.push_back(es ? "Predeterminado de Windows" : "Windows default");
        if (enUso < 0) enUso = (int)menu.opciones.size() - 1;
        menu.opciones[enUso] += es ? "   (en uso)" : "   (in use)";
        menu.opciones.push_back(es ? u8"Agregar reproductor…" : u8"Add a player…");
        for (int i = 0; i < (int)propiosMenu().size(); ++i) {
            const std::string& r = propiosMenu()[i];
            const std::string corto = std::filesystem::u8path(r).stem().u8string();
            menu.opciones.push_back(i == porQuitarPrograma ? (es ? u8"Pulsa otra vez para quitar: " : "Press again to remove: ") + corto
                                                           : (es ? "Quitar: " : "Remove: ") + corto + u8"  ·  " + r);
        }
        menu.fila = std::min(menu.fila, (int)menu.opciones.size() - 1);
    }
    void usarReproductor(int i) {
        if (i < 0 || i >= (int)menu.opciones.size()) return;
        const int n = (int)enMenu.size(), sistema_ = menuMusica ? -1 : n + 1, agregar = menuMusica ? n + 1 : n + 2;
        if (i == agregar) { agregarPrograma(); return; }
        if (i > agregar) {
            const int q = i - agregar - 1;
            if (porQuitarPrograma != q) porQuitarPrograma = q;
            else {
                med.quitarReproductor(menuMusica, q);
                porQuitarPrograma = -1;
                olvidarBusqueda();
            }
            opcionesReproductor();
            return;
        }
        const std::string ruta = i == sistema_ ? "sistema" : i == 0 ? "" : delMenu()[enMenu[i - 1]].ruta;
        const std::string nombre = i == sistema_ || (menuMusica && i == 0) ? std::string(es ? "el predeterminado de Windows" : "the Windows default")
                                 : i == 0 ? std::string(es ? u8"elección automática" : "automatic choice") : delMenu()[enMenu[i - 1]].nombre;
        med.elegirReproductor(menuMusica, ruta);
        cerrarMenu();
        notificar(conQue(nombre), 3500);
    }
    // Para los portables que la busqueda no encuentra: se elige su .exe
    void agregarPrograma() {
        if (propiosMenu().size() >= 4) {
            menu.nota = es ? u8"Ya hay 4 agregados a mano: quita uno primero." : "There are already 4 added players: remove one first.";
            return;
        }
        std::string f = elegirPrograma(ventanaNativa());
        SDL_RaiseWindow(ventana);
        if (f.empty()) return;
        f = exeDeVerdad(f);
        olvidarBusqueda();
        for (const Programa& p : delMenu())
            if (mismaRuta(p.ruta, f)) {
                med.elegirReproductor(menuMusica, p.ruta);
                cerrarMenu();
                notificar((es ? u8"Ese ya estaba en la lista. " : "It was already listed. ") + conQue(p.nombre), 4000);
                return;
            }
        med.agregarReproductor(menuMusica, f);
        med.elegirReproductor(menuMusica, f);
        olvidarBusqueda();
        for (const Programa& p : delMenu()) {
            if (p.ruta != f) continue;
            const std::string nombre = p.nombre;
            const bool completo = menuMusica || p.completo();
            cerrarMenu();
            notificar(conQue(nombre) +
                          (completo ? "" : es ? u8" (básico: solo abre, sin minuto ni mando)" : " (basic: only opens)"), completo ? 3500 : 6000);
            return;
        }
        med.quitarReproductor(menuMusica, (int)propiosMenu().size() - 1);    // no se pudo leer el archivo
    }
    bool sinFoco() const { return !(SDL_GetWindowFlags(ventana) & SDL_WINDOW_INPUT_FOCUS); }
    // Solo mientras un video controlable esta abierto se escucha el mando sin tener la ventana delante
    // (y solo se le hace caso si el video se ve: mandoAlVideo)
    void escucharDeFondo() {
        const bool si = !vGrupo.empty() && vProg.completo() && !emu.abierto();
        if (si == escuchaFondo) return;
        escuchaFondo = si;
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, si ? "1" : "0");
    }
    // Mando con el video delante. Con otra cosa delante (un juego, el navegador) no se toca nada
    void mandoAlVideo(int b) {
        if (!escuchaFondo || !rep.aLaVista()) return;
        if (repetido(b)) return;
        ordenVideo(b);
    }
    void ordenVideo(int b) {
        // el stick izquierdo llega como cruceta; vale tambien si la accion se asigno al stick
        const int igual = b == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? ejeMando(SDL_CONTROLLER_AXIS_LEFTX, false)
                        : b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? ejeMando(SDL_CONTROLLER_AXIS_LEFTX, true)
                        : b == SDL_CONTROLLER_BUTTON_DPAD_UP ? ejeMando(SDL_CONTROLLER_AXIS_LEFTY, false)
                        : b == SDL_CONTROLLER_BUTTON_DPAD_DOWN ? ejeMando(SDL_CONTROLLER_AXIS_LEFTY, true) : SIN_BOTON;
        for (size_t i = 0; i < ctl.de("VIS").acciones.size(); ++i) {
            if (!ctl.mando("VIS", i, b) && !ctl.mando("VIS", i, igual)) continue;
            switch ((int)i) {
                case V_PAUSA: rep.mandar(Orden::PAUSA); break;
                case V_ATRAS: rep.mandar(Orden::ATRAS); break;
                case V_ADELANTE: rep.mandar(Orden::ADELANTE); break;
                case V_SUBIR: rep.mandar(Orden::SUBIR); break;
                case V_BAJAR: rep.mandar(Orden::BAJAR); break;
                case V_AUDIO: rep.mandar(Orden::AUDIO); break;
                case V_SUBTITULOS: rep.mandar(Orden::SUBTITULOS); break;
                case V_OPENING: saltarOpening(); break;
                case V_CERRAR: rep.pedirSalir(); break;
            }
            return;
        }
    }
    void stickAlVideo() {
        const int dir = direccionFija();
        if (dir == dirFondo) return;
        dirFondo = dir;
        if (dir) mandoAlVideo(dir == 1 ? SDL_CONTROLLER_BUTTON_DPAD_LEFT : dir == 2 ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT
                              : dir == 3 ? SDL_CONTROLLER_BUTTON_DPAD_UP : SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    }
    void continuarSerie() {
        const Grupo* g = grupoSel();
        if (!g || !g->serie) return;
        const int i = med.continuar(*g);
        if (i >= 0) reproducir(*g, i);
    }
    void alternarVisto() {
        const Medio* a = medioSel() ? medioSel() : peliculaSel();
        if (!a) return;
        const std::string id = a->id();
        med.marcar(id, !med.terminados.count(id));
    }
    void alternarOrden() {
        if (!enMedios() || !grupo.empty() || buscandoMusica() || enMisListas()) return;
        const Grupo* g = grupoSel();
        const std::string id = g ? g->id : "";
        if (enMusica()) med.ordenarMusica(!med.porArtista);
        else med.ordenar(!med.porRecientes);
        sel = 0;
        filtrar();
        for (int i = 0; i < (int)lista.size(); ++i) if (grupos()[lista[i]].id == id) sel = i;
        pos = (float)sel;
    }
    const Grupo* serie(const std::string& id) const {
        for (const Grupo& g : med.videos) if (g.id == id) return &g;
        return nullptr;
    }
    static int indiceDe(const Grupo& g, const std::string& archivo) {
        for (int i = 0; i < (int)g.medios.size(); ++i) if (g.medios[i].id() == archivo) return i;
        return -1;
    }
    // La cancion que suena y su album; el album puede faltar si se quito del launcher
    const Medio* cancionSuena() const {
        return suenan.empty() ? nullptr : &suenan[std::clamp(suena, 0, (int)suenan.size() - 1)];
    }
    const Grupo* albumDe(const Medio& a) const {
        for (const Grupo& g : med.musica)
            if (!g.lista) for (const Medio& m : g.medios) if (m.ruta == a.ruta) return &g;
        return nullptr;
    }
    void revisarMusica() {
        const EstadoMusica e = rmus.estado();
        if (!e.activa) return;
        rmus.usarTeclas(vGrupo.empty() && !e.cerrado);     // con un video abierto, las teclas son del video
        if (e.indice >= 0 && e.indice < (int)suenan.size() && e.indice != suena) {
            suena = e.indice;
            med.visto(suenan[suena].id());
        }
        if (!e.cerrado) return;
        if (!e.sono) notificar(es ? u8"No se pudo reproducir esa música" : "That music could not be played", 4000);
        rmus.cerrar();
        suenan.clear();
        suena = -1;
        enPantallaMusica = false;
    }
    void abrirPantallaMusica() {
        if (suenan.empty()) return;
        dejarDeEscribir();
        enPantallaMusica = true;
        direccionHeld = 0;
    }
    void detenerMusica() {
        rmus.cerrar();
        suenan.clear();
        suena = -1;
        enPantallaMusica = false;
        noLanzarHasta = SDL_GetTicks() + 500;
    }
    void favoritaSuena() {
        const Medio* a = cancionSuena();
        if (!a) return;
        const std::string donde = enMusica() && grupoSel() ? grupoSel()->id : "";
        med.favorito(a->id());
        if (enMusica()) quedarse(donde);
        else if (conFavs()) refrescarFavs();
    }
    void accionMusica(int cual) {
        switch (cual) {
            case R_PAUSA: rmus.mandar(ReproductorMusica::PAUSA); break;
            case R_ANTERIOR: rmus.mandar(ReproductorMusica::ANTERIOR); break;
            case R_SIGUIENTE: rmus.mandar(ReproductorMusica::SIGUIENTE); break;
            case R_FAVORITA: favoritaSuena(); break;
            case R_REPETIR: rmus.mandar(ReproductorMusica::REPETIR); break;
            case R_MEZCLAR: rmus.mandar(ReproductorMusica::MEZCLAR); break;
            case R_DETENER: detenerMusica(); break;
            case R_RETROCEDER: rmus.mandar(ReproductorMusica::ATRAS); break;
            case R_ADELANTAR: rmus.mandar(ReproductorMusica::ADELANTE); break;
        }
    }
    void mandoMusica(int b) {
        if (b == SDL_CONTROLLER_BUTTON_B) { enPantallaMusica = false; return; }
        for (int i = 0; i < (int)ctl.de("REP").acciones.size(); ++i)
            if (ctl.mando("REP", i, b)) { accionMusica(i); return; }
    }
    void direccionMusica(int dir) {
        rmus.mandar(dir == 1 ? ReproductorMusica::ANTERIOR : dir == 2 ? ReproductorMusica::SIGUIENTE
                    : dir == 3 ? ReproductorMusica::SUBIR : ReproductorMusica::BAJAR);
    }
    void anotarVideo() {
        if (vGrupo.empty()) return;
        const EstadoVideo e = rep.estado();
        if (e.activo) med.recordarPistas(vPista, e.elegidas);
        if (e.activo && e.duracion > 0) med.progreso(vArchivo, e.segundos, e.duracion);
    }
    void revisarVideo() {
        escucharDeFondo();
        if (sig.abierta && SDL_GetTicks() >= sig.fin) { elegirSiguiente(0); return; }
        if (vGrupo.empty()) return;
        const EstadoVideo e = rep.estado();
        if (!e.cerrado && !e.suelto) {
            med.recordarPistas(vPista, e.elegidas);
            if (e.duracion > 0 && std::abs(e.segundos - vGuardado) >= 10) { anotarVideo(); vGuardado = e.segundos; }
            revisarBoton(e);
            return;
        }
        anotarVideo();
        const std::string grupoVisto = vGrupo, archivo = vArchivo;
        vGrupo.clear();
        avisoVideo = false;
        botonOp.ocultar();
        rep.soltar();
        escucharDeFondo();
        if (e.suelto) return;             // paso el video a otra ventana suya: no se sabe mas
        noLanzarHasta = SDL_GetTicks() + 800;
        if (!jugandoId.empty() || emu.abierto()) return;        // se puso a jugar: no interrumpir
        if (SDL_GetWindowFlags(ventana) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(ventana);
        SDL_RaiseWindow(ventana);
        const Grupo* g = serie(grupoVisto);
        const int i = g ? indiceDe(*g, archivo) : -1;
        if (i < 0) return;
        bool alFinal = e.hastaElFinal();
        if (!vProg.completo()) {          // sin minuto exacto: cuenta si estuvo abierto casi lo que dura
            const DetalleVideo* v = red.detalle(archivo);
            alFinal = v && v->segundos > 0 && (int)((SDL_GetTicks() - vInicio) / 1000) >= v->segundos * 9 / 10;
        }
        if (alFinal) med.marcar(archivo, true);
        if (!g->serie) return;            // pelicula o coleccion: se queda donde estaba
        cerrarTodo();
        irAVideos();
        mostrar(grupoVisto, alFinal && i + 1 < (int)g->medios.size() ? i + 1 : i);
        if (!alFinal) return;
        if (i + 1 >= (int)g->medios.size()) {
            notificar(es ? u8"Era el último capítulo" : "That was the last episode", 5000);
            return;
        }
        sig = {true, grupoVisto, g->medios[i + 1].id(), SDL_GetTicks() + 5000, 0};
        direccionHeld = 0;
    }
    void cerrarTodo() {
        dejarDeEscribir();
        menu.cerrar();
        menuDe = MENU_NADA;
        info.cerrar();
        pl.cerrar();
        pcol.cerrar();
        casillas.cerrar();
        pc.cerrar();
    }
    void irAVideos() {
        for (int i = 0; i < N_SISTEMAS; ++i)
            if (std::string(SISTEMAS[i]) == "vid" && i != sistema) cambiarSistema(i);
    }
    void elegirSiguiente(int opcion_) {
        if (!sig.abierta) return;
        sig.abierta = false;
        if (opcion_ != 0) return;                        // se queda en la lista, sobre el siguiente
        const Grupo* g = serie(sig.grupo);
        if (!g) return;
        noLanzarHasta = 0;
        reproducir(*g, indiceDe(*g, sig.archivo));
    }

    void reescanear() {
        const std::string venia = grupo;
        textos_.clear();
        pesos_.clear();
        med.escanear();
        grupo = venia;
        filtrar();
    }
    // Sin carpetas todavia se abre directo el explorador
    void agregarCarpeta() {
        menuDe = MENU_CARPETAS;
        porQuitar = -1;
        menu.abrir(enMusica() ? (es ? "Carpetas y canciones" : "Folders and songs") : (es ? "Carpetas y videos" : "Folders and videos"));
        opcionesCarpetas();
        direccionHeld = 0;
    }
    void opcionesCarpetas() {
        menu.nota = es ? u8"Quitar una carpeta solo la saca de la lista: no se borra nada." : "Removing a folder only takes it off the list: nothing is deleted.";
        menu.opciones = {es ? u8"Agregar carpeta…" : u8"Add folder…"};
        menu.opciones.push_back(enMusica() ? (es ? u8"Agregar canciones sueltas…" : u8"Add single songs…")
                                           : (es ? u8"Agregar videos sueltos…" : u8"Add single videos…"));
        if (!enMusica()) menu.opciones.push_back(es ? u8"Nueva carpeta personal…" : u8"New personal folder…");
        if (enMusica() && !med.musica.empty())
            {
            // con el mando, si no tiene boton propio, se quita desde el menu de opciones
            const std::string q = conMando && ctl.de("LCH").enlaces[L_QUITAR].m[0] < 0 && ctl.de("MED").enlaces[M_OPCIONES].m[0] >= 0
                ? control("MED", M_OPCIONES) + (es ? u8" → Quitar del launcher" : u8" → Remove from the launcher") : control("LCH", L_QUITAR);
            menu.nota = (es ? u8"Para quitar solo una canción o un álbum: elígelo y pulsa " : "To remove just a song or album: select it and press ") + q +
                        (es ? ". No se borra nada." : ". Nothing is deleted.");
        }
        if (!enMusica() && !med.archivosVideo.empty())
            menu.nota = es ? u8"Video suelto: elígelo y pulsa Quitar. No se borra el archivo."
                           : "Single video: select it and press Remove. The file is kept.";
        const std::vector<std::string>& v = enMusica() ? med.carpetasMusica : med.carpetasVideo;
        for (int i = 0; i < (int)v.size(); ++i)
        {
            std::string r = v[i];
            while (r.size() > 3 && (r.back() == '/' || r.back() == '\\')) r.pop_back();
            const size_t barra = r.find_last_of("/\\");
            const std::string corto = barra == std::string::npos || barra + 1 >= r.size() ? r : r.substr(barra + 1);
            menu.opciones.push_back(i == porQuitar ? (es ? u8"Pulsa otra vez para quitar: " : "Press again to remove: ") + corto
                                                   : (es ? "Quitar: " : "Remove: ") + corto + u8"  ·  " + v[i]);
        }
        if (enMusica() && !med.ocultas.empty())
            menu.opciones.push_back((es ? u8"Volver a mostrar lo quitado  ·  " : u8"Show removed music again  ·  ") + contar((int)med.ocultas.size()));
        menu.opciones.push_back(es ? "Cerrar" : "Close");
        menu.fila = std::min(menu.fila, (int)menu.opciones.size() - 1);
    }
    void elegirNueva() {
        dejarDeEscribir();
        const std::string c = elegirCarpeta(ventanaNativa());
        SDL_RaiseWindow(ventana);
        if (c.empty()) return;
        if (med.agregar(enMusica(), c)) {
            soloListas = soloAlbumes = false;
            grupo.clear();
            sel = 0;
            reescanear();
            const size_t n = grupos().size();
            notificar(n ? (es ? "Carpeta agregada" : "Folder added")
                        : (es ? u8"En esa carpeta no hay archivos compatibles" : "No supported files in that folder"), 3500);
        }
        menu.cerrar();
        menuDe = MENU_NADA;
    }
    bool hayMedios() const {
        return !(enMusica() ? med.carpetasMusica : med.carpetasVideo).empty() || !(enMusica() ? med.archivosMusica : med.archivosVideo).empty();
    }
    // Videos o canciones sueltas: se agregan uno o varios sin agregar su carpeta
    void elegirArchivos() {
        dejarDeEscribir();
        const std::vector<std::string> v = elegirArchivosDe(ventanaNativa(), enMusica());
        SDL_RaiseWindow(ventana);
        if (v.empty()) return;
        menu.cerrar();
        menuDe = MENU_NADA;
        agregarSueltos(v);
    }
    void agregarSueltos(const std::vector<std::string>& v) {
        const int n = med.agregarArchivos(enMusica(), v);
        if (!n) {
            notificar(enMusica() ? (es ? u8"Esas canciones ya estaban o no son compatibles" : "Those songs were already there or are not supported") :
                      es ? u8"Esos videos ya estaban o no son compatibles" : "Those videos were already there or are not supported", 3500);
            return;
        }
        soloListas = soloAlbumes = false;
        grupo.clear();
        busqueda.clear();
        sel = 0;
        reescanear();
        const std::vector<std::string>& todos = enMusica() ? med.archivosMusica : med.archivosVideo;
        const std::string primero = todos[todos.size() - n];
        for (int i = 0; i < (int)lista.size(); ++i)          // queda elegido el primero que entro
            for (const Medio& a : grupos()[lista[i]].medios)
                if (a.ruta == primero) sel = i;
        pos = (float)sel;
        if (enMusica()) {
            notificar(n == 1 ? (es ? u8"Canción agregada" : "Song added")
                             : std::to_string(n) + (es ? " canciones agregadas" : " songs added"), 3500);
            return;
        }
        notificar(n == 1 ? (es ? "Video agregado" : "Video added")
                         : std::to_string(n) + (es ? " videos agregados" : " videos added"), 3500);
    }
    // Lo elegido, si son videos sueltos: esos se pueden sacar del launcher
    std::vector<std::string> quitables() const {
        std::vector<std::string> v;
        if (const Medio* a = medioSel()) {
            if (a->agregado || (enMusica() && !grupoSel()->lista)) v.push_back(a->ruta);      // en musica, tambien lo que viene de una carpeta
        } else if (const Grupo* g = grupoSel()) {
            for (const Medio& a : g->medios) {
                if (!a.agregado && (!g->musica || g->lista)) return {};
                v.push_back(a.ruta);
            }
        }
        return v;
    }
    bool confirmandoQuitar() const {
        const std::vector<std::string> v = quitables();
        return !v.empty() && porQuitarMedio == v.front() + "|" + std::to_string(v.size()) && SDL_GetTicks() < porQuitarHasta;
    }
    // La primera vez pide confirmar; la segunda lo saca de la lista (el archivo no se toca)
    bool quitarSueltos() {
        const Grupo* gl = enMusica() ? grupoSel() : nullptr;
        if (gl && gl->lista) {
            if (const Medio* a = medioSel()) quitarDeLista(*gl, *a);
            else if (gl->lista > 0) borrarLista(*gl);
            return false;
        }
        if (const Grupo* gc = enMusica() ? nullptr : grupoSel(); gc && gc->carpeta) {   // nada se quita del launcher:
            if (const Medio* a = medioSel()) sacarDeCarpeta(gc->carpeta, a->ruta);       // el video sale de la carpeta
            else borrarCarpeta(gc->carpeta);                                             // o se elimina la carpeta
            return false;
        }
        const std::vector<std::string> v = quitables();
        if (v.empty()) return false;
        if (!confirmandoQuitar()) {
            porQuitarMedio = v.front() + "|" + std::to_string(v.size());
            porQuitarHasta = SDL_GetTicks() + 4000;
            notificar(v.size() == 1 ? std::string(es ? u8"Pulsa otra vez para quitar. El archivo no se borra."
                                                     : "Press again to remove it. The file is not deleted.")
                                    : (es ? (enMusica() ? u8"Pulsa otra vez para quitar las " : u8"Pulsa otra vez para quitar los ") : "Press again to remove all ") +
                                          std::to_string(v.size()) + (enMusica() ? (es ? " canciones. No se borran." : " songs. Nothing is deleted.")
                                                      : (es ? " videos. No se borran." : " videos. Nothing is deleted.")), 4000);
            return false;
        }
        porQuitarMedio.clear();
        if (enMusica()) {
            const std::string donde = grupoSel()->id;
            const int puesto = grupo.empty() ? sel : 0;
            med.quitarMusica(v);
            quedarse(donde);
            if (grupo.empty() && !buscandoMusica()) {              // si el album ya no esta, el de al lado
                bool sigue = false;
                for (int i : lista) sigue = sigue || grupos()[i].id == donde;
                if (!sigue) pos = (float)(sel = std::clamp(puesto, 0, std::max(0, (int)lista.size() - 1)));
            }
            notificar(es ? "Quitado del launcher. El archivo sigue en tu PC." : "Removed from the launcher. The file is still on your PC.", 3000);
            return true;
        }
        med.quitarArchivos(false, v);
        reescanear();
        if (sel >= (int)lista.size() && !lista.empty()) pos = (float)(sel = (int)lista.size() - 1);   // no en "Agregar"
        notificar(es ? "Quitado del launcher" : "Removed from the launcher", 2500);
        return true;
    }
    // --- Opciones de Musica con el mando: lo que en el teclado tiene tecla propia ---
    enum { O_VER, O_SUENA, O_PAUSA, O_SIGUIENTE, O_ANTERIOR, O_BUSCAR, O_RENOMBRAR, O_LISTA, O_QUITAR, O_ORDEN, O_MEZCLAR, O_REPRODUCTOR, O_AGREGAR, O_ACTUALIZAR, O_CERRAR, O_CARPETA, O_NUEVA_CARPETA, O_VIDEOS, O_VISTO };
    std::vector<int> accionesOpciones;
    void abrirOpcionesVideo() {
        dejarDeEscribir();
        const Grupo* g = grupoSel();
        const Medio* a = medioSel();
        menuDe = MENU_OPCIONES;
        menu.abrir(es ? "Opciones" : "Options");
        menu.nota = a ? nombreMedio(*a) : g ? g->nombre : std::string("Videos");
        menu.opciones.clear();
        accionesOpciones.clear();
        porQuitarMedio.clear();
        auto sumar = [this](int accion, const std::string& s) { accionesOpciones.push_back(accion); menu.opciones.push_back(s); };
        if (a || peliculaSel()) {
            sumar(O_CARPETA, es ? u8"Guardar en una carpeta…" : u8"Put in a folder…");
            sumar(O_VISTO, es ? u8"Marcar o desmarcar como visto" : u8"Mark as watched or not");
        }
        if (g && g->carpeta && a) sumar(O_QUITAR, es ? "Sacar de la carpeta" : "Take out of the folder");
        if (g && g->carpeta) {
            sumar(O_VIDEOS, es ? u8"Agregar o quitar videos de la carpeta…" : u8"Add or remove folder videos…");
            sumar(O_RENOMBRAR, es ? u8"Renombrar la carpeta…" : u8"Rename the folder…");
            if (!a) sumar(O_QUITAR, es ? "Eliminar la carpeta" : "Delete the folder");
        } else if (!quitables().empty()) sumar(O_QUITAR, es ? "Quitar del launcher" : "Remove from the launcher");
        sumar(O_NUEVA_CARPETA, es ? u8"Nueva carpeta personal…" : u8"New personal folder…");
        sumar(O_BUSCAR, es ? u8"Buscar…" : u8"Search…");
        sumar(O_REPRODUCTOR, es ? u8"Reproductor de video…" : u8"Video player…");
        sumar(O_AGREGAR, es ? u8"Agregar carpetas o videos…" : u8"Add folders or videos…");
        sumar(O_ACTUALIZAR, t().actualizar);
        sumar(O_CERRAR, es ? "Cerrar" : "Close");
        direccionHeld = 0;
    }
    void abrirOpciones() {
        if (!enMusica()) { abrirOpcionesVideo(); return; }
        dejarDeEscribir();
        const Grupo* g = grupoSel();
        const Medio* a = medioSel();
        menuDe = MENU_OPCIONES;
        menu.abrir(es ? "Opciones" : "Options");
        menu.nota = a ? nombreMedio(*a) : g ? g->nombre : std::string(es ? u8"Música" : "Music");
        menu.opciones.clear();
        accionesOpciones.clear();
        porQuitarMedio.clear();                          // borrar siempre pide confirmar aqui
        auto sumar = [this](int accion, const std::string& s) { accionesOpciones.push_back(accion); menu.opciones.push_back(s); };
        if (!suenan.empty()) {
            sumar(O_PAUSA, rmus.estado().pausa ? (es ? u8"Seguir con la música" : "Resume the music") : (es ? u8"Pausar la música" : "Pause the music"));
            sumar(O_SIGUIENTE, es ? u8"Siguiente canción" : "Next song");
            sumar(O_ANTERIOR, es ? u8"Canción anterior" : "Previous song");
            sumar(O_SUENA, es ? u8"Reproduciendo…" : u8"Now playing…");
        }
        if (g && (a || !g->lista)) sumar(O_LISTA, es ? u8"Agregar a una lista…" : u8"Add to a playlist…");
        if (g && g->lista && a) sumar(O_QUITAR, g->lista < 0 ? (es ? "Quitar de Favoritas" : "Remove from Favorites")
                                                             : (es ? "Quitar de esta lista" : "Remove from this playlist"));
        else if (g && g->lista > 0) sumar(O_RENOMBRAR, es ? u8"Renombrar la lista…" : u8"Rename the playlist…");
        if (g && g->lista > 0 && !a) sumar(O_QUITAR, es ? "Borrar la lista" : "Delete the playlist");
        else if (!quitables().empty()) sumar(O_QUITAR, es ? "Quitar del launcher" : "Remove from the launcher");
        if (grupo.empty() && !buscandoMusica()) sumar(O_VER, verSiguiente());
        if (grupo.empty() && !buscandoMusica() && !soloListas)
            sumar(O_ORDEN, std::string(es ? "Orden: " : "Sort: ") + (med.porArtista ? (es ? "Artista" : "Artist") : (es ? "Nombre" : "Name")));
        sumar(O_BUSCAR, es ? u8"Buscar…" : u8"Search…");
        sumar(O_MEZCLAR, es ? u8"Mezclar toda la música" : "Shuffle all music");
        sumar(O_REPRODUCTOR, es ? u8"Reproductor de música…" : u8"Music player…");
        sumar(O_AGREGAR, es ? u8"Agregar carpetas o canciones…" : u8"Add folders or songs…");
        sumar(O_ACTUALIZAR, t().actualizar);
        sumar(O_CERRAR, es ? "Cerrar" : "Close");
        direccionHeld = 0;
    }
    void usarOpcion(int i) {
        if (i < 0 || i >= (int)accionesOpciones.size()) return;
        const int accion = accionesOpciones[i];
        const Grupo* g = grupoSel();
        if (accion == O_ORDEN) {                         // se queda abierto, para ver como cambia
            alternarOrden();
            menu.opciones[i] = std::string(es ? "Orden: " : "Sort: ") + (med.porArtista ? (es ? "Artista" : "Artist") : (es ? "Nombre" : "Name"));
            return;
        }
        if (accion == O_QUITAR && g && !((g->lista || g->carpeta) && medioSel())) {   // borrar o quitar: dos veces
            const bool confirmado = g->lista ? confirmandoLista(*g) : g->carpeta ? confirmandoCarpeta(g->carpeta) : confirmandoQuitar();
            if (!confirmado) {
                quitarSueltos();
                menu.opciones[i] = es ? "Pulsa otra vez para confirmar" : "Press again to confirm";
                menu.nota = es ? "Los archivos no se borran." : "No files are deleted.";
                return;
            }
        }
        const int carpeta_ = g ? g->carpeta : 0;
        menu.cerrar();
        menuDe = MENU_NADA;
        switch (accion) {
            case O_CARPETA: abrirCarpetas(); break;
            case O_NUEVA_CARPETA: nuevaCarpeta(); break;
            case O_VIDEOS: casillasContenido(carpeta_); break;
            case O_VISTO: alternarVisto(); break;
            case O_VER: verMusica((vistaMusica() + 1) % 3); break;
            case O_SUENA: abrirPantallaMusica(); break;
            case O_PAUSA: rmus.mandar(ReproductorMusica::PAUSA); break;
            case O_ANTERIOR: rmus.mandar(ReproductorMusica::ANTERIOR); break;
            case O_SIGUIENTE: rmus.mandar(ReproductorMusica::SIGUIENTE); break;
            case O_BUSCAR: escribir(); break;
            case O_RENOMBRAR: if (carpeta_) renombrarCarpeta(carpeta_); else renombrarLista(); break;
            case O_LISTA: abrirListas(); break;
            case O_QUITAR: quitarSueltos(); break;
            case O_MEZCLAR: tocarTodo(); break;
            case O_REPRODUCTOR: abrirReproductores(); break;
            case O_AGREGAR: agregarCarpeta(); break;
            case O_ACTUALIZAR: actualizar(); break;
            default: break;
        }
    }

    // --- Listas propias ---
    std::vector<std::string> paraLista;      // canciones que se van a agregar
    std::string volverA;                     // lo que estaba elegido al abrir el menu
    int renombrando = 0;
    std::string nombreNueva() const {        // "Lista 1", "Lista 2"...
        for (int i = 1;; ++i) {
            const std::string n = (es ? "Lista " : "Playlist ") + std::to_string(i);
            if (!listaLlamada(n)) return n;
        }
    }
    int listaLlamada(const std::string& nombre) const {      // su id, o 0
        for (const ListaPropia& l : med.listas) if (plano(l.nombre) == plano(nombre)) return l.id;
        return 0;
    }
    void abrirListas() {
        const Grupo* g = enMusica() ? grupoSel() : nullptr;
        const Medio* a = medioSel();
        if (!g || (!a && g->lista)) return;
        dejarDeEscribir();
        paraLista.clear();
        if (a) paraLista.push_back(a->ruta);
        else for (const Medio& m : g->medios) paraLista.push_back(m.ruta);
        volverA = g->id;
        menuDe = MENU_LISTA;
        menu.abrir(es ? "Agregar a una lista" : "Add to a playlist");
        menu.nota = a ? nombreMedio(*a) : g->suelto() ? g->nombre
                  : g->nombre + u8"  ·  " + std::to_string(paraLista.size()) + (es ? " canciones" : " songs");
        menu.opciones = {es ? u8"Nueva lista…" : u8"New playlist…"};
        for (const ListaPropia& l : med.listas) {
            bool todas = true;
            for (const std::string& r : paraLista) todas = todas && std::find(l.rutas.begin(), l.rutas.end(), r) != l.rutas.end();
            menu.opciones.push_back(l.nombre + u8"  ·  " + (todas ? std::string(es ? u8"ya está" : "already there") : contar((int)l.rutas.size())));
        }
        menu.opciones.push_back(es ? "Cerrar" : "Close");
        direccionHeld = 0;
    }
    void nuevaLista() {                      // sin canciones todavia
        dejarDeEscribir();
        paraLista.clear();
        volverA.clear();
        menuDe = MENU_LISTA;
        menu.abrir(es ? "Nueva lista" : "New playlist");
        menu.opciones.clear();
        menu.nombrar("");
        direccionHeld = 0;
    }
    std::string contar(int n) const { return std::to_string(n) + (n == 1 ? (es ? u8" canción" : " song") : (es ? " canciones" : " songs")); }
    void ponerEnLista(int id, const std::string& nombre) {
        const int n = med.ponerEnLista(id, paraLista);
        cerrarMenu();
        if (paraLista.empty()) {
            quedarse("lis:" + std::to_string(id));
            notificar((es ? "Lista creada: " : "Playlist created: ") + nombre, 3000);
            return;
        }
        quedarse(volverA);
        notificar(n ? contar(n) + (es ? " en la lista " : " added to ") + nombre
                    : (es ? u8"Ya estaba en la lista " : "Already in ") + nombre, 3000);
    }
    void renombrarLista() {
        const Grupo* g = grupoSel();
        if (!g || g->lista <= 0) return;
        dejarDeEscribir();
        renombrando = g->lista;
        volverA = g->id;
        const std::string antes = g->nombre;
        menuDe = MENU_RENOMBRAR;
        menu.abrir(es ? "Cambiar el nombre de la lista" : "Rename playlist");
        menu.opciones.clear();
        menu.nombrar(antes);
        direccionHeld = 0;
    }
    void nombreDeLista(std::string n) {
        for (char& c : n) if (c == '\t') c = ' ';
        while (!n.empty() && n.front() == ' ') n.erase(0, 1);
        const int ya = n.empty() ? 0 : listaLlamada(n);
        if (menuDe == MENU_RENOMBRAR) {
            if (n.empty()) return;
            if (ya && ya != renombrando) { menu.nota = es ? "Ya tienes una lista con ese nombre." : "You already have a playlist with that name."; return; }
            med.renombrarLista(renombrando, n);
            cerrarMenu();
            quedarse(volverA);
            return;
        }
        if (n.empty()) n = nombreNueva();
        ponerEnLista(ya ? ya : med.crearLista(n), n);
    }
    void quitarDeLista(const Grupo& g, const Medio& a) {
        if (g.lista < 0) { favorito(); return; }
        const std::string donde = g.id, nombre = g.nombre, ruta_ = a.ruta;
        med.quitarDeLista(g.lista, ruta_);
        quedarse(donde);
        notificar((es ? "Quitada de " : "Removed from ") + nombre, 2500);
    }
    bool confirmandoLista(const Grupo& g) const { return porQuitarMedio == g.id && SDL_GetTicks() < porQuitarHasta; }
    void borrarLista(const Grupo& g) {
        if (!confirmandoLista(g)) {
            porQuitarMedio = g.id;
            porQuitarHasta = SDL_GetTicks() + 4000;
            notificar(es ? "Pulsa otra vez para borrar la lista. Las canciones no se borran."
                         : "Press again to delete the playlist. The songs are kept.", 4000);
            return;
        }
        porQuitarMedio.clear();
        med.borrarLista(g.lista);
        filtrar();
        notificar(es ? "Lista borrada" : "Playlist deleted", 2500);
    }
    // --- Carpetas personales de videos ---
    static int numeroCarpeta(const std::string& idGrupo) { return idGrupo.compare(0, 4, "car:") ? 0 : std::atoi(idGrupo.c_str() + 4); }
    std::string nombreCarpetaNueva() const {
        for (int i = 1;; ++i) {
            const std::string n = (es ? "Carpeta " : "Folder ") + std::to_string(i);
            if (!carpetaLlamada(n)) return n;
        }
    }
    int carpetaLlamada(const std::string& nombre) const {
        for (const ListaPropia& l : med.carpetas) if (plano(l.nombre) == plano(nombre)) return l.id;
        return 0;
    }
    std::string cuantosVideos(size_t n) const { return std::to_string(n) + (n == 1 ? " video" : " videos"); }
    size_t enCarpeta(int id) const {
        for (const Grupo& g : med.videos) if (g.carpeta == id) return g.medios.size();
        return 0;
    }
    // Rehace la lista de videos y deja elegida esa tarjeta, o lo que habia en ese puesto
    void refrescarVideos(const std::string& idElegir = "") {
        const int puesto = sel;
        filtrar();
        if (!grupo.empty() && !abierto()) { grupo.clear(); filtrar(); }        // la serie se quedo sin capitulos
        sel = std::clamp(puesto, 0, std::max(0, total() - 1));
        if (grupo.empty())
            for (int i = 0; i < (int)lista.size(); ++i) if (med.videos[lista[i]].id == idElegir) sel = i;
        pos = (float)sel;
    }
    // Meter o sacar, sin perder la estrella de una pelicula (afuera se marca la tarjeta; dentro, el archivo)
    void moverACarpeta(int id, const std::string& ruta, bool poner) {
        const std::string idArchivo = "arc:" + ruta;
        std::string deAntes;
        for (const Grupo& g : med.videosBase)
            if (g.suelto() && g.medios[0].ruta == ruta) deAntes = g.id;
        if (poner && !deAntes.empty() && med.favoritos.count(deAntes) && !med.favoritos.count(idArchivo)) med.favorito(idArchivo);
        med.ponerEnCarpeta(id, ruta, poner);
        if (!poner && !deAntes.empty() && med.favoritos.count(deAntes) != med.favoritos.count(idArchivo)) med.favorito(deAntes);
    }
    void sacarDeCarpeta(int id, const std::string& ruta) {
        moverACarpeta(id, ruta, false);
        refrescarVideos("car:" + std::to_string(id));
        notificar(es ? "Sacado de la carpeta" : "Taken out of the folder", 2500);
    }
    // El menu "A carpeta" de un video
    void abrirCarpetas() {
        const Medio* a = medioSel() ? medioSel() : peliculaSel();
        if (!a) return;
        dejarDeEscribir();
        paraCarpeta = a->ruta;
        const std::string titulo_ = a->nombre;
        menuDe = MENU_A_CARPETA;
        menu.abrir(es ? "Guardar en una carpeta" : "Put in a folder");
        menu.nota = titulo_;
        menu.opciones = {es ? u8"Nueva carpeta…" : u8"New folder…"};
        const ListaPropia* actual_ = med.carpetaDe(paraCarpeta);
        for (const ListaPropia& l : med.carpetas)
            menu.opciones.push_back(l.nombre + u8"  ·  " + (&l == actual_ ? std::string(es ? u8"está aquí" : "it is here") : cuantosVideos(enCarpeta(l.id))));
        if (actual_) menu.opciones.push_back(es ? "Sacar de la carpeta" : "Take out of the folder");
        menu.opciones.push_back(es ? "Cerrar" : "Close");
        direccionHeld = 0;
    }
    void elegirCarpetaPersonal(int i) {
        const int n = (int)med.carpetas.size();
        const ListaPropia* actual_ = med.carpetaDe(paraCarpeta);
        if (i == 0) { menu.opciones.clear(); menuDe = MENU_NOMBRE_CARPETA; carpetaMenu = 0; menu.nombrar(""); return; }
        if (i >= 1 && i <= n) {
            const ListaPropia l = med.carpetas[i - 1];
            cerrarMenu();
            moverACarpeta(l.id, paraCarpeta, true);
            refrescarVideos("car:" + std::to_string(l.id));
            notificar((es ? "Guardado en " : "Saved in ") + l.nombre, 3000);
            return;
        }
        const bool sacar = actual_ && i == n + 1;
        const int id = sacar ? actual_->id : 0;
        cerrarMenu();
        if (sacar) sacarDeCarpeta(id, paraCarpeta);
    }
    void nuevaCarpeta() {                    // vacia: despues se marcan sus videos
        dejarDeEscribir();
        casillas.cerrar();
        paraCarpeta.clear();
        carpetaMenu = 0;
        menuDe = MENU_NOMBRE_CARPETA;
        menu.abrir(es ? "Nueva carpeta" : "New folder");
        menu.opciones.clear();
        menu.nombrar("");
        direccionHeld = 0;
    }
    void renombrarCarpeta(int id) {
        std::string antes;
        for (const ListaPropia& l : med.carpetas) if (l.id == id) antes = l.nombre;
        if (antes.empty()) return;
        dejarDeEscribir();
        carpetaMenu = id;
        menuDe = MENU_NOMBRE_CARPETA;
        menu.abrir(es ? "Cambiar el nombre de la carpeta" : "Rename folder");
        menu.opciones.clear();
        menu.nombrar(antes);
        direccionHeld = 0;
    }
    void nombreDeCarpeta(std::string n) {
        for (char& c : n) if (c == '\t') c = ' ';
        while (!n.empty() && n.front() == ' ') n.erase(0, 1);
        const int ya = n.empty() ? 0 : carpetaLlamada(n);
        if (carpetaMenu) {                                 // renombrar
            if (n.empty()) return;
            if (ya && ya != carpetaMenu) { menu.nota = es ? "Ya tienes una carpeta con ese nombre." : "You already have a folder with that name."; return; }
            const int id = carpetaMenu;
            med.renombrarCarpeta(id, n);
            cerrarMenu();
            refrescarVideos("car:" + std::to_string(id));
            return;
        }
        if (n.empty()) n = nombreCarpetaNueva();
        const int id = ya ? ya : med.crearCarpeta(n);
        const std::string ruta = paraCarpeta;
        cerrarMenu();
        if (!ruta.empty()) moverACarpeta(id, ruta, true);
        refrescarVideos("car:" + std::to_string(id));
        notificar((es ? "Carpeta: " : "Folder: ") + n, 2500);
        if (ruta.empty()) casillasContenido(id);
    }
    // Marcar de una vez los videos de una carpeta
    void casillasContenido(int id) {
        std::string titulo_;
        for (const ListaPropia& l : med.carpetas) if (l.id == id) titulo_ = l.nombre;
        struct Uno { PantallaElegir::Fila fila; std::string ruta; };
        std::vector<Uno> v;
        for (const Grupo& g : med.videosBase)
            for (const Medio& a : g.medios) {
                std::string nombre = g.suelto() ? g.nombre : a.nombre, detalle;
                if (g.serie && a.capitulo)
                    nombre = g.nombre + u8" \u00b7 " + (a.temporada ? "T" + std::to_string(a.temporada) + " " : std::string()) + "Cap. " + std::to_string(a.capitulo);
                const ListaPropia* c = med.carpetaDe(a.ruta);
                if (c && c->id != id) detalle = (es ? "en " : "in ") + c->nombre;
                v.push_back({{nombre, detalle, c && c->id == id}, a.ruta});
            }
        if (v.empty()) { notificar(es ? u8"Primero agrega videos al launcher" : "Add some videos to the launcher first", 4000); return; }
        auto natural = [](const std::string& t_) {           // "Cap. 2" antes que "Cap. 10"
            std::string o, n;
            for (const char c : plano(t_) + " ") {
                if (c >= '0' && c <= '9') { n += c; continue; }
                if (!n.empty()) o += std::string(n.size() < 8 ? 8 - n.size() : 0, '0') + n;
                n.clear();
                o += c;
            }
            return o;
        };
        std::stable_sort(v.begin(), v.end(), [&natural](const Uno& a, const Uno& b) { return natural(a.fila.texto) < natural(b.fila.texto); });
        std::vector<PantallaElegir::Fila> filas;
        std::vector<std::string> rutas;
        for (const Uno& u : v) { filas.push_back(u.fila); rutas.push_back(u.ruta); }
        dejarDeEscribir();
        casillas.abrir(titulo_, es ? "Marca los videos de la carpeta. Cada video solo puede estar en una"
                                   : "Tick the videos for this folder. A video can only be in one", "", filas,
                       [this, id, rutas](int i, bool poner) { moverACarpeta(id, rutas[i], poner); refrescarVideos("car:" + std::to_string(id)); }, [] {});
        casillas.exclusiva = false;
        direccionHeld = 0;
    }
    void menuDeCarpeta(int id) {
        std::string nombre;
        for (const ListaPropia& l : med.carpetas) if (l.id == id) nombre = l.nombre;
        dejarDeEscribir();
        carpetaMenu = id;
        porQuitarMedio.clear();
        menuDe = MENU_CARPETA;
        menu.abrir(nombre);
        menu.nota = es ? u8"Eliminarla no borra ningún video." : "Deleting it removes no videos.";
        menu.opciones = {es ? u8"Agregar o quitar videos…" : u8"Add or remove videos…", es ? u8"Cambiar nombre…" : u8"Rename…",
                         es ? "Eliminar carpeta" : "Delete folder", es ? "Cerrar" : "Close"};
        direccionHeld = 0;
    }
    bool confirmandoCarpeta(int id) const { return porQuitarMedio == "car:" + std::to_string(id) && SDL_GetTicks() < porQuitarHasta; }
    bool borrarCarpeta(int id) {
        if (!confirmandoCarpeta(id)) {
            porQuitarMedio = "car:" + std::to_string(id);
            porQuitarHasta = SDL_GetTicks() + 4000;
            notificar(es ? "Pulsa otra vez para eliminar la carpeta. Los videos no se borran."
                         : "Press again to delete the folder. The videos are kept.", 4000);
            return false;
        }
        porQuitarMedio.clear();
        std::vector<std::string> rutas;
        for (const ListaPropia& l : med.carpetas) if (l.id == id) rutas = l.rutas;
        for (const std::string& r : rutas) moverACarpeta(id, r, false);
        Pedido p;                                            // la portada elegida a mano no pasa a otra carpeta
        p.id = "car:" + std::to_string(id);
        p.tipo = Pedido::ARCHIVO;
        red.restaurar(p);
        if (grupo == p.id) grupo.clear();
        med.borrarCarpeta(id);
        refrescarVideos();
        notificar(es ? "Carpeta eliminada" : "Folder deleted", 2500);
        return true;
    }
    // G (o "Editar"): sobre una carpeta, sus opciones; sobre un video, a que carpeta va
    void accionCarpeta() {
        const Grupo* g = grupoSel();
        if (medioSel() || peliculaSel()) abrirCarpetas();
        else if (g && g->carpeta) menuDeCarpeta(g->carpeta);
        else nuevaCarpeta();
    }
    void* ventanaNativa() {
#ifdef _WIN32
        SDL_SysWMinfo info_;
        SDL_VERSION(&info_.version);
        if (SDL_GetWindowWMInfo(ventana, &info_)) return info_.info.win.window;
#endif
        return nullptr;
    }

    Pedido pedidoGrupo(const Grupo& g) const {
        Pedido p;
        p.id = g.id;
        p.nombre = g.nombre;
        p.anio = g.anio;
        p.tipo = g.musica ? Pedido::ARCHIVO : g.serie ? Pedido::SERIE : g.suelto() ? Pedido::PELICULA : Pedido::ARCHIVO;
        p.poster = g.poster;
        if (!g.lista && !g.medios.empty()) p.archivo = g.medios[0].ruta;
        if (g.musica && !g.album.empty()) {
            p.tipo = Pedido::ALBUM;
            p.nombre = g.album;
            p.artista = g.varios ? "Various Artists" : g.artista;
            for (size_t i = 1; i < g.medios.size() && i < 5; ++i) p.mas.push_back(g.medios[i].ruta);
        }
        return p;
    }
    Pedido pedidoMedio(const Grupo& g, const Medio& a) const {
        if (a.de) return pedidoMedio(*a.de, a.de->medios[a.enDe]);       // como fuera de la carpeta
        Pedido p;
        p.id = a.id();
        p.nombre = a.nombre;
        p.archivo = a.ruta;
        p.poster = a.poster;
        if (g.musica) p.tipo = Pedido::ARCHIVO;
        else if (g.serie && a.capitulo) {
            p.tipo = Pedido::CAPITULO;
            p.serie = g.id;
            p.nombre = g.nombre;
            p.anio = g.anio;
            p.temporada = a.temporada;
            p.capitulo = a.capitulo;
        } else {
            p.tipo = g.serie ? Pedido::ARCHIVO : Pedido::PELICULA;
            p.exacto = !g.suelto();       // en "Cumpleaños/torta.mp4" no queremos la pelicula parecida
        }
        return p;
    }

    static int matizDe(const std::string& s) {
        unsigned n = 2166136261u;
        for (unsigned char c : s) n = (n ^ c) * 16777619u;
        return (int)(n % 360);
    }
    // El titulo del capitulo (TMDB o el del archivo) con su numero
    std::string nombreMedio(const Medio& a) const {
        if (!a.capitulo) return a.nombre;
        std::string titulo = a.nombre;
        if (const Ficha* f = red.ficha(a.id())) if (!f->genero.empty()) titulo = f->genero;
        std::string s = a.temporada ? "T" + std::to_string(a.temporada) + u8" · " : std::string();
        s += (es ? u8"Capítulo " : "Episode ") + std::to_string(a.capitulo);
        return titulo.empty() ? s : s + u8" · " + titulo;
    }
    // Portada de una serie o pelicula; si es una carpeta sin imagen propia, la de su primer archivo
    // El album de una cancion que se esta viendo dentro de una lista
    const Grupo& dueno(const Grupo& g, const Medio& a) const {
        if (g.lista) for (const Grupo& o : med.musica) if (o.id == a.deGrupo) return o;
        return g;
    }
    SDL_Texture* portadaGrupo(const Grupo& g) {
        if (g.carpeta)                      // la imagen elegida a mano, o una con su nombre
            return d.portada(g.nombre.c_str(), es ? "CARPETA" : "FOLDER", matizDe(g.id), matizDe(g.nombre) % 5, red.archivoPortada(g.id), false);
        red.pedirMedio(pedidoGrupo(g));
        std::string archivo = red.archivoPortada(g.id);
        if (archivo.empty() && !g.suelto() && !g.lista) {
            red.pedirMedio(pedidoMedio(g, g.medios[0]));
            archivo = red.archivoPortada(g.medios[0].id());
        }
        const char* clase = g.lista ? (es ? "LISTA" : "PLAYLIST") : g.musica ? (es ? u8"MÚSICA" : "MUSIC") : g.serie ? "SERIE" : g.suelto() ? (es ? u8"PELÍCULA" : "MOVIE") : "VIDEOS";
        return d.portada(g.nombre.c_str(), clase, matizDe(g.id), matizDe(g.nombre) % 5, archivo, g.musica);
    }
    SDL_Texture* portadaMedio(const Grupo& g, const Medio& a) {
        if (a.de) return a.de->suelto() ? portadaGrupo(*a.de) : portadaMedio(*a.de, a.de->medios[a.enDe]);
        if (const Grupo& o = dueno(g, a); &o != &g) {
            red.pedirMedio(pedidoGrupo(o));
            return portadaMedio(o, a);
        }
        red.pedirMedio(pedidoMedio(g, a));
        std::string archivo = red.archivoPortada(a.id());
        if (archivo.empty() && g.musica) archivo = red.archivoPortada(g.id);    // la caratula del album
        const std::string nombre = a.capitulo ? (es ? u8"Capítulo " : "Episode ") + std::to_string(a.capitulo) : a.nombre;
        return d.portada(nombre.c_str(), g.nombre.c_str(), matizDe(g.id), matizDe(a.ruta) % 5, archivo, g.musica);
    }

    std::string propio(const std::string& archivoTexto) {
        if (archivoTexto.empty()) return "";
        auto it = textos_.find(archivoTexto);
        if (it == textos_.end()) it = textos_.emplace(archivoTexto, leerTexto(archivoTexto)).first;
        return it->second;
    }

    // --- Portadas elegidas a mano ---
    enum { P_PC, P_OTRA, P_NOMBRE, P_AUTO, P_CERRAR, P_QUITAR, P_CARATULAS };
    std::string opcionCaratulas() const {
        return std::string(es ? u8"Buscar carátulas en internet: " : "Look for covers online: ") + (med.caratulas ? (es ? u8"Sí" : "Yes") : "No");
    }
    void abrirPortada() {
        dejarDeEscribir();
        std::string titulo;
        if (const Medio* a = medioSel()) { portadaDe = pedidoMedio(*grupoSel(), *a); titulo = nombreMedio(*a); }
        else if (const Grupo* g = grupoSel()) { portadaDe = pedidoGrupo(*g); titulo = g->nombre; }
        else if (const Juego* j = actual(); j && !enCarpetas()) { portadaDe = red.pedidoJuego(*j); titulo = j->nombre; }
        else return;
        menuDe = MENU_PORTADA;
        menu.abrir(titulo);
        menu.cuadrada = enMusica();
        const bool linea = portadaDe.tipo != Pedido::ARCHIVO;
        const bool nombre = linea && portadaDe.tipo != Pedido::CAPITULO;
        accionesPortada = {P_PC};
        menu.opciones = {es ? "Elegir una imagen de mi PC" : "Choose an image from my PC"};
        if (linea) { accionesPortada.push_back(P_OTRA); menu.opciones.push_back(es ? u8"Buscar otra en internet" : "Find another one online"); }
        if (nombre) { accionesPortada.push_back(P_NOMBRE); menu.opciones.push_back(es ? "Buscar con otro nombre" : "Search under another name"); }
        accionesPortada.push_back(P_AUTO); menu.opciones.push_back(es ? u8"Volver a la automática" : "Back to automatic");
        if (!quitables().empty()) { accionesPortada.push_back(P_QUITAR); menu.opciones.push_back(es ? "Quitar del launcher" : "Remove from the launcher"); }
        if (enMusica()) { accionesPortada.push_back(P_CARATULAS); menu.opciones.push_back(opcionCaratulas()); }
        accionesPortada.push_back(P_CERRAR); menu.opciones.push_back(es ? "Cerrar" : "Close");
        menu.nota = es ? u8"También puedes arrastrar una imagen a esta ventana." : "You can also drag an image onto this window.";
        direccionHeld = 0;
    }
    void sinClave() {
        menu.nota = conControles(portadaDe.tipo == Pedido::JUEGO
            ? (es ? u8"Falta la clave de SteamGridDB. Pulsa {claves} en la pantalla principal." : "The SteamGridDB key is missing. Press {claves} on the main screen.")
            : (es ? u8"Falta la clave de TMDB. Pulsa {claves} en la pantalla principal." : "The TMDB key is missing. Press {claves} on the main screen."));
    }
    void ponerImagen(const std::string& archivo) {
        if (archivo.empty()) return;
        if (!red.ponerPortada(portadaDe.id, archivo)) {
            menu.nota = es ? u8"No se pudo leer esa imagen. Usa jpg, png o bmp." : "Could not read that image. Use jpg, png or bmp.";
            return;
        }
        d.olvidarPortadas();
        menu.nota = es ? "Portada cambiada." : "Cover changed.";
    }
    // Al cambiar el nombre de una serie, sus capitulos se vuelven a buscar
    void olvidarCapitulos() {
        if (portadaDe.tipo != Pedido::SERIE) return;
        for (const Grupo& g : med.videos)
            if (g.id == portadaDe.id)
                for (const Medio& a : g.medios) red.borrar(a.id());
    }
    void elegirMenu(int i) {
        if (menuDe == MENU_CARPETAS) {
            const int cuantas = (int)(enMusica() ? med.carpetasMusica : med.carpetasVideo).size();
            const int antes = enMusica() ? 2 : 3;             // opciones de arriba
            if (i == 0) elegirNueva();
            else if (i == 1) elegirArchivos();
            else if (i < antes) nuevaCarpeta();
            else if (i == antes + cuantas && enMusica() && !med.ocultas.empty()) {
                med.mostrarOcultas();
                reescanear();
                cerrarMenu();
            }
            else if (i >= antes + cuantas) cerrarMenu();
            else if (porQuitar != i - antes) { porQuitar = i - antes; opcionesCarpetas(); }
            else {
                med.quitar(enMusica(), i - antes);
                porQuitar = -1;
                grupo.clear();
                sel = 0;
                reescanear();
                opcionesCarpetas();
            }
            return;
        }
        if (menuDe == MENU_REPRODUCTOR) { usarReproductor(i); return; }
        if (menuDe == MENU_A_CARPETA) { elegirCarpetaPersonal(i); return; }
        if (menuDe == MENU_NOMBRE_CARPETA) return;
        if (menuDe == MENU_CARPETA) {
            const int id = carpetaMenu;
            if (i == 0) { cerrarMenu(); casillasContenido(id); }
            else if (i == 1) renombrarCarpeta(id);
            else if (i == 2) {
                if (confirmandoCarpeta(id)) { cerrarMenu(); borrarCarpeta(id); }
                else { borrarCarpeta(id); menu.opciones[2] = es ? "Pulsa otra vez para confirmar" : "Press again to confirm"; }
            } else cerrarMenu();
            return;
        }
        if (menuDe == MENU_LISTA) {
            if (i == 0) menu.nombrar("");
            else if (i > 0 && i <= (int)med.listas.size()) {
                const ListaPropia l = med.listas[i - 1];
                ponerEnLista(l.id, l.nombre);
            } else cerrarMenu();
            return;
        }
        if (menuDe == MENU_RENOMBRAR) return;
        if (menuDe == MENU_OPCIONES) { usarOpcion(i); return; }
        if (i < 0 || i >= (int)accionesPortada.size()) return;
        switch (accionesPortada[i]) {
            case P_PC: {
                const std::string f = elegirImagen(ventanaNativa());
                SDL_RaiseWindow(ventana);
                ponerImagen(f);
                break;
            }
            case P_OTRA:
                if (!red.otraPortada(portadaDe)) sinClave();
                else menu.nota = es ? u8"Buscando otra… si el servicio solo tiene una, se queda igual." : u8"Searching… if there is only one, it stays the same.";
                break;
            case P_QUITAR:
                if (quitarSueltos()) { menu.cerrar(); menuDe = MENU_NADA; }
                else menu.opciones[i] = es ? "Pulsa otra vez para quitarlo" : "Press again to remove it";
                break;
            case P_CARATULAS:
                med.buscarCaratulas(!med.caratulas);
                red.buscarCaratulas(med.caratulas);
                menu.opciones[i] = opcionCaratulas();
                menu.nota = med.caratulas ? (es ? u8"Solo para álbumes sin carátula: se envían el artista y el álbum a MusicBrainz." : "Only for albums without a cover: artist and album are sent to MusicBrainz.")
                                          : (es ? u8"Ya no se busca sola. Las que se bajaron se quedan." : "No more automatic lookups. Downloaded covers stay.");
                break;
            case P_NOMBRE: {
                const std::string antes = red.nombreBuscado(portadaDe.id);
                const std::string de = portadaDe.artista.empty() || portadaDe.artista == "Various Artists" ? "" : portadaDe.artista + " ";
                menu.nombrar(antes.empty() ? de + portadaDe.nombre : antes);
                break;
            }
            case P_AUTO: {
                const bool renombrado = !red.nombreBuscado(portadaDe.id).empty();
                red.restaurar(portadaDe);
                if (renombrado) olvidarCapitulos();
                d.olvidarPortadas();
                menu.nota = es ? u8"Portada automática." : "Automatic cover.";
                break;
            }
            default: cerrarMenu(); break;
        }
    }
    void confirmarNombre() {
        std::string n = menu.nombre;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        if (menuDe == MENU_LISTA || menuDe == MENU_RENOMBRAR) { nombreDeLista(n); return; }
        if (menuDe == MENU_NOMBRE_CARPETA) { nombreDeCarpeta(n); return; }
        if (n.empty()) return;
        menu.dejarDeNombrar();
        if (!red.buscarComo(portadaDe, n)) { sinClave(); return; }
        olvidarCapitulos();
        d.olvidarPortadas();
        menu.nota = (es ? "Buscando como: " : "Searching as: ") + n;
    }
    void cerrarMenu() { menu.cerrar(); menuDe = MENU_NADA; filtrar(indiceActual()); }
    void volverMenu() {
        if (menu.nombrando && !menu.opciones.empty()) menu.dejarDeNombrar();
        else cerrarMenu();
    }
    void dibujarMenu() {
        SDL_Texture* vista = nullptr;
        if (menuDe == MENU_PORTADA || menuDe == MENU_CARPETA) {
            if (const Medio* a = medioSel()) vista = portadaMedio(*grupoSel(), *a);
            else if (const Grupo* g = grupoSel()) vista = portadaGrupo(*g);
            else if (const Juego* j = actual()) vista = portada(*j);
        }
        const bool ps = mandos.esPlayStation();
        const bool deLista = menuDe == MENU_LISTA || menuDe == MENU_RENOMBRAR || menuDe == MENU_NOMBRE_CARPETA;
        const std::string ayudaMenu = tecladoDe == C_MENU ? std::string()          // la da el teclado en pantalla
            : menu.nombrando && deLista ? std::string(es ? u8"Enter: guardar  ·  Esc: volver" : u8"Enter: save  ·  Esc: back")
            : menu.nombrando ? std::string(es ? "Enter: buscar  ·  Esc: volver" : "Enter: search  ·  Esc: back")
            : conMando ? poner(poner(t().ayudaPausa, "{si}", ps ? (es ? "Cruz" : "Cross") : "A"), "{no}", ps ? (es ? u8"Círculo" : "Circle") : "B")
            : std::string(es ? u8"Flechas: elegir  ·  Enter o clic: aceptar  ·  Esc: volver" : u8"Arrows: choose  ·  Enter or click: accept  ·  Esc: back");
        zonas.clear();
        menu.dibujar(d, W, H, ayudaMenu,
                     menuDe == MENU_RENOMBRAR ? std::string(es ? "Nombre de la lista:" : "Playlist name:")
                     : menuDe == MENU_NOMBRE_CARPETA ? (carpetaMenu ? std::string(es ? "Nombre de la carpeta:" : "Folder name:")
                                               : (es ? u8"Nombre de la carpeta (si lo dejas vacío: " : "Folder name (if left empty: ") + nombreCarpetaNueva() + "):")
                     : menuDe == MENU_LISTA ? (es ? u8"Nombre de la lista (si lo dejas vacío: " : "Playlist name (if left empty: ") + nombreNueva() + "):"
                     : std::string(es ? "Escribe el nombre con el que aparece en internet:" : "Type the name it has online:"),
                     vista, [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); },
                     [this](int i) { elegirMenu(i); });
    }

    // --- Capitulos de una serie o videos de una carpeta: fila horizontal y ficha debajo ---
    bool enCapitulos() const {
        const Grupo* g = enMedios() ? abierto() : nullptr;
        return g && !g->musica;
    }
    static std::string reloj(int s) {
        char b[32];
        if (s >= 3600) std::snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
        else std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
        return b;
    }
    static std::string duracion(int s) {
        if (s < 60) return std::to_string(s) + " s";
        const int m = (s + 30) / 60;
        return m < 60 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
    }
    static std::string peso(long long bytes) {
        char b[32];
        if (bytes >= (1LL << 30)) std::snprintf(b, sizeof b, "%.2f GB", bytes / 1073741824.0);
        else std::snprintf(b, sizeof b, "%.1f MB", bytes / 1048576.0);
        return b;
    }
    const DatoArchivo& datoArchivo(const std::string& ruta) {       // una sola vez por archivo, no en cada cuadro
        auto it = pesos_.find(ruta);
        if (it == pesos_.end()) {
            DatoArchivo a;
            std::error_code ec;
            const auto n = std::filesystem::file_size(std::filesystem::u8path(ruta), ec);
            if (!ec) a.bytes = (long long)n;
            a.nube = archivoEnNube(ruta);
            it = pesos_.emplace(ruta, a).first;
        }
        return it->second;
    }
    std::string tituloCapitulo(const Medio& a) const {      // el de TMDB o el del archivo, sin el numero
        if (const Ficha* f = red.ficha(a.id())) if (!f->genero.empty()) return f->genero;
        return a.nombre;
    }
    // Parte un nombre largo sin espacios en varias lineas
    std::vector<std::string> trozos(const std::string& s, float tam, float tope, int cuantas) {
        std::vector<std::string> o(1);
        for (size_t i = 0; i < s.size();) {
            const size_t antes = i;
            siguienteCodigo(s, i);
            const std::string letra = s.substr(antes, i - antes);
            if (!o.back().empty() && d.medir(o.back() + letra, tam, false) > tope) {
                if ((int)o.size() == cuantas) { o.back() = PantallaMenu::recortado(d, o.back() + s.substr(antes), tam, false, tope); break; }
                o.push_back("");
            }
            o.back() += letra;
        }
        return o;
    }

    void tarjetaCapitulo(const Grupo& g, int i, float x, float y, float w, float h) {
        const Medio& a = g.medios[lista[i]];
        const bool elegido = i == sel;
        red.pedirMedio(pedidoMedio(g, a));
        const std::string archivo = red.archivoPortada(a.id());
        d.sombra(x, y + 8, w, h, elegido ? 160 : 90);
        if (!archivo.empty())
            d.escena(d.portada(a.nombre.c_str(), g.nombre.c_str(), matizDe(g.id), matizDe(a.ruta) % 5, archivo),
                     x, y, w, h, elegido ? 255 : 150);
        else {                                              // todavia sin imagen: el numero en grande
            d.caja(x, y, w, h, 6, hsl((float)matizDe(g.id), .45f, elegido ? .30f : .20f));
            centrado(a.capitulo ? std::to_string(a.capitulo) : std::string(u8"\u25ba"), x + w / 2, y + h / 2 - 30, 46,
                     alfa(BLANCO, 190), true);
        }
        if (elegido) d.borde(x - 3, y - 3, w + 6, h + 6, 6, 3, BLANCO);
        auto marca = [&](const std::string& s, float mx, float my) {
            d.caja(mx, my, d.medir(s, 12, true) + 16, 20, 10, {0, 0, 0, 200});
            d.texto(s, mx + 8, my + 2, 12, BLANCO, true);
        };
        const auto p = med.progresos.find(a.id());
        if (med.terminados.count(a.id())) marca(es ? "Visto" : "Watched", x + 8, y + 8);
        else if (p != med.progresos.end()) {
            const DetalleVideo* v = red.detalle(a.id());
            if (v && v->segundos) {          // cuanto lleva
                const float parte = std::min(1.f, p->second / (float)v->segundos);
                d.caja(x + 8, y + h - 7, w - 16, 4, 2, {0, 0, 0, 190});
                d.caja(x + 8, y + h - 7, std::max(4.f, (w - 16) * parte), 4, 2, {255, 205, 90, 255});
            }
            marca(es ? "A medias" : "In progress", x + 8, y + 8);
        } else if (med.vistos.count(a.id())) marca(es ? "Abierto" : "Opened", x + 8, y + 8);
        if (const DetalleVideo* v = red.detalle(a.id()); v && v->segundos) {
            const std::string s = reloj(v->segundos);
            marca(s, x + w - d.medir(s, 12, true) - 24, y + h - 28);
        }
        if (!g.serie && med.favoritos.count(a.id())) d.estrella(x + w - 30, y + 8, 22, BLANCO, true);
        std::string rotulo = tituloCapitulo(a);
        if (a.capitulo) {
            const std::string n = std::to_string(a.capitulo);
            rotulo = rotulo.empty() ? (es ? u8"Capítulo " : "Episode ") + n : n + ". " + rotulo;
            if (a.temporada) rotulo = "T" + std::to_string(a.temporada) + u8" · " + rotulo;
        }
        d.corrido(rotulo, x, y + h + 12, w, 14, alfa(BLANCO, elegido ? 255 : 150), elegido, elegido);
        zona(x, y, w, h + 36, [this, i](int clics) { elegir(i); if (clics >= 2) lanzar(); });
    }

    void pastillasTemporada(const Grupo& g) {
        const std::vector<int> t = temporadasDe(g);
        std::vector<std::string> nombres;
        float total = -8;
        for (int n : t) {
            nombres.push_back(n ? (es ? "Temporada " : "Season ") + std::to_string(n) : std::string(es ? "Otros" : "Other"));
            total += d.medir(nombres.back(), 13, true) + 24 + 8;
        }
        float x = (W - total) / 2;
        if (total > W - 80) {                    // muchas: nombres cortos
            total = -8;
            for (size_t i = 0; i < t.size(); ++i) { nombres[i] = "T" + std::to_string(t[i]); total += d.medir(nombres[i], 13, true) + 24 + 8; }
            x = (W - total) / 2;
        }
        for (size_t i = 0; i < t.size(); ++i) {
            const float w = d.medir(nombres[i], 13, true) + 24;
            const bool on = t[i] == temporadaSel;
            const int numero = t[i];
            d.caja(x, 143, w, 24, 12, on ? BLANCO : SDL_Color{255, 255, 255, 30});
            d.texto(nombres[i], x + 12, 146, 13, on ? SDL_Color{17, 17, 17, 255} : BLANCO, true);
            zona(x, 143, w, 24, [this, numero](int) { temporadaSel = numero; sel = 0; filtrar(); });
            x += w + 8;
        }
    }
    void botonOrden() {
        const Grupo* dentro = enMedios() && !enMusica() ? abierto() : nullptr;
        if ((!grupo.empty() && !(dentro && dentro->carpeta)) || (enMusica() && med.musica.empty())) return;
        float fin = W - 36;
        auto pastilla = [&](const std::string& s, std::function<void(int)> f, bool on = false) {
            const float w = d.medir(s, 13, true) + 28, x = fin - w;
            d.caja(x, 114, w, 26, 13, on ? BLANCO : SDL_Color{255, 255, 255, 30});
            d.texto(s, x + 14, 118, 13, on ? SDL_Color{17, 17, 17, 255} : BLANCO, true);
            zona(x, 114, w, 26, f);
            fin = x - 8;
        };
        if (dentro) {                            // dentro de una carpeta personal
            const int id = dentro->carpeta;
            pastilla(confirmandoCarpeta(id) ? (es ? u8"¿Seguro? Pulsa otra vez" : "Sure? Press again") : (es ? "Eliminar carpeta" : "Delete folder"),
                     [this, id](int) { borrarCarpeta(id); });
            pastilla(es ? "Renombrar" : "Rename", [this, id](int) { renombrarCarpeta(id); });
            pastilla(es ? "Agregar videos" : "Add videos", [this, id](int) { casillasContenido(id); });
            return;
        }
        if (enMusica()) {
            pastilla(es ? "Aleatorio: todo" : "Shuffle all", [this](int) { tocarTodo(); });
            std::string cual = "Windows";
            if (!med.reproductorMusica.empty())
                for (const Programa& p : reproductoresMusica()) if (p.ruta == med.reproductorMusica) cual = p.nombre;
            pastilla((es ? "Reproductor: " : "Player: ") + cual, [this](int) { abrirReproductores(); });
            if (!buscandoMusica()) {                 // de derecha a izquierda: Todo, Listas, Albumes
                pastilla(es ? u8"Álbumes" : "Albums", [this](int) { verMusica(2); }, soloAlbumes);
                pastilla(es ? "Listas" : "Lists", [this](int) { verMusica(1); }, soloListas);
                pastilla(es ? "Todo" : "All", [this](int) { verMusica(0); }, !soloListas && !soloAlbumes);
            }
            if (!buscandoMusica() && !soloListas)
                pastilla(std::string(es ? "Orden: " : "Sort: ") + (med.porArtista ? (es ? "Artista" : "Artist") : (es ? "Nombre" : "Name")),
                         [this](int) { alternarOrden(); });
            return;
        }
        if (!lista.empty())
            pastilla(std::string(es ? "Orden: " : "Sort: ") +
                         (med.porRecientes ? (es ? "Recientes" : "Recent") : (es ? "Nombre" : "Name")),
                     [this](int) { alternarOrden(); });
        std::string cual = med.reproductor == "sistema" ? "Windows" : es ? u8"Automático" : "Automatic";
        if (!med.reproductor.empty())
            for (const Programa& p : reproductores()) if (p.ruta == med.reproductor) cual = p.nombre;
        pastilla((es ? "Reproductor: " : "Player: ") + cual, [this](int) { abrirReproductores(); });
    }

    // Encima del launcher mientras el video esta en el reproductor
    void dibujarReproduciendo() {
        const Grupo* g = serie(vGrupo);
        const int i = g ? indiceDe(*g, vArchivo) : -1;
        zonas.clear();
        d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 240});
        centrado((es ? "Reproduciendo en " : "Playing in ") + vProg.nombre, W / 2, H / 2 - 66, 30, BLANCO, true);
        if (i >= 0)
            d.corrido(g->suelto() ? g->nombre : g->nombre + u8"  ·  " + nombreMedio(g->medios[i]),
                      60, H / 2 - 16, W - 120, 16, alfa(BLANCO, 190), false, true, true);
        const char* aviso_ = !vProg.completo()
            ? (es ? u8"Con este reproductor no se guarda el minuto" : "This player does not report the position")
            : g && g->serie ? (es ? u8"Al terminar el capítulo vuelves aquí" : "You will return here when the episode ends")
                            : (es ? u8"Se guarda el minuto en que lo dejes" : "The position is saved when you stop");
        centrado(aviso_, W / 2, H / 2 + 14, 14, alfa(BLANCO, 140));
        const std::string s = es ? "Volver al launcher" : "Back to the launcher";
        const float w = d.medir(s, 15, true) + 50;
        boton((W - w) / 2, H / 2 + 56, w, s, false, [this](int) { avisoVideo = false; });
        if (vProg.completo() && mandos.hay()) {      // con los botones elegidos en Controles
            const bool ps = mandos.esPlayStation();
            auto bot = [&](int i) -> std::string {
                const Enlace& e = ctl.de("VIS").enlaces[i];
                return e.m[0] < 0 ? "" : PantallaControles::nombreBoton(e.m[0], es, ps);
            };
            auto dos = [&](int uno, int otro, int primero, const char* junto) -> std::string {
                const Enlace& x = ctl.de("VIS").enlaces[uno], &y = ctl.de("VIS").enlaces[otro];
                if (x.m[0] == primero && y.m[0] == primero + 1) return junto;
                const std::string p = bot(uno), q = bot(otro);
                return p.empty() ? q : q.empty() ? p : p + " / " + q;
            };
            std::string m = es ? u8"Con el mando:" : u8"Gamepad:";
            bool primero = true;
            auto sumar = [&](const std::string& b_, const char* que) {
                if (b_.empty()) return;
                m += std::string(primero ? "  " : u8"  ·  ") + b_ + " " + que;
                primero = false;
            };
            sumar(bot(V_PAUSA), es ? "pausa" : "pause");
            sumar(dos(V_ATRAS, V_ADELANTE, SDL_CONTROLLER_BUTTON_DPAD_LEFT, u8"←→"), "10 s");
            sumar(bot(V_OPENING), es ? "saltar opening" : "skip intro");
            sumar(dos(V_SUBIR, V_BAJAR, SDL_CONTROLLER_BUTTON_DPAD_UP, u8"↑↓"), es ? "volumen" : "volume");
            sumar(bot(V_AUDIO), "audio");
            sumar(bot(V_SUBTITULOS), es ? u8"subtítulos" : "subtitles");
            sumar(bot(V_CERRAR), es ? "cerrar" : "close");
            d.corrido(m, 30, H / 2 + 118, W - 60, 13, alfa(BLANCO, 120), false, true, true);
        }
        if (vProg.completo() && g && g->serie) {
            op::Rango r;
            const Openings::Estado o = openings.estado(vRuta, r);
            const auto min = [](int s) { return std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60); };
            const std::string t_ = o == Openings::BUSCANDO ? std::string(es ? u8"Buscando el opening…" : u8"Looking for the intro…")
                                 : o == Openings::HAY ? (es ? "Opening: " : "Intro: ") + min(r.inicio) + " - " + min(r.fin)
                                 : std::string(es ? u8"No se reconoció un opening en este capítulo" : "No intro found in this episode");
            centrado(t_, W / 2, H / 2 + 148, 13, alfa(BLANCO, 140));
        }
    }
    // Pantalla de lo que suena: una columna con la caratula, el avance y los botones, como en cualquier reproductor
    void dibujarMusica() {
        const Medio* a = cancionSuena();
        if (!a) { enPantallaMusica = false; return; }
        const EstadoMusica e = rmus.estado();
        const Grupo* g = albumDe(*a);
        zonas.clear();
        const Ficha* f = red.ficha(a->id());
        if ((!f || f->matiz < 0) && g) f = red.ficha(g->id);
        d.fondo((float)(f && f->matiz >= 0 ? f->matiz : matizDe(g ? g->id : a->ruta)), W, H);      // el color de la caratula
        zona(0, 0, W, H, [](int) {});

        const float lado = std::clamp(H - 366, 300.f, 560.f), cx = W / 2, x0 = cx - lado / 2, x1 = cx + lado / 2;
        float y = 74 + std::max(0.f, (H - 366 - lado) / 2);
        auto redondo = [&](Dibujo::Icono i, float xc, float yc, float tam, float dibujo, SDL_Color fondo, SDL_Color tinta, std::function<void()> accion) {
            if (fondo.a) d.caja(xc - tam / 2, yc - tam / 2, tam, tam, tam / 2, fondo);
            d.icono(i, xc - dibujo / 2 + (i == Dibujo::SEGUIR ? dibujo * .05f : 0), yc - dibujo / 2, dibujo, tinta);
            zona(xc - tam / 2, yc - tam / 2, tam, tam, [accion](int) { accion(); });
        };
        const SDL_Color nada = {0, 0, 0, 0}, velo = {255, 255, 255, 28}, negro = {17, 17, 17, 255};

        // Arriba: volver, de donde sale lo que suena y detener
        redondo(Dibujo::BAJAR, 56, 44, 42, 22, velo, BLANCO, [this] { enPantallaMusica = false; });
        const char* rotulo = e.sono ? (es ? "REPRODUCIENDO" : "NOW PLAYING") : (es ? "ABRIENDO" : "OPENING");
        d.texto(rotulo, cx - d.medir(rotulo, 11, true, 1.5f) / 2, 26, 11, alfa(BLANCO, 150), true, 1.5f);
        const std::string deDonde = g && !g->suelto() ? g->nombre : std::string(es ? u8"Música" : "Music");
        d.corrido(deDonde, cx - 220, 42, 440, 14, BLANCO, true, true, true);
        redondo(Dibujo::PARAR, W - 56, 44, 42, 18, velo, BLANCO, [this] { detenerMusica(); });

        d.sombra(x0, y + 14, lado, lado, 170);
        d.imagen(g ? portadaMedio(*g, *a) : d.portada(a->nombre.c_str(), es ? u8"MÚSICA" : "MUSIC", matizDe(a->ruta), matizDe(a->ruta) % 5, "", true),
                 x0, y, lado, lado, 255);
        y += lado + 16;

        // Titulo y artista a la izquierda, la estrella a la derecha
        d.corrido(nombreMedio(*a), x0, y, lado - 48, 22, BLANCO, true);
        d.corrido(a->artista.empty() ? deDonde : a->artista, x0, y + 31, lado - 48, 15, alfa(BLANCO, 180));
        const bool fav = med.favoritos.count(a->id()) > 0;
        d.estrella(x1 - 28, y + 10, 28, alfa(BLANCO, fav ? 255 : 190), fav);
        zona(x1 - 40, y, 48, 48, [this](int) { favoritaSuena(); });
        y += 68;

        // Una barra que se puede pulsar en cualquier punto
        auto barra = [&](float xb, float yb, float wb, float parte, float bola, int trozos, std::function<void(float)> ir) {
            d.caja(xb, yb, wb, 4, 2, {255, 255, 255, 60});
            if (parte > .005f) d.caja(xb, yb, std::max(4.f, wb * parte), 4, 2, BLANCO);
            d.caja(xb + wb * parte - bola / 2, yb + 2 - bola / 2, bola, bola, bola / 2, BLANCO);
            for (int i = 0; i < trozos; ++i) {
                const float p = trozos > 1 ? (float)i / (trozos - 1) : 0.f;
                zona(xb + wb * i / trozos, yb - 9, wb / trozos + .5f, 22, [ir, p](int) { ir(p); });
            }
        };
        const int dura = e.duracion;
        barra(x0, y, lado, dura > 0 ? std::clamp((float)e.segundos / dura, 0.f, 1.f) : 0.f, 12, dura > 0 ? 90 : 0,
              [this, dura](float p) { rmus.irA((int)(p * std::max(0, dura - 2))); });
        const std::string total_ = dura > 0 ? reloj(dura) : "";
        d.texto(reloj(e.segundos), x0, y + 12, 12, alfa(BLANCO, 170));
        d.texto(total_, x1 - d.medir(total_, 12, false), y + 12, 12, alfa(BLANCO, 170));
        y += 62;

        // Aleatorio, anterior, pausa, siguiente y repetir
        const float paso = lado * .235f;
        redondo(Dibujo::MEZCLAR, cx - paso * 1.86f, y, 44, 22, nada, alfa(BLANCO, 200), [this] { rmus.mandar(ReproductorMusica::MEZCLAR); });
        redondo(Dibujo::ANTERIOR, cx - paso, y, 50, 26, nada, BLANCO, [this] { rmus.mandar(ReproductorMusica::ANTERIOR); });
        redondo(e.pausa ? Dibujo::SEGUIR : Dibujo::PAUSA, cx, y, 62, 26, BLANCO, negro, [this] { rmus.mandar(ReproductorMusica::PAUSA); });
        redondo(Dibujo::SIGUIENTE, cx + paso, y, 50, 26, nada, BLANCO, [this] { rmus.mandar(ReproductorMusica::SIGUIENTE); });
        const float xr = cx + paso * 1.86f;
        redondo(Dibujo::REPETIR, xr, y, 44, 22, nada, alfa(BLANCO, e.repetir ? 255 : 120), [this] { rmus.mandar(ReproductorMusica::REPETIR); });
        if (e.repetir) d.caja(xr - 2.5f, y + 16, 5, 5, 2.5f, BLANCO);      // encendido
        if (e.repetir == 2) {
            d.caja(xr + 4, y - 17, 15, 15, 7.5f, BLANCO);
            d.texto("1", xr + 11.5f - d.medir("1", 10, true) / 2, y - 16.5f, 10, negro, true);
        }
        y += 50;

        // Volumen
        const float wv = lado * .5f, xv = cx - wv / 2 + 12;
        d.icono(Dibujo::VOLUMEN, xv - 28, y - 7, 18, alfa(BLANCO, 190));
        barra(xv, y, wv, std::clamp(std::max(0, e.volumen) / 100.f, 0.f, 1.f), 10, e.volumen >= 0 ? 21 : 0,
              [this](float p) { rmus.ponerVolumen((int)std::lround(p * 100)); });
        y += 24;

        std::string pie = e.repetir == 2 ? std::string(es ? u8"Se repite esta canción" : "Repeating this song")
            : e.siguiente >= 0 && e.siguiente < (int)suenan.size() ? (es ? u8"A continuación: " : "Up next: ") + nombreMedio(suenan[e.siguiente]) : "";
        if (e.sono && suenan.size() > 1) pie = std::to_string(std::max(1, e.puesto)) + (es ? " de " : " of ") + std::to_string(suenan.size()) + (pie.empty() ? "" : u8"  ·  " + pie);
        d.corrido(pie, cx - 300, y, 600, 13, alfa(BLANCO, 190), false, true, true);

        const bool ps = mandos.esPlayStation();
        auto de = [&](int i) -> std::string {          // la tecla o el boton elegidos en Controles
            const Enlace& x = ctl.de("REP").enlaces[i];
            if (conMando) return x.m[0] < 0 ? "" : PantallaControles::nombreBoton(x.m[0], es, ps);
            return x.t[0] ? PantallaControles::nombreTecla(x.t[0], es) : "";
        };
        std::string m;
        auto sumar = [&](const std::string& que, const char* texto) {
            if (que.empty()) return;
            m += std::string(m.empty() ? "" : u8"  ·  ") + que + " " + texto;
        };
        auto par = [&](int uno, int otro) {
            const std::string x = de(uno), y = de(otro);
            return x.empty() ? y : y.empty() ? x : x + " " + y;
        };
        sumar(de(R_PAUSA), es ? "pausa" : "pause");
        sumar(u8"←→", es ? u8"canción" : "song");
        sumar(par(R_RETROCEDER, R_ADELANTAR), "10 s");
        sumar(u8"↑↓", es ? "volumen" : "volume");
        sumar(de(R_FAVORITA), es ? "favorita" : "favorite");
        sumar(de(R_REPETIR), es ? "repetir" : "repeat");
        sumar(de(R_MEZCLAR), es ? "mezclar" : "shuffle");
        sumar(de(R_DETENER), es ? "detener" : "stop");
        sumar(conMando ? std::string(ps ? (es ? u8"Círculo" : "Circle") : "B") : std::string("Esc"), es ? "volver" : "back");
        if (e.teclas) m += es ? u8"  ·  Mientras juegas: teclas multimedia" : u8"  ·  While you play: media keys";
        d.corrido(m, 30, H - 28, W - 60, 12, alfa(BLANCO, 105), false, true, true);
    }
    void dibujarSiguiente() {
        const Grupo* g = serie(sig.grupo);
        const int i = g ? indiceDe(*g, sig.archivo) : -1;
        if (i < 0) { sig.abierta = false; return; }
        const Medio& a = g->medios[i];
        const Uint32 ahora = SDL_GetTicks();
        const Uint32 falta = sig.fin > ahora ? sig.fin - ahora : 0;
        zonas.clear();
        d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 244});
        const float w = std::min(480.f, W * .5f), h = w * 9 / 16, y = std::max(96.f, (H - h - 190) / 2);
        centrado((es ? u8"Siguiente capítulo en " : "Next episode in ") + std::to_string((falta + 999) / 1000),
                 W / 2, y - 56, 30, BLANCO, true);
        red.pedirMedio(pedidoMedio(*g, a));
        const std::string archivo = red.archivoPortada(a.id());
        if (!archivo.empty())
            d.escena(d.portada(a.nombre.c_str(), g->nombre.c_str(), matizDe(g->id), matizDe(a.ruta) % 5, archivo),
                     (W - w) / 2, y, w, h, 255);
        else {
            d.caja((W - w) / 2, y, w, h, 8, hsl((float)matizDe(g->id), .45f, .28f));
            centrado(a.capitulo ? std::to_string(a.capitulo) : std::string(u8"\u25ba"), W / 2, y + h / 2 - 40, 60,
                     alfa(BLANCO, 190), true);
        }
        d.caja((W - w) / 2, y + h + 10, w, 5, 2.5f, {255, 255, 255, 50});
        d.caja((W - w) / 2, y + h + 10, std::max(5.f, w * (1 - falta / 5000.f)), 5, 2.5f, BLANCO);
        std::string rotulo = tituloCapitulo(a);
        const std::string n = std::to_string(a.capitulo);
        if (a.capitulo) rotulo = (es ? u8"Capítulo " : "Episode ") + n + (rotulo.empty() ? "" : u8"  ·  " + rotulo);
        if (a.temporada) rotulo = "T" + std::to_string(a.temporada) + u8"  ·  " + rotulo;
        d.corrido(rotulo, 60, y + h + 30, W - 120, 17, alfa(BLANCO, 210), false, true, true);
        const std::string ver = es ? "Ver siguiente" : "Play next", no = es ? "Volver al launcher" : "Back to the launcher";
        const float wv = d.medir(ver, 15, true) + 60, wn = d.medir(no, 15, true) + 40;
        const float x = (W - wv - wn - 14) / 2, yb = y + h + 70;
        boton(x, yb, wv, ver, sig.opcion == 0, [this](int) { elegirSiguiente(0); });
        boton(x + wv + 14, yb, wn, no, sig.opcion == 1, [this](int) { elegirSiguiente(1); });
    }

    void capitulos() {
        const Grupo& g = *abierto();
        const int n = (int)lista.size();
        if (!n) {
            const bool vacia = g.carpeta && g.medios.empty();
            centrado(vacia ? (es ? u8"Carpeta vacía" : "Empty folder") : t().vacio, W / 2, H / 2 - 40, 18, alfa(BLANCO, 180));
            if (vacia) {
                const std::string s = es ? "Agregar videos" : "Add videos";
                const float wb = d.medir(s, 15, true) + 60;
                const int id = g.carpeta;
                boton(W / 2 - wb / 2, H / 2, wb, s, true, [this, id](int) { casillasContenido(id); });
            }
            return;
        }
        const float margen = 56, sep = 16;
        const float w = std::clamp(300 + (H - 720) * .5f, 300.f, 420.f), h = w * 9 / 16, paso = w + sep;
        const bool temporadas = conTemporadas();
        const float y = temporadas ? 176 : 162;
        if (temporadas) pastillasTemporada(g);
        const float tope = std::max(0.f, n - (W - 2 * margen + sep) / paso);
        const float inicio = std::clamp(pos - 1, 0.f, tope);        // la elegida queda la segunda
        for (int i = 0; i < n; ++i) {
            const float x = margen + (i - inicio) * paso;
            if (x + w > 0 && x < W) tarjetaCapitulo(g, i, x, y, w, h);
        }
        auto flecha = [&](const char* s, float x, int salto) {
            d.caja(x, y + h / 2 - 20, 40, 40, 20, {0, 0, 0, 200});
            centrado(s, x + 20, y + h / 2 - 17, 24, BLANCO, true);
            zona(x, y + h / 2 - 20, 40, 40, [this, salto](int) { elegir(sel + salto); });
        };
        if (inicio > .05f) flecha(u8"\u2039", 8, -1);
        if (inicio < tope - .05f) flecha(u8"\u203a", W - 48, 1);

        const Medio* a = medioSel();
        if (!a) return;
        const std::string id = a->id();
        const std::string deFicha = a->de && a->de->suelto() ? a->de->id : id;     // pelicula dentro de una carpeta
        if (a->de) red.pedirMedio(pedidoMedio(g, *a));
        const Ficha* f = red.ficha(deFicha);
        const DetalleVideo* v = red.detalle(id);
        const DatoArchivo& dato = datoArchivo(a->ruta);
        const float yi = y + h + 58, ancho = (W - 2 * margen) * .56f;

        // Izquierda: el capitulo
        d.corrido(nombreMedio(*a), margen, yi, ancho, 28, BLANCO, true);
        std::string linea = g.nombre + u8"  ·  " + std::to_string(sel + 1) + (es ? " de " : " of ") + std::to_string(n);
        const Ficha* fg = red.ficha(g.id);
        if ((fg && fg->anio) || g.anio) linea += u8"  ·  " + std::to_string(fg && fg->anio ? fg->anio : g.anio);
        if (v && v->segundos) linea += u8"  ·  " + duracion(v->segundos);
        d.corrido(linea, margen, yi + 42, ancho, 14, alfa(BLANCO, 180));

        std::string texto = propio(a->texto);
        const bool deTmdb = texto.empty() && f && f->datos == 1;
        if (texto.empty() && f) texto = f->descripcion;
        Uint8 tono = 210;
        if (texto.empty()) {
            tono = 130;
            texto = red.hayTmdb()
                ? (es ? u8"Sin sinopsis. Puedes escribirla en un .txt con el mismo nombre que el video."
                      : "No synopsis. You can write one in a .txt named like the video.")
                : conControles(es ? u8"Sin sinopsis. Pulsa {claves} para poner tu clave de TMDB y descargarla, o escríbela en un .txt con el mismo nombre que el video."
                      : "No synopsis. Press {claves} to add your TMDB key and download it, or write one in a .txt named like the video.");
        }
        d.pasando(lineas(texto, ancho, 999), margen, yi + 72, 20, 5, 14, alfa(BLANCO, tono));
        const float yb = std::min(H - 108, yi + 186);
        const auto p = med.progresos.find(id);
        const bool aMedias = p != med.progresos.end();
        const std::string ver = aMedias ? (es ? "Continuar  " : "Resume  ") + reloj(p->second) : std::string(es ? "Reproducir" : "Play");
        float xb = margen;
        auto otro = [&](const std::string& s, std::function<void(int)> f) {
            const float wo = d.medir(s, 15, true) + 32;
            boton(xb, yb, wo, s, false, f);
            xb += wo + 10;
        };
        const float wb = d.medir(ver, 15, true) + 70;
        boton(xb, yb, wb, ver, true, [this](int) { lanzar(); });
        xb += wb + 10;
        if (aMedias) otro(es ? "Desde el inicio" : "Start over", [this](int) {
            if (const Grupo* gr = abierto(); gr && medioSel()) reproducir(*gr, lista[sel], true);
        });
        otro(med.terminados.count(id) ? (es ? "Quitar visto" : "Unmark") : (es ? "Marcar visto" : "Mark watched"),
             [this](int) { alternarVisto(); });
        otro(es ? "Portada" : "Cover", [this](int) { abrirPortada(); });
        botonEstrella(xb, yb, med.favoritos.count(g.serie ? g.id : id) > 0, [this] { favorito(); });      // la serie entera, o este video
        xb += 48;
        if (g.carpeta) otro(es ? "Sacar" : "Take out", [this](int) { quitarSueltos(); });
        else otro(es ? "A carpeta" : "To folder", [this](int) { abrirCarpetas(); });
        if (a->agregado)
            otro(confirmandoQuitar() ? (es ? "Confirmar" : "Confirm") : (es ? "Quitar" : "Remove"), [this](int) { quitarSueltos(); });

        // Derecha: el archivo
        const float xa = margen + ancho + 32, wa = W - margen - xa, dentro = wa - 36;
        const size_t barra = a->ruta.find_last_of("/\\");
        const std::string nombre = a->ruta.substr(barra == std::string::npos ? 0 : barra + 1);
        std::string carpeta = barra == std::string::npos ? "" : a->ruta.substr(0, barra);
        const size_t otra = carpeta.find_last_of("/\\");
        if (otra != std::string::npos) carpeta.erase(0, otra + 1);
        std::vector<std::pair<std::string, std::string>> filas;
        const size_t punto = nombre.rfind('.');
        if (punto != std::string::npos) {
            std::string ext = nombre.substr(punto + 1);
            for (char& c : ext) c = (char)std::toupper((unsigned char)c);
            filas.push_back({es ? "Formato" : "Format", ext});
        }
        if (dato.bytes >= 0) filas.push_back({es ? u8"Tamaño" : "Size", peso(dato.bytes)});
        if (v && v->segundos) filas.push_back({es ? u8"Duración" : "Length", reloj(v->segundos)});
        if (v && v->ancho) filas.push_back({es ? u8"Resolución" : "Resolution", std::to_string(v->ancho) + u8" × " + std::to_string(v->alto)});
        filas.push_back({es ? "Carpeta" : "Folder", carpeta});
        const auto visto = med.vistos.find(id);
        filas.push_back({es ? "Abierto" : "Opened", visto != med.vistos.end() ? cuando(visto->second) : std::string(es ? "nunca" : "never")});
        if (med.terminados.count(id)) filas.push_back({es ? "Visto" : "Watched", es ? u8"Sí" : "Yes"});
        if (dato.nube) filas.push_back({es ? "Estado" : "Status", es ? u8"Solo en la nube" : "Online only"});
        std::vector<std::string> partes = trozos(nombre, 13, dentro, 2);
        std::string junto;
        for (const std::string& p : partes) junto += p;
        if (junto != nombre) partes = {nombre};          // ni en dos lineas: una sola que corre
        const float alto = 48 + 19 * (float)partes.size() + 22 * (float)filas.size();
        d.caja(xa, yi, wa, alto, 14, {0, 0, 0, 90});
        d.texto(es ? "ARCHIVO" : "FILE", xa + 18, yi + 12, 12, alfa(BLANCO, 140), true, 2);
        float ya = yi + 36;
        for (const std::string& p : partes) { d.corrido(p, xa + 18, ya, dentro, 13, BLANCO); ya += 19; }
        ya += 6;
        for (const auto& fila : filas) {
            d.texto(fila.first, xa + 18, ya, 13, alfa(BLANCO, 140));
            d.corrido(fila.second, xa + 118, ya, dentro - 100, 13, alfa(BLANCO, 225));
            ya += 22;
        }

        if (deTmdb || (f && f->portada == 1 && !red.tienePortadaPropia(deFicha))) {     // TMDB pide que se le cite
            const char* credito = es ? "Datos: TMDB" : "Data: TMDB";
            const float wc = d.medir(credito, 11, false), xc = W - 24 - wc;
            d.texto(credito, xc, H - 56, 11, alfa(BLANCO, 130));
            zona(xc - 6, H - 60, wc + 12, 22, [](int) { SDL_OpenURL("https://www.themoviedb.org"); });
        }
    }

    // --- Musica en lista: las canciones de un album o lo que se busca. A la izquierda, el album ---
    void listaMusica() {
        const int n = (int)lista.size();
        const Grupo* g = grupoSel();
        if (!n && g && g->lista && busqueda.empty()) {
            centrado((es ? u8"Lista vacía: elige una canción de un álbum y pulsa " : "Empty playlist: pick a song from an album and press ") +
                         control("MED", conMando && ctl.de("MED").enlaces[M_CARPETAS].m[0] < 0 && ctl.de("MED").enlaces[M_OPCIONES].m[0] >= 0 ? M_OPCIONES : M_CARPETAS),
                     W / 2, H / 2 - 40, 18, alfa(BLANCO, 180));
            return;
        }
        if (!n || !g) {
            centrado(es ? u8"No hay canciones ni álbumes con ese nombre" : "No songs or albums with that name", W / 2, H / 2 - 40, 18, alfa(BLANCO, 180));
            return;
        }
        const bool buscando = buscandoMusica();
        const Medio* a = medioSel();
        const float margen = 56, arriba = 162, lado = std::clamp(H * .36f, 250.f, 400.f);

        d.sombra(margen, arriba + 10, lado, lado, 120);
        d.imagen(a ? portadaMedio(*g, *a) : portadaGrupo(*g), margen, arriba, lado, lado, 255);
        float y = arriba + lado + 18;
        d.corrido(g->nombre, margen, y, lado, 22, BLANCO, true);
        // Las duraciones se leen de los archivos en segundo plano; en listas enormes, solo las de las filas a la vista
        int segundos = 0;
        bool todas = true;
        const bool corto = g->medios.size() <= 40;
        for (int i = (int)g->medios.size() - 1; i >= 0; --i) {       // al reves: lo ultimo pedido se lee primero
            const Medio& m = g->medios[i];
            if (corto) red.pedirMedio(pedidoMedio(*g, m));
            const DetalleVideo* v = red.detalle(m.id());
            if (v && v->segundos) segundos += v->segundos;
            else todas = false;
        }
        std::string detalle = g->suelto() ? std::string(es ? u8"Canción" : "Song") : contar((int)g->medios.size());
        if (todas) detalle += u8"  ·  " + duracion(segundos);
        if (!g->genero.empty()) detalle += u8"  ·  " + g->genero;
        if (g->anio) detalle = std::to_string(g->anio) + u8"  ·  " + detalle;
        const std::string artista = artistaDe(*g);
        if (!artista.empty()) d.corrido(artista, margen, y + 31, lado, 15, alfa(BLANCO, 225), true);
        if (!artista.empty()) y += 22;
        d.corrido(detalle, margen, y + 32, lado, 14, alfa(BLANCO, 180));
        y += 62;
        if (!g->suelto()) {
            boton(margen, y, lado, g->lista ? (es ? "Reproducir lista" : "Play playlist") : (es ? u8"Reproducir álbum" : "Play album"), true, [this](int) { tocarElegido(false); });
            y += 48;
            const float mitad = (lado - 10) / 2;
            boton(margen, y, mitad, es ? "Aleatorio" : "Shuffle", false, [this](int) { tocarElegido(true); });
            boton(margen + mitad + 10, y, mitad, es ? "Portada" : "Cover", false, [this](int) { abrirPortada(); });
        } else boton(margen, y, lado, es ? "Reproducir" : "Play", true, [this](int) { lanzar(); });
        // Lo elegido a la derecha: a una lista y, si se puede, fuera de esta lista o del launcher
        const bool aLista = a || !g->lista, fuera = (a && g->lista) || !quitables().empty();
        const float parte = aLista && fuera ? (lado - 10) / 2 : lado;
        if (aLista) boton(margen, y + 48, parte, es ? "A una lista" : "To playlist", false, [this](int) { abrirListas(); });
        if (fuera)
            boton(margen + lado - parte, y + 48, parte, !g->lista && confirmandoQuitar() ? (es ? "Confirmar" : "Confirm") : (es ? "Quitar" : "Remove"), false,
                  [this](int) { quitarSueltos(); });

        const float x = margen + lado + 40, w = W - margen - x, fila = 40;
        cabenFilas = std::max(1, (int)((H - 52 - arriba) / fila));
        const int desde = std::clamp((int)std::lround(pos) - cabenFilas / 2, 0, std::max(0, n - cabenFilas));
        for (int i = desde; i < n && i < desde + cabenFilas; ++i) {
            const Grupo& gi = buscando ? grupos()[lista[i]] : *g;
            const int c = buscando ? canciones[i] : lista[i];
            const float yf = arriba + (i - desde) * fila, yt = yf + 9;
            const bool elegida = i == sel;
            if (elegida) d.caja(x, yf, w, fila - 4, 10, {255, 255, 255, 46});
            if (buscando) d.imagen(portadaGrupo(gi), x + 12, yf + 3, 30, 30, 255);
            else {
                const std::string num = std::to_string(c + 1);
                d.texto(num, x + 42 - d.medir(num, 14, false), yt, 14, alfa(BLANCO, elegida ? 220 : 130));
            }
            const float xt = x + 58;
            float fin = x + w - 16;
            auto aLaDerecha = [&](const std::string& s) {
                fin -= d.medir(s, 13, false);
                d.texto(s, fin, yt + 1, 13, alfa(BLANCO, 160));
                fin -= 20;
            };
            // La estrella: siempre en las favoritas y, vacia, en la elegida
            float xEstrella = -1;
            auto estrella = [&](bool fav) {
                if (fav || elegida) d.estrella(fin - 18, yf + 9, 18, alfa(BLANCO, fav ? 255 : 130), fav);
                if (fav || elegida) xEstrella = fin - 18;
                fin -= 34;
            };
            if (c < 0) {
                aLaDerecha((gi.lista ? (es ? u8"Lista  ·  " : u8"Playlist  ·  ") : (es ? u8"Álbum  ·  " : u8"Album  ·  ")) + contar((int)gi.medios.size()));
                if (gi.lista >= 0) estrella(med.esFavorito(gi));
                const std::string de = artistaDe(gi);
                if (!de.empty()) {
                    const float wa = (fin - xt) * .38f;
                    d.corrido(de, fin - wa, yt + 1, wa, 13, alfa(BLANCO, 150), false, elegida);
                    fin -= wa + 20;
                }
                d.corrido(gi.nombre, xt, yt, fin - xt, 15, BLANCO, true, elegida);
            } else {
                const Medio& m = gi.medios[c];
                red.pedirMedio(pedidoMedio(gi, m));
                const DetalleVideo* v = red.detalle(m.id());
                const float antes = fin;
                if (v && v->segundos) aLaDerecha(reloj(v->segundos));
                fin = std::min(fin, antes - 60);                  // la columna no baila al ir llegando los datos
                estrella(med.favoritos.count(m.id()) > 0);
                // Al buscar, de quien es y de que album; dentro de un album, solo si no es del artista del album
                std::string de = buscando || plano(m.artista) != plano(gi.artista) ? m.artista : "";
                const std::string alb = gi.lista ? m.album : buscando && !gi.suelto() ? gi.nombre : "";
                if (!alb.empty()) de += (de.empty() ? "" : u8"  ·  ") + alb;
                if (!de.empty()) {
                    const float wa = (fin - xt) * .38f;
                    d.corrido(de, fin - wa, yt + 1, wa, 13, alfa(BLANCO, 150), false, elegida);
                    fin -= wa + 20;
                }
                d.corrido(nombreMedio(m), xt, yt, fin - xt, 15, alfa(BLANCO, elegida ? 255 : 215), elegida, elegida);
            }
            zona(x, yf, w, fila - 4, [this, i](int clics) { elegir(i); if (clics >= 2) lanzar(); });
            if (xEstrella >= 0) zona(xEstrella - 8, yf, 34, fila - 4, [this, i](int) { elegir(i); favorito(); });
        }
        if (n > cabenFilas) {                                     // por donde va la lista
            const float alto = cabenFilas * fila - 4, barra = std::max(28.f, alto * cabenFilas / n);
            d.caja(x + w + 10, arriba, 4, alto, 2, {255, 255, 255, 24});
            d.caja(x + w + 10, arriba + (alto - barra) * desde / (n - cabenFilas), 4, barra, 2, {255, 255, 255, 120});
        }
    }

    // Botones bajo un album, centrados
    void botonesMusica(const Grupo& g, float cx, float y, const std::string& abrir, bool fav) {
        struct B { std::string s; float w; std::function<void()> f; };
        std::vector<B> v;
        auto sumar = [&](const std::string& s, float margen, std::function<void()> f) { v.push_back({s, d.medir(s, 15, true) + margen, f}); };
        sumar(abrir, 70, [this] { lanzar(); });
        if (!g.suelto()) {
            sumar(g.lista ? (es ? "Reproducir lista" : "Play playlist") : (es ? u8"Reproducir álbum" : "Play album"), 32, [this] { tocarElegido(false); });
            sumar(es ? "Aleatorio" : "Shuffle", 32, [this] { tocarElegido(true); });
        }
        if (g.lista >= 0) v.push_back({"", 38, [this] { favorito(); }});       // la estrella
        if (!g.lista) sumar(es ? "A una lista" : "To playlist", 32, [this] { abrirListas(); });
        sumar(es ? "Portada" : "Cover", 32, [this] { abrirPortada(); });
        sumar(es ? "Agregar" : "Add", 32, [this] { agregarCarpeta(); });
        if (g.lista > 0) {
            sumar(es ? "Renombrar" : "Rename", 32, [this] { renombrarLista(); });
            sumar(confirmandoLista(g) ? (es ? "Confirmar" : "Confirm") : (es ? "Borrar lista" : "Delete"), 32, [this] { quitarSueltos(); });
        }
        if (!quitables().empty())
            sumar(confirmandoQuitar() ? (es ? "Confirmar" : "Confirm") : (es ? "Quitar" : "Remove"), 32, [this] { quitarSueltos(); });
        float total_ = -10;
        for (const B& b : v) total_ += b.w + 10;
        float x = cx - total_ / 2;
        for (size_t i = 0; i < v.size(); ++i) {
            const std::function<void()> f = v[i].f;
            if (v[i].s.empty()) {
                d.caja(x, y, 38, 38, 19, {255, 255, 255, 30});
                d.estrella(x + 9, y + 9, 20, BLANCO, fav);
                zona(x, y, 38, 38, [f](int) { f(); });
            } else boton(x, y, v[i].w, v[i].s, i == 0, [f](int) { f(); });
            x += v[i].w + 10;
        }
    }

    // Nombre, datos y botones de la serie, pelicula o archivo elegido
    void fichaMedio() {
        const float cx = W / 2, y = H - 212;
        const Grupo* g = grupoSel();
        const Medio* a = medioSel();
        if (!g) {
            if (!grupo.empty() || !total()) return;
            if (enMisListas()) {
                centrado(es ? "Nueva lista" : "New playlist", cx, y, 34, BLANCO, true);
                centrado(es ? u8"Créala aquí y después agrégale canciones con «A una lista»" : "Create it here, then add songs with \"To playlist\"", cx, y + 47, 15, alfa(BLANCO, 180));
                const std::string s = es ? "Crear" : "Create";
                const float wb = d.medir(s, 15, true) + 70;
                boton(cx - wb / 2, y + 116, wb, s, true, [this](int) { nuevaLista(); });
                return;
            }
            const bool hay = hayMedios();
            centrado(hay ? (enMusica() ? (es ? "Agregar carpetas o canciones" : "Add folders or songs")
                                       : (es ? "Agregar carpetas o videos" : "Add folders or videos"))
                         : (enMusica() ? (es ? "Agregar carpeta o canciones" : "Add folder or songs") : (es ? "Agregar carpeta o videos" : "Add folder or videos")),
                     cx, y, 34, BLANCO, true);
            centrado(enMusica() ? (es ? u8"Cada carpeta se muestra como un álbum" : "Each folder shows up as an album")
                                : (es ? u8"Cada carpeta es una colección; las subcarpetas, temporadas" : "Each folder is a collection; subfolders are seasons"),
                     cx, y + 47, 15, alfa(BLANCO, 180));
            if (!enMusica())
                centrado(es ? u8"También agrupa por nombre: \"Serie - [cap001]\" o \"Serie S01E03\"" : "It also groups by name: \"Show - [cap001]\" or \"Show S01E03\"",
                         cx, y + 73, 14, alfa(BLANCO, 150));
            const std::string s = hay ? (es ? "Agregar" : "Add") : (es ? "Elegir carpeta" : "Choose folder");
            const float wb = d.medir(s, 15, true) + 70;
            if (!hay) {
                const std::string sueltos = enMusica() ? (es ? "Elegir canciones" : "Choose songs") : (es ? "Elegir videos" : "Choose videos");
                const float ws = d.medir(sueltos, 15, true) + 50, x0 = cx - (wb + 10 + ws) / 2;
                boton(x0, y + 116, wb, s, true, [this](int) { elegirNueva(); });
                boton(x0 + wb + 10, y + 116, ws, sueltos, false, [this](int) { elegirArchivos(); });
            } else boton(cx - wb / 2, y + 116, wb, s, true, [this](int) { agregarCarpeta(); });
            return;
        }
        const std::string id = a ? a->id() : g->id;
        const Ficha* f = red.ficha(id);
        const bool fav = !a && med.esFavorito(*g);
        titulo(a ? nombreMedio(*a) : g->nombre, y, fav);

        std::string detalle;
        auto sumar = [&detalle](const std::string& s) { if (!s.empty()) detalle += (detalle.empty() ? "" : u8"  ·  ") + s; };
        const std::string cuantos = std::to_string(g->medios.size());
        if (a) {
            sumar(g->nombre);
            const auto v = med.vistos.find(id);
            if (v != med.vistos.end()) sumar((es ? "Abierto: " : "Opened: ") + cuando(v->second));
            const size_t barra = a->ruta.find_last_of("/\\");
            sumar(a->ruta.substr(barra == std::string::npos ? 0 : barra + 1));
        } else {
            if (g->musica) sumar(artistaDe(*g));
            if (g->lista) sumar(es ? "Lista" : "Playlist");
            if (g->carpeta) sumar((es ? u8"Carpeta  ·  " : u8"Folder  ·  ") + cuantosVideos(g->medios.size()));
            else if (g->musica) sumar(g->suelto() ? (es ? u8"Canción" : "Song") : contar((int)g->medios.size()));
            else if (g->serie) sumar(u8"Serie  ·  " + cuantos + (es ? u8" capítulos" : " episodes"));
            else if (g->suelto()) sumar(es ? u8"Película" : "Movie");
            else sumar(cuantos + " videos");
            if (f && !f->genero.empty()) sumar(f->genero);
            else sumar(g->genero);
            if ((f && f->anio) || g->anio) sumar(std::to_string(f && f->anio ? f->anio : g->anio));
        }
        d.corrido(detalle, 40, y + 47, W - 80, 15, alfa(BLANCO, 180), false, true, true);

        std::string texto = propio(a ? a->texto : g->texto);
        const bool deTmdb = texto.empty() && f && f->datos == 1;
        if (texto.empty() && f) texto = f->descripcion;
        d.pasando(lineas(texto, 720, 999), cx, y + 71, 19, 2, 14, alfa(BLANCO, 150), true);
        if (deTmdb || (f && f->portada == 1 && !red.tienePortadaPropia(id))) {     // TMDB pide que se le cite
            const bool mus = g->musica;
            const char* credito = mus ? (es ? u8"Carátula: Cover Art Archive" : "Cover: Cover Art Archive") : es ? "Datos: TMDB" : "Data: TMDB";
            const float wc = d.medir(credito, 11, false), xc = W - 24 - wc;
            d.texto(credito, xc, H - 56, 11, alfa(BLANCO, 130));
            zona(xc - 6, H - 60, wc + 12, 22, [mus](int) { SDL_OpenURL(mus ? "https://coverartarchive.org" : "https://www.themoviedb.org"); });
        }

        const std::string abrir = a || g->suelto() ? (es ? "Reproducir" : "Play") : (es ? "Abrir" : "Open");
        if (g->musica) { botonesMusica(*g, cx, y + 116, abrir, fav); return; }
        const int seguir = !a && g->serie ? med.continuar(*g) : -1;
        float wb = d.medir(abrir, 15, true) + 70, x = cx - wb / 2;
        const Medio* peli = peliculaSel();
        const std::string marcar = peli && med.terminados.count(peli->id()) ? (es ? "Quitar vista" : "Unmark")
                                                                            : (es ? "Marcar vista" : "Mark watched");
        auto encajar = [&](float desde, float principales) {
            if (!peli) return desde;
            auto ancho = [&](const std::string& s) { return d.medir(s, 15, true) + 32 + 10; };
            float resto = 10 + 48 + ancho(es ? "Portada" : "Cover") + ancho(marcar) + ancho(es ? "Agregar" : "Add");
            if (!quitables().empty()) resto += ancho(es ? "Confirmar" : "Confirm");
            resto += ancho(es ? "A carpeta" : "To folder");
            return std::max(16.f, std::min(desde, W - 16 - principales - resto));
        };
        int enMin = -1;                             // pelicula a medias
        if (!a && !g->musica && g->suelto())
            if (const auto p = med.progresos.find(g->medios[0].id()); p != med.progresos.end()) enMin = p->second;
        if (enMin >= 0) {
            const std::string c = (es ? "Continuar  " : "Resume  ") + reloj(enMin), cero = es ? "Desde el inicio" : "Start over";
            const float wc = d.medir(c, 15, true) + 50;
            wb = d.medir(cero, 15, true) + 32;
            x = encajar(cx - (wc + 10 + wb) / 2, wc + 10 + wb);
            boton(x, y + 116, wc, c, true, [this](int) { lanzar(); });
            x += wc + 10;
        } else if (seguir >= 0) {
            const Medio& s = g->medios[seguir];
            std::string c = es ? "Continuar" : "Resume";
            if (s.temporada) c += " T" + std::to_string(s.temporada);
            if (s.capitulo) c += (es ? " cap. " : " ep. ") + std::to_string(s.capitulo);
            const float wc = d.medir(c, 15, true) + 50;
            wb = d.medir(abrir, 15, true) + 40;
            x = cx - (wc + 10 + wb) / 2;
            boton(x, y + 116, wc, c, true, [this](int) { continuarSerie(); });
            x += wc + 10;
        }
        if (enMin < 0) x = encajar(x, wb);
        if (enMin >= 0)
            boton(x, y + 116, wb, es ? "Desde el inicio" : "Start over", false, [this](int) {
                if (const Grupo* gr = grupoSel()) reproducir(*gr, 0, true);
            });
        else boton(x, y + 116, wb, abrir, seguir < 0, [this](int) { lanzar(); });
        x += wb + 10;
        if (!a) {
            d.caja(x, y + 116, 38, 38, 19, {255, 255, 255, 30});
            d.estrella(x + 9, y + 125, 20, BLANCO, fav);
            zona(x, y + 116, 38, 38, [this](int) { favorito(); });
            x += 48;
        }
        const std::string rotulo = es ? "Portada" : "Cover";
        const float wp = d.medir(rotulo, 15, true) + 32;
        boton(x, y + 116, wp, rotulo, false, [this](int) { abrirPortada(); });
        if (peli) {
            x += wp + 10;
            const float wv = d.medir(marcar, 15, true) + 32;
            boton(x, y + 116, wv, marcar, false, [this](int) { alternarVisto(); });
            x += wv - wp;                       // los siguientes siguen contando desde "Portada"
        }
        if (!a) {                               // agregar o quitar carpetas sin ir al final de la fila
            float xs = x + wp + 10;
            auto mas = [&](const std::string& s_, std::function<void(int)> f_) {
                const float w_ = d.medir(s_, 15, true) + 32;
                boton(xs, y + 116, w_, s_, false, f_);
                xs += w_ + 10;
            };
            if (g->carpeta) {
                const int id = g->carpeta;
                if (g->medios.empty()) mas(es ? "Agregar videos" : "Add videos", [this, id](int) { casillasContenido(id); });
                mas(es ? "Editar" : "Edit", [this, id](int) { menuDeCarpeta(id); });
            } else {
                if (peli) mas(es ? "A carpeta" : "To folder", [this](int) { abrirCarpetas(); });
                mas(es ? "Agregar" : "Add", [this](int) { agregarCarpeta(); });
                if (!quitables().empty())
                    mas(confirmandoQuitar() ? (es ? "Confirmar" : "Confirm") : (es ? "Quitar" : "Remove"), [this](int) { quitarSueltos(); });
            }
        }
    }

    // --- Emulacion ---
    static std::string poner(std::string texto, const std::string& marca, const std::string& valor) {
        size_t i = texto.find(marca);
        if (i != std::string::npos) texto.replace(i, marca.size(), valor);
        return texto;
    }
    // La tecla o el boton que la persona eligio en Controles, para nombrarlo en las ayudas
    std::string control(const char* mapa, int accion) {
        const Enlace& e = ctl.de(mapa).enlaces[accion];
        if (conMando && e.m[0] >= 0) return PantallaControles::nombreBoton(e.m[0], es, mandos.esPlayStation());
        if (e.t[0]) return PantallaControles::nombreTecla(e.t[0], es) + (conMando ? (es ? " (teclado)" : " (keyboard)") : "");
        const Accion& a = ctl.de(mapa).acciones[accion];
        return es ? std::string(u8"«") + a.es + u8"» (elige su tecla en Controles)" : std::string("\"") + a.en + "\" (set its key in Controls)";
    }
    std::string conControles(const std::string& texto) {
        return poner(poner(texto, "{act}", control("LCH", L_ACTUALIZAR)), "{claves}", control("LCH", L_CLAVES));
    }
    void notificar(const std::string& texto, Uint32 ms) { mensaje = texto; mensajeHasta = SDL_GetTicks() + ms; }

    void avisar(const char* texto, bool bien) { avisoPartida = texto; avisoBien = bien; avisoHasta = SDL_GetTicks() + 2500; }

    void emular(const Juego& g) {
        const Consola* c = consola(g.sistema);
        if (!c) return;
        emu.espanol = es;
        emu.apiladas = bib.dsApiladas;
        emu.mapa = &ctl.de(c->sistema);
        Emulador::Error e = emu.abrir(d.r, carpetaApp + "cores/" + c->nucleo + "_libretro" + EXTENSION, g.destino,
                                      carpetaApp + "saves/" + c->carpeta, carpetaApp + "bios");
        if (e != Emulador::BIEN) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Vizziuz Launcher",
                                     e == Emulador::SIN_NUCLEO ? t().sinNucleo : e == Emulador::SIN_GL ? t().sinGl : t().malaRom, ventana);
            return;
        }
        ra.es = es;
        ra.cargar(c->sistema, g.destino, &emu);
        if (Juego* j = actual(); j && j->id == g.id) bib.jugado(*j);
        jugandoId = g.id;
        enPausa = false;
        rapidoFijo = false;
        segundosEmu = desdeGuardado = desdeRevision = 0;
        mensajeHasta = avisoHasta = 0;
        if (emu.habiaPartida) avisar(t().partidaCargada, true);
        const std::string s = c->sistema;
        emu.ignorarHastaSoltar();
        emu.palancaPs1(mandos.hay() && !bib.ps1Cruceta);
        if (ctl.cambiado(s, conMando)) {
            notificar(conMando ? poner(es ? u8"Controles personalizados  ·  {pausa}: menú de pausa" : "Custom controls  ·  {pausa}: pause menu",
                                       "{pausa}", comboPausa())
                               : std::string(es ? "Controles personalizados  ·  Esc: pausa" : "Custom controls  ·  Esc: pause"), 7000);
            return;
        }
        if (conMando) {
            notificar(poner(s == "DS" ? t().juegoMandoDs : s == "PS1" ? t().juegoMandoPs1 : s == "N64" ? t().juegoMandoN64 : t().juegoMando, "{pausa}", comboPausa()), 7000);
            return;
        }
        if (s == "DC") {
            notificar(es ? u8"Flechas: stick  ·  Z: A  ·  X: B  ·  A: X  ·  S: Y  ·  Q/W: gatillos  ·  T F G H: cruceta  ·  Enter: Start  ·  Esc: pausa"
                         : u8"Arrows: stick  ·  Z: A  ·  X: B  ·  A: X  ·  S: Y  ·  Q/W: triggers  ·  T F G H: d-pad  ·  Enter: Start  ·  Esc: pause", 7000);
            return;
        }
        if (s == "MD" || s == "SMS" || s == "GG" || s == "PCE" || s == "Arcade" || s == "MAME") {
            notificar(ayudaTeclas(s), 7000);
            return;
        }
        notificar(s == "DS" ? std::string(t().controlesDs) : s == "PS1" ? std::string(t().controlesPs1) : s == "N64" ? std::string(t().controlesN64) : poner(t().controles, "{mas}", s == "SNES" ? u8"  ·  A: Y  ·  S: X  ·  Q: L  ·  W: R"
                                                : s == "GBA" ? u8"  ·  Q: L  ·  W: R" : ""), 7000);
    }

    // "Flechas: mover  ·  Z: A  ·  ...", con los nombres de los botones de esa consola
    std::string ayudaTeclas(const std::string& s) {
        std::string o = es ? "Flechas: mover" : "Arrows: move";
        const Mapa& m = ctl.de(s);
        for (size_t i = 0; i < m.acciones.size(); ++i) {
            const std::string clave = m.acciones[i].clave;
            if (clave == "arriba" || clave == "abajo" || clave == "izq" || clave == "der" || !m.enlaces[i].t[0]) continue;
            o += std::string(u8"  ·  ") + SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)m.enlaces[i].t[0])) + ": " +
                 (es ? m.acciones[i].es : m.acciones[i].en);
        }
        return o + (es ? u8"  ·  Esc: pausa" : u8"  ·  Esc: pause");
    }

    std::string comboPausa() const { return mandos.esPlayStation() ? "Select + Start (Share + Options)" : "Back + Start"; }

    // Botones del menu de pausa, en el orden en que se ven
    std::vector<int> menuPausa() const {
        std::vector<int> v = {0};
        v.push_back(1); v.push_back(2);
        if (emu.dosPantallas()) v.push_back(4);
        if (emu.esPs1()) v.push_back(5);
        v.push_back(6);                   // controles
        if (ra.hayJuego()) v.push_back(7);
        v.push_back(3);                   // "Salir" siempre al final
        return v;
    }
    void elegirPausa(int i) {
        if (i == 0) pausa(false);
        else if (i == 1) abrirRanuras(true);
        else if (i == 2) abrirRanuras(false);
        else if (i == 3) salirEmulacion();
        else if (i == 4) cambiarPantallas();
        else if (i == 6) abrirControles();
        else if (i == 7) pl.abrirLista();
        else { bib.ps1Cruceta = !bib.ps1Cruceta; bib.guardar(); emu.palancaPs1(!bib.ps1Cruceta); }
    }

    // --- Mando ---
    void moverLista(int dir) {            // de una en una, o por paginas con izquierda y derecha
        elegir(sel + (dir == 3 ? -1 : dir == 4 ? 1 : dir == 1 ? -cabenFilas : cabenFilas));
    }
    void direccion(int dir) {             // 1 izquierda, 2 derecha, 3 arriba, 4 abajo
        if (tecladoDe) { teclado.mover(dir); return; }
        if (pc.abierta) { pc.mover(dir); return; }
        if (info.abierta) { if (dir >= 3) info.mover(dir == 3 ? -1 : 1); return; }
        if (menu.abierta) { if (dir >= 3) menu.mover(dir == 3 ? -1 : 1); return; }
        if (pl.abierta) { if (dir >= 3) pl.mover(dir == 3 ? -1 : 1); else pl.lado(); return; }
        if (pcol.abierta) { pcol.mover(dir); return; }
        if (casillas.abierta) { casillas.mover(dir == 1 ? -9 : dir == 2 ? 9 : dir == 3 ? -1 : 1); return; }
        if (emu.abierto()) {
            if (ranuras.abierta) { ranuras.mover(dir); return; }
            if (enPausa && dir >= 3) {
                const int n = (int)menuPausa().size();
                opcion = (opcion + (dir == 3 ? n - 1 : 1)) % n;
            }
            return;
        }
        if (sig.abierta) { if (dir <= 2) sig.opcion = dir == 2; return; }
        if (enPantallaMusica) { direccionMusica(dir); return; }
        if (avisoVideo) {
            if (vProg.completo()) ordenVideo(dir == 1 ? SDL_CONTROLLER_BUTTON_DPAD_LEFT : dir == 2 ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT
                                             : dir == 3 ? SDL_CONTROLLER_BUTTON_DPAD_UP : SDL_CONTROLLER_BUTTON_DPAD_DOWN);
            return;
        }
        if (lanzando || escribiendo) return;
        if (enLaFila()) {
            if (dir <= 2) moverSeguir(dir == 1 ? -1 : 1);
            else if (dir == 4) enSeguir = false;
            return;
        }
        if (dir == 3 && !pendientes().empty()) { entrarSeguir(); return; }
        if (conTemporadas() && dir >= 3) { cambiarTemporada(dir == 3 ? -1 : 1); return; }
        if (enLista()) { moverLista(dir); return; }
        if (dir == 1) elegir(sel - 1);
        else if (dir == 2) elegir(sel + 1);
        else pasarSistema(dir == 3 ? -1 : 1);
    }
    // Hay un menu, ventana o juego encima: ahi los controles son fijos (cruceta, A y B)
    bool haySuperpuesta() const {
        return pc.abierta || pl.abierta || emu.abierto() || sig.abierta || avisoVideo || lanzando || info.abierta ||
               menu.abierta || pcol.abierta || casillas.abierta || enPantallaMusica;
    }
    int direccionFija() const {
        const int x = mandos.eje(SDL_CONTROLLER_AXIS_LEFTX), y = mandos.eje(SDL_CONTROLLER_AXIS_LEFTY);
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) return 1;
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) return 2;
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_UP)) return 3;
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) return 4;
        if (std::abs(x) > std::abs(y)) return x < -Mandos::UMBRAL ? 1 : x > Mandos::UMBRAL ? 2 : 0;
        return y < -Mandos::UMBRAL ? 3 : y > Mandos::UMBRAL ? 4 : 0;
    }
    int direccionMando() {
        if (haySuperpuesta() || escribiendo) return direccionFija();
        const Mapa& m = ctl.de("LCH");
        int mejor = 0, dir = 0;
        for (int i = L_IZQ; i <= L_ABAJO; ++i)
            for (int c : m.enlaces[i].m) {
                const int f = Mapa::fuerza(&mandos, c);
                if (f > umbral(c) && f > mejor) { mejor = f; dir = i - L_IZQ + 1; }
            }
        return dir;
    }
    static int umbral(int c) { return c < 100 ? 0 : Mapa::esGatillo(c) ? 8000 : Mandos::UMBRAL; }
    // Que direccion del launcher da este boton (0: ninguna)
    int direccionDe(int b) {
        for (int i = L_IZQ; i <= L_ABAJO; ++i) if (ctl.mando("LCH", i, b)) return i - L_IZQ + 1;
        return 0;
    }
    // --- Acciones de la pantalla principal, segun los controles elegidos ---
    void accionAtras(bool conBorrar) {
        if (enLaFila()) enSeguir = false;
        else if (!busqueda.empty()) {
            if (conBorrar) { escribir(); borrarBusqueda(); }        // sigue editando lo buscado
            else { busqueda.clear(); filtrar(); }
        }
        else if (!grupo.empty()) volverAGrupos();
        else if (enMisListas() || enMisAlbumes()) verMusica(0);
        else if (!coleccion.empty()) volverACarpetas();
    }
    // Devuelve false si aqui no pinta nada, y entonces la tecla o el boton siguen libres
    bool accionMedios(int cual, int boton) {
        const Grupo* g = grupoSel();
        const bool conMandoAhora = boton != SIN_BOTON;
        switch (cual) {
            case M_CONTINUAR:
                if (enMusica() || !g || !g->serie || (!grupo.empty() && ctl.mando("LCH", L_ACEPTAR, boton)) || med.continuar(*g) < 0) return false;
                continuarSerie(); return true;
            case M_ALBUM: case M_ALEATORIO:
                if (!enMusica() || (conMandoAhora && !g)) return false;
                tocarElegido(cual == M_ALEATORIO); return true;
            case M_MEZCLAR:
                if (!enMusica()) return false;
                tocarTodo(); return true;
            case M_ORDEN:
                if (!grupo.empty() || (enMusica() && (buscandoMusica() || enMisListas() || ctl.mando("MED", M_ALEATORIO, boton)))) return false;
                alternarOrden(); return true;
            case M_VISTO:
                if (enMusica() || (!enCapitulos() && !peliculaSel()) || (enCapitulos() && boton == SDL_CONTROLLER_BUTTON_START && ctl.de("MED").enlaces[M_VISTO].m[1] >= 0)) return false;   // con otro boton a mano, Start reproduce
                alternarVisto(); return true;
            case M_VISTA:
                if (!enMusica() || !grupo.empty() || buscandoMusica()) return false;
                verMusica((vistaMusica() + 1) % 3); return true;
            case M_CARPETAS:
                if (enMusica()) abrirListas(); else accionCarpeta();
                return true;
            case M_OPCIONES: abrirOpciones(); return true;
            case M_REPRODUCTOR: abrirReproductores(); return true;
            case M_PANTALLA:
                if (!enMusica()) return false;
                abrirPantallaMusica(); return true;
        }
        return false;
    }
    void accionLauncher(int cual, int boton) {
        switch (cual) {
            case L_IZQ: case L_DER: case L_ARRIBA: case L_ABAJO: direccion(cual - L_IZQ + 1); break;
            case L_ACEPTAR: if (enLaFila()) seguirElegido(); else lanzar(); break;
            case L_ATRAS: accionAtras(false); break;
            case L_FAVORITO: favorito(); break;
            case L_TAB_ANT: pasarSistema(-1); break;
            case L_TAB_SIG: pasarSistema(1); break;
            case L_BUSCAR: enSeguir = false; escribir(); break;
            case L_ACTUALIZAR:
                if (boton != SIN_BOTON && !coleccionPropiaSel().empty()) eliminarColeccion();
                else actualizar();
                break;
            case L_PORTADA: abrirPortada(); break;
            case L_COLECCIONES: abrirColecciones(); break;
            case L_INFO: abrirInfo(); break;
            case L_LOGROS: abrirCuenta(); break;
            case L_CONTROLES: abrirControles(); break;
            case L_QUITAR: if (enCarpetas()) eliminarColeccion(); else if (enMedios()) quitarSueltos(); else quitar(); break;
            case L_CLAVES: red.abrirClaves(); break;
        }
    }
    // Busca a que accion corresponde lo pulsado, por orden de prioridad
    template <class Asignada>
    void repartir(Asignada asignada, int boton) {
        if (!suenan.empty())                       // en cualquier pestana, mientras haya musica (teclado)
            for (int i : {(int)R_PAUSA, (int)R_ANTERIOR, (int)R_SIGUIENTE})
                if (boton == SIN_BOTON && asignada("REP", i) && !(i == R_PAUSA && asignada("LCH", L_ACEPTAR))) { accionMusica(i); return; }
        if (enLaFila() && asignada("LCH", L_ACEPTAR)) { seguirElegido(); return; }
        if (enMedios())
            for (int i = 0; i < (int)ctl.de("MED").acciones.size(); ++i)
                if (asignada("MED", i) && accionMedios(i, boton)) return;
        if (actual() && asignada("LCH", L_COLECCIONES)) { abrirColecciones(); return; }
        for (int i = 0; i < (int)ctl.de("LCH").acciones.size(); ++i)
            if (i != L_COLECCIONES && asignada("LCH", i)) { accionLauncher(i, boton); return; }
    }
    // Al mantener la direccion se repite. Devuelve true mientras siga mantenida
    bool repetirDireccion() {
        if (sinFoco()) direccionHeld = 0;          // con el video delante no se mueve el launcher
        if (!direccionHeld || bloqueoStick) return false;
        if (direccionMando() != direccionHeld) { direccionHeld = 0; return false; }
        if (SDL_GetTicks() >= repetirEn) { direccion(direccionHeld); repetirEn = SDL_GetTicks() + 130; }
        return true;
    }
    void empujar(int dir) {
        if (bloqueoStick) { if (dir) return; bloqueoStick = false; }
        if (dir == direccionHeld) return;
        direccionHeld = dir;
        repetirEn = SDL_GetTicks() + 380;
        if (dir) direccion(dir);
    }
    // Un mismo mando visto dos veces (p. ej. con DS4Windows) no debe pulsar doble
    bool repetido(int b) {
        if (b == ultimoBoton && SDL_GetTicks() - ultimoBotonT < 40) return true;
        ultimoBoton = b;
        ultimoBotonT = SDL_GetTicks();
        return false;
    }
    void botonMando(int b) {
        if (repetido(b)) return;
        if (pc.capturandoMando()) { pc.boton(b); direccionHeld = 0; if (!pc.abierta) cerradaControles(); return; }
        if (!haySuperpuesta() && !escribiendo && !tecladoDe && !campoActivo()) {     // pantalla principal: los controles elegidos
            if (const int dir = direccionDe(b)) { empujar(dir); return; }
            repartir([this, b](const char* mapa, int i) { return ctl.mando(mapa, i, b); }, b);
            return;
        }
        if (b >= 100) return;                           // gatillos y sticks no hacen nada en las ventanas
        if (b >= SDL_CONTROLLER_BUTTON_DPAD_UP && b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
            empujar(b == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? 1 : b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 2
                    : b == SDL_CONTROLLER_BUTTON_DPAD_UP ? 3 : 4);
            return;
        }
        const bool si = b == SDL_CONTROLLER_BUTTON_A, no = b == SDL_CONTROLLER_BUTTON_B;
        if (tecladoDe) { botonTeclado(b); return; }
        if (campoActivo() && !emu.abierto()) return;     // se escribia con el teclado de verdad: el primer boton solo muestra este
        if (pc.abierta) { pc.boton(b); if (!pc.abierta) cerradaControles(); return; }
        if (pl.abierta) {
            if (si) pl.aceptar();
            else if (no) pl.cerrar();
            if (!pl.abierta) cerradaControles();
            return;
        }
        if (emu.abierto()) {
            if (!enPausa && mandos.boton(SDL_CONTROLLER_BUTTON_BACK) &&
                (b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER || b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) {
                if (b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) alternarRapido();
                else capturar();
                emu.ignorarHastaSoltar();
                return;
            }
            if (ranuras.abierta && (si || no)) {
                if (si) usarRanura(ranuras.elegida);
                else ranuras.cerrar();
                return;
            }
            if (b == SDL_CONTROLLER_BUTTON_GUIDE ||
                (b == SDL_CONTROLLER_BUTTON_START && mandos.boton(SDL_CONTROLLER_BUTTON_BACK)) ||
                (b == SDL_CONTROLLER_BUTTON_BACK && mandos.boton(SDL_CONTROLLER_BUTTON_START)))
                pausa(!enPausa);
            else if (enPausa && no) pausa(false);
            else if (enPausa && si) {
                const std::vector<int> menu = menuPausa();
                elegirPausa(menu[std::min(opcion, (int)menu.size() - 1)]);
            }
            return;
        }
        if (sig.abierta) {
            if (si || b == SDL_CONTROLLER_BUTTON_START) elegirSiguiente(sig.opcion);
            else if (no) elegirSiguiente(1);
            return;
        }
        if (avisoVideo) {                                   // tambien desde aqui
            bool conOtroUso = false;                        // B vuelve al launcher, salvo que se le haya dado otra cosa
            for (int i = 0; i < V_CERRAR; ++i) conOtroUso = conOtroUso || ctl.mando("VIS", i, SDL_CONTROLLER_BUTTON_B);
            if (no && !conOtroUso) avisoVideo = false;
            else if (vProg.completo()) ordenVideo(b);
            return;
        }
        if (enPantallaMusica) { mandoMusica(b); return; }
        if (lanzando) { if (si || no) lanzando = false; return; }
        if (info.abierta) {
            if (si) info.aceptar();
            else if (no) info.cerrar();
            return;
        }
        if (menu.abierta) {
            if (menu.nombrando) { if (si) confirmarNombre(); else if (no) volverMenu(); }
            else if (si) elegirMenu(menu.fila);
            else if (no) cerrarMenu();
            return;
        }
        if (pcol.abierta) {
            if (si) pcol.aceptar();
            else if (no) pcol.volver();
            else if (b == SDL_CONTROLLER_BUTTON_X) pcol.borrar();
            if (!pcol.abierta || si || b == SDL_CONTROLLER_BUTTON_X) cerradaColecciones();
            return;
        }
        if (casillas.abierta) {
            if (si) casillas.aceptar();
            else if (no) casillas.cerrar();
            return;
        }
        if (escribiendo) { if (si || no || b == SDL_CONTROLLER_BUTTON_START) dejarDeEscribir(); return; }
    }

    // Al volver a la pausa, lo que siga pulsado no llega al juego
    void cerradaControles() { if (emu.abierto()) emu.ignorarHastaSoltar(); }

    void sumarTiempo() {
        long long s = (long long)segundosEmu;
        if (!s) return;
        for (Juego& g : bib.juegos) if (g.id == jugandoId) g.segundos += s;
        segundosEmu -= (double)s;
    }

    void pausa(bool si) { ranuras.cerrar(); enPausa = si; opcion = 0; emu.pausar(); emu.ignorarHastaSoltar(); }
    void cambiarPantallas() { bib.dsApiladas = emu.apiladas = !emu.apiladas; bib.guardar(); }
    std::string nombreRanura(int i) const { return std::string(es ? "ranura " : "slot ") + std::to_string(i + 1); }
    // El avance de los logros viaja con cada estado guardado
    void guardarProgreso() {
        const std::filesystem::path p = std::filesystem::u8path(emu.archivoRanura(emu.ranura) + ".ra");
        const std::vector<uint8_t> v = ra.progreso();
        std::error_code ec;
        if (v.empty()) std::filesystem::remove(p, ec);
        else std::ofstream(p, std::ios::binary).write((const char*)v.data(), (std::streamsize)v.size());
    }
    void cargarProgreso() {
        std::ifstream f(std::filesystem::u8path(emu.archivoRanura(emu.ranura) + ".ra"), std::ios::binary);
        ra.restaurar(std::vector<uint8_t>{std::istreambuf_iterator<char>(f), {}});
    }
    void guardarEstado() {
        const bool ok = emu.guardarEstado();
        if (ok) guardarProgreso();
        const std::string s = std::string(ok ? t().guardado : t().noGuardado) + u8"  ·  " + nombreRanura(emu.ranura);
        avisar(s.c_str(), ok);
    }
    void cargarEstado() {
        const bool ok = emu.cargarEstado();
        if (ok) cargarProgreso();
        const std::string s = std::string(ok ? t().cargadoEst : t().noEstado) + u8"  ·  " + nombreRanura(emu.ranura);
        avisar(s.c_str(), ok);
        if (ok) pausa(false);
    }
    void abrirRanuras(bool guardar) { ranuras.abrir(d.r, emu, guardar); }
    void usarRanura(int i) {
        ranuras.elegida = i;
        const bool guardar = ranuras.paraGuardar;
        if (!guardar && !ranuras.ocupada(i)) { avisar(t().noEstado, false); return; }
        ranuras.cerrar();
        emu.ranura = i;
        if (guardar) guardarEstado();
        else cargarEstado();
    }
    void cambiarRanura(int paso) {
        emu.ranura = (emu.ranura + paso + Emulador::RANURAS) % Emulador::RANURAS;
        const std::string cuando = PantallaRanuras::fecha(emu.archivoRanura(emu.ranura));
        std::string s = (es ? "Ranura " : "Slot ") + std::to_string(emu.ranura + 1) + u8"  ·  " +
                        (cuando.empty() ? std::string(es ? u8"vacía" : "empty") : cuando);
        avisar(s.c_str(), true);
    }
    void alternarRapido() {
        rapidoFijo = !rapidoFijo;
        if (!rapidoFijo) avisar(es ? "Velocidad normal" : "Normal speed", true);
    }
    // Espacio acelera mientras se mantiene, salvo que se haya asignado a un boton del juego
    bool espacioAcelera() const {
        if (!emu.mapa || !SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE]) return false;
        for (const Enlace& e : emu.mapa->enlaces)
            if (e.t[0] == SDL_SCANCODE_SPACE || e.t[1] == SDL_SCANCODE_SPACE) return false;
        return true;
    }
    // En app/capturas, con el nombre del juego y la hora
    void capturar() {
        namespace fs = std::filesystem;
        const Juego* g = enSesion();
        if (!g) return;
        char hora[32] = "";
        const std::time_t ahora = std::time(nullptr);
        if (const std::tm* h = std::localtime(&ahora)) std::strftime(hora, sizeof hora, "%Y-%m-%d %H-%M-%S", h);
        const std::string base = carpetaApp + "capturas/" + fs::u8path(g->destino).stem().u8string() + " " + hora;
        std::string archivo = base + ".png";
        std::error_code ec;
        for (int i = 2; fs::exists(fs::u8path(archivo), ec); ++i) archivo = base + " (" + std::to_string(i) + ").png";
        const bool ok = emu.capturar(archivo);
        avisar(ok ? (es ? "Captura guardada" : "Screenshot saved") : (es ? "No se pudo capturar" : "Screenshot failed"), ok);
    }

    void salirEmulacion() {
        ranuras.cerrar();
        sumarTiempo();
        bool ok = emu.guardarPartida();
        pl.cerrar();
        ra.descargar();
        emu.cerrar();
        jugandoId.clear();
        bib.guardar();
        if (!ok) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Vizziuz Launcher", "No se pudo guardar la partida.", ventana);
        filtrar(indiceActual());
    }

    void cuadroEmulacion(double dt) {
        if (enPausa) ra.reposo();
        if (!enPausa) {
            emu.rapido = !pc.abierta && (rapidoFijo || espacioAcelera());
            if (emu.avanzar(dt)) {
                segundosEmu += dt;
                if ((desdeRevision += dt) >= 1) {
                    desdeRevision = 0;
                    const int r = emu.revisarPartida();
                    if (r) avisar(r > 0 ? t().partidaGuardada : t().noGuardado, r > 0);
                }
                if ((desdeGuardado += dt) >= 30) { desdeGuardado = 0; emu.guardarPartida(); sumarTiempo(); bib.guardar(); }
            }
        }
        if (emu.pidioSalir()) { salirEmulacion(); return; }
        int pw, ph;
        SDL_GetRendererOutputSize(d.r, &pw, &ph);
        float e = std::max(.5f, std::min(pw / 1280.f, ph / 720.f));
        d.cambiarEscala(e);
        W = pw / e; H = ph / e;
        zonas.clear();
        emu.dibujar(d.r, pw, ph);
        if (pc.abierta) {
            d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 232});
            dibujarControles();
        } else if (pl.abierta) {
            d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 232});
            pl.dibujar(d, W, H, es, [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
        } else if (ranuras.abierta) {
            d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 225});
            const std::string ayuda = conMando
                ? poner(poner(t().ayudaPausa, "{si}", mandos.esPlayStation() ? (es ? "Cruz" : "Cross") : "A"),
                        "{no}", mandos.esPlayStation() ? (es ? u8"Círculo" : "Circle") : "B")
                : std::string(es ? u8"Flechas: elegir  ·  Enter o clic: aceptar  ·  Esc: volver"
                                 : u8"Arrows: choose  ·  Enter or click: accept  ·  Esc: back");
            ranuras.dibujar(d, W, H, es, ayuda, [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); },
                            [this](int i) { usarRanura(i); });
        } else if (enPausa) {
            d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 190});
            centrado(t().pausa, W / 2, H / 2 - 170, 32, BLANCO, true);
            int hechos = 0, total = 0, ph = 0, pt = 0;
            if (ra.hayJuego()) ra.resumen(hechos, total, ph, pt);
            const std::string cuenta = (es ? "Logros  " : "Achievements  ") + std::to_string(hechos) + "/" + std::to_string(total);
            const char* opciones[] = {t().seguir, t().guardarEst, t().cargarEst, t().salir,
                                      emu.apiladas ? t().pantallasV : t().pantallasH,
                                      bib.ps1Cruceta ? t().stickCruceta : t().stickAnalogico,
                                      es ? "Controles" : "Controls", cuenta.c_str()};
            const char* teclas[] = {"Esc", "F5", "F8", "Q", "Tab", "", "F3", "L"};
            const std::vector<int> menu = menuPausa();
            for (int fila = 0; fila < (int)menu.size(); ++fila) {
                const int i = menu[fila];
                float x = W / 2 - 150, y = H / 2 - 100 + fila * 52.f;
                d.caja(x, y, 300, 42, 21, {255, 255, 255, (Uint8)(conMando && fila == opcion ? 70 : 34)});
                if (conMando && fila == opcion) d.borde(x, y, 300, 42, 21, 2, BLANCO);
                d.texto(opciones[i], x + 22, y + 10, 16, BLANCO, true);
                if (!conMando) d.texto(teclas[i], x + 278 - d.medir(teclas[i], 13, false), y + 12, 13, alfa(BLANCO, 150));
                zona(x, y, 300, 42, [this, i](int) { elegirPausa(i); });
            }
            if (conMando)
                centrado(poner(poner(t().ayudaPausa, "{si}", mandos.esPlayStation() ? (es ? "Cruz" : "Cross") : "A"),
                               "{no}", mandos.esPlayStation() ? (es ? u8"Círculo" : "Circle") : "B"),
                         W / 2, H / 2 - 100 + menu.size() * 52.f + 6, 13, alfa(BLANCO, 150));
            std::string atajos = es ? u8"Espacio: avance rápido (F4 lo deja fijo)  ·  F6/F7: ranura  ·  F12: captura"
                                    : u8"Space: fast forward (F4 locks it)  ·  F6/F7: slot  ·  F12: screenshot";
            if (conMando) {
                const bool ps = mandos.esPlayStation();
                const std::string back = ps ? "Share" : "Back", r = ps ? "R1" : "RB", l = ps ? "L1" : "LB";
                atajos = back + " + " + r + (es ? u8": avance rápido  ·  " : u8": fast forward  ·  ") + back + " + " + l +
                         (es ? ": captura" : ": screenshot");
            }
            centrado(atajos, W / 2, H / 2 - 100 + menu.size() * 52.f + 28, 13, alfa(BLANCO, 150));
        }
        if (SDL_GetTicks() < mensajeHasta) {
            float wm = d.medir(mensaje, 14, false) + 32;
            d.caja((W - wm) / 2, H - 46, wm, 30, 15, {0, 0, 0, 200});
            centrado(mensaje, W / 2, H - 40, 14, BLANCO);
        }
        if (emu.rapido && !enPausa) {
            const char* r = es ? u8"Avance rápido  »" : u8"Fast forward  »";
            const float wr = d.medir(r, 14, true) + 28;
            d.caja(14, 14, wr, 32, 16, {0, 0, 0, 180});
            d.texto(r, 28, 21, 14, BLANCO, true);
        }
        if (SDL_GetTicks() < avisoHasta) {
            const float wa = d.medir(avisoPartida, 14, true) + 46, x = W - wa - 14;
            d.caja(x, 14, wa, 32, 16, {0, 0, 0, 205});
            d.caja(x + 14, 25, 10, 10, 5, avisoBien ? SDL_Color{82, 214, 134, 255} : SDL_Color{255, 184, 76, 255});
            d.texto(avisoPartida, x + 32, 21, 14, BLANCO, true);
        }
        dibujarRotulo(pl.abierta || ranuras.abierta || pc.abierta);
        SDL_RenderPresent(d.r);
    }

    // Aviso de logros arriba, al centro; uno detras de otro
    void dibujarRotulo(bool oculto) {
        const Uint32 ahora = SDL_GetTicks();
        if (ahora >= rotuloHasta) {
            if (oculto || !ra.recogerMensaje(rotulo)) return;
            rotuloHasta = ahora + (rotulo.desbloqueo ? 5500 : 4000);
        }
        if (oculto) return;
        std::string titulo = rotulo.titulo, detalle = rotulo.detalle;
        auto ajustar = [this](std::string& s, float tam, bool bold) {
            const float tope = std::min(640.f, W - 80);
            if (d.medir(s, tam, bold) <= tope) return;
            while (!s.empty() && d.medir(s + u8"…", tam, bold) > tope) {
                while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
                if (!s.empty()) s.pop_back();
            }
            s += u8"…";
        };
        ajustar(titulo, 16, true);
        ajustar(detalle, 13, false);
        const float w = std::max(d.medir(titulo, 16, true), d.medir(detalle, 13, false)) + 44;
        const float h = detalle.empty() ? 40.f : 60.f, x = (W - w) / 2, y = 54;
        d.caja(x, y, w, h, 14, {0, 0, 0, 222});
        if (rotulo.desbloqueo) d.borde(x, y, w, h, 14, 2, {255, 205, 90, 255});
        centrado(titulo, W / 2, y + 10, 16, rotulo.desbloqueo ? SDL_Color{255, 215, 120, 255} : BLANCO, true);
        if (!detalle.empty()) centrado(detalle, W / 2, y + 35, 13, alfa(BLANCO, 190));
    }

    Juego* enSesion() {
        for (Juego& g : bib.juegos) if (g.id == jugandoId) return &g;
        return nullptr;
    }

    void terminarSesion() {
        jugandoId.clear();
        lanzando = false;
        bib.guardar();
        filtrar(indiceActual());
        if (minimizado) { SDL_RestoreWindow(ventana); SDL_RaiseWindow(ventana); minimizado = false; }
    }

    // Woof! se sigue por su proceso: en cuanto se cierra vuelve el launcher.
    // Los demas juegos: cada 2 s mira si sigue abierto algun programa de su carpeta.
    void revisarSesion() {
        if (jugandoId.empty()) return;
        const int programa = estadoPrograma();
        Uint32 ahora = SDL_GetTicks();
        if (programa != 0 && ahora - ultimaRevision < 2000) return;
        Uint32 paso = ahora - ultimaRevision;
        ultimaRevision = ahora;
        Juego* g = enSesion();
        if (!g) { terminarSesion(); return; }
        if (programa == 0) {
            if (visto) g->segundos += (paso + 500) / 1000;
            noLanzarHasta = ahora + 800;
            terminarSesion();
            SDL_RaiseWindow(ventana);
            return;
        }
        if (programa == 1 || hayProcesoEn(g->carpeta)) {
            if (!visto) { visto = true; minimizado = true; SDL_MinimizeWindow(ventana); }
            else {
                long long s = (paso + 500) / 1000;
                g->segundos += s;
                if ((sinGuardar += s) >= 60) { bib.guardar(); sinGuardar = 0; }
            }
            ultimoVisto = ahora;
        } else if (visto ? ahora - ultimoVisto > 10000 : ahora - inicio > 180000) {
            terminarSesion();
        }
    }

    void actualizar() {
        if (enMedios()) {
            const int donde = sel;
            red.reintentarNoHallados(true);
            reescanear();
            sel = std::clamp(donde, 0, std::max(0, total() - 1));
            pos = (float)sel;
            red.pedir(bib.juegos, true);
            return;
        }
        med.escaneado = false;                  // videos y musica se revisan al volver a entrar
        std::string id = actual() ? actual()->id : "";
        bib.escanear();
        int i = 0;
        while (i < (int)bib.juegos.size() && bib.juegos[i].id != id) ++i;
        sel = std::min(sel, std::max(0, total() - 1));
        filtrar(i);
        red.pedir(bib.juegos, true);
    }

    void quitar() {
        Juego* g = actual();
        if (!g || !g->propio) return;
        int i = (int)(g - bib.juegos.data());
        const SDL_MessageBoxButtonData botones[] = {
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, t().no}, {0, 1, t().si}};
        const SDL_MessageBoxData caja = {SDL_MESSAGEBOX_INFORMATION, ventana, g->nombre.c_str(), t().preguntaQuitar, 2, botones, nullptr};
        int respuesta = 0;
        if (SDL_ShowMessageBox(&caja, &respuesta) == 0 && respuesta == 1) { bib.quitar(i); filtrar(); }
    }

    void soltar(const char* archivo) {
        if (menu.abierta) {
            if (menuDe == MENU_PORTADA) ponerImagen(archivo);
            return;
        }
        if (enMedios()) {                       // arrastrar una carpeta la agrega; un archivo, solo el
            if (med.agregar(enMusica(), archivo)) { soloListas = soloAlbumes = false; grupo.clear(); sel = 0; reescanear(); }
            else if (enMusica() ? esAudio(archivo) : esVideo(archivo)) agregarSueltos({archivo});
            return;
        }
        int i = bib.agregarExe(archivo);
        if (i < 0) return;
        busqueda.clear();
        sistema = 0;
        coleccion.clear();
        grupo.clear();
        filtrar(i);
        red.pedir(bib.juegos, false);
    }
    // --- Teclado en pantalla: sale solo cuando hay que escribir y se esta usando el mando ---
    enum { C_NADA, C_BUSCAR, C_MENU, C_COLECCION };
    PantallaTeclado teclado;
    int tecladoDe = C_NADA;                  // lo que se esta escribiendo con el, si esta a la vista
    int campoActivo() const {
        return menu.abierta && menu.nombrando ? C_MENU : pcol.abierta && pcol.nombrando ? C_COLECCION : escribiendo ? C_BUSCAR : C_NADA;
    }
    void revisarTeclado() {
        const int campo = conMando ? campoActivo() : C_NADA;
        if (campo == tecladoDe) return;
        tecladoDe = campo;
        if (campo) teclado.abrir(campo != C_BUSCAR && (campo == C_MENU ? menu.nombre.empty() : pcol.sinNombre()));   // los nombres, con mayuscula
        direccionHeld = 0;
    }
    void letraTeclado(const std::string& s) {
        if (tecladoDe == C_MENU) menu.texto(s.c_str());
        else if (tecladoDe == C_COLECCION) pcol.texto(s.c_str());
        else if (busqueda.size() < 60) { busqueda += s; filtrar(); }
    }
    void borrarTeclado() {
        if (tecladoDe == C_MENU) menu.borrarLetra();
        else if (tecladoDe == C_COLECCION) pcol.borrarLetra();
        else borrarBusqueda();
    }
    void acabarTeclado(bool aceptar) {
        if (tecladoDe == C_MENU) { if (aceptar) confirmarNombre(); else volverMenu(); }
        else if (tecladoDe == C_COLECCION) { if (aceptar) pcol.aceptar(); else pcol.volver(); cerradaColecciones(); }
        else {
            if (!aceptar) busqueda.clear();
            dejarDeEscribir();
            filtrar();
        }
    }
    void botonTeclado(int b) {
        std::string s;
        switch (b) {
            case SDL_CONTROLLER_BUTTON_A:
                switch (teclado.pulsar(s)) {
                    case PantallaTeclado::LETRA: letraTeclado(s); break;
                    case PantallaTeclado::ESPACIO: letraTeclado(" "); break;
                    case PantallaTeclado::BORRAR: borrarTeclado(); break;
                    case PantallaTeclado::LISTO: acabarTeclado(true); break;
                    default: break;
                }
                break;
            case SDL_CONTROLLER_BUTTON_X: borrarTeclado(); break;
            case SDL_CONTROLLER_BUTTON_Y: letraTeclado(" "); break;
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: teclado.alternarMayuscula(); break;
            case SDL_CONTROLLER_BUTTON_START: acabarTeclado(true); break;
            case SDL_CONTROLLER_BUTTON_B: acabarTeclado(false); break;
            default: break;
        }
    }
    void dibujarTeclado() {
        const bool ps = mandos.esPlayStation();
        std::string m = es ? u8"{si}: escribir  ·  {x}: borrar  ·  {y}: espacio  ·  {lb}: mayúscula  ·  {st}: listo  ·  {no}: cancelar"
                           : u8"{si}: type  ·  {x}: delete  ·  {y}: space  ·  {lb}: shift  ·  {st}: done  ·  {no}: cancel";
        m = poner(poner(m, "{si}", ps ? (es ? "Cruz" : "Cross") : "A"), "{no}", ps ? (es ? u8"Círculo" : "Circle") : "B");
        m = poner(poner(m, "{x}", ps ? (es ? "Cuadrado" : "Square") : "X"), "{y}", ps ? (es ? u8"Triángulo" : "Triangle") : "Y");
        m = poner(poner(m, "{lb}", ps ? "L1" : "LB"), "{st}", ps ? "Options" : "Start");
        teclado.dibujar(d, W, H, es, m);
    }
    void limpiarBusqueda() {
        busqueda.clear();
        sel = 0;
        filtrar();
        escribir();
    }
    void borrarBusqueda() {
        if (busqueda.empty()) return;
        do {
            const unsigned char c = busqueda.back();
            busqueda.pop_back();
            if ((c & 0xC0) != 0x80) break;
        } while (!busqueda.empty());
        filtrar();
    }
    // L2 / LT: en Musica, todo en aleatorio (alli se busca desde Opciones); en lo demas, buscar
    void escribir() { escribiendo = true; SDL_StartTextInput(); }
    void dejarDeEscribir() { escribiendo = false; SDL_StopTextInput(); }

    // --- Dibujo ---
    SDL_Texture* portada(const Juego& g) {
        return d.portada(g.nombre.c_str(), g.sistema.c_str(), g.matiz, g.forma, red.archivoPortada(g.id));
    }
    void estado() {
        std::string s;
        const bool nueva = act.estado() == Actualizador::HAY_NUEVA;
        if (nueva && suenan.empty()) {            // en otra linea, para no tapar los avisos; con musica, ahi va el mini reproductor
            const std::string aviso = (es ? u8"Hay una versión nueva (" : "New version available (") + act.version() +
                                      (es ? u8"). Haz clic aquí." : "). Click here.");
            d.texto(aviso, 36, 118, 12, {255, 215, 120, 255}, true);
            zona(32, 114, d.medir(aviso, 12, true) + 8, 22, [this](int) { abrirInfo(); });
        }
        if (red.estado() == Internet::CLAVE_SGDB) s = t().claveSgdb;
        else if (red.estado() == Internet::CLAVE_RAWG) s = t().claveRawg;
        else if (red.estado() == Internet::CLAVE_TMDB) s = es ? u8"La clave de TMDB no es válida. Pulsa {claves} para revisarla." : "The TMDB key is not valid. Press {claves} to check it.";
        else if (red.estado() == Internet::SIN_RED) s = t().sinRed;
        else if (red.pendientes() > 0) s = std::string(t().bajando) + " " + std::to_string(red.pendientes());
        else if (std::string(SISTEMAS[sistema]) == "vid" && !red.hayTmdb())
            s = es ? "Pulsa {claves} y pon tu clave de TMDB para ver portadas y sinopsis." : "Press {claves} and add your TMDB key to get covers and summaries.";
        else if (!red.hayClaves() && !enMedios()) s = t().ponClaves;
        const bool avisoMedios = enMedios() && SDL_GetTicks() < mensajeHasta;     // "Abriendo...", "Carpeta agregada"
        s = avisoMedios ? mensaje : conControles(s);
        if (!s.empty()) d.texto(s, 36, 52, 12, alfa(BLANCO, avisoMedios ? 255 : 140));
    }
    void centrado(const std::string& s, float cx, float y, float tam, SDL_Color c, bool bold = false) {
        d.texto(s, cx - d.medir(s, tam, bold) / 2, y, tam, c, bold);
    }
    void zona(float x, float y, float w, float h, std::function<void(int)> f) { zonas.push_back({{x, y, w, h}, f}); }

    void cabecera() {
        d.texto("VIZZIUZ LAUNCHER", 36, 28, 15, BLANCO, true, 5);
        float xi = W - 36 - d.medir(t().idioma, 15, false);
        d.texto(t().idioma, xi, 27, 15, BLANCO);
        zona(xi - 8, 22, W - 36 - xi + 16, 32, [this](int) { es = !es; bib.idioma = es ? "es" : "en"; bib.guardar(); filtrar(indiceActual()); });

        float x = xi - 18 - 230;
        d.caja(x, 22, 230, 34, 17, {255, 255, 255, (Uint8)(escribiendo ? 46 : 26)});
        if (escribiendo) d.borde(x, 22, 230, 34, 17, 1.5f, alfa(BLANCO, 170));
        std::string q = busqueda;
        while (!q.empty() && d.medir(q, 14, false) > 174) {     // muestra el final si es largo
            size_t i = 0; siguienteCodigo(q, i); q.erase(0, i);
        }
        if (q.empty() && !escribiendo) d.texto(std::string(SISTEMAS[sistema]) == "all" ? (es ? "Buscar en todo" : "Search everything") : enMedios() || enFavoritos() ? (es ? "Buscar" : "Search") : t().buscar, x + 16, 29, 14, alfa(BLANCO, 120));
        else d.texto(q, x + 16, 29, 14, BLANCO);
        if (escribiendo) d.caja(x + 17 + d.medir(q, 14, false), 30, 1.5f, 18, 1, BLANCO);
        zona(x, 22, 230, 34, [this](int) { escribir(); });
        if (!busqueda.empty()) {                  // la x: borra todo de una vez y deja listo para escribir otra cosa
            const float xc = x + 230 - 17;
            d.caja(xc - 10, 29, 20, 20, 10, {255, 255, 255, 50});
            d.icono(Dibujo::CERRAR, xc - 5, 34, 10, BLANCO);
            zona(xc - 15, 22, 32, 34, [this](int) { limpiarBusqueda(); });
        }

        const char* rotulo = es ? "Controles" : "Controls";
        const float wc = d.medir(rotulo, 14, true) + 32, xc = x - 12 - wc;
        d.caja(xc, 22, wc, 34, 17, {255, 255, 255, 40});
        d.texto(rotulo, xc + 16, 29, 14, BLANCO, true);
        zona(xc, 22, wc, 34, [this](int) { abrirControles(); });

        const char* rl = es ? "Logros" : "Achievements";
        const float wl = d.medir(rl, 14, true) + 32, xl = xc - 12 - wl;
        d.caja(xl, 22, wl, 34, 17, {255, 255, 255, 40});
        d.texto(rl, xl + 16, 29, 14, BLANCO, true);
        zona(xl, 22, wl, 34, [this](int) { abrirCuenta(); });

        const float xq = xl - 12 - 34;            // informacion y actualizaciones
        d.caja(xq, 22, 34, 34, 17, {255, 255, 255, 40});
        d.texto("i", xq + (34 - d.medir("i", 17, true)) / 2, 27, 17, BLANCO, true);
        if (act.estado() == Actualizador::HAY_NUEVA) d.caja(xq + 24, 21, 11, 11, 5.5f, {255, 205, 90, 255});
        zona(xq, 22, 34, 34, [this](int) { abrirInfo(); });
    }

    void dibujarControles() {
        pc.dibujar(d, W, H, es, conMando, [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
    }

    // La barra de pestanas: sigue a la elegida, salvo que se mueva con sus flechas para mirar las demas
    float barraX = 0, barraMeta = 0;
    bool barraLibre = false, barraLista = false;
    void pestanas() {
        std::vector<int> v;
        std::vector<float> anchos;
        float total = -6, medio = 0;
        for (int i = 0; i < N_SISTEMAS; ++i) {
            if (!visible(i)) continue;
            v.push_back(i);
            anchos.push_back(d.medir(nombreSistema(i), 15, i == sistema) + 26);
            if (i == sistema) medio = total + 6 + anchos.back() / 2;
            total += anchos.back() + 6;
        }
        float x = (W - total) / 2;
        const bool caben = total <= W - 80;
        if (!caben) {
            barraMeta = std::clamp(barraLibre ? barraMeta : W / 2 - medio, W - 40 - total, 40.f);
            if (!barraLista) barraX = barraMeta;
            x = barraX;
        }
        barraLista = !caben;
        for (size_t k = 0; k < v.size(); ++k) {
            const int i = v[k];
            if (x < 30 || x + anchos[k] > W - 30) {}          // no cabe: se llega con las flechas
            else {
                const bool on = i == sistema;
                if (on) d.caja(x, 76, anchos[k], 32, 16, BLANCO);
                d.texto(nombreSistema(i), x + 13, 81, 15, on ? SDL_Color{17, 17, 17, 255} : alfa(BLANCO, 150), on);
                zona(x, 76, anchos[k], 32, [this, i](int) { cambiarSistema(i); });
            }
            x += anchos[k] + 6;
        }
        if (caben) return;
        const float paso = (W - 80) * .6f, minimo = W - 40 - total;
        auto flecha = [&](const char* s, float xf, float xz, float destino) {        // solo mueven la barra
            d.texto(s, xf, 78, 22, BLANCO, true);
            zona(xz, 70, 34, 42, [this, destino](int) { barraLibre = true; barraMeta = destino; });
        };
        if (barraMeta < 39.5f) flecha(u8"\u2039", 14, 0, std::min(40.f, barraMeta + paso));
        if (barraMeta > minimo + .5f) flecha(u8"\u203a", W - 24, W - 34, std::max(minimo, barraMeta - paso));
    }

    void carrusel() {
        const float arriba = pendientes().empty() ? 120.f : 232.f, abajo = H - 218;
        // Las caratulas de musica son cuadradas y algo mas bajas, para que no se vean enormes
        const float alto = std::min((abajo - arriba) * .9f, 450.f) * (enMusica() ? .8f : 1.f);
        const float ancho = enMusica() ? alto : alto * 2 / 3;
        const float cy = (arriba + abajo) / 2, cx = W / 2;
        if (!total()) {
            std::string k = SISTEMAS[sistema];
            const Consola* c = consola(k);
            if (enMedios()) { centrado(t().vacio, cx, cy, 18, alfa(BLANCO, 180)); return; }
            std::string msg = k == "fav" && busqueda.empty() ? std::string(es ? u8"Aquí verás todo lo que marques con ★: juegos, colecciones, series, películas, videos y música." : "Everything you star shows up here: games, collections, series, movies, videos and music.")
                              : k == "all" && !busqueda.empty() ? std::string(es ? u8"No hay nada en el launcher con ese nombre" : "Nothing in the launcher has that name")
                              : !busqueda.empty() || k == "fav" ? t().vacio
                              : k == "rec" ? std::string(es ? u8"Aquí aparecerán los juegos que vayas abriendo." : "Games you open will show up here.")
                              : k == "col" ? std::string(es ? u8"Esta colección está vacía. Elige un juego y pulsa {col} para añadirlo."
                                                            : "This collection is empty. Pick a game and press {col} to add it.") : (k == "all" || k == "PC") ? t().vacioPc
                              : k == "DOOM" ? t().ponWads : !c ? t().emulacion
                              : poner(poner(t().ponRoms, "{ext}", c->exts), "{dir}", c->carpeta);
            msg = conControles(poner(msg, "{col}", control("LCH", L_COLECCIONES)));
            centrado(msg, cx, cy, 18, alfa(BLANCO, 180));
            return;
        }

        // De las mas lejanas a la central, para que la elegida quede encima
        std::vector<int> orden;
        for (int i = 0; i < total(); ++i)
            if (std::fabs(i - pos) <= 3.6f) orden.push_back(i);
        std::sort(orden.begin(), orden.end(), [this](int a, int b) { return std::fabs(a - pos) > std::fabs(b - pos); });

        for (int i : orden) {
            float dif = i - pos, a = std::fabs(dif), signo = dif < 0 ? -1.f : 1.f;
            float cerca = std::min(a, 1.f);
            float esc = a < 1 ? 1 - .27f * a : std::max(.55f, .80f - a * .07f);
            float dx = signo * (a * ancho * .74f + cerca * ancho * .3f);
            float op = std::clamp(a <= 3 ? 1 - a * .2f : .4f * (3.6f - a) / .6f, 0.f, 1.f);
            float w = ancho * esc, h = alto * esc, x = cx + dx - w / 2, y = cy - h / 2;
            const Fav* f = conFavs() && i >= (int)lista.size() ? &favs[i - lista.size()] : nullptr;
            if (f && f->tipo >= F_LISTA) { y += (h - w) / 2; h = w; }        // las caratulas de musica son cuadradas
            d.sombra(x, y + 14, w, h, (Uint8)(150 * op));
            if (f) tarjetaFav(*f, x, y, w, h, op);
            else if (enCarpetas()) tarjeta(i, x, y, w, h, op);
            else if (enMedios()) tarjetaMedio(i, x, y, w, h, op);
            else d.imagen(portada(bib.juegos[lista[i]]), x, y, w, h, (Uint8)(255 * op));
            if (i == sel && a < .5f) d.borde(x - 3, y - 3, w + 6, h + 6, w * .055f + 3, 3, BLANCO);
            if (a <= 3) zona(x, y, w, h, [this, i](int clics) { elegir(i); if (clics >= 2) lanzar(); });
        }
    }

    void tarjetaMedio(int i, float x, float y, float w, float h, float op) {
        const Uint8 a = (Uint8)(255 * op);
        if (const Grupo* g = abierto()) {
            d.imagen(portadaMedio(*g, g->medios[lista[i]]), x, y, w, h, a);
            return;
        }
        if (i >= (int)lista.size()) {           // agregar carpeta
            d.caja(x, y, w, h, w * .055f, {28, 30, 40, a});
            d.borde(x, y, w, h, w * .055f, 1.5f, alfa(BLANCO, (Uint8)(60 * op)));
            const float esc = std::min(w / 230.f, h / 345.f);
            centrado("+", x + w / 2, y + h * .26f, 90 * esc, {255, 255, 255, a});
            if (enMisListas()) {
                centrado(es ? "Nueva lista" : "New playlist", x + w / 2, y + h * .62f, 18 * esc, {255, 255, 255, a}, true);
                return;
            }
            if (!hayMedios())
                centrado(es ? "Agregar" : "Add", x + w / 2, y + h * .62f,
                         18 * esc, {255, 255, 255, a}, true);
            else {                              // ya hay carpetas: aqui tambien se quitan
                centrado(es ? "Agregar" : "Add", x + w / 2, y + h * .62f, 18 * esc,
                         {255, 255, 255, a}, true);
                centrado(enMusica() ? (es ? "Carpetas o canciones" : "Folders or songs") : (es ? "Carpetas o videos" : "Folders or videos"),
                         x + w / 2, y + h * .62f + 27 * esc, 14 * esc,
                         {255, 255, 255, (Uint8)(170 * op)});
            }
            return;
        }
        const Grupo& g = grupos()[lista[i]];
        d.imagen(portadaGrupo(g), x, y, w, h, a);
        if (!g.musica && g.suelto() && med.terminados.count(g.medios[0].id())) {      // pelicula vista
            const float esc = std::clamp(w / 230.f, .7f, 1.3f), alto = 26 * esc;
            const char* s = es ? "VISTA" : "WATCHED";
            const float wm = d.medir(s, 13 * esc, true) + 20 * esc;
            d.caja(x + 8, y + 8, wm, alto, alto / 2, {255, 255, 255, a});
            d.texto(s, x + 8 + 10 * esc, y + 8 + (alto - 18 * esc) / 2, 13 * esc, {17, 17, 17, a}, true);
        }
        if (g.medios.size() > 1) {              // cuantos hay dentro
            const std::string n = std::to_string(g.medios.size());
            const float wn = d.medir(n, 13, true) + 18;
            d.caja(x + w - wn - 8, y + 8, wn, 22, 11, {0, 0, 0, (Uint8)(190 * op)});
            d.texto(n, x + w - wn + 1, y + 11, 13, {255, 255, 255, a}, true);
        }
    }

    // Carpeta de una coleccion: color propio, nombre y cuantos juegos tiene
    void tarjetaFav(const Fav& f, float x, float y, float w, float h, float op) {
        if (f.tipo == F_COLECCION) { tarjetaColeccion(f.id.substr(4), x, y, w, h, op); return; }
        const Grupo& g = grupoFav(f);
        d.imagen(f.tipo == F_VIDEO || f.tipo == F_CANCION ? portadaMedio(g, g.medios[f.m]) : portadaGrupo(g), x, y, w, h, (Uint8)(255 * op));
    }
    void tarjeta(int i, float x, float y, float w, float h, float op) {
        tarjetaColeccion(i >= (int)carpetas.size() ? std::string() : carpetas[i], x, y, w, h, op);
    }
    void tarjetaColeccion(const std::string& clave, float x, float y, float w, float h, float op) {      // "" = crear una
        const bool nueva = clave.empty();
        const std::string nombre = nueva ? std::string(es ? u8"Nueva colección" : "New collection") : nombreColeccion(clave, es);
        const SDL_Color c = {255, 255, 255, (Uint8)(255 * op)};
        d.caja(x, y, w, h, w * .055f, {28, 30, 40, (Uint8)(255 * op)});
        d.borde(x, y, w, h, w * .055f, 1.5f, alfa(BLANCO, (Uint8)(60 * op)));
        const float esc = w / 230.f, cx = x + w / 2;
        if (nueva) centrado("+", cx, y + h * .26f, 90 * esc, c);
        else {
            unsigned n = 2166136261u;
            for (unsigned char l : clave) n = (n ^ l) * 16777619u;
            static const SDL_Color tonos[] = {{224, 160, 72, 255}, {96, 190, 130, 255}, {112, 146, 232, 255},
                                              {200, 108, 188, 255}, {214, 96, 96, 255}, {88, 186, 196, 255}};
            SDL_Color tono = clave == Biblioteca::PENDIENTES ? tonos[0]
                             : clave == Biblioteca::TERMINADOS ? tonos[1] : tonos[2 + n % 4];
            tono.a = (Uint8)(255 * op);
            d.caja(cx - 62 * esc, y + h * .22f, 56 * esc, 24 * esc, 8 * esc, tono);        // pestana de la carpeta
            d.caja(cx - 62 * esc, y + h * .22f + 12 * esc, 124 * esc, 86 * esc, 10 * esc, tono);
        }
        float ty = y + h * .62f;
        for (const std::string& l : lineas(nombre, 160, 2)) {       // 160 a 14 pt son unos 205 a 18 pt
            centrado(l, cx, ty, 18 * esc, c, true);
            ty += 24 * esc;
        }
        if (!nueva) {
            const size_t cuantos = juegosDe(clave).size();
            centrado(std::to_string(cuantos) + (es ? (cuantos == 1 ? " juego" : " juegos") : (cuantos == 1 ? " game" : " games")),
                     cx, y + h - 34 * esc, 13 * esc, alfa(BLANCO, (Uint8)(150 * op)));
        }
    }

    // "hoy", "ayer" o dd/mm/aaaa
    std::string cuando(long long ultima) const {
        const std::time_t antes = (std::time_t)ultima, ahora = std::time(nullptr);
        std::tm a = {}, h = {};
        if (const std::tm* x = std::localtime(&antes)) a = *x; else return "";
        if (const std::tm* x = std::localtime(&ahora)) h = *x; else return "";
        a.tm_hour = h.tm_hour = 12; a.tm_min = h.tm_min = 0; a.tm_sec = h.tm_sec = 0;
        const long dias = std::lround(std::difftime(std::mktime(&h), std::mktime(&a)) / 86400);
        if (dias <= 0) return es ? "hoy" : "today";
        if (dias == 1) return es ? "ayer" : "yesterday";
        char s[16] = "";
        const std::tm* x = std::localtime(&antes);
        std::strftime(s, sizeof s, es ? "%d/%m/%Y" : "%m/%d/%Y", x);
        return s;
    }

    // Parte un texto en lineas; la ultima termina en "..." si no cabe todo
    std::vector<std::string> lineas(const std::string& s, float maximo, int cuantas) {
        const std::string clave = std::to_string((int)maximo) + "|" + std::to_string(cuantas) + "|" +
                                  std::to_string((int)(d.escala * 100)) + "|" + s;
        const auto ya = lineas_.find(clave);
        if (ya != lineas_.end()) return ya->second;
        if (lineas_.size() > 60) lineas_.clear();
        return lineas_[clave] = partir(s, maximo, cuantas);
    }
    std::vector<std::string> partir(const std::string& s, float maximo, int cuantas) {
        std::vector<std::string> o;
        std::string linea;
        size_t i = 0;
        while (i < s.size()) {
            size_t f = s.find(' ', i);
            if (f == std::string::npos) f = s.size();
            std::string palabra = s.substr(i, f - i), prueba = linea.empty() ? palabra : linea + " " + palabra;
            if (!linea.empty() && d.medir(prueba, 14, false) > maximo) {
                if ((int)o.size() == cuantas - 1) {
                    while (d.medir(linea + "...", 14, false) > maximo && linea.rfind(' ') != std::string::npos)
                        linea.resize(linea.rfind(' '));
                    o.push_back(linea + "...");
                    return o;
                }
                o.push_back(linea);
                linea = palabra;
            } else linea = prueba;
            i = f + 1;
        }
        if (!linea.empty()) o.push_back(linea);
        return o;
    }

    void boton(float x, float y, float w, const std::string& texto, bool lleno, std::function<void(int)> f) {
        d.caja(x, y, w, 38, 19, lleno ? BLANCO : SDL_Color{255, 255, 255, 30});
        centrado(texto, x + w / 2, y + 8, 15, lleno ? SDL_Color{17, 17, 17, 255} : BLANCO, true);
        zona(x, y, w, 38, f);
    }

    void fichaCarpeta() {
        float cx = W / 2, y = H - 212;
        const bool nueva = sel >= (int)carpetas.size();
        const bool fav = !nueva && med.favoritos.count("col:" + carpetas[sel]) > 0;
        titulo(nueva ? std::string(es ? u8"Nueva colección" : "New collection") : nombreColeccion(carpetas[sel], es), y, fav);
        std::string detalle = es ? u8"Agrupa juegos por saga o como quieras" : "Group games by series or any way you like";
        if (!nueva) {
            const std::vector<int> v = juegosDe(carpetas[sel]);
            long long segundos = 0;
            for (int i : v) segundos += bib.juegos[i].segundos;
            detalle = std::to_string(v.size()) + (es ? (v.size() == 1 ? " juego" : " juegos") : (v.size() == 1 ? " game" : " games")) +
                      (segundos ? u8"  ·  " + std::string(t().jugado) + ": " + tiempo(segundos) : std::string());
        }
        centrado(detalle, cx, y + 47, 15, alfa(BLANCO, 180));
        const std::string abrir = nueva ? (es ? "Crear" : "Create") : (es ? "Abrir" : "Open");
        const float wb = d.medir(abrir, 15, true) + 70;
        if (nueva) { boton(cx - wb / 2, y + 116, wb, abrir, true, [this](int) { abrirCarpeta(); }); return; }
        if (coleccionPropiaSel().empty()) {
            boton(cx - (wb + 48) / 2, y + 116, wb, abrir, true, [this](int) { abrirCarpeta(); });
            botonEstrella(cx + (wb + 48) / 2 - 38, y + 116, fav, [this] { favorito(); });
            return;
        }
        const std::string quitar_ = confirmandoColeccion() ? (es ? "Confirmar" : "Confirm") : (es ? "Eliminar" : "Delete");
        const float wq = d.medir(quitar_, 15, true) + 32, x = cx - (wb + 58 + wq) / 2;
        boton(x, y + 116, wb, abrir, true, [this](int) { abrirCarpeta(); });
        botonEstrella(x + wb + 10, y + 116, fav, [this] { favorito(); });
        boton(x + wb + 58, y + 116, wq, quitar_, false, [this](int) { eliminarColeccion(); });
    }

    // Encima del carrusel, dentro de una coleccion: volver a las carpetas
    // Lo que suena, arriba a la izquierda de cualquier pestana: anterior, pausa, siguiente y, al pulsarlo, la pantalla completa
    float anchoMini() const { return suenan.empty() ? 0.f : 410.f; }
    void miniReproductor() {
        const Medio* a = cancionSuena();
        if (!a) return;
        const EstadoMusica e = rmus.estado();
        const bool bajo = std::string(SISTEMAS[sistema]) == "vid";       // en Videos hay menos sitio: una sola linea
        const float x = 36, y = bajo ? 111 : 110, w = anchoMini(), h = bajo ? 28 : 45;
        d.caja(x, y, w, h, bajo ? 14 : 12, {22, 24, 32, 215});
        d.borde(x, y, w, h, bajo ? 14 : 12, 1, alfa(BLANCO, 50));
        zona(x, y, w, h, [this](int) { abrirPantallaMusica(); });
        const float lado = bajo ? 26 : 34, xs = x + w - 8 - lado, xp = xs - lado - 4, xa = xp - lado - 4, yb = y + (h - lado) / 2;
        float xt = x + 14;
        if (!bajo) {
            const Grupo* g = albumDe(*a);
            d.imagen(g ? portadaMedio(*g, *a) : d.portada(a->nombre.c_str(), es ? u8"MÚSICA" : "MUSIC", matizDe(a->ruta), matizDe(a->ruta) % 5, "", true),
                     x + 5, y + 5, 35, 35, 255);
            xt = x + 50;
            const std::string estado_ = e.pausa ? (es ? "En pausa" : "Paused") : (es ? "Reproduciendo" : "Now playing");
            d.corrido(a->artista.empty() ? estado_ : estado_ + u8"  ·  " + a->artista, xt, y + 23, xa - 10 - xt, 12, alfa(BLANCO, 165));
        }
        d.corrido(nombreMedio(*a), xt, y + 5, xa - 10 - xt, 13, BLANCO, true);
        auto circulo = [&](float xc, Dibujo::Icono i, bool lleno, ReproductorMusica::Orden o) {
            d.caja(xc, yb, lado, lado, lado / 2, lleno ? BLANCO : SDL_Color{255, 255, 255, 34});
            const float t_ = lado * .42f;
            d.icono(i, xc + (lado - t_) / 2 + (i == Dibujo::SEGUIR ? 1 : 0), yb + (lado - t_) / 2, t_, lleno ? SDL_Color{17, 17, 17, 255} : BLANCO);
            zona(xc, yb, lado, lado, [this, o](int) { rmus.mandar(o); });
        };
        circulo(xa, Dibujo::ANTERIOR, false, ReproductorMusica::ANTERIOR);
        circulo(xp, e.pausa ? Dibujo::SEGUIR : Dibujo::PAUSA, true, ReproductorMusica::PAUSA);
        circulo(xs, Dibujo::SIGUIENTE, false, ReproductorMusica::SIGUIENTE);
        if (!bajo && e.duracion > 0) {                    // por donde va
            const float wl = w - 24, parte = std::clamp((float)e.segundos / e.duracion, 0.f, 1.f);
            d.caja(x + 12, y + h - 4, wl, 2, 1, {255, 255, 255, 40});
            if (parte > .01f) d.caja(x + 12, y + h - 4, wl * parte, 2, 1, BLANCO);
        }
    }

    std::string deDondeVino() const { return favBusqueda.empty() || std::string(SISTEMAS[favPestana]) == "fav" ? (es ? "Favoritos" : "Favorites") : (es ? u8"Búsqueda: " : "Search: ") + favBusqueda; }
    void miga() {
        std::string s, largo;
        if (const Grupo* g = enMedios() ? abierto() : nullptr) {
            largo = g->nombre;
            s = std::string(u8"‹  ") + (desdeFav ? deDondeVino() : std::string(nombreSistema(sistema))) + u8"  ·  ";
        }
        else if (std::string(SISTEMAS[sistema]) == "col" && !coleccion.empty())
            s = std::string(u8"‹  ") + (desdeFav ? deDondeVino() : std::string(es ? "Colecciones" : "Collections")) + u8"  ·  " + nombreColeccion(coleccion, es);
        else return;
        const float ws = d.medir(s, 14, true);
        const float izq = suenan.empty() ? 0.f : 36 + anchoMini() + 14;
        float fin = W, wl = largo.empty() ? 0 : std::min(520.f, d.medir(largo, 14, true) + 1);
        if (const Grupo* g = enMedios() ? abierto() : nullptr; g && g->carpeta) {      // a la derecha van sus botones
            fin = W - 480;
            wl = std::min(wl, std::max(60.f, fin - izq - ws - 28));
        }
        const float w = ws + wl + 28, x = std::max(std::min((W - w) / 2, fin - w), izq);
        d.caja(x, 114, w, 24, 12, {255, 255, 255, 30});
        d.texto(s, x + 14, 117, 14, BLANCO, true);
        if (!largo.empty()) d.corrido(largo, x + 14 + ws, 117, wl, 14, BLANCO, true);
        zona(x, 114, w, 24, [this](int) { if (enMedios()) volverAGrupos(); else volverACarpetas(); });
    }

    // Nombre grande centrado, con estrella si es favorito
    void titulo(const std::string& nombre, float y, bool favorito) {
        const float extra = favorito ? 40.f : 0.f, tope = W - 140 - extra;
        const float ancho = std::min(tope, d.medir(nombre, 34, true)), x = W / 2 - (ancho + extra) / 2;
        if (favorito) d.estrella(x, y + 8, 28, BLANCO, true);
        d.corrido(nombre, x + extra, y, ancho + 1, 34, BLANCO, true);
    }

    void fichaFav(const Fav& f) {
        const float cx = W / 2, y = H - 212;
        const bool marcado = med.favoritos.count(marcaDe(f)) > 0 || (f.tipo == F_GRUPO && med.esFavorito(grupoFav(f)));
        titulo(nombreFav(f), y, marcado);
        std::string detalle;
        auto sumar = [&detalle](const std::string& s) { if (!s.empty()) detalle += (detalle.empty() ? "" : u8"  ·  ") + s; };
        const Grupo* g = f.tipo == F_COLECCION ? nullptr : &grupoFav(f);
        const bool suena = f.tipo == F_CANCION || f.tipo == F_VIDEO || (f.tipo == F_GRUPO && g->suelto());
        if (!g) {
            const size_t n = juegosDe(f.id.substr(4)).size();
            sumar(es ? u8"Colección" : "Collection");
            sumar(std::to_string(n) + (es ? (n == 1 ? " juego" : " juegos") : (n == 1 ? " game" : " games")));
        } else if (f.tipo == F_GRUPO) {
            const std::string n = std::to_string(g->medios.size());
            sumar(g->carpeta ? (es ? "Carpeta" : "Folder") : g->serie ? "Serie" : g->suelto() ? (es ? u8"Película o video" : "Movie or video") : "Videos");
            if (!g->suelto()) sumar(g->serie ? n + (es ? u8" capítulos" : " episodes") : cuantosVideos(g->medios.size()));
            const Ficha* x = red.ficha(g->id);
            if (x) sumar(x->genero);
            if ((x && x->anio) || g->anio) sumar(std::to_string(x && x->anio ? x->anio : g->anio));
        } else if (f.tipo == F_VIDEO) { sumar(g->serie ? (es ? u8"Capítulo" : "Episode") : "Video"); sumar(g->nombre); }
        else if (f.tipo == F_CANCION) { sumar(es ? u8"Canción" : "Song"); sumar(g->medios[f.m].artista); if (!g->suelto()) sumar(g->nombre); }
        else { sumar(f.tipo == F_LISTA ? (es ? "Lista" : "Playlist") : (es ? u8"Álbum" : "Album")); sumar(artistaDe(*g)); sumar(contar((int)g->medios.size())); }
        if (suena && buscandoTodo()) sumar(nombreArchivo(g->medios[f.tipo == F_GRUPO ? 0 : f.m].ruta));      // pudo salir por el archivo
        d.corrido(detalle, 40, y + 47, W - 80, 15, alfa(BLANCO, 180), false, true, true);

        struct B { std::string s; float w; std::function<void()> f; };
        std::vector<B> v;
        auto poner_ = [&](const std::string& s, float margen, std::function<void()> h) { v.push_back({s, d.medir(s, 15, true) + margen, h}); };
        poner_(suena ? (es ? "Reproducir" : "Play") : (es ? "Abrir" : "Open"), 70, [this] { lanzar(); });
        if (f.tipo == F_LISTA || f.tipo == F_ALBUM) {
            const std::string id = f.id;
            auto toca = [this, id](bool azar) { for (const Grupo& o : med.musica) if (o.id == id) { tocarAlbum(o, 0, azar); return; } };
            poner_(f.tipo == F_LISTA ? (es ? "Reproducir lista" : "Play playlist") : (es ? u8"Reproducir álbum" : "Play album"), 32, [toca] { toca(false); });
            poner_(es ? "Aleatorio" : "Shuffle", 32, [toca] { toca(true); });
        }
        v.push_back({"", 38, [this] { favorito(); }});
        float ancho_ = -10;
        for (const B& b : v) ancho_ += b.w + 10;
        float x = cx - ancho_ / 2;
        for (size_t i = 0; i < v.size(); ++i) {
            const std::function<void()> h = v[i].f;
            if (v[i].s.empty()) botonEstrella(x, y + 116, marcado, h);
            else boton(x, y + 116, v[i].w, v[i].s, i == 0, [h](int) { h(); });
            x += v[i].w + 10;
        }
    }
    void botonEstrella(float x, float y, bool llena, std::function<void()> h) {
        d.caja(x, y, 38, 38, 19, {255, 255, 255, 30});
        d.estrella(x + 9, y + 9, 20, BLANCO, llena);
        zona(x, y, 38, 38, [h](int) { h(); });
    }

    void ficha() {
        if (enCarpetas()) { if (total()) fichaCarpeta(); return; }
        if (enMedios()) { fichaMedio(); return; }
        if (const Fav* f = favSel()) { fichaFav(*f); return; }
        Juego* g = actual();
        if (!g) return;
        float cx = W / 2, y = H - 212;
        titulo(g->nombre, y, g->favorito);
        std::string origen = g->sistema == "PC" ? (g->tienda.empty() ? std::string(t().propio) : g->tienda) : "";
        std::string detalle = g->sistema + (origen.empty() ? "" : u8"  ·  " + origen);
        if (const Ficha* f = red.ficha(g->id)) {
            if (!f->genero.empty()) detalle += u8"  ·  " + genero(f->genero, es);
            if (f->anio) detalle += u8"  ·  " + std::to_string(f->anio);
        }
        detalle += std::string(u8"  ·  ") + t().jugado + ": " + tiempo(g->segundos);
        if (std::string(SISTEMAS[sistema]) == "rec" && g->ultima)
            detalle += std::string(u8"  ·  ") + (es ? u8"Última vez: " : "Last: ") + cuando(g->ultima);
        std::string marcas;
        for (const std::string& c : g->colecciones) marcas += u8"  ·  " + nombreColeccion(c, es);
        detalle += marcas;
        d.corrido(detalle, 40, y + 47, W - 80, 15, alfa(BLANCO, 180), false, true, true);
        if (const Ficha* f = red.ficha(g->id)) {
            d.pasando(lineas(f->descripcion, 720, 999), cx, y + 71, 19, 2, 14, alfa(BLANCO, 150), true);
            if (f->datos == 1) {                          // RAWG pide que se le cite con enlace
                const char* credito = "Datos: RAWG.io";
                if (!es) credito = "Data: RAWG.io";
                float wc = d.medir(credito, 11, false), xc = W - 24 - wc;
                d.texto(credito, xc, H - 56, 11, alfa(BLANCO, 130));
                zona(xc - 6, H - 60, wc + 12, 22, [](int) { SDL_OpenURL("https://rawg.io"); });
            }
        }
        float wb = d.medir(t().jugar, 15, true) + 70;
        d.caja(cx - wb / 2, y + 116, wb, 38, 19, BLANCO);
        centrado(t().jugar, cx, y + 124, 15, {17, 17, 17, 255}, true);
        zona(cx - wb / 2, y + 116, wb, 38, [this](int) { lanzar(); });
        float xf = cx + wb / 2 + 10;                              // favorito con el mouse
        d.caja(xf, y + 116, 38, 38, 19, {255, 255, 255, 30});
        d.estrella(xf + 9, y + 125, 20, BLANCO, g->favorito);
        zona(xf, y + 116, 38, 38, [this](int) { favorito(); });
        const std::string rotulo = es ? u8"+ Colección" : "+ Collection";
        const float wr = d.medir(rotulo, 15, true) + 32;
        boton(xf + 48, y + 116, wr, rotulo, false, [this](int) { abrirColecciones(); });
        const std::string rp = es ? "Portada" : "Cover";
        boton(xf + 48 + wr + 10, y + 116, d.medir(rp, 15, true) + 32, rp, false, [this](int) { abrirPortada(); });
    }

    void ayuda() {                        // el pie sale de los controles elegidos
        const bool ps = mandos.esPlayStation();
        // el primer boton o tecla de cada accion, segun lo ultimo que se uso
        auto de = [&](const char* mapa, int accion) -> std::string {
            const Enlace& e = ctl.de(mapa).enlaces[accion];
            if (conMando) return e.m[0] < 0 ? "" : PantallaControles::nombreBoton(e.m[0], es, ps);
            return e.t[0] ? PantallaControles::nombreTecla(e.t[0], es) : "";
        };
        auto lch = [&](int i) { return de("LCH", i); };
        auto med_ = [&](int i) { return de("MED", i); };
        auto par = [&](int uno, int dos, int teclaUno, int botonUno, const char* junto) -> std::string {
            const Enlace& x_ = ctl.de("LCH").enlaces[uno], &y_ = ctl.de("LCH").enlaces[dos];
            const bool normal = conMando ? x_.m[0] == botonUno && y_.m[0] == botonUno + 1 : x_.t[0] == teclaUno && y_.t[0] == teclaUno - 1;
            if (normal) return junto;
            const std::string x = lch(uno), y = lch(dos);
            return x.empty() ? y : y.empty() ? x : x + " " + y;
        };
        const std::string lados = par(L_IZQ, L_DER, SDL_SCANCODE_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT, u8"←→");
        const std::string vertical = par(L_ARRIBA, L_ABAJO, SDL_SCANCODE_UP, SDL_CONTROLLER_BUTTON_DPAD_UP, u8"↑↓");
        const std::string mover = enLista() ? vertical : lados;      // en las listas se recorre de arriba abajo
        const std::string pestanas_ = lch(L_TAB_ANT) + (lch(L_TAB_ANT).empty() ? "" : " ") + lch(L_TAB_SIG);
        const std::string buscar = conMando || !lch(L_BUSCAR).empty() ? lch(L_BUSCAR) : "/";
        std::vector<std::pair<std::string, std::string>> a;
        auto mas = [&](const std::string& tecla_, const std::string& que) { if (!tecla_.empty()) a.push_back({tecla_, que}); };

        if (!enMedios()) {
            const bool carpetas_ = enCarpetas();           // en las carpetas se abre, no se juega
            const bool deFav = enFavoritos() || std::string(SISTEMAS[sistema]) == "all";
            std::string aceptar = carpetas_ ? (es ? "Abrir" : "Open") : t().jugar;
            if (const Fav* f = favSel())
                aceptar = f->tipo == F_CANCION || f->tipo == F_VIDEO || (f->tipo == F_GRUPO && grupoFav(*f).suelto())
                              ? (es ? "Reproducir" : "Play") : (es ? "Abrir" : "Open");
            mas(mover, t().mover);
            mas(lch(L_ACEPTAR), aceptar);
            if (!carpetas_ || sel < (int)carpetas.size()) mas(lch(L_FAVORITO), t().favorito);
            mas(vertical + " " + pestanas_, t().consola);
            mas(buscar, deFav ? (es ? "Buscar" : "Search") : t().buscar);
            if (carpetas_ && !coleccionPropiaSel().empty()) mas(lch(conMando ? L_ACTUALIZAR : L_QUITAR), es ? "Eliminar" : "Delete");
            else mas(lch(L_ACTUALIZAR), t().actualizar);
            if (!conMando) mas(lch(L_CLAVES), t().claves);
            mas(lch(L_CONTROLES), es ? "Controles" : "Controls");
            mas(lch(L_LOGROS), es ? "Logros" : "Achievements");
            mas(lch(L_INFO), "Info");
            if (actual()) mas(lch(L_COLECCIONES), es ? "Colecciones" : "Collections");
            if (actual() && !conMando) mas(lch(L_PORTADA), es ? "Portada" : "Cover");
            if (actual() && actual()->propio && !conMando) mas(lch(L_QUITAR), t().quitar);
            if (std::string(SISTEMAS[sistema]) == "col" && !coleccion.empty()) mas(lch(L_ATRAS), es ? "Volver" : "Back");
        } else {
            const Grupo* g = grupoSel();
            const bool arriba_ = grupo.empty(), conFila = !pendientes().empty(), musica = enMusica();
            const bool enL = musica && g && g->lista, conF = musica ? medioSel() || !enL || g->lista > 0 : arriba_ || medioSel();
            mas(mover, t().mover);
            mas(lch(L_ACEPTAR), enLaFila() || medioSel() || (g && g->suelto()) ? (es ? "Reproducir" : "Play") : (es ? "Abrir" : "Open"));
            if (conF) mas(lch(L_FAVORITO), t().favorito);
            if (!musica && arriba_ && g && g->serie) mas(med_(M_CONTINUAR), es ? "Continuar" : "Resume");
            if (peliculaSel()) mas(med_(M_VISTO), es ? "Vista" : "Watched");
            else if (enCapitulos() && medioSel()) {          // en el mando, el boton que no sea el de continuar
                const Enlace& v = ctl.de("MED").enlaces[M_VISTO];
                mas(conMando && v.m[0] == SDL_CONTROLLER_BUTTON_START && v.m[1] >= 0
                        ? PantallaControles::nombreBoton(v.m[1], es, ps) : med_(M_VISTO), es ? "Visto" : "Watched");
            }
            if (conTemporadas()) mas(vertical, es ? "Temporada" : "Season");
            if (conFila) mas(lch(enLaFila() ? L_ABAJO : L_ARRIBA), enLaFila() ? (es ? "Portadas" : "Covers") : (es ? "Seguir viendo" : "Continue"));
            if (arriba_ && !buscandoMusica() && !enMisListas() && !(musica && conMando && ctl.mando("MED", M_ALEATORIO, ctl.de("MED").enlaces[M_ORDEN].m[0]))) mas(med_(M_ORDEN), es ? "Orden" : "Sort");
            if (musica && g) {
                mas(med_(M_ALBUM), enL ? (es ? "Lista" : "Playlist") : es ? u8"Álbum" : "Album");
                mas(med_(M_ALEATORIO), es ? "Aleatorio" : "Shuffle");
            }
            if (musica) mas(med_(M_MEZCLAR), es ? "Mezclar todo" : "Shuffle all");
            if (musica && arriba_ && !buscandoMusica())
                mas(med_(M_VISTA), vistaMusica() == 0 ? (es ? "Mis listas" : "Playlists")
                                   : vistaMusica() == 1 ? (es ? u8"Álbumes" : "Albums") : (es ? "Ver todo" : "Show all"));
            if (musica && g && conF) mas(med_(M_CARPETAS), es ? "A lista" : "Playlist");
            if (!musica) mas(med_(M_CARPETAS), medioSel() || peliculaSel() ? (es ? "A carpeta" : "To folder")
                                                : g && g->carpeta ? (es ? "Editar" : "Edit") : (es ? "Nueva carpeta" : "New folder"));
            if (!conMando) {
                if (enL && (medioSel() || g->lista > 0)) mas(lch(L_QUITAR), medioSel() ? (es ? "Quitar" : "Remove") : (es ? "Borrar" : "Delete"));
                else if (!musica && g && g->carpeta) mas(lch(L_QUITAR), medioSel() ? (es ? "Sacar" : "Take out") : (es ? "Eliminar" : "Delete"));
                else if (!quitables().empty()) mas(lch(L_QUITAR), es ? "Quitar" : "Remove");
            }
            if (arriba_) mas(med_(M_REPRODUCTOR), es ? "Reproductor" : "Player");
            mas(conTemporadas() || conFila ? pestanas_ : vertical + " " + pestanas_, es ? u8"Pestaña" : "Tab");
            if (!musica || !conMando) mas(buscar, es ? "Buscar" : "Search");
            mas(lch(L_PORTADA), es ? "Portada" : "Cover");
            if (conMando) mas(med_(M_OPCIONES), es ? "Opciones" : "Options");
            else mas(lch(L_ACTUALIZAR), t().actualizar);
            if (!conMando) mas(lch(L_CONTROLES), es ? "Controles" : "Controls");
            if (!arriba_) mas(lch(L_ATRAS), es ? "Volver" : "Back");
        }

        // si no cabe, se aprieta antes de salirse de la ventana
        float tam = 12, hueco = 22, total = 0;
        auto medirTodo = [&] {
            total = -hueco;
            for (auto& p : a) total += d.medir(p.first, tam, false) + d.medir(p.second, tam, false) + 17 + hueco;
        };
        medirTodo();
        while (total > W - 24 && (hueco > 10 || tam > 10)) {
            if (hueco > 10) hueco -= 4; else tam -= 1;
            medirTodo();
        }
        float x = (W - total) / 2, y = H - 34;
        for (auto& p : a) {
            float wk = d.medir(p.first, tam, false) + 12;
            d.borde(x, y, wk, 19, 4, 1, alfa(BLANCO, 110));
            d.texto(p.first, x + 6, y + 1, tam, alfa(BLANCO, 170));
            d.texto(p.second, x + wk + 5, y + 1, tam, alfa(BLANCO, 170));
            x += wk + 5 + d.medir(p.second, tam, false) + hueco;
        }
    }

    void aviso() {
        Juego* g = enSesion();
        if (!g) return;
        zonas.clear();
        zona(0, 0, W, H, [this](int) { lanzando = false; });
        d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 247});
        float h = std::min(320.f, H * .5f), w = h * 2 / 3;
        float y = (H - h - 90) / 2;
        d.imagen(portada(*g), (W - w) / 2, y, w, h);
        centrado(std::string(visto ? t().jugando : t().abriendo) + " " + g->nombre, W / 2, y + h + 20, 24, BLANCO, true);
        centrado(t().aviso, W / 2, y + h + 58, 15, alfa(BLANCO, 180));
    }

    void dibujar() {
        int pw, ph;
        SDL_GetRendererOutputSize(d.r, &pw, &ph);
        float e = std::max(.5f, std::min(pw / 1280.f, ph / 720.f));
        d.cambiarEscala(e);
        W = pw / e; H = ph / e;
        zonas.clear();
        d.nuevoCuadro();
        const bool delante = (SDL_GetWindowFlags(ventana) & SDL_WINDOW_INPUT_FOCUS) != 0;
        const bool encima = info.abierta || lanzando || avisoVideo || enPantallaMusica || sig.abierta;
        d.anima = delante && !encima && !menu.abierta && !pcol.abierta && !casillas.abierta && !pl.abierta;
        d.fondo(matiz, W, H);
        if (pc.abierta) {
            dibujarControles();
            SDL_RenderPresent(d.r);
            return;
        }
        cabecera();
        estado();
        pestanas();
        if (enCapitulos()) { miga(); capitulos(); }
        else if (enLista()) { miga(); listaMusica(); }
        else {
            if (const std::vector<Pendiente> v = pendientes(); !v.empty()) filaSeguir(v);
            carrusel(); miga(); ficha();
        }
        if (enMedios()) botonOrden();
        miniReproductor();
        ayuda();
        if (pcol.abierta) {
            d.anima = delante && !encima && !menu.abierta && !pl.abierta;
            const bool ps = mandos.esPlayStation();
            pcol.dibujar(d, W, H, es, conMando, ps ? (es ? "Cruz" : "Cross") : "A", ps ? (es ? u8"Círculo" : "Circle") : "B",
                         ps ? (es ? "Cuadrado" : "Square") : "X",
                         [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
        }
        if (casillas.abierta) {
            d.anima = delante && !encima && !menu.abierta && !pl.abierta;
            const bool ps = mandos.esPlayStation();
            zonas.clear();
            casillas.dibujar(d, W, H, conMando ? std::string(ps ? (es ? "Cruz" : "Cross") : "A") + (es ? ": marcar  ·  " : ": tick  ·  ") +
                                                     (ps ? (es ? u8"Círculo" : "Circle") : "B") + (es ? ": listo" : ": done")
                                               : std::string(es ? u8"Enter o clic: marcar  ·  Esc: listo" : "Enter or click: tick  ·  Esc: done"),
                             es ? "Listo" : "Done", [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
        }
        if (menu.abierta) { d.anima = delante && !encima && !pl.abierta; dibujarMenu(); }
        if (pl.abierta) {
            d.anima = delante && !encima;
            zonas.clear();
            d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 238});
            pl.dibujar(d, W, H, es, [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
        }
        if (info.abierta) {
            zonas.clear();
            d.caja(-4, -4, W + 8, H + 8, 1, {0, 0, 0, 238});
            const bool ps = mandos.esPlayStation();
            const std::string ayudaInfo = conMando
                ? poner(poner(t().ayudaPausa, "{si}", ps ? (es ? "Cruz" : "Cross") : "A"), "{no}", ps ? (es ? u8"Círculo" : "Circle") : "B")
                : std::string(es ? u8"Flechas: elegir  ·  Enter o clic: aceptar  ·  Esc: volver"
                                 : u8"Arrows: choose  ·  Enter or click: accept  ·  Esc: back");
            info.dibujar(d, W, H, es, ayudaInfo,
                         [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
        }
        actDibujado = act.estado();
        if (lanzando) aviso();
        d.anima = delante;
        if (avisoVideo) dibujarReproduciendo();
        if (enPantallaMusica) dibujarMusica();
        if (tecladoDe) dibujarTeclado();
        if (sig.abierta) dibujarSiguiente();
        dibujarRotulo(false);
        SDL_RenderPresent(d.r);
    }

    // Avanza las animaciones. Devuelve true si aun se mueven.
    bool animar(float dt) {
        float k = 1 - std::exp(-dt * 14);
        float metaP = (float)sel;
        float metaM = 230.f;
        if (const Grupo* g = grupoSel()) {
            const Medio* a = medioSel();
            const Ficha* f = red.ficha(a ? a->id() : g->id);
            metaM = (float)(f && f->matiz >= 0 ? f->matiz : matizDe(g->id));
        } else if (const Fav* v = favSel()) {
            const std::string id = v->tipo == F_CANCION ? grupoFav(*v).id : v->id;
            const Ficha* f = red.ficha(v->id);
            if (!f || f->matiz < 0) f = red.ficha(id);
            metaM = (float)(f && f->matiz >= 0 ? f->matiz : matizDe(id));
        } else if (Juego* g = actual()) {
            const Ficha* f = red.ficha(g->id);
            metaM = (float)(f && f->portada == 1 ? f->matiz : g->matiz);
        }
        float dm = std::fmod(metaM - matiz + 540, 360.f) - 180;     // camino corto del color
        const float faltaBarra = barraMeta - barraX;
        barraX = std::fabs(faltaBarra) > .5f ? barraX + faltaBarra * k : barraMeta;
        const bool mueve = std::fabs(faltaBarra) > .5f || std::fabs(metaP - pos) > .002f || std::fabs(dm) > .3f;
        pos = mueve ? pos + (metaP - pos) * k : metaP;
        matiz = mueve ? matiz + dm * k : metaM;
        return mueve;
    }

    // --- Entrada ---
    void tecla(const SDL_Keysym& ks) {
        SDL_Keycode k = ks.sym;
        if (sig.abierta) {
            if (k == SDLK_LEFT || k == SDLK_RIGHT) sig.opcion = k == SDLK_RIGHT;
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) elegirSiguiente(sig.opcion);
            else if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) elegirSiguiente(1);
            return;
        }
        if (avisoVideo) {
            if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) avisoVideo = false;
            return;
        }
        if (enPantallaMusica) {
            if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) enPantallaMusica = false;
            else if (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN)
                direccionMusica(k == SDLK_LEFT ? 1 : k == SDLK_RIGHT ? 2 : k == SDLK_UP ? 3 : 4);
            else
                for (int i = 0; i < (int)ctl.de("REP").acciones.size(); ++i)
                    if (ctl.tecla("REP", i, ks.scancode == SDL_SCANCODE_KP_ENTER ? SDL_SCANCODE_RETURN : ks.scancode)) { accionMusica(i); break; }
            return;
        }
        if (pl.abierta) {
            pl.tecla(ks);
            if (!pl.abierta) cerradaControles();
            return;
        }
        if (emu.abierto()) {
            if (ranuras.abierta) {
                if (k == SDLK_ESCAPE) ranuras.cerrar();
                else if (k == SDLK_LEFT) ranuras.mover(1);
                else if (k == SDLK_RIGHT) ranuras.mover(2);
                else if (k == SDLK_UP) ranuras.mover(3);
                else if (k == SDLK_DOWN) ranuras.mover(4);
                else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) usarRanura(ranuras.elegida);
                return;
            }
            if (k == SDLK_F4 && !(ks.mod & KMOD_ALT)) alternarRapido();
            else if (k == SDLK_F6) cambiarRanura(-1);
            else if (k == SDLK_F7) cambiarRanura(1);
            else if (k == SDLK_F12) capturar();
            else if (k == SDLK_F3) { if (!enPausa) pausa(true); abrirControles(); }
            else if (k == SDLK_ESCAPE) pausa(!enPausa);
            else if (k == SDLK_F5) guardarEstado();
            else if (k == SDLK_F8) cargarEstado();
            else if (k == SDLK_q && enPausa) salirEmulacion();
            else if (k == SDLK_l && enPausa && ra.hayJuego()) pl.abrirLista();
            else if (k == SDLK_TAB && emu.dosPantallas()) cambiarPantallas();
            return;
        }
        if (lanzando) {
            if (k == SDLK_ESCAPE || k == SDLK_RETURN || k == SDLK_KP_ENTER) lanzando = false;
            return;
        }
        if (info.abierta) {
            if (k == SDLK_ESCAPE || k == SDLK_i || k == SDLK_F1 || k == SDLK_BACKSPACE) info.cerrar();
            else if (k == SDLK_UP) info.mover(-1);
            else if (k == SDLK_DOWN) info.mover(1);
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) info.aceptar();
            return;
        }
        if (menu.abierta) {
            const bool enter = k == SDLK_RETURN || k == SDLK_KP_ENTER;
            if (k == SDLK_ESCAPE) volverMenu();
            else if (menu.nombrando) { if (enter) confirmarNombre(); else if (k == SDLK_BACKSPACE) menu.borrarLetra(); }
            else if (k == SDLK_BACKSPACE) cerrarMenu();
            else if (k == SDLK_UP) menu.mover(-1);
            else if (k == SDLK_DOWN) menu.mover(1);
            else if (enter) elegirMenu(menu.fila);
            return;
        }
        if (pcol.abierta) {
            if (k == SDLK_ESCAPE) pcol.volver();
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) pcol.aceptar();
            else if (k == SDLK_BACKSPACE) { if (pcol.nombrando) pcol.borrarLetra(); }
            else if (k == SDLK_DELETE) pcol.borrar();
            else if (k == SDLK_UP) pcol.mover(3);
            else if (k == SDLK_DOWN) pcol.mover(4);
            else return;
            cerradaColecciones();
            return;
        }
        if (casillas.abierta) {
            if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE || k == SDLK_g) casillas.cerrar();
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) casillas.aceptar();
            else if (k == SDLK_UP) casillas.mover(-1);
            else if (k == SDLK_DOWN) casillas.mover(1);
            else if (k == SDLK_LEFT) casillas.mover(-9);
            else if (k == SDLK_RIGHT) casillas.mover(9);
            return;
        }
        if (escribiendo) {
            if (k == SDLK_ESCAPE) { busqueda.clear(); dejarDeEscribir(); filtrar(); }
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_DOWN) dejarDeEscribir();
            else if (k == SDLK_BACKSPACE) borrarBusqueda();
            return;
        }
        const SDL_Scancode sc = ks.scancode;
        const bool modificadora = sc >= SDL_SCANCODE_LCTRL && sc <= SDL_SCANCODE_RGUI;
        if (!modificadora && (ks.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI))) return;
        if (k == SDLK_ESCAPE) { accionAtras(false); return; }                    // Esc siempre vuelve
        const bool enAtras = ctl.tecla("LCH", L_ATRAS, sc);
        if (enAtras) { accionAtras(true); return; }
        repartir([this, sc](const char* mapa, int i) { return ctl.tecla(mapa, i, sc); }, SIN_BOTON);
    }

    void evento(const SDL_Event& e) {
        switch (e.type) {
            case SDL_QUIT: activo = false; break;
            case SDL_WINDOWEVENT:
                if (e.window.windowID != SDL_GetWindowID(ventana)) break;
                // N64 usa una segunda ventana oculta: cerrar la principal ya no avisa por si solo
                if (e.window.event == SDL_WINDOWEVENT_CLOSE) activo = false;
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST && emu.abierto()) pausa(true);
                break;
            case SDL_DROPFILE:
                if (!emu.abierto() && !pc.abierta && !pcol.abierta && !casillas.abierta && !pl.abierta && !info.abierta && !lanzando && !avisoVideo && !enPantallaMusica &&
                    !sig.abierta) soltar(e.drop.file);
                SDL_free(e.drop.file);
                break;
            case SDL_KEYDOWN:
                conMando = false;
                if (pc.abierta) { pc.tecla(e.key); if (!pc.abierta) cerradaControles(); }
                else tecla(e.key.keysym);
                break;
            case SDL_JOYDEVICEADDED:
                if (mandos.conectar(e.jdevice.which)) {
                    if (emu.abierto()) { emu.palancaPs1(!bib.ps1Cruceta); avisar(t().mandoConectado, true); }
                }
                break;
            case SDL_JOYDEVICEREMOVED: {
                const bool habia = mandos.hay();
                mandos.desconectar(e.jdevice.which);
                if (habia && !mandos.hay()) {
                    conMando = false;
                    if (emu.abierto()) { pausa(true); avisar(t().mandoSin, false); }
                }
                break;
            }
            case SDL_CONTROLLERBUTTONDOWN:
                conMando = true;
                mandos.usado(e.cbutton.which);
                if (sinFoco()) mandoAlVideo(e.cbutton.button);
                else botonMando(e.cbutton.button);
                break;
            case SDL_CONTROLLERAXISMOTION: {
                if (std::abs(e.caxis.value) > Mandos::UMBRAL) { conMando = true; mandos.usado(e.caxis.which); }
                const bool stickIzq = e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY;
                int nuevo = SIN_BOTON;                  // gatillo o stick que acaba de pasar del umbral
                for (int lado = 0; lado < 2; ++lado) {
                    const int cod = ejeMando(e.caxis.axis, lado);
                    if ((lado ? e.caxis.value : -e.caxis.value) <= umbral(cod)) ejesFuera.erase(cod);
                    else if (ejesFuera.insert(cod).second) nuevo = cod;
                }
                if (sinFoco()) {
                    if (stickIzq) stickAlVideo();
                    else if (nuevo != SIN_BOTON) mandoAlVideo(nuevo);
                    break;
                }
                if (pc.capturandoMando()) {
                    if (pc.eje(e.caxis.axis, e.caxis.value)) { bloqueoStick = direccionMando() != 0; direccionHeld = 0; }
                    break;
                }
                empujar(direccionMando());
                if (nuevo != SIN_BOTON && !haySuperpuesta() && !escribiendo && !direccionDe(nuevo)) botonMando(nuevo);
                break;
            }
            case SDL_TEXTINPUT:
                if (pl.abierta) { pl.texto(e.text.text); break; }
                if (menu.nombrando) { menu.texto(e.text.text); break; }
                if (pcol.nombrando) { pcol.texto(e.text.text); break; }
                if (!escribiendo) break;
                if (busqueda.size() < 60) { busqueda += e.text.text; filtrar(); }
                break;
            case SDL_MOUSEWHEEL:
                if (pl.abierta && e.wheel.y) { if (pl.enLista) pl.mover(e.wheel.y < 0 ? 1 : -1); break; }
                if (!lanzando && !avisoVideo && !enPantallaMusica && !sig.abierta && !emu.abierto() && !pc.abierta && !info.abierta && e.wheel.y && SDL_GetTicks() - ultimaRueda > 90) {
                    ultimaRueda = SDL_GetTicks();
                    if (menu.abierta) menu.mover(e.wheel.y < 0 ? 1 : -1);
                    else if (pcol.abierta) pcol.mover(e.wheel.y < 0 ? 4 : 3);
                    else if (casillas.abierta) casillas.mover(e.wheel.y < 0 ? 1 : -1);
                    else elegir(sel + (e.wheel.y < 0 ? 1 : -1));
                }
                break;
            case SDL_MOUSEBUTTONDOWN: {
                if (e.button.button != SDL_BUTTON_LEFT) break;
                conMando = false;
                int ww, wh, pw, ph;
                SDL_GetWindowSize(ventana, &ww, &wh);
                SDL_GetRendererOutputSize(d.r, &pw, &ph);
                SDL_FPoint p = {e.button.x * (float)pw / ww / d.escala, e.button.y * (float)ph / wh / d.escala};
                if (escribiendo) dejarDeEscribir();
                bool enZona = false;
                for (auto it = zonas.rbegin(); it != zonas.rend(); ++it)
                    if (SDL_PointInFRect(&p, &it->r)) {
                        auto f = it->accion;
                        const bool enVentana = pcol.abierta;
                        f(e.button.clicks);
                        if (enVentana) cerradaColecciones();
                        enZona = true;
                        break;
                    }
                if (!enZona && emu.abierto() && !enPausa && !pc.abierta && !pl.abierta) emu.pulsar(e.button.x, e.button.y);
                break;
            }
            case SDL_RENDER_TARGETS_RESET:
            case SDL_RENDER_DEVICE_RESET: d.liberar(); emu.soltarTextura(); ranuras.cerrar(); break;
        }
    }
};

int fallo(const std::string& que) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Vizziuz Launcher", que.c_str(), nullptr);
    SDL_Log("%s", que.c_str());
    SDL_Quit();
    return 1;
}

}  // namespace

int main(int, char**) {
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    SDL_SetHint("SDL_WINDOWS_DPI_SCALING", "1");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
#ifdef _WIN32
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d11");   // solo deja un cuadro en espera: menos retraso al pulsar
    SDL_SetHint("SDL_FORCE_RAISEWINDOW", "1");           // al cerrar Doom, volver al frente
#endif
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return fallo(SDL_GetError());

    App app;
    app.ventana = SDL_CreateWindow("Vizziuz Launcher", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!app.ventana) return fallo(SDL_GetError());
    SDL_SetWindowMinimumSize(app.ventana, 960, 540);
    SDL_Renderer* render = SDL_CreateRenderer(app.ventana, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!render) render = SDL_CreateRenderer(app.ventana, -1, SDL_RENDERER_SOFTWARE);
    if (!render) return fallo(SDL_GetError());
    if (!app.d.iniciar(render)) return fallo("No se pudo cargar la fuente del sistema.");
    SDL_StopTextInput();
    char* base = SDL_GetBasePath();                      // todo se guarda junto al programa (portable)
    const std::string carpeta = std::string(base ? base : "") + "datos";
    app.carpetaApp = base ? base : "";
    SDL_free(base);
    app.bib.iniciar(carpeta);
    app.med.iniciar(carpeta);
    app.openings.iniciar(carpeta);
    const Uint32 llegada = SDL_RegisterEvents(1);        // el hilo de descargas despierta la ventana
    app.red.iniciar(carpeta, [llegada] {
        SDL_Event e = {};
        e.type = llegada;
        SDL_PushEvent(&e);
    });
    app.es = app.bib.idioma != "en";
    app.ra.es = app.es;
    app.red.idioma(app.es);
    app.ra.iniciar(carpeta, [llegada] {
        SDL_Event e = {};
        e.type = llegada;
        SDL_PushEvent(&e);
    });
    app.pl.logros = &app.ra;
    app.emu.trasCuadro = [&app] { app.ra.cuadro(); };
    app.mandos.iniciar(app.carpetaApp + "gamecontrollerdb.txt");
    app.ctl.iniciar(carpeta + "/controles.txt");
    app.pcol.bib = &app.bib;
    app.pc.ctl = &app.ctl;
    app.pc.mandos = &app.mandos;
    app.info.act = &app.act;
    app.emu.mando = &app.mandos;
    app.bib.escanear();
    app.filtrar();
    app.red.pedir(app.bib.juegos, false);
    app.act.buscar();

    Uint64 antes = SDL_GetPerformanceCounter();
    bool mueve = true;
    while (app.activo) {
        SDL_Event e;
        // En reposo espera eventos (casi 0% de CPU)
        // Mientras se busca una version nueva no se duerme del todo: la respuesta no genera un evento
        const bool esperaAct = app.act.estado() == Actualizador::BUSCANDO || app.act.estado() != app.actDibujado;
        const bool hayAviso = !app.emu.abierto() && SDL_GetTicks() < app.mensajeHasta + 200;
        const Uint32 correr = app.d.proximoCambio();      // textos largos desplazandose
        const bool deslizando = correr && correr <= 16;   // en marcha: el ritmo lo pone el monitor
        bool hay = mueve || deslizando || app.emu.abierto() ? SDL_PollEvent(&e)
                         : correr ? SDL_WaitEventTimeout(&e, (int)std::min<Uint32>(correr, 200))
                         : hayAviso ? SDL_WaitEventTimeout(&e, 200)
                         : app.jugandoId.empty() && app.vGrupo.empty() && app.suenan.empty() && !app.sig.abierta ? (esperaAct ? SDL_WaitEventTimeout(&e, 200) : app.ra.conectado() ? SDL_WaitEventTimeout(&e, 1000) : SDL_WaitEvent(&e))
                         : SDL_WaitEventTimeout(&e, 250);
        bool abrirBusqueda = false;
        if (!mueve && !app.emu.abierto()) antes = SDL_GetPerformanceCounter();
        while (hay) {
            // El "/" llega como texto; asi funciona tambien con teclado espanol (Shift+7)
            bool estaba = app.escribiendo;
            if (!estaba && !app.lanzando && !app.avisoVideo && !app.enPantallaMusica && !app.sig.abierta && !app.emu.abierto() && !app.pc.abierta && !app.pcol.abierta && !app.casillas.abierta && !app.pl.abierta && !app.info.abierta &&
                !app.menu.abierta && e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                bool barra = k == SDLK_SLASH || k == SDLK_KP_DIVIDE ||
                             (k == SDLK_7 && (e.key.keysym.mod & KMOD_SHIFT));
                if (barra) abrirBusqueda = true;
            }
            app.evento(e);
            hay = SDL_PollEvent(&e);
        }
        if (abrirBusqueda) {       // despues de vaciar la cola, para no escribir la propia "/"
            SDL_PumpEvents();
            SDL_FlushEvent(SDL_TEXTINPUT);
            app.escribir();
        }
        Uint64 ahora = SDL_GetPerformanceCounter();
        float dt = std::min(.05f, (float)(ahora - antes) / SDL_GetPerformanceFrequency());
        antes = ahora;
        bool cambiaImagen = false;
        app.red.recoger(&cambiaImagen);
        if (cambiaImagen) app.d.olvidarPortadas();
        app.ra.es = app.es;
        app.red.idioma(app.es);
        app.ra.atender();
        if (!app.emu.abierto()) app.ra.reposo();
        const bool mantiene = app.repetirDireccion();
        if (app.emu.abierto()) {
            if (SDL_GetWindowFlags(app.ventana) & SDL_WINDOW_MINIMIZED) SDL_Delay(50);
            else app.cuadroEmulacion(dt);
            SDL_Delay(1);
            mueve = true;
            continue;
        }
        app.revisarSesion();
        app.revisarVideo();
        app.revisarMusica();
        app.revisarTeclado();
        mueve = app.animar(dt > 0 ? dt : .016f) || mantiene || app.sig.abierta;     // la cuenta atras se mueve
        if (SDL_GetWindowFlags(app.ventana) & SDL_WINDOW_MINIMIZED) mueve = false;     // no gasta mientras juegas
        else app.dibujar();
        if (mueve || app.d.proximoCambio() == 16) SDL_Delay(4);
    }

    if (app.emu.abierto()) app.salirEmulacion();
    app.anotarVideo();                  // si se cierra el launcher con un capitulo abierto
    app.rep.soltar();
    app.rmus.cerrar();                  // VLC no tiene ventana: no puede quedarse sonando
    app.botonOp.ocultar();
    app.openings.parar();
    app.bib.guardar();
    app.ra.parar();
    app.red.parar();
    app.d.liberar();
    SDL_DestroyRenderer(render);
    SDL_DestroyWindow(app.ventana);
    SDL_Quit();
    return 0;
}
