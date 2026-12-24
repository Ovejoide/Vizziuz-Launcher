// Cuenta de RetroAchievements (entrar y salir) y lista de logros del juego abierto.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "dibujo.h"
#include "logros.h"

class PantallaLogros {
public:
    using Zona = std::function<void(float, float, float, float, std::function<void(int)>)>;
    static constexpr int FILAS = 7;

    Logros* logros = nullptr;
    bool abierta = false, enLista = false;

    void abrirCuenta() {
        cerrar();
        abierta = true;
        enLista = false;
        nombre = logros->usuario();
        campo = 0;
        opcion = 1;
        SDL_StartTextInput();
    }
    void abrirLista() {
        cerrar();
        datos = logros->lista();
        abierta = enLista = true;
        desde = 0;
    }
    void cerrar() {
        if (abierta && !enLista) SDL_StopTextInput();
        std::fill(clave.begin(), clave.end(), '\0');     // que la contrasena no quede en memoria
        clave.clear();
        abierta = false;
    }

    void mover(int paso) {                       // en la lista desplaza; en la cuenta cambia de campo
        if (enLista) desde = std::clamp(desde + paso, 0, std::max(0, (int)datos.size() - FILAS));
        else if (!logros->conectado()) campo = 1 - campo;
        else opcion = 1 - opcion;
    }

    void lado() {                                // izquierda/derecha: cambiar de boton con la sesion abierta
        if (!enLista && logros->conectado()) opcion = 1 - opcion;
    }

    void aceptar() {
        if (!enLista && logros->conectado() && opcion == 0) { logros->salir(); campo = 0; opcion = 1; return; }
        if (enLista || logros->conectado()) { cerrar(); return; }
        if (campo == 0 && clave.empty()) { campo = 1; return; }
        logros->entrar(nombre, clave);
    }

    void texto(const char* t) {
        if (enLista || logros->conectado() || logros->entrando()) return;
        std::string& c = campo ? clave : nombre;
        if (c.size() < 64) c += t;
    }

    void tecla(const SDL_Keysym& k) {
        if (k.sym == SDLK_ESCAPE) cerrar();
        else if (k.sym == SDLK_UP) mover(-1);
        else if (k.sym == SDLK_DOWN || k.sym == SDLK_TAB) mover(1);
        else if (k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) aceptar();
        else if (k.sym == SDLK_LEFT || k.sym == SDLK_RIGHT) lado();
        else if (enLista || logros->conectado()) return;
        else if (k.sym == SDLK_BACKSPACE) {
            std::string& c = campo ? clave : nombre;
            while (!c.empty()) {
                const unsigned char u = c.back();
                c.pop_back();
                if ((u & 0xC0) != 0x80) break;
            }
        } else if (k.sym == SDLK_v && (k.mod & KMOD_CTRL)) {       // pegar (gestores de contrasenas)
            if (char* p = SDL_GetClipboardText()) {
                std::string s = p;
                SDL_free(p);
                s.erase(std::remove_if(s.begin(), s.end(), [](char x) { return x == '\r' || x == '\n'; }), s.end());
                texto(s.c_str());
            }
        }
    }

    void dibujar(Dibujo& d, float W, float H, bool es, const Zona& zona) {
        if (enLista) dibujarLista(d, W, H, es, zona);
        else dibujarCuenta(d, W, H, es, zona);
    }

private:
    std::string nombre, clave;
    int campo = 0, desde = 0, opcion = 1;
    std::vector<Logro> datos;

    const SDL_Color blanco = {255, 255, 255, 255}, gris = {255, 255, 255, 150};

