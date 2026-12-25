// Pantalla para reasignar los controles; se abre desde el launcher o desde la pausa.
#pragma once
#include <SDL.h>
#include <functional>
#include <string>
#include "controles.h"
#include "datos.h"
#include "dibujo.h"

class PantallaControles {
public:
    using Zona = std::function<void(float, float, float, float, std::function<void(int)>)>;

    Controles* ctl = nullptr;
    const Mandos* mandos = nullptr;
    bool abierta = false;

    static constexpr int N_CONSOLAS = (int)(sizeof(CONSOLAS) / sizeof(CONSOLAS[0]));
    static constexpr int N_PROPIAS = 4;      // las del launcher van primero: LCH, MED, REP, VIS
    static constexpr int N_MAPAS = N_PROPIAS + N_CONSOLAS;

    void abrir(const std::string& s, bool enJuego) {
        consola = 0;
        for (int i = 0; i < N_MAPAS; ++i) if (s == nombreMapa(i)) consola = i;
        fija = enJuego;
        fila = columna = captura = 0;
        nota = 0;
        abierta = true;
    }
    void cerrar() { abierta = false; captura = 0; }
    bool capturandoMando() const { return abierta && captura == 2; }

    void tecla(const SDL_KeyboardEvent& e) {
        if (e.repeat && captura) return;
        const SDL_Scancode s = e.keysym.scancode;
        if (captura) {
            if (s == SDL_SCANCODE_ESCAPE) captura = 0;
            else if (captura == 2) { if (s == SDL_SCANCODE_DELETE) borrar(); }
            else if (s == SDL_SCANCODE_DELETE) borrar();
            else if (!propio() && (s == SDL_SCANCODE_F3 || s == SDL_SCANCODE_F4 || s == SDL_SCANCODE_F5 || s == SDL_SCANCODE_F6 ||
                     s == SDL_SCANCODE_F7 || s == SDL_SCANCODE_F8 || s == SDL_SCANCODE_F12 || s == SDL_SCANCODE_TAB)) nota = 1;
            else if (propio() && s == SDL_SCANCODE_SLASH) nota = 1;        // buscar
            else if (s != SDL_SCANCODE_UNKNOWN) poner(false, s);
            return;
        }
        const SDL_Keycode k = e.keysym.sym;
        if (soloMando()) columna = 1;
        if (k == SDLK_ESCAPE || k == SDLK_F3) cerrar();
        else if (k == SDLK_UP) mover(3);
        else if (k == SDLK_DOWN) mover(4);
        else if (k == SDLK_LEFT) mover(1);
        else if (k == SDLK_RIGHT) mover(2);
        else if (k == SDLK_q || k == SDLK_PAGEUP) cambiarConsola(-1);
        else if (k == SDLK_e || k == SDLK_PAGEDOWN) cambiarConsola(1);
        else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) activar();
        else if (k == SDLK_DELETE && fila < total()) borrar();
    }

    void boton(int b) {
        if (captura == 2) {
            if (b != SDL_CONTROLLER_BUTTON_GUIDE) poner(true, b);
            return;
        }
        if (captura) { captura = 0; return; }        // un boton cancela la espera de una tecla
        if (b == SDL_CONTROLLER_BUTTON_A) activar();
        else if (b == SDL_CONTROLLER_BUTTON_B) cerrar();
        else if (b == SDL_CONTROLLER_BUTTON_X && fila < total()) borrar();
        else if (b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) cambiarConsola(-1);
        else if (b == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) cambiarConsola(1);
    }

    // Devuelve true si el movimiento se uso como nueva asignacion
    bool eje(int cual, int valor) {
        if (!capturandoMando()) return false;
        if (esperaReposo) {
            if (!mandos || enReposo()) esperaReposo = false;
            return false;
        }
        const bool gatillo = cual == SDL_CONTROLLER_AXIS_TRIGGERLEFT || cual == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        if (std::abs(valor) < (gatillo ? 16000 : 22000)) return false;
        poner(true, ejeMando(cual, valor > 0));
        return true;
    }

    void mover(int dir) {                            // 1 izquierda, 2 derecha, 3 arriba, 4 abajo
        if (captura) return;
        nota = 0;
        const int n = total(), mitad = (n + 1) / 2;
        if (soloMando()) {                           // una sola columna de botones
            if (dir <= 2) { if (fila >= n) fila = dir == 1 ? n : n + 1;
                            else if (dir == 1 && fila >= mitad) fila -= mitad;
                            else if (dir == 2 && fila + mitad < n) fila += mitad;
                            columna = 1; return; }
        }
        if (dir == 3) fila = (fila + n + 1) % (n + 2);
        else if (dir == 4) fila = (fila + 1) % (n + 2);
        else if (fila >= n) fila = dir == 1 ? n : n + 1;
        else if (dir == 1) {
            if (columna == 1) columna = 0;
            else if (fila >= mitad) { fila -= mitad; columna = 1; }
        } else {
            if (columna == 0) columna = 1;
            else if (fila < mitad && fila + mitad < n) { fila += mitad; columna = 0; }
        }
    }

    void dibujar(Dibujo& d, float W, float H, bool es, bool conMando, const Zona& zona) {
        auto centrado = [&](const std::string& s, float cx, float y, float tam, SDL_Color c, bool bold) {
            d.texto(s, cx - d.medir(s, tam, bold) / 2, y, tam, c, bold);
        };
        const SDL_Color blanco = {255, 255, 255, 255}, tenue = {255, 255, 255, 150}, oscuro = {17, 17, 17, 255};
        const bool ps = mandos && mandos->esPlayStation();
        const Mapa& m = ctl->de(sistema());
        const int n = total(), mitad = (n + 1) / 2;

        if (soloMando()) columna = 1;
        centrado(es ? "Controles" : "Controls", W / 2, 14, 26, blanco, true);
        if (fija) centrado(sistema(), W / 2, 70, 17, tenue, true);
        else {
            auto fila_ = [&](int desde, int hasta, float y) {
                float ancho = -6;
                for (int i = desde; i < hasta; ++i) ancho += d.medir(rotulo(i, es), 15, true) + 32;
                float x = (W - ancho) / 2;
                for (int i = desde; i < hasta; ++i) {
                    const std::string s = rotulo(i, es);
                    const float w = d.medir(s, 15, true) + 26;
                    const bool on = i == consola;
                    if (on) d.caja(x, y, w, 30, 15, blanco);
                    d.texto(s, x + 13, y + 4, 15, on ? oscuro : tenue, on);
                    zona(x, y, w, 30, [this, i](int) { consola = i; fila = columna = captura = nota = 0; });
                    x += w + 6;
                }
            };
            fila_(0, N_PROPIAS, 52);
            fila_(N_PROPIAS, N_MAPAS, 88);
        }

        const bool uno = soloMando();
        for (int col = 0; col < 2; ++col) {
            const float x = W / 2 + (col ? 20 : -590);
            if (!uno) d.texto(es ? "Teclado" : "Keyboard", x + 190, 128, 13, tenue, true);
            d.texto(es ? "Mando" : "Controller", x + 380, 128, 13, tenue, true);
        }
        for (int i = 0; i < n; ++i) {
            const float x = W / 2 + (i < mitad ? -590 : 20), y = 150 + (i % mitad) * 39.f;
            d.corrido(es ? m.acciones[i].es : m.acciones[i].en, x + 8, y + 7, uno ? 360.f : 178.f, 15, blanco, false, i == fila);
            for (int c = uno ? 1 : 0; c < 2; ++c) {
                const float bx = x + (c ? 380 : 190), bw = c ? 190.f : 180.f;
                const bool aqui = i == fila && c == columna;
                const bool esperando = aqui && captura == c + 1;
                d.caja(bx, y, bw, 34, 10, {255, 255, 255, (Uint8)(esperando ? 255 : aqui ? 64 : 26)});
                if (aqui && !esperando) d.borde(bx, y, bw, 34, 10, 2, blanco);
                std::string s = esperando ? (c ? (es ? u8"Pulsa un botón..." : "Press a button...")
                                               : (es ? u8"Pulsa una tecla..." : "Press a key..."))
                                          : c ? nombreMando(m.enlaces[i], es, ps) : nombreTeclas(m.enlaces[i], es);
                float tam = 14;
                while (tam > 10 && d.medir(s, tam, false) > bw - 16) tam -= 1;
                centrado(s, bx + bw / 2, y + 9 + (14 - tam) / 2, tam, esperando ? oscuro : blanco, false);
                zona(bx, y, bw, 34, [this, i, c](int) { fila = i; columna = c; activar(); });
            }
        }

        const float yn = 150 + mitad * 39.f + 10;
        std::string ayuda;
        if (nota == 2) ayuda = (es ? u8"Guardado. Ojo, también se usa para: " : "Saved. Note, it is also used for: ") + nombreAccion(es);
        else if (nota) ayuda = es ? "Esa tecla la usa el launcher. Elige otra." : "The launcher uses that key. Pick another.";
        else if (captura) ayuda = es ? "Esc: cancelar  ·  Supr: dejar sin asignar" : "Esc: cancel  ·  Del: leave unassigned";
        else if (conMando) {
            ayuda = std::string(ps ? (es ? "Cruz" : "Cross") : "A") + (es ? ": cambiar  ·  " : ": change  ·  ") +
                    (ps ? (es ? u8"Círculo" : "Circle") : "B") + (es ? ": volver  ·  " : ": back  ·  ") +
                    (ps ? (es ? "Cuadrado" : "Square") : "X") + (es ? ": borrar" : ": clear");
            if (!fija) ayuda += std::string("  ·  ") + (ps ? "L1 R1" : "LB RB") + (es ? u8": sección" : ": section");
        } else {
            ayuda = es ? u8"Clic o Enter: cambiar  ·  Supr: borrar  ·  Esc: volver" : "Click or Enter: change  ·  Del: clear  ·  Esc: back";
            if (!fija) ayuda += es ? u8"  ·  Q E: sección" : "  ·  Q E: section";
        }
        centrado(ayuda, W / 2, yn, 14, blanco, false);
        std::string extra = es ? "Fijas: Esc pausa, F5 guardar estado, F8 cargar estado."
                               : "Fixed: Esc pause, F5 save state, F8 load state.";
        if (sistema() == "DS") extra += es ? u8" Táctil: mouse, o stick derecho y R2. Tab cambia las pantallas."
                                           : " Touch: mouse, or right stick and R2. Tab switches screens.";
        if (sistema() == "LCH") extra = es ? u8"En menús y ventanas quedan fijos: flechas, Enter y Esc (cruceta, A y B). Buscar: /"
                                           : "In menus and windows these are fixed: arrows, Enter and Esc (d-pad, A and B). Search: /";
        if (sistema() == "MED") extra = es ? u8"Valen en Videos y Música. La música suena en tu reproductor, con sus propios controles."
                                           : "Used in Videos and Music. Music plays in your own player, with its own controls.";
        if (sistema() == "REP") extra = es ? u8"En la pantalla de música. Las flechas (cruceta) cambian de canción y volumen; Esc (B) sale."
                                           : "In the music screen. Arrows (d-pad) change song and volume; Esc (B) leaves.";
        if (sistema() == "VIS") extra = es ? u8"Mando mientras el video está en el reproductor (el stick izquierdo hace de cruceta)."
                                           : "Controller while the video is in the player (the left stick acts as the d-pad).";
        centrado(extra, W / 2, yn + 22, 12, tenue, false);

        const char* botones[] = {es ? "Restaurar predeterminados" : "Restore defaults", es ? "Volver" : "Back"};
        const float anchos[] = {280, 160};
        float x = W / 2 - (280 + 160 + 16) / 2.f;
        const float y = std::min(yn + 46, H - 48);
        for (int i = 0; i < 2; ++i) {
            const bool aqui = fila == n + i;
            d.caja(x, y, anchos[i], 40, 20, {255, 255, 255, (Uint8)(aqui ? 70 : 34)});
            if (aqui) d.borde(x, y, anchos[i], 40, 20, 2, blanco);
            centrado(botones[i], x + anchos[i] / 2, y + 10, 15, blanco, true);
            zona(x, y, anchos[i], 40, [this, i](int) { fila = total() + i; captura = 0; activar(); });
            x += anchos[i] + 16;
        }
    }

