// Controles de teclado y mando por consola. Solo se guardan los que se cambian (datos/controles.txt).
#pragma once
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "libretro.h"
#include "mando.h"

// Codigos de mando: 0..99 es un boton; desde 100 es una direccion de stick o un gatillo
constexpr int SIN_TECLA = 0, SIN_BOTON = -1;
constexpr int ejeMando(int eje, bool positivo) { return 100 + eje * 2 + (positivo ? 1 : 0); }

struct Enlace {
    int t[2] = {SIN_TECLA, SIN_TECLA};     // hasta dos teclas (SDL_Scancode)
    int m[2] = {SIN_BOTON, SIN_BOTON};     // hasta dos botones o direcciones del mando
    bool operator==(const Enlace& o) const { return t[0] == o.t[0] && t[1] == o.t[1] && m[0] == o.m[0] && m[1] == o.m[1]; }
};

struct Accion {
    const char *clave, *es, *en;
    int id;          // boton del RetroPad, o eje (0 = X, 1 = Y) si es de un stick
    int stick;       // -1: boton; 0: stick izquierdo; 1: stick derecho
    int signo;
    Enlace inicial;
};

inline std::vector<Accion> crearAcciones(const std::string& s) {
    const int LX = SDL_CONTROLLER_AXIS_LEFTX, LY = SDL_CONTROLLER_AXIS_LEFTY;
    const int RX = SDL_CONTROLLER_AXIS_RIGHTX, RY = SDL_CONTROLLER_AXIS_RIGHTY;
    const int LT = SDL_CONTROLLER_AXIS_TRIGGERLEFT, RT = SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    std::vector<Accion> v;
    auto boton = [&](const char* clave, const char* es, const char* en, int id, int t1, int m1, int t2 = SIN_TECLA, int m2 = SIN_BOTON) {
        v.push_back({clave, es, en, id, -1, 0, {{t1, t2}, {m1, m2}}});
    };
    auto palanca = [&](const char* clave, const char* es, const char* en, int stick, int eje, int signo, int t, int m) {
        v.push_back({clave, es, en, eje, stick, signo, {{t, SIN_TECLA}, {m, SIN_BOTON}}});
    };
    const bool n64 = s == "N64", ps1 = s == "PS1";

    if (n64) {
        palanca("stick_arriba", u8"Stick ↑", u8"Stick ↑", 0, 1, -1, SDL_SCANCODE_UP, ejeMando(LY, false));
        palanca("stick_abajo", u8"Stick ↓", u8"Stick ↓", 0, 1, 1, SDL_SCANCODE_DOWN, ejeMando(LY, true));
        palanca("stick_izq", u8"Stick ←", u8"Stick ←", 0, 0, -1, SDL_SCANCODE_LEFT, ejeMando(LX, false));
        palanca("stick_der", u8"Stick →", u8"Stick →", 0, 0, 1, SDL_SCANCODE_RIGHT, ejeMando(LX, true));
        boton("a", "A", "A", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_A);
        boton("b", "B", "B", RETRO_DEVICE_ID_JOYPAD_Y, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_X, SDL_SCANCODE_A);
        boton("z", "Z", "Z", RETRO_DEVICE_ID_JOYPAD_L2, SDL_SCANCODE_E, ejeMando(LT, true), SIN_TECLA, ejeMando(RT, true));
        boton("l", "L", "L", RETRO_DEVICE_ID_JOYPAD_L, SDL_SCANCODE_Q, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        boton("r", "R", "R", RETRO_DEVICE_ID_JOYPAD_R, SDL_SCANCODE_W, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        boton("start", "Start", "Start", RETRO_DEVICE_ID_JOYPAD_START, SDL_SCANCODE_RETURN, SDL_CONTROLLER_BUTTON_START, SDL_SCANCODE_KP_ENTER);
        palanca("c_arriba", u8"C ↑", u8"C ↑", 1, 1, -1, SDL_SCANCODE_I, ejeMando(RY, false));
        palanca("c_abajo", u8"C ↓", u8"C ↓", 1, 1, 1, SDL_SCANCODE_K, ejeMando(RY, true));
        palanca("c_izq", u8"C ←", u8"C ←", 1, 0, -1, SDL_SCANCODE_J, ejeMando(RX, false));
        palanca("c_der", u8"C →", u8"C →", 1, 0, 1, SDL_SCANCODE_L, ejeMando(RX, true));
        boton("arriba", u8"Cruceta ↑", u8"D-pad ↑", RETRO_DEVICE_ID_JOYPAD_UP, SDL_SCANCODE_T, SDL_CONTROLLER_BUTTON_DPAD_UP);
        boton("abajo", u8"Cruceta ↓", u8"D-pad ↓", RETRO_DEVICE_ID_JOYPAD_DOWN, SDL_SCANCODE_G, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        boton("izq", u8"Cruceta ←", u8"D-pad ←", RETRO_DEVICE_ID_JOYPAD_LEFT, SDL_SCANCODE_F, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        boton("der", u8"Cruceta →", u8"D-pad →", RETRO_DEVICE_ID_JOYPAD_RIGHT, SDL_SCANCODE_H, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        return v;
    }
    if (s == "DC") {      // stick y cruceta por separado; L y R son gatillos
        palanca("stick_arriba", u8"Stick ↑", u8"Stick ↑", 0, 1, -1, SDL_SCANCODE_UP, ejeMando(LY, false));
        palanca("stick_abajo", u8"Stick ↓", u8"Stick ↓", 0, 1, 1, SDL_SCANCODE_DOWN, ejeMando(LY, true));
        palanca("stick_izq", u8"Stick ←", u8"Stick ←", 0, 0, -1, SDL_SCANCODE_LEFT, ejeMando(LX, false));
        palanca("stick_der", u8"Stick →", u8"Stick →", 0, 0, 1, SDL_SCANCODE_RIGHT, ejeMando(LX, true));
        boton("a", "A", "A", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_A);
        boton("b", "B", "B", RETRO_DEVICE_ID_JOYPAD_A, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_B);
        boton("x", "X", "X", RETRO_DEVICE_ID_JOYPAD_Y, SDL_SCANCODE_A, SDL_CONTROLLER_BUTTON_X);
        boton("y", "Y", "Y", RETRO_DEVICE_ID_JOYPAD_X, SDL_SCANCODE_S, SDL_CONTROLLER_BUTTON_Y);
        boton("l", "Gatillo L", "L trigger", RETRO_DEVICE_ID_JOYPAD_L2, SDL_SCANCODE_Q, ejeMando(LT, true), SIN_TECLA, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        boton("r", "Gatillo R", "R trigger", RETRO_DEVICE_ID_JOYPAD_R2, SDL_SCANCODE_W, ejeMando(RT, true), SIN_TECLA, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        boton("start", "Start", "Start", RETRO_DEVICE_ID_JOYPAD_START, SDL_SCANCODE_RETURN, SDL_CONTROLLER_BUTTON_START, SDL_SCANCODE_KP_ENTER);
        boton("arriba", u8"Cruceta ↑", u8"D-pad ↑", RETRO_DEVICE_ID_JOYPAD_UP, SDL_SCANCODE_T, SDL_CONTROLLER_BUTTON_DPAD_UP);
        boton("abajo", u8"Cruceta ↓", u8"D-pad ↓", RETRO_DEVICE_ID_JOYPAD_DOWN, SDL_SCANCODE_G, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        boton("izq", u8"Cruceta ←", u8"D-pad ←", RETRO_DEVICE_ID_JOYPAD_LEFT, SDL_SCANCODE_F, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        boton("der", u8"Cruceta →", u8"D-pad →", RETRO_DEVICE_ID_JOYPAD_RIGHT, SDL_SCANCODE_H, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        return v;
    }

    boton("arriba", "Arriba", "Up", RETRO_DEVICE_ID_JOYPAD_UP, SDL_SCANCODE_UP, SDL_CONTROLLER_BUTTON_DPAD_UP, SIN_TECLA, ejeMando(LY, false));
    boton("abajo", "Abajo", "Down", RETRO_DEVICE_ID_JOYPAD_DOWN, SDL_SCANCODE_DOWN, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SIN_TECLA, ejeMando(LY, true));
    boton("izq", "Izquierda", "Left", RETRO_DEVICE_ID_JOYPAD_LEFT, SDL_SCANCODE_LEFT, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SIN_TECLA, ejeMando(LX, false));
    boton("der", "Derecha", "Right", RETRO_DEVICE_ID_JOYPAD_RIGHT, SDL_SCANCODE_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SIN_TECLA, ejeMando(LX, true));
    auto comunes = [&](bool select, const char* es, const char* en) {      // Start y, si hay, Select
        boton("start", "Start", "Start", RETRO_DEVICE_ID_JOYPAD_START, SDL_SCANCODE_RETURN, SDL_CONTROLLER_BUTTON_START, SDL_SCANCODE_KP_ENTER);
        if (select) boton("select", es, en, RETRO_DEVICE_ID_JOYPAD_SELECT, SDL_SCANCODE_RSHIFT, SDL_CONTROLLER_BUTTON_BACK, SDL_SCANCODE_BACKSPACE);
    };
    if (s == "MD") {      // Genesis Plus GX reparte los seis botones asi
        boton("a", "A", "A", RETRO_DEVICE_ID_JOYPAD_Y, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_X);
        boton("b", "B", "B", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_A);
        boton("c", "C", "C", RETRO_DEVICE_ID_JOYPAD_A, SDL_SCANCODE_C, SDL_CONTROLLER_BUTTON_B);
        boton("x", "X", "X", RETRO_DEVICE_ID_JOYPAD_L, SDL_SCANCODE_A, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        boton("y", "Y", "Y", RETRO_DEVICE_ID_JOYPAD_X, SDL_SCANCODE_S, SDL_CONTROLLER_BUTTON_Y);
        boton("z", "Z", "Z", RETRO_DEVICE_ID_JOYPAD_R, SDL_SCANCODE_D, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        comunes(true, "Mode", "Mode");
        return v;
    }
    if (s == "SMS" || s == "GG") {
        boton("b", u8"Botón 1", "Button 1", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_A);
        boton("a", u8"Botón 2", "Button 2", RETRO_DEVICE_ID_JOYPAD_A, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_B);
        comunes(false, "", "");
        return v;
    }
    if (s == "PCE") {
        boton("b", u8"Botón II", "Button II", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_A);
        boton("a", u8"Botón I", "Button I", RETRO_DEVICE_ID_JOYPAD_A, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_B);
        comunes(true, "Select", "Select");
        return v;
    }
    if (s == "Arcade" || s == "MAME") {   // FinalBurn Neo y MAME 2003-Plus usan el mismo orden; moneda tambien con la tecla 5
        boton("b1", u8"Botón 1", "Button 1", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_A);
        boton("b2", u8"Botón 2", "Button 2", RETRO_DEVICE_ID_JOYPAD_A, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_B);
        boton("b3", u8"Botón 3", "Button 3", RETRO_DEVICE_ID_JOYPAD_Y, SDL_SCANCODE_A, SDL_CONTROLLER_BUTTON_X);
        boton("b4", u8"Botón 4", "Button 4", RETRO_DEVICE_ID_JOYPAD_X, SDL_SCANCODE_S, SDL_CONTROLLER_BUTTON_Y);
        boton("b5", u8"Botón 5", "Button 5", RETRO_DEVICE_ID_JOYPAD_L, SDL_SCANCODE_Q, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        boton("b6", u8"Botón 6", "Button 6", RETRO_DEVICE_ID_JOYPAD_R, SDL_SCANCODE_W, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        boton("start", "Start", "Start", RETRO_DEVICE_ID_JOYPAD_START, SDL_SCANCODE_RETURN, SDL_CONTROLLER_BUTTON_START, SDL_SCANCODE_KP_ENTER);
        boton("select", "Moneda", "Coin", RETRO_DEVICE_ID_JOYPAD_SELECT, SDL_SCANCODE_5, SDL_CONTROLLER_BUTTON_BACK, SDL_SCANCODE_RSHIFT);
        return v;
    }

    // Los botones van por posicion: en PlayStation, Cruz es el B de Nintendo y Circulo el A
    boton("b", ps1 ? "Cruz" : "B", ps1 ? "Cross" : "B", RETRO_DEVICE_ID_JOYPAD_B, SDL_SCANCODE_Z, SDL_CONTROLLER_BUTTON_A);
    boton("a", ps1 ? u8"Círculo" : "A", ps1 ? "Circle" : "A", RETRO_DEVICE_ID_JOYPAD_A, SDL_SCANCODE_X, SDL_CONTROLLER_BUTTON_B);
    if (s == "SNES" || s == "DS" || ps1) {
        boton("y", ps1 ? "Cuadrado" : "Y", ps1 ? "Square" : "Y", RETRO_DEVICE_ID_JOYPAD_Y, SDL_SCANCODE_A, SDL_CONTROLLER_BUTTON_X);
        boton("x", ps1 ? u8"Triángulo" : "X", ps1 ? "Triangle" : "X", RETRO_DEVICE_ID_JOYPAD_X, SDL_SCANCODE_S, SDL_CONTROLLER_BUTTON_Y);
    } else if (s == "NES" || s == "GB" || s == "GBC" || s == "GBA") {
        boton("turbo_b", "Turbo B", "Turbo B", RETRO_DEVICE_ID_JOYPAD_Y, SDL_SCANCODE_A, SDL_CONTROLLER_BUTTON_X);
        boton("turbo_a", "Turbo A", "Turbo A", RETRO_DEVICE_ID_JOYPAD_X, SDL_SCANCODE_S, SDL_CONTROLLER_BUTTON_Y);
    }
    if (s == "SNES" || s == "DS" || s == "GBA" || ps1) {
        boton("l", ps1 ? "L1" : "L", ps1 ? "L1" : "L", RETRO_DEVICE_ID_JOYPAD_L, SDL_SCANCODE_Q, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        boton("r", ps1 ? "R1" : "R", ps1 ? "R1" : "R", RETRO_DEVICE_ID_JOYPAD_R, SDL_SCANCODE_W, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    }
    if (ps1) {
        boton("l2", "L2", "L2", RETRO_DEVICE_ID_JOYPAD_L2, SDL_SCANCODE_E, ejeMando(LT, true));
        boton("r2", "R2", "R2", RETRO_DEVICE_ID_JOYPAD_R2, SDL_SCANCODE_R, ejeMando(RT, true));
        boton("l3", "L3", "L3", RETRO_DEVICE_ID_JOYPAD_L3, SIN_TECLA, SDL_CONTROLLER_BUTTON_LEFTSTICK);
        boton("r3", "R3", "R3", RETRO_DEVICE_ID_JOYPAD_R3, SIN_TECLA, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    }
    boton("start", "Start", "Start", RETRO_DEVICE_ID_JOYPAD_START, SDL_SCANCODE_RETURN, SDL_CONTROLLER_BUTTON_START, SDL_SCANCODE_KP_ENTER);
    boton("select", "Select", "Select", RETRO_DEVICE_ID_JOYPAD_SELECT, SDL_SCANCODE_RSHIFT, SDL_CONTROLLER_BUTTON_BACK, SDL_SCANCODE_BACKSPACE);
    if (s == "DS")   // en DeSmuME L3 es el microfono
        boton("microfono", u8"Micrófono", "Microphone", RETRO_DEVICE_ID_JOYPAD_L3, SDL_SCANCODE_M, SDL_CONTROLLER_BUTTON_LEFTSTICK);
    return v;
}

struct Mapa {
    std::vector<Accion> acciones;
    std::vector<Enlace> enlaces;       // en el mismo orden que las acciones

    static bool teclaPulsada(const Enlace& e, const Uint8* k) {
        return (e.t[0] && k[e.t[0]]) || (e.t[1] && k[e.t[1]]);
    }
    // Cuanto esta pulsado un boton o direccion del mando (0 a 32767)
    static int fuerza(const Mandos* m, int c) {
        if (!m || c < 0) return 0;
        if (c < 100) return m->boton((SDL_GameControllerButton)c) ? 32767 : 0;
        const int v = m->eje((SDL_GameControllerAxis)((c - 100) / 2)) * ((c - 100) % 2 ? 1 : -1);
        return std::max(0, std::min(v, 32767));
    }
    static bool esGatillo(int c) {
        return c >= 100 && ((c - 100) / 2 == SDL_CONTROLLER_AXIS_TRIGGERLEFT || (c - 100) / 2 == SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    }
    static bool esStickIzq(int c) {
        return c >= 100 && ((c - 100) / 2 == SDL_CONTROLLER_AXIS_LEFTX || (c - 100) / 2 == SDL_CONTROLLER_AXIS_LEFTY);
    }

    // stickIzqLibre es false en PS1 con palanca analogica: el stick no actua como cruceta
    bool pulsado(unsigned id, const Uint8* k, const Mandos* m, bool stickIzqLibre) const {
        for (size_t i = 0; i < acciones.size(); ++i) {
            const Accion& a = acciones[i];
            if (a.stick >= 0 || a.id != (int)id) continue;
            if (teclaPulsada(enlaces[i], k)) return true;
            const bool cruceta = id >= RETRO_DEVICE_ID_JOYPAD_UP && id <= RETRO_DEVICE_ID_JOYPAD_RIGHT;
            for (int c : enlaces[i].m) {
                if (c < 0 || (cruceta && !stickIzqLibre && esStickIzq(c))) continue;
                if (fuerza(m, c) > (c < 100 ? 0 : esGatillo(c) ? 8000 : Mandos::UMBRAL)) return true;
            }
        }
        return false;
    }

    bool tienePalanca(int stick) const {
        for (const Accion& a : acciones) if (a.stick == stick) return true;
        return false;
    }

    // Sticks de N64. El izquierdo es analogico; el derecho son los botones C, todo o nada.
    int16_t palanca(int stick, int eje, const Uint8* k, const Mandos* m) const {
        int tecla = 0, mas = 0, menos = 0;
        for (size_t i = 0; i < acciones.size(); ++i) {
            const Accion& a = acciones[i];
            if (a.stick != stick || a.id != eje) continue;
            if (teclaPulsada(enlaces[i], k)) tecla += a.signo;
            for (int c : enlaces[i].m) {
                int v = fuerza(m, c);
                if (stick == 1 && c >= 100 && !esGatillo(c)) {
                    // Basta inclinar el stick un 30 %, y el eje secundario se ignora si es mucho menor
                    const int otro = m ? std::abs(m->eje((SDL_GameControllerAxis)(((c - 100) / 2) ^ 1))) : 0;
                    v = v >= 9800 && v * 10 >= otro * 6 ? 32767 : 0;
                } else if (stick == 1) {
                    v = v > (c < 100 ? 0 : 8000) ? 32767 : 0;
                }
                (a.signo > 0 ? mas : menos) = std::max(a.signo > 0 ? mas : menos, v);
            }
        }
        if (tecla) return (int16_t)(tecla * 32767);
        return (int16_t)(mas - menos);
    }
};

class Controles {
public:
    void iniciar(const std::string& ruta) {
        archivo = ruta;
        std::string todo;
        if (SDL_RWops* f = SDL_RWFromFile(archivo.c_str(), "rb")) {
            char b[512];
            size_t n;
            while ((n = SDL_RWread(f, b, 1, sizeof b)) > 0) todo.append(b, n);
            SDL_RWclose(f);
        }
        // Formato: consola <tab> accion <tab> tecla1 tecla2 boton1 boton2
        size_t a = 0;
        while (a < todo.size()) {
            size_t b = todo.find('\n', a);
            if (b == std::string::npos) b = todo.size();
            char sistema[16], clave[24];
            Enlace e;
            if (std::sscanf(todo.substr(a, b - a).c_str(), "%15s %23s %d %d %d %d", sistema, clave, &e.t[0], &e.t[1], &e.m[0], &e.m[1]) == 6) {
                for (int& t : e.t) if (t < 0 || t >= SDL_NUM_SCANCODES) t = SIN_TECLA;
                Mapa& m = de(sistema);
                for (size_t i = 0; i < m.acciones.size(); ++i)
                    if (std::string(clave) == m.acciones[i].clave) m.enlaces[i] = e;
            }
            a = b + 1;
        }
    }

    bool guardar() const {
        std::string todo;
        for (const auto& p : mapas)
            for (size_t i = 0; i < p.second.acciones.size(); ++i) {
                const Enlace& e = p.second.enlaces[i];
                if (e == p.second.acciones[i].inicial) continue;
                todo += p.first + "\t" + p.second.acciones[i].clave + "\t" + std::to_string(e.t[0]) + " " +
                        std::to_string(e.t[1]) + " " + std::to_string(e.m[0]) + " " + std::to_string(e.m[1]) + "\n";
            }
        SDL_RWops* f = SDL_RWFromFile(archivo.c_str(), "wb");
        if (!f) return false;
        const bool ok = SDL_RWwrite(f, todo.data(), 1, todo.size()) == todo.size();
        return SDL_RWclose(f) == 0 && ok;
    }

    Mapa& de(const std::string& sistema) {
        auto it = mapas.find(sistema);
        if (it != mapas.end()) return it->second;
        Mapa& m = mapas[sistema];
        m.acciones = crearAcciones(sistema);
        for (const Accion& a : m.acciones) m.enlaces.push_back(a.inicial);
        return m;
    }

    // Asigna una tecla (o boton). Si otra accion la usaba y se queda sin nada, recibe la anterior.
    void asignar(const std::string& sistema, size_t cual, bool mando, int codigo) {
        Mapa& m = de(sistema);
        const int nada = mando ? SIN_BOTON : SIN_TECLA;
        auto par = [&](size_t i) { return mando ? m.enlaces[i].m : m.enlaces[i].t; };
        const int anterior = par(cual)[0];
        for (size_t i = 0; i < m.enlaces.size(); ++i) {
            int* p = par(i);
            if (i == cual || (p[0] != codigo && p[1] != codigo)) continue;
            if (p[1] == codigo) p[1] = nada;
            if (p[0] == codigo) { p[0] = p[1]; p[1] = nada; }
            if (p[0] == nada && anterior != codigo) p[0] = anterior;
        }
        par(cual)[0] = codigo;
        par(cual)[1] = nada;
        guardar();
    }
    void borrar(const std::string& sistema, size_t cual, bool mando) {
        Enlace& e = de(sistema).enlaces[cual];
        if (mando) e.m[0] = e.m[1] = SIN_BOTON;
        else e.t[0] = e.t[1] = SIN_TECLA;
        guardar();
    }
    void restaurar(const std::string& sistema) {
        Mapa& m = de(sistema);
        for (size_t i = 0; i < m.acciones.size(); ++i) m.enlaces[i] = m.acciones[i].inicial;
        guardar();
    }
    bool cambiado(const std::string& sistema, bool mando) {
        const Mapa& m = de(sistema);
        for (size_t i = 0; i < m.acciones.size(); ++i) {
            const Enlace &a = m.enlaces[i], &b = m.acciones[i].inicial;
            if (mando ? a.m[0] != b.m[0] || a.m[1] != b.m[1] : a.t[0] != b.t[0] || a.t[1] != b.t[1]) return true;
        }
        return false;
    }

private:
    std::string archivo;
    std::map<std::string, Mapa> mapas;
};
