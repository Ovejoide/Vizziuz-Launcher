// Mandos: PlayStation, Xbox y genericos a traves de SDL_GameController.
// Todos los mandos conectados controlan al jugador 1.
#pragma once
#include <SDL.h>
#include <cstdlib>
#include <string>
#include <vector>

class Mandos {
public:
    static constexpr int UMBRAL = 16000;       // cuanto hay que mover un stick para que cuente

    void iniciar(const std::string& baseDatos) {
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) return;
        SDL_GameControllerAddMappingsFromFile(baseDatos.c_str());   // si no esta, sirven los de SDL
        for (int i = 0; i < SDL_NumJoysticks(); ++i) conectar(i);
    }

    bool conectar(int indice) {                // true si es un mando nuevo
        const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(indice);
        for (SDL_GameController* c : lista)
            if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c)) == id) return false;
        if (!SDL_IsGameController(indice)) mapaGenerico(indice);
        SDL_GameController* c = SDL_GameControllerOpen(indice);
        if (!c) return false;
        lista.push_back(c);
        return true;
    }

    void desconectar(SDL_JoystickID id) {
        for (size_t i = 0; i < lista.size(); ++i)
            if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(lista[i])) == id) {
                SDL_GameControllerClose(lista[i]);
                lista.erase(lista.begin() + i);
                return;
            }
    }

    bool hay() const { return !lista.empty(); }

    // Para escribir los nombres de los botones como salen en el mando
    void usado(SDL_JoystickID id) {
        SDL_GameController* c = SDL_GameControllerFromInstanceID(id);
        if (!c) return;
        const SDL_GameControllerType t = SDL_GameControllerGetType(c);
        play = t == SDL_CONTROLLER_TYPE_PS3 || t == SDL_CONTROLLER_TYPE_PS4 || t == SDL_CONTROLLER_TYPE_PS5;
    }
    bool esPlayStation() const { return play; }

    bool boton(SDL_GameControllerButton b) const {
        for (SDL_GameController* c : lista)
            if (SDL_GameControllerGetButton(c, b)) return true;
        return false;
    }
    int eje(SDL_GameControllerAxis a) const {          // el que este mas inclinado
        int v = 0;
        for (SDL_GameController* c : lista) {
            const int n = SDL_GameControllerGetAxis(c, a);
            if (std::abs(n) > std::abs(v)) v = n;
        }
        return v;
    }
    bool gatillo(SDL_GameControllerAxis a) const { return eje(a) > 8000; }

    bool algunoPulsado() const {
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
            if (boton((SDL_GameControllerButton)b)) return true;
        return gatillo(SDL_CONTROLLER_AXIS_TRIGGERLEFT) || gatillo(SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    }

private:
    // Mando sin ficha conocida: se usa la disposicion mas comun de los adaptadores tipo PlayStation
    static void mapaGenerico(int indice) {
        SDL_Joystick* j = SDL_JoystickOpen(indice);
        if (!j) return;
        const bool sirve = SDL_JoystickNumButtons(j) >= 8 && SDL_JoystickNumAxes(j) >= 2;
        SDL_JoystickClose(j);
        if (!sirve) return;
        char guid[64];
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(indice), guid, sizeof guid);
        const std::string mapa = std::string(guid) +
            ",Mando generico,a:b2,b:b1,x:b3,y:b0,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,"
            "back:b8,start:b9,leftstick:b10,rightstick:b11,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,"
            "leftx:a0,lefty:a1,rightx:a2,righty:a3,";
        SDL_GameControllerAddMapping(mapa.c_str());
    }

    std::vector<SDL_GameController*> lista;
    bool play = false;
};