private:
    int consola = 0, fila = 0, columna = 0, captura = 0, nota = 0;   // captura: 1 tecla, 2 mando; nota: 1 no vale, 2 compartida
    int otraSeccion = 0, otraFila = 0;                                // con que accion se comparte
    bool fija = false, esperaReposo = false;

    static std::string nombreMapa(int i) {
        return i == 0 ? "LCH" : i == 1 ? "MED" : i == 2 ? "REP" : i == 3 ? "VIS" : CONSOLAS[i - N_PROPIAS].sistema;
    }
    static std::string rotulo(int i, bool es) {
        if (i == 0) return "Launcher";
        if (i == 1) return es ? u8"Videos y música" : "Videos and music";
        if (i == 2) return es ? u8"Música sonando" : "Now playing";
        if (i == 3) return es ? "Al ver un video" : "While watching";
        return nombreMapa(i);
    }
    std::string sistema() const { return nombreMapa(consola); }
    bool propio() const { return consola < N_PROPIAS; }
    bool soloMando() const { return sistema() == "VIS"; }
    int total() const { return (int)ctl->de(sistema()).acciones.size(); }
    void cambiarConsola(int d) {
        if (fija) return;
        consola = (consola + d + N_MAPAS) % N_MAPAS;
        fila = columna = nota = 0;
    }
    bool enReposo() const {
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; ++a)
            if (std::abs(mandos->eje((SDL_GameControllerAxis)a)) > 12000) return false;
        return true;
    }
    std::string nombreAccion(bool es) const {
        const Accion& a = ctl->de(nombreMapa(otraSeccion)).acciones[otraFila];
        return std::string(es ? a.es : a.en) + " (" + rotulo(otraSeccion, es) + ")";
    }
    // Las secciones Launcher, Videos y musica y Musica sonando valen a la vez: se avisa si una pisa a otra
    void poner(bool mando, int codigo) {
        ctl->asignar(sistema(), fila, mando, codigo);
        captura = nota = 0;
        for (int i = 0; i < 3 && consola < 3; ++i) {
            if (i == consola || (mando && (i == 2 || consola == 2))) continue;      // con el mando, la musica solo en su pantalla
            const std::string cual = nombreMapa(i);
            for (int k = 0; k < (int)ctl->de(cual).acciones.size(); ++k) {
                if ((i == 2 && k > R_SIGUIENTE) || (consola == 2 && fila > R_SIGUIENTE)) continue;
                if (mando ? !ctl->mando(cual, k, codigo) : !ctl->tecla(cual, k, codigo)) continue;
                nota = 2;
                otraSeccion = i;
                otraFila = k;
                return;
            }
        }
    }
    void borrar() { ctl->borrar(sistema(), fila, captura ? captura == 2 : columna == 1); captura = nota = 0; }
    void activar() {
        nota = 0;
        if (fila == total()) ctl->restaurar(sistema());
        else if (fila == total() + 1) cerrar();
        else {
            captura = columna + 1;
            esperaReposo = captura == 2 && mandos && !enReposo();   // que no se capture un stick ya inclinado
        }
    }