    static void centrado(Dibujo& d, const std::string& s, float cx, float y, float tam, SDL_Color c, bool bold = false) {
        d.texto(s, cx - d.medir(s, tam, bold) / 2, y, tam, c, bold);
    }
    static std::string cortar(Dibujo& d, std::string s, float ancho, float tam, bool bold = false) {
        if (d.medir(s, tam, bold) <= ancho) return s;
        while (!s.empty() && d.medir(s + u8"…", tam, bold) > ancho) {
            while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + u8"…";
    }
    void boton(Dibujo& d, const Zona& zona, float x, float y, float w, const std::string& t, bool lleno,
               std::function<void(int)> f) {
        d.caja(x, y, w, 42, 21, {255, 255, 255, (Uint8)(lleno ? 80 : 34)});
        centrado(d, t, x + w / 2, y + 10, 16, blanco, true);
        zona(x, y, w, 42, f);
    }

    void dibujarCuenta(Dibujo& d, float W, float H, bool es, const Zona& zona) {
        const float w = 520, x = (W - w) / 2;
        float y = H / 2 - 230;
        centrado(d, "RetroAchievements", W / 2, y, 30, blanco, true);
        y += 58;
        if (logros->conectado()) {
            centrado(d, (es ? "Conectado como " : "Signed in as ") + logros->usuario(), W / 2, y, 18, blanco, true);
            centrado(d, std::to_string(logros->puntos()) + (es ? " puntos softcore" : " softcore points"), W / 2, y + 30, 14, gris);
            centrado(d, es ? u8"Los logros se activan solos al abrir un juego compatible"
                           : "Achievements activate when you open a supported game", W / 2, y + 68, 14, gris);
            boton(d, zona, x + 40, y + 110, 210, es ? u8"Cerrar sesión" : "Sign out", opcion == 0, [this](int) { logros->salir(); });
            boton(d, zona, x + 270, y + 110, 210, es ? "Volver" : "Back", opcion == 1, [this](int) { cerrar(); });
            y += 190;
        } else {
            const char* rotulos[] = {es ? "Usuario" : "Username", es ? u8"Contraseña" : "Password"};
            for (int i = 0; i < 2; ++i) {
                d.texto(rotulos[i], x + 40, y, 13, gris);
                d.caja(x + 40, y + 20, 440, 42, 10, {255, 255, 255, (Uint8)(campo == i ? 50 : 24)});
                if (campo == i) d.borde(x + 40, y + 20, 440, 42, 10, 1.5f, blanco);
                std::string v = i ? std::string() : nombre;
                if (i) for (unsigned char c : clave) if ((c & 0xC0) != 0x80) v += u8"•";
                while (!v.empty() && d.medir(v, 16, false) > 400) {       // muestra el final
                    size_t p = 0; siguienteCodigo(v, p); v.erase(0, p);
                }
                d.texto(v, x + 56, y + 31, 16, blanco);
                if (campo == i) d.caja(x + 58 + d.medir(v, 16, false), y + 31, 1.5f, 20, 1, blanco);
                zona(x + 40, y + 20, 440, 42, [this, i](int) { campo = i; });
                y += 76;
            }
            boton(d, zona, x + 40, y + 6, 210, logros->entrando() ? (es ? u8"Entrando…" : u8"Signing in…") : (es ? "Entrar" : "Sign in"),
                  true, [this](int) { campo = 1; aceptar(); });
            boton(d, zona, x + 270, y + 6, 210, es ? "Volver" : "Back", false, [this](int) { cerrar(); });
            y += 62;
            if (!logros->error().empty())
                centrado(d, cortar(d, logros->error(), 700, 14), W / 2, y, 14, {255, 184, 76, 255});
            y += 30;
            centrado(d, es ? u8"La contraseña no se guarda: solo una ficha de acceso en datos\\logros.txt"
                           : "Your password is not stored, only an access token in datos\\logros.txt", W / 2, y, 13, gris);
            centrado(d, es ? u8"La cuenta es gratis en retroachievements.org"
                           : "Accounts are free at retroachievements.org", W / 2, y + 22, 13, gris);
            y += 44;
        }
        centrado(d, es ? u8"Modo softcore. Al abrir un juego puede salir el aviso «Unknown Emulator»."
                       : "Softcore mode. An \"Unknown Emulator\" notice may show when a game starts.", W / 2, y + 6, 13, gris);
    }

    void dibujarLista(Dibujo& d, float W, float H, bool es, const Zona& zona) {
        const float w = std::min(860.f, W - 60), x = (W - w) / 2, alto = 62;
        const float y0 = H / 2 - (FILAS * alto) / 2 + 14;
        int hechos, total, ph, pt;
        logros->resumen(hechos, total, ph, pt);
        centrado(d, cortar(d, logros->titulo(), w, 26, true), W / 2, y0 - 82, 26, blanco, true);
        centrado(d, std::to_string(hechos) + (es ? " de " : " of ") + std::to_string(total) + (es ? " logros  ·  " : " achievements  ·  ") +
                        std::to_string(ph) + "/" + std::to_string(pt) + (es ? " puntos" : " points"), W / 2, y0 - 46, 14, gris);
        for (int f = 0; f < FILAS && desde + f < (int)datos.size(); ++f) {
            const Logro& l = datos[desde + f];
            const float y = y0 + f * alto;
            d.caja(x, y, w, alto - 6, 12, {255, 255, 255, (Uint8)(l.hecho ? 52 : 20)});
            d.caja(x + 18, y + 22, 12, 12, 6, l.hecho ? SDL_Color{82, 214, 134, 255} : SDL_Color{255, 255, 255, 60});
            std::string dcha = std::to_string(l.puntos) + " pts";
            if (!l.compatible) dcha = es ? "No compatible" : "Unsupported";
            else if (!l.hecho && !l.progreso.empty()) dcha = l.progreso + "  ·  " + dcha;
            d.texto(dcha, x + w - 18 - d.medir(dcha, 13, false), y + 9, 13, gris);
            d.texto(cortar(d, l.titulo, w - 250, 16, true), x + 44, y + 7, 16, l.hecho ? blanco : SDL_Color{255, 255, 255, 190}, true);
            d.texto(cortar(d, l.descripcion, w - 66, 13), x + 44, y + 31, 13, gris);
        }
        const std::string pie = (datos.size() > FILAS ? std::to_string(desde + 1) + "-" +
                                 std::to_string(std::min((int)datos.size(), desde + FILAS)) + (es ? " de " : " of ") +
                                 std::to_string(datos.size()) + (es ? u8"  ·  ↑↓ o rueda para ver más  ·  " : u8"  ·  ↑↓ or wheel to scroll  ·  ") : "") +
                                (es ? "Esc: volver" : "Esc: back");
        centrado(d, pie, W / 2, y0 + FILAS * alto + 4, 13, gris);
        zona(0, y0 + FILAS * alto - 4, W, 40, [this](int) { cerrar(); });
    }
};
