// Teclado en pantalla para escribir con el mando. Solo guarda que tecla esta elegida; lo escrito va a quien lo pidio.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "dibujo.h"

class PantallaTeclado {
public:
    enum Tecla { LETRA, MAYUSCULA, SIGNOS, ESPACIO, BORRAR, LISTO };
    static constexpr float ALTO = 268;       // lo que ocupa abajo

    void abrir(bool conMayuscula) {
        fila = 1;
        col = 0;
        signos = false;
        mayuscula = conMayuscula;
    }
    void mover(int dir) {                    // 1 izquierda, 2 derecha, 3 arriba, 4 abajo
        if (dir >= 3) { fila = (fila + (dir == 3 ? 4 : 1)) % 5; return; }
        const int paso = fila == 4 ? 2 : 1;                  // las de abajo ocupan dos
        if (fila == 4) col = col / 2 * 2;
        col = (col + (dir == 1 ? 10 - paso : paso)) % 10;
    }
    void alternarMayuscula() { mayuscula = !mayuscula; }
    // Lo que hace la tecla elegida; en las letras, "letra" es lo que hay que escribir
    Tecla pulsar(std::string& letra) {
        if (fila == 4) {
            const Tecla t = (Tecla)(MAYUSCULA + col / 2);
            if (t == MAYUSCULA) alternarMayuscula();
            else if (t == SIGNOS) signos = !signos;
            return t;
        }
        letra = de(fila, col);
        mayuscula = false;                   // vale para una letra
        return LETRA;
    }

    void dibujar(Dibujo& d, float W, float H, bool es, const std::string& ayuda) {
        const SDL_Color blanco = {255, 255, 255, 255}, negro = {17, 17, 17, 255};
        const float an = 64, al = 38, sep = 6, x0 = (W - (10 * (an + sep) - sep)) / 2, y0 = H - ALTO + 14;
        d.caja(x0 - 22, H - ALTO, W - 2 * (x0 - 22), ALTO + 40, 22, {24, 26, 34, 255});
        auto tecla = [&](const std::string& s, float x, float y, float w, bool on, bool puesta) {
            d.caja(x, y, w, al, 10, on ? blanco : SDL_Color{255, 255, 255, (Uint8)(puesta ? 90 : 28)});
            d.texto(s, x + (w - d.medir(s, 16, true)) / 2, y + 8, 16, on ? negro : blanco, true);
        };
        for (int f = 0; f < 4; ++f)
            for (int c = 0; c < 10; ++c)
                tecla(de(f, c), x0 + c * (an + sep), y0 + f * (al + sep), an, f == fila && c == col, false);
        const std::string abajo[] = {es ? u8"Mayús" : "Shift", signos ? "abc" : es ? u8"á ¿ !" : u8"é ! &", es ? "Espacio" : "Space",
                                     es ? "Borrar" : "Delete", es ? "Listo" : "Done"};
        for (int k = 0; k < 5; ++k)
            tecla(abajo[k], x0 + k * 2 * (an + sep), y0 + 4 * (al + sep), an * 2 + sep, fila == 4 && col / 2 == k,
                  (k == 0 && mayuscula) || (k == 1 && signos));
        d.texto(ayuda, (W - d.medir(ayuda, 12, false)) / 2, y0 + 5 * (al + sep) + 4, 12, {255, 255, 255, 150});
    }

private:
    int fila = 1, col = 0;
    bool mayuscula = false, signos = false;

    std::string de(int f, int c) const {
        static const char* const LETRAS[4][10] = {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
                                                  {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"},
                                                  {"a", "s", "d", "f", "g", "h", "j", "k", "l", u8"ñ"},
                                                  {"z", "x", "c", "v", "b", "n", "m", ",", ".", "-"}};
        static const char* const OTROS[4][10] = {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
                                                 {u8"á", u8"é", u8"í", u8"ó", u8"ú", u8"ü", u8"ç", u8"à", u8"è", u8"ê"},
                                                 {u8"¿", "?", u8"¡", "!", "&", "'", "\"", "#", "+", "_"},
                                                 {"(", ")", "[", "]", "/", ":", ";", "*", "=", "@"}};
        const std::string s = (signos ? OTROS : LETRAS)[f][c];
        if (!mayuscula) return s;
        if (s.size() == 1) return std::string(1, (char)SDL_toupper(s[0]));
        if (s.size() == 2 && (unsigned char)s[0] == 0xC3 && (unsigned char)s[1] >= 0xA0) return std::string{s[0], (char)(s[1] - 0x20)};
        return s;
    }
};