public:
    static std::string nombreTecla(int s, bool es) {
        switch (s) {
            case SDL_SCANCODE_UP: return u8"↑";
            case SDL_SCANCODE_DOWN: return u8"↓";
            case SDL_SCANCODE_LEFT: return u8"←";
            case SDL_SCANCODE_RIGHT: return u8"→";
            case SDL_SCANCODE_RETURN: return "Enter";
            case SDL_SCANCODE_KP_ENTER: return es ? u8"Enter núm." : "Num Enter";
            case SDL_SCANCODE_SPACE: return es ? "Espacio" : "Space";
            case SDL_SCANCODE_BACKSPACE: return es ? "Retroceso" : "Backspace";
            case SDL_SCANCODE_DELETE: return es ? "Supr" : "Del";
            case SDL_SCANCODE_LSHIFT: return es ? "Shift izq." : "L-Shift";
            case SDL_SCANCODE_RSHIFT: return es ? "Shift der." : "R-Shift";
            case SDL_SCANCODE_LCTRL: return es ? "Ctrl izq." : "L-Ctrl";
            case SDL_SCANCODE_RCTRL: return es ? "Ctrl der." : "R-Ctrl";
            default: break;
        }
        std::string n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)s));   // segun la distribucion del teclado
        if (n.empty()) n = SDL_GetScancodeName((SDL_Scancode)s);
        return n.empty() ? "?" : n;
    }
    static std::string nombreBoton(int c, bool es, bool ps) {
        static const char* const FLECHA[] = {u8"↑", u8"↓", u8"←", u8"→"};
        if (c >= SDL_CONTROLLER_BUTTON_DPAD_UP && c <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT)
            return std::string(es ? "Cruceta " : "D-pad ") + FLECHA[c - SDL_CONTROLLER_BUTTON_DPAD_UP];
        if (c >= 100) {
            const int a = (c - 100) / 2;
            const bool mas = (c - 100) % 2;
            if (a == SDL_CONTROLLER_AXIS_TRIGGERLEFT) return ps ? "L2" : "LT";
            if (a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return ps ? "R2" : "RT";
            const bool izq = a == SDL_CONTROLLER_AXIS_LEFTX || a == SDL_CONTROLLER_AXIS_LEFTY;
            const bool vertical = a == SDL_CONTROLLER_AXIS_LEFTY || a == SDL_CONTROLLER_AXIS_RIGHTY;
            return std::string(es ? (izq ? "Stick izq. " : "Stick der. ") : (izq ? "L-stick " : "R-stick ")) +
                   FLECHA[vertical ? (mas ? 1 : 0) : (mas ? 3 : 2)];
        }
        switch (c) {
            case SDL_CONTROLLER_BUTTON_A: return ps ? (es ? "Cruz" : "Cross") : "A";
            case SDL_CONTROLLER_BUTTON_B: return ps ? (es ? u8"Círculo" : "Circle") : "B";
            case SDL_CONTROLLER_BUTTON_X: return ps ? (es ? "Cuadrado" : "Square") : "X";
            case SDL_CONTROLLER_BUTTON_Y: return ps ? (es ? u8"Triángulo" : "Triangle") : "Y";
            case SDL_CONTROLLER_BUTTON_BACK: return ps ? "Share" : "Back";
            case SDL_CONTROLLER_BUTTON_START: return ps ? "Options" : "Start";
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return ps ? "L1" : "LB";
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return ps ? "R1" : "RB";
            case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "L3";
            case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "R3";
            default: return std::string(es ? u8"Botón " : "Button ") + std::to_string(c);
        }
    }
    static std::string nombreTeclas(const Enlace& e, bool es) {
        std::string s;
        for (int t : e.t) if (t) s += (s.empty() ? "" : " / ") + nombreTecla(t, es);
        return s.empty() ? "-" : s;
    }
    static std::string nombreMando(const Enlace& e, bool es, bool ps) {
        std::string s;
        for (int c : e.m) if (c >= 0) s += (s.empty() ? "" : " / ") + nombreBoton(c, es, ps);
        return s.empty() ? "-" : s;
    }
};
