// Vizziuz Launcher - etapa 7: emulacion (NES, SNES, GB, GBC, GBA, PS1, DS, N64) con nucleos libretro
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include "biblioteca.h"
#include "datos.h"
#include "dibujo.h"
#include "emulador.h"
#include "internet.h"
#include "pantalla_info.h"
#include "pantalla_colecciones.h"
#include "pantalla_logros.h"
#include "pantalla_controles.h"
#include "pantalla_ranuras.h"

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
    Emulador emu;
    Mandos mandos;
    Controles ctl;
    PantallaControles pc;
    PantallaRanuras ranuras;
    PantallaColecciones pcol;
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
    int total() const { return enCarpetas() ? (int)carpetas.size() + 1 : (int)lista.size(); }
    std::vector<int> juegosDe(const std::string& clave) const {
        std::vector<int> v;
        for (int i = 0; i < (int)bib.juegos.size(); ++i) if (Biblioteca::en(bib.juegos[i], clave)) v.push_back(i);
        return v;
    }

    void filtrar(int mantener = -1) {
        lista.clear();
        carpetas.clear();
        std::string k = SISTEMAS[sistema], q = plano(busqueda);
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
            if (entra && plano(g.nombre).find(q) != std::string::npos) lista.push_back(i);
        }
        if (k == "rec") {          // el ultimo abierto primero; los jugados antes de anotar la fecha, al final
            std::stable_sort(lista.begin(), lista.end(), [this](int a, int b) { return bib.juegos[a].ultima > bib.juegos[b].ultima; });
            if (lista.size() > 20) lista.resize(20);
        }
        auto it = std::find(lista.begin(), lista.end(), mantener);
        sel = it != lista.end() ? (int)(it - lista.begin()) : 0;
        pos = (float)sel;
    }

    Juego* actual() { return lista.empty() ? nullptr : &bib.juegos[lista[sel]]; }
    int indiceActual() { return actual() ? (int)(actual() - bib.juegos.data()) : -1; }
    void elegir(int i) { if (total()) sel = std::clamp(i, 0, total() - 1); }
    // Las consolas sin juegos no salen en las pestanas
    bool visible(int i) const {
        if (i == sistema || i < 4) return true;           // todos, favoritos, recientes y colecciones
        for (const Juego& g : bib.juegos) if (g.sistema == SISTEMAS[i]) return true;
        return false;
    }
    void pasarSistema(int paso) {
        int i = sistema;
        do i = (i + paso + N_SISTEMAS) % N_SISTEMAS; while (!visible(i));
        cambiarSistema(i);
    }
    void cambiarSistema(int i) {
        sistema = (i + N_SISTEMAS) % N_SISTEMAS;
        coleccion.clear();
        sel = 0;
        filtrar();
    }
    void abrirCarpeta() {
        if (sel >= (int)carpetas.size()) { dejarDeEscribir(); pcol.abrir(""); return; }
        coleccion = carpetas[sel];
        busqueda.clear();
        filtrar();
    }
    void volverACarpetas() {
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
    void favorito() {
        if (Juego* g = actual()) { g->favorito = !g->favorito; bib.guardar(); filtrar((int)(g - bib.juegos.data())); }
    }
    void lanzar() {
        if (enCarpetas()) { abrirCarpeta(); return; }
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
            else s = SISTEMAS[sistema];
        }
        pc.abrir(s, emu.abierto());
        direccionHeld = 0;
    }

    // --- Emulacion ---
    static std::string poner(std::string texto, const std::string& marca, const std::string& valor) {
        size_t i = texto.find(marca);
        if (i != std::string::npos) texto.replace(i, marca.size(), valor);
        return texto;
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
    void direccion(int dir) {             // 1 izquierda, 2 derecha, 3 arriba, 4 abajo
        if (pc.abierta) { pc.mover(dir); return; }
        if (info.abierta) { if (dir >= 3) info.mover(dir == 3 ? -1 : 1); return; }
        if (pl.abierta) { if (dir >= 3) pl.mover(dir == 3 ? -1 : 1); else pl.lado(); return; }
        if (pcol.abierta) { pcol.mover(dir); return; }
        if (emu.abierto()) {
            if (ranuras.abierta) { ranuras.mover(dir); return; }
            if (enPausa && dir >= 3) {
                const int n = (int)menuPausa().size();
                opcion = (opcion + (dir == 3 ? n - 1 : 1)) % n;
            }
            return;
        }
        if (lanzando || escribiendo) return;
        if (dir == 1) elegir(sel - 1);
        else if (dir == 2) elegir(sel + 1);
        else cambiarSistema(sistema + (dir == 3 ? -1 : 1));
    }
    int direccionMando() const {
        const int x = mandos.eje(SDL_CONTROLLER_AXIS_LEFTX), y = mandos.eje(SDL_CONTROLLER_AXIS_LEFTY);
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) return 1;
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) return 2;
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_UP)) return 3;
        if (mandos.boton(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) return 4;
        if (std::abs(x) > std::abs(y)) return x < -Mandos::UMBRAL ? 1 : x > Mandos::UMBRAL ? 2 : 0;
        return y < -Mandos::UMBRAL ? 3 : y > Mandos::UMBRAL ? 4 : 0;
    }
    // Al mantener la direccion se repite. Devuelve true mientras siga mantenida
    bool repetirDireccion() {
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
    void botonMando(int b) {
        // Un mismo mando visto dos veces (p. ej. con DS4Windows) no debe pulsar doble
        if (b == ultimoBoton && SDL_GetTicks() - ultimoBotonT < 40) return;
        ultimoBoton = b;
        ultimoBotonT = SDL_GetTicks();
        if (pc.capturandoMando()) { pc.boton(b); direccionHeld = 0; if (!pc.abierta) cerradaControles(); return; }
        if (b >= SDL_CONTROLLER_BUTTON_DPAD_UP && b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
            empujar(b == SDL_CONTROLLER_BUTTON_DPAD_LEFT ? 1 : b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 2
                    : b == SDL_CONTROLLER_BUTTON_DPAD_UP ? 3 : 4);
            return;
        }
        const bool si = b == SDL_CONTROLLER_BUTTON_A, no = b == SDL_CONTROLLER_BUTTON_B;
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
        if (lanzando) { if (si || no) lanzando = false; return; }
        if (info.abierta) {
            if (si) info.aceptar();
            else if (no) info.cerrar();
            return;
        }
        if (pcol.abierta) {
            if (si) pcol.aceptar();
            else if (no) pcol.volver();
            else if (b == SDL_CONTROLLER_BUTTON_X) pcol.borrar();
            if (!pcol.abierta || si || b == SDL_CONTROLLER_BUTTON_X) cerradaColecciones();
            return;
        }
        if (escribiendo) { if (si || no || b == SDL_CONTROLLER_BUTTON_START) dejarDeEscribir(); return; }
        if (b == SDL_CONTROLLER_BUTTON_START && actual()) abrirColecciones();
        else if (si || b == SDL_CONTROLLER_BUTTON_START) lanzar();
        else if (b == SDL_CONTROLLER_BUTTON_Y) favorito();
        else if (b == SDL_CONTROLLER_BUTTON_X) actualizar();
        else if (b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) pasarSistema(-1);
        else if (b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) pasarSistema(1);
        else if (no && !busqueda.empty()) { busqueda.clear(); filtrar(); }
        else if (no && !coleccion.empty()) volverACarpetas();
        else if (b == SDL_CONTROLLER_BUTTON_BACK) abrirControles();
        else if (b == SDL_CONTROLLER_BUTTON_RIGHTSTICK) abrirCuenta();
        else if (b == SDL_CONTROLLER_BUTTON_LEFTSTICK) abrirInfo();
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
        int i = bib.agregarExe(archivo);
        if (i < 0) return;
        busqueda.clear();
        sistema = 0;
        coleccion.clear();
        filtrar(i);
        red.pedir(bib.juegos, false);
    }
    void escribir() { escribiendo = true; SDL_StartTextInput(); }
    void dejarDeEscribir() { escribiendo = false; SDL_StopTextInput(); }

    // --- Dibujo ---
    SDL_Texture* portada(const Juego& g) {
        return d.portada(g.nombre.c_str(), g.sistema.c_str(), g.matiz, g.forma, red.archivoPortada(g.id));
    }
    void estado() {
        std::string s;
        const bool nueva = act.estado() == Actualizador::HAY_NUEVA;
        if (nueva) {                              // en otra linea, para no tapar los avisos de siempre
            const std::string aviso = (es ? u8"Hay una versión nueva (" : "New version available (") + act.version() +
                                      (es ? u8"). Haz clic aquí." : "). Click here.");
            d.texto(aviso, 36, 118, 12, {255, 215, 120, 255}, true);
            zona(32, 114, d.medir(aviso, 12, true) + 8, 22, [this](int) { abrirInfo(); });
        }
        if (red.estado() == Internet::CLAVE_SGDB) s = t().claveSgdb;
        else if (red.estado() == Internet::CLAVE_RAWG) s = t().claveRawg;
        else if (red.estado() == Internet::SIN_RED) s = t().sinRed;
        else if (red.pendientes() > 0) s = std::string(t().bajando) + " " + std::to_string(red.pendientes());
        else if (!red.hayClaves()) s = t().ponClaves;
        if (!s.empty()) d.texto(s, 36, 52, 12, alfa(BLANCO, 140));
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
        while (!q.empty() && d.medir(q, 14, false) > 192) {     // muestra el final si es largo
            size_t i = 0; siguienteCodigo(q, i); q.erase(0, i);
        }
        if (q.empty() && !escribiendo) d.texto(t().buscar, x + 16, 29, 14, alfa(BLANCO, 120));
        else d.texto(q, x + 16, 29, 14, BLANCO);
        if (escribiendo) d.caja(x + 17 + d.medir(q, 14, false), 30, 1.5f, 18, 1, BLANCO);
        zona(x, 22, 230, 34, [this](int) { escribir(); });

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
        if (total > W - 80) x = std::clamp(W / 2 - medio, W - 40 - total, 40.f);   // se desplazan con la elegida
        for (size_t k = 0; k < v.size(); ++k) {
            const int i = v[k];
            if (x < 30) d.texto(u8"\u2039", 16, 80, 18, BLANCO, true);
            else if (x + anchos[k] > W - 30) { d.texto(u8"\u203a", W - 24, 80, 18, BLANCO, true); break; }
            else {
                const bool on = i == sistema;
                if (on) d.caja(x, 76, anchos[k], 32, 16, BLANCO);
                d.texto(nombreSistema(i), x + 13, 81, 15, on ? SDL_Color{17, 17, 17, 255} : alfa(BLANCO, 150), on);
                zona(x, 76, anchos[k], 32, [this, i](int) { cambiarSistema(i); });
            }
            x += anchos[k] + 6;
        }
    }

    void carrusel() {
        const float arriba = 120, abajo = H - 218;
        const float alto = std::min((abajo - arriba) * .9f, 450.f), ancho = alto * 2 / 3;
        const float cy = (arriba + abajo) / 2, cx = W / 2;
        if (!total()) {
            std::string k = SISTEMAS[sistema];
            const Consola* c = consola(k);
            std::string msg = !busqueda.empty() || k == "fav" ? t().vacio
                              : k == "rec" ? std::string(es ? u8"Aquí aparecerán los juegos que vayas abriendo." : "Games you open will show up here.")
                              : k == "col" ? std::string(es ? u8"Esta colección está vacía. Elige un juego y pulsa C para añadirlo."
                                                            : "This collection is empty. Pick a game and press C to add it.") : (k == "all" || k == "PC") ? t().vacioPc
                              : k == "DOOM" ? t().ponWads : !c ? t().emulacion
                              : poner(poner(t().ponRoms, "{ext}", c->exts), "{dir}", c->carpeta);
            if (conMando && k == "col") msg = es ? u8"Esta colección está vacía. Elige un juego y pulsa Start para añadirlo."
                                                 : "This collection is empty. Pick a game and press Start to add it.";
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
            d.sombra(x, y + 14, w, h, (Uint8)(150 * op));
            if (enCarpetas()) tarjeta(i, x, y, w, h, op);
            else d.imagen(portada(bib.juegos[lista[i]]), x, y, w, h, (Uint8)(255 * op));
            if (i == sel && a < .5f) d.borde(x - 3, y - 3, w + 6, h + 6, w * .055f + 3, 3, BLANCO);
            if (a <= 3) zona(x, y, w, h, [this, i](int clics) { elegir(i); if (clics >= 2) lanzar(); });
        }
    }

    // Carpeta de una coleccion: color propio, nombre y cuantos juegos tiene
    void tarjeta(int i, float x, float y, float w, float h, float op) {
        const bool nueva = i >= (int)carpetas.size();
        const std::string nombre = nueva ? std::string(es ? u8"Nueva colección" : "New collection") : nombreColeccion(carpetas[i], es);
        const SDL_Color c = {255, 255, 255, (Uint8)(255 * op)};
        d.caja(x, y, w, h, w * .055f, {28, 30, 40, (Uint8)(255 * op)});
        d.borde(x, y, w, h, w * .055f, 1.5f, alfa(BLANCO, (Uint8)(60 * op)));
        const float esc = w / 230.f, cx = x + w / 2;
        if (nueva) centrado("+", cx, y + h * .26f, 90 * esc, c);
        else {
            unsigned n = 2166136261u;
            for (unsigned char l : carpetas[i]) n = (n ^ l) * 16777619u;
            static const SDL_Color tonos[] = {{224, 160, 72, 255}, {96, 190, 130, 255}, {112, 146, 232, 255},
                                              {200, 108, 188, 255}, {214, 96, 96, 255}, {88, 186, 196, 255}};
            SDL_Color tono = carpetas[i] == Biblioteca::PENDIENTES ? tonos[0]
                             : carpetas[i] == Biblioteca::TERMINADOS ? tonos[1] : tonos[2 + n % 4];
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
            const size_t cuantos = juegosDe(carpetas[i]).size();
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
        centrado(nueva ? std::string(es ? u8"Nueva colección" : "New collection") : nombreColeccion(carpetas[sel], es), cx, y, 34, BLANCO, true);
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
        boton(cx - wb / 2, y + 116, wb, abrir, true, [this](int) { abrirCarpeta(); });
    }

    // Encima del carrusel, dentro de una coleccion: volver a las carpetas
    void miga() {
        if (std::string(SISTEMAS[sistema]) != "col" || coleccion.empty()) return;
        const std::string s = std::string(u8"‹  ") + (es ? "Colecciones" : "Collections") + u8"  ·  " + nombreColeccion(coleccion, es);
        const float w = d.medir(s, 14, true) + 28;
        d.caja((W - w) / 2, 114, w, 24, 12, {255, 255, 255, 30});
        centrado(s, W / 2, 117, 14, BLANCO, true);
        zona((W - w) / 2, 114, w, 24, [this](int) { volverACarpetas(); });
    }

    void ficha() {
        if (enCarpetas()) { if (total()) fichaCarpeta(); return; }
        Juego* g = actual();
        if (!g) return;
        float cx = W / 2, y = H - 212;
        float extra = g->favorito ? 40.f : 0.f;                   // hueco para la estrella
        float xt = cx - (d.medir(g->nombre, 34, true) + extra) / 2;
        if (g->favorito) d.estrella(xt, y + 8, 28, BLANCO, true);
        d.texto(g->nombre, xt + extra, y, 34, BLANCO, true);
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
        if (d.medir(detalle + marcas, 15, false) < W - 80) detalle += marcas;
        centrado(detalle, cx, y + 47, 15, alfa(BLANCO, 180));
        if (const Ficha* f = red.ficha(g->id)) {
            float yd = y + 71;
            for (const std::string& l : lineas(f->descripcion, 720, 2)) {
                centrado(l, cx, yd, 14, alfa(BLANCO, 150));
                yd += 19;
            }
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
        boton(xf + 48, y + 116, d.medir(rotulo, 15, true) + 32, rotulo, false, [this](int) { abrirColecciones(); });
    }

    void ayuda() {
        std::vector<std::pair<const char*, const char*>> a = {
            {u8"←→", t().mover}, {"Enter", t().jugar}, {"F", t().favorito},
            {u8"↑↓ Q E", t().consola}, {"/", t().buscar}, {"F5", t().actualizar}, {"F2", t().claves},
            {"F3", es ? "Controles" : "Controls"}, {"L", es ? "Logros" : "Achievements"}, {"I", "Info"}};
        if (actual()) a.push_back({"C", es ? u8"Colecciones" : "Collections"});
        if (actual() && actual()->propio) a.push_back({es ? "Supr" : "Del", t().quitar});
        if (conMando) {
            const bool ps = mandos.esPlayStation();
            a = {{u8"←→", t().mover}, {ps ? (es ? "Cruz" : "Cross") : "A", t().jugar},
                 {ps ? (es ? u8"Triángulo" : "Triangle") : "Y", t().favorito},
                 {ps ? u8"↑↓ L1 R1" : u8"↑↓ LB RB", t().consola},
                 {ps ? (es ? "Cuadrado" : "Square") : "X", t().actualizar},
                 {ps ? "Share" : "Back", es ? "Controles" : "Controls"}, {"R3", es ? "Logros" : "Achievements"}, {"L3", "Info"}};
            if (actual()) a.push_back({ps ? "Options" : "Start", es ? "Colecciones" : "Collections"});
            if (std::string(SISTEMAS[sistema]) == "col" && !coleccion.empty())
                a.push_back({ps ? (es ? u8"Círculo" : "Circle") : "B", es ? "Volver" : "Back"});
        }
        if (enCarpetas()) {                    // en las carpetas se abre, no se juega
            a[1].second = es ? "Abrir" : "Open";
            a.erase(a.begin() + 2);
        }
        float total = -22;
        for (auto& p : a) total += d.medir(p.first, 12, false) + d.medir(p.second, 12, false) + 17 + 22;
        float x = (W - total) / 2, y = H - 34;
        for (auto& p : a) {
            float wk = d.medir(p.first, 12, false) + 12;
            d.borde(x, y, wk, 19, 4, 1, alfa(BLANCO, 110));
            d.texto(p.first, x + 6, y + 1, 12, alfa(BLANCO, 170));
            d.texto(p.second, x + wk + 5, y + 1, 12, alfa(BLANCO, 170));
            x += wk + 5 + d.medir(p.second, 12, false) + 22;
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
        d.fondo(matiz, W, H);
        if (pc.abierta) {
            dibujarControles();
            SDL_RenderPresent(d.r);
            return;
        }
        cabecera();
        estado();
        pestanas();
        carrusel();
        miga();
        ficha();
        ayuda();
        if (pcol.abierta) {
            const bool ps = mandos.esPlayStation();
            pcol.dibujar(d, W, H, es, conMando, ps ? (es ? "Cruz" : "Cross") : "A", ps ? (es ? u8"Círculo" : "Circle") : "B",
                         ps ? (es ? "Cuadrado" : "Square") : "X",
                         [this](float x, float y, float w, float h, std::function<void(int)> f) { zona(x, y, w, h, f); });
        }
        if (pl.abierta) {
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
        dibujarRotulo(false);
        SDL_RenderPresent(d.r);
    }

    // Avanza las animaciones. Devuelve true si aun se mueven.
    bool animar(float dt) {
        float k = 1 - std::exp(-dt * 14);
        float metaP = (float)sel;
        float metaM = 230.f;
        if (Juego* g = actual()) {
            const Ficha* f = red.ficha(g->id);
            metaM = (float)(f && f->portada == 1 ? f->matiz : g->matiz);
        }
        float dm = std::fmod(metaM - matiz + 540, 360.f) - 180;     // camino corto del color
        bool mueve = std::fabs(metaP - pos) > .002f || std::fabs(dm) > .3f;
        pos = mueve ? pos + (metaP - pos) * k : metaP;
        matiz = mueve ? matiz + dm * k : metaM;
        return mueve;
    }

    // --- Entrada ---
    void tecla(const SDL_Keysym& ks) {
        SDL_Keycode k = ks.sym;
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
        if (escribiendo) {
            if (k == SDLK_ESCAPE) { busqueda.clear(); dejarDeEscribir(); filtrar(); }
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_DOWN) dejarDeEscribir();
            else if (k == SDLK_BACKSPACE && !busqueda.empty()) {
                do {
                    unsigned char c = busqueda.back();
                    busqueda.pop_back();
                    if ((c & 0xC0) != 0x80) break;
                } while (!busqueda.empty());
                filtrar();
            }
            return;
        }
        if (ks.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) return;
        if (k == SDLK_LEFT) elegir(sel - 1);
        else if (k == SDLK_RIGHT) elegir(sel + 1);
        else if (k == SDLK_UP || k == SDLK_q) pasarSistema(-1);
        else if (k == SDLK_DOWN || k == SDLK_e) pasarSistema(1);
        else if (k == SDLK_f) favorito();
        else if (k == SDLK_c) abrirColecciones();
        else if (k == SDLK_BACKSPACE && !coleccion.empty()) volverACarpetas();
        else if (k == SDLK_F5) actualizar();
        else if (k == SDLK_DELETE) quitar();
        else if (k == SDLK_F2) red.abrirClaves();
        else if (k == SDLK_F3) abrirControles();
        else if (k == SDLK_l) abrirCuenta();
        else if (k == SDLK_i || k == SDLK_F1) abrirInfo();
        else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) lanzar();
        else if (k == SDLK_ESCAPE && !busqueda.empty()) { busqueda.clear(); filtrar(); }
        else if (k == SDLK_ESCAPE && !coleccion.empty()) volverACarpetas();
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
                if (!emu.abierto() && !pc.abierta && !pcol.abierta && !pl.abierta && !info.abierta) soltar(e.drop.file);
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
                botonMando(e.cbutton.button);
                break;
            case SDL_CONTROLLERAXISMOTION:
                if (std::abs(e.caxis.value) > Mandos::UMBRAL) { conMando = true; mandos.usado(e.caxis.which); }
                if (pc.capturandoMando()) {
                    if (pc.eje(e.caxis.axis, e.caxis.value)) { bloqueoStick = direccionMando() != 0; direccionHeld = 0; }
                } else if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) empujar(direccionMando());
                break;
            case SDL_TEXTINPUT:
                if (pl.abierta) { pl.texto(e.text.text); break; }
                if (pcol.nombrando) { pcol.texto(e.text.text); break; }
                if (!escribiendo) break;
                if (busqueda.size() < 60) { busqueda += e.text.text; filtrar(); }
                break;
            case SDL_MOUSEWHEEL:
                if (pl.abierta && e.wheel.y) { if (pl.enLista) pl.mover(e.wheel.y < 0 ? 1 : -1); break; }
                if (!lanzando && !emu.abierto() && !pc.abierta && !info.abierta && e.wheel.y && SDL_GetTicks() - ultimaRueda > 90) {
                    ultimaRueda = SDL_GetTicks();
                    if (pcol.abierta) pcol.mover(e.wheel.y < 0 ? 4 : 3);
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
    const Uint32 llegada = SDL_RegisterEvents(1);        // el hilo de descargas despierta la ventana
    app.red.iniciar(carpeta, [llegada] {
        SDL_Event e = {};
        e.type = llegada;
        SDL_PushEvent(&e);
    });
    app.es = app.bib.idioma != "en";
    app.ra.es = app.es;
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
        bool hay = mueve || app.emu.abierto() ? SDL_PollEvent(&e)
                         : app.jugandoId.empty() ? (esperaAct ? SDL_WaitEventTimeout(&e, 200) : app.ra.conectado() ? SDL_WaitEventTimeout(&e, 1000) : SDL_WaitEvent(&e))
                         : SDL_WaitEventTimeout(&e, 250);
        bool abrirBusqueda = false;
        if (!mueve && !app.emu.abierto()) antes = SDL_GetPerformanceCounter();
        while (hay) {
            // El "/" llega como texto; asi funciona tambien con teclado espanol (Shift+7)
            bool estaba = app.escribiendo;
            if (!estaba && !app.lanzando && !app.emu.abierto() && !app.pc.abierta && !app.pcol.abierta && !app.pl.abierta && !app.info.abierta &&
                e.type == SDL_KEYDOWN) {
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
        app.red.recoger();
        app.ra.es = app.es;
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
        mueve = app.animar(dt > 0 ? dt : .016f) || mantiene;
        if (SDL_GetWindowFlags(app.ventana) & SDL_WINDOW_MINIMIZED) mueve = false;     // no gasta mientras juegas
        else app.dibujar();
        if (mueve) SDL_Delay(4);
    }

    if (app.emu.abierto()) app.salirEmulacion();
    app.bib.guardar();
    app.ra.parar();
    app.red.parar();
    app.d.liberar();
    SDL_DestroyRenderer(render);
    SDL_DestroyWindow(app.ventana);
    SDL_Quit();
    return 0;
}
