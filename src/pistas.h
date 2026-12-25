// Audio y subtitulos que se recuerdan por serie, y la logica comun a VLC, MPC y mpv:
// al abrir un capitulo se ponen los guardados; despues, lo que cambie la persona se vuelve a guardar.
#pragma once
#include <string>
#include <vector>

struct Pista {
    int orden = -2;          // puesto entre las de su tipo; -1 = apagada; -2 = sin recordar
    std::string nombre;      // sin numeros ("Track 2 - [Japanese]" y "Track 1 - [Japanese]" son la misma)
};

struct Preferencia { Pista audio, sub; };

inline std::string nombrePista(const std::string& s) {
    std::string o;
    for (char c : s)
        if (!(c >= '0' && c <= '9') && c != '\t' && c != '\r' && c != '\n') o += c;
    return o;
}

// Sigue un tipo de pista (audio o subtitulos) mientras el video esta abierto
class Seguimiento {
public:
    void empezar(const Pista& guardada) { *this = Seguimiento(); deseada = guardada; }

    // nombres: las pistas que ofrece el video; activa: la puesta (-1 ninguna).
    // poner: la que hay que activar, o -2 si ninguna. Devuelve true si la persona cambio y hay que guardar.
    bool leer(const std::vector<std::string>& nombres, int activa, int& poner, Pista& nueva) {
        poner = -2;
        const int n = (int)nombres.size();
        if (!n || activa >= n || activa < -1) return false;
        if (base == -2) {                              // primera lectura: se pone lo guardado
            const int objetivo = buscar(nombres);
            if (objetivo != -2 && objetivo != activa) {
                poner = base = objetivo;
                espera = 3;
            } else base = activa;
            return false;
        }
        if (espera > 0) {                              // aun no refleja lo que se le pidio
            if (activa == base) espera = 0;
            else if (--espera == 0) base = activa;     // no hizo caso: no es cosa de la persona
            return false;
        }
        if (activa == base) { candidata = -2; return false; }
        if (activa != candidata) { candidata = activa; return false; }   // dos lecturas seguidas
        base = activa;
        candidata = -2;
        nueva = {activa, activa < 0 ? std::string() : nombrePista(nombres[activa])};
        return true;
    }

private:
    Pista deseada;
    int base = -2, candidata = -2, espera = 0;

    int buscar(const std::vector<std::string>& nombres) const {
        if (deseada.orden == -2 || deseada.orden == -1) return deseada.orden;
        const int n = (int)nombres.size();
        if (deseada.orden < n && nombrePista(nombres[deseada.orden]) == deseada.nombre) return deseada.orden;
        for (int i = 0; i < n; ++i)
            if (nombrePista(nombres[i]) == deseada.nombre) return i;
        return -2;                                     // este capitulo no la trae: se deja la suya
    }
};
