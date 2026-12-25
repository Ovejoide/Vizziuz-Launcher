// Reconocer el opening (sin dependencias, para poder probarlo aparte):
//   1. las marcas "Intro" / "OP" / "Opening" que traen muchos .mkv
//   2. si no las hay, el tramo de audio que se repite entre dos capitulos
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace op {

constexpr int FRECUENCIA = 8000;          // el audio se analiza en mono a 8 kHz
constexpr int VENTANA = 2048, PASO = 512;
constexpr double POR_CUADRO = (double)PASO / FRECUENCIA;   // 0,064 s
constexpr int MIN_S = 20, MAX_S = 180;    // lo que puede durar un opening

struct Rango {
    int inicio = 0, fin = 0;              // segundos; fin 0: no hay
    bool hay() const { return fin > inicio; }
};

// ---------------------------------------------------------------- huella del audio

struct Huella {                           // un numero de 32 bits cada 0,064 s
    std::vector<uint32_t> bits;
    std::vector<uint8_t> mudo;
    int cuadros() const { return (int)bits.size(); }
    Huella trozo(int desde, int hasta) const {
        desde = std::clamp(desde, 0, cuadros());
        hasta = std::clamp(hasta, desde, cuadros());
        Huella h;
        h.bits.assign(bits.begin() + desde, bits.begin() + hasta);
        h.mudo.assign(mudo.begin() + desde, mudo.begin() + hasta);
        return h;
    }
};

inline void fft(std::vector<float>& re, std::vector<float>& im) {
    const int n = (int)re.size();
    for (int i = 1, j = 0; i < n; ++i) {
        int b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (int largo = 2; largo <= n; largo <<= 1) {
        const float ang = -6.28318531f / largo, wr = std::cos(ang), wi = std::sin(ang);
        for (int i = 0; i < n; i += largo) {
            float cr = 1, ci = 0;
            for (int k = 0; k < largo / 2; ++k) {
                const int a = i + k, b = a + largo / 2;
                const float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr; im[a] += ti;
                const float s = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = s;
            }
        }
    }
}

// Cada bit dice si la diferencia de energia entre dos bandas vecinas subio o bajo
inline Huella huella(const std::vector<float>& audio) {
    Huella h;
    if ((int)audio.size() < VENTANA) return h;
    std::vector<float> hann(VENTANA), re(VENTANA), im(VENTANA);
    for (int i = 0; i < VENTANA; ++i) hann[i] = 0.5f - 0.5f * std::cos(6.28318531f * i / (VENTANA - 1));
    int borde[34];
    for (int b = 0; b < 34; ++b)          // 33 bandas entre 300 y 2000 Hz, repartidas como el oido
        borde[b] = (int)std::lround(300.0 * std::pow(2000.0 / 300.0, b / 33.0) * VENTANA / FRECUENCIA);
    float antes[33] = {};
    for (size_t p = 0; p + VENTANA <= audio.size(); p += PASO) {
        float total = 0;
        for (int i = 0; i < VENTANA; ++i) {
            re[i] = audio[p + i] * hann[i];
            im[i] = 0;
            total += audio[p + i] * audio[p + i];
        }
        fft(re, im);
        float banda[33];
        for (int b = 0; b < 33; ++b) {
            banda[b] = 0;
            for (int k = borde[b]; k <= std::max(borde[b], borde[b + 1] - 1); ++k) banda[b] += re[k] * re[k] + im[k] * im[k];
        }
        uint32_t v = 0;
        for (int b = 0; b < 32; ++b)
            if ((banda[b] - banda[b + 1]) - (antes[b] - antes[b + 1]) > 0) v |= 1u << b;
        std::copy(banda, banda + 33, antes);
        h.bits.push_back(v);
        h.mudo.push_back(total / VENTANA < 1e-5f);      // por debajo de -50 dB
    }
    return h;
}

inline int unos(uint32_t v) {
    v = v - ((v >> 1) & 0x55555555u);
    v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
    return (int)((((v + (v >> 4)) & 0x0F0F0F0Fu) * 0x01010101u) >> 24);
}

struct Tramo { int a = 0, b = 0, largo = 0; };    // en cuadros: donde empieza en cada uno

// El tramo parecido mas largo entre dos huellas, probando todos los desfases
inline Tramo comun(const Huella& A, const Huella& B, int minimo) {
    constexpr int SUAVE = 48, UMBRAL = 10, HUECO = 16;   // ~3 s; 10 de 32 bits distintos; ~1 s de tolerancia
    Tramo mejor;
    const int na = A.cuadros(), nb = B.cuadros();
    std::vector<int> d;
    for (int desfase = -(nb - minimo); desfase <= na - minimo; ++desfase) {
        const int i0 = std::max(0, desfase), i1 = std::min(na, nb + desfase), n = i1 - i0;
        if (n < minimo || n <= mejor.largo || n < SUAVE) continue;
        d.resize(n);
        for (int k = 0; k < n; ++k) {
            const int i = i0 + k, j = i - desfase;
            d[k] = A.mudo[i] || B.mudo[j] ? (A.mudo[i] && B.mudo[j] ? UMBRAL : 16) : unos(A.bits[i] ^ B.bits[j]);
        }
        int suma = 0, desde = -1, ultimo = -1;
        for (int k = 0; k < SUAVE; ++k) suma += d[k];
        for (int c = SUAVE / 2; c + SUAVE / 2 <= n; ++c) {
            if (suma < UMBRAL * SUAVE) {
                if (desde < 0 || c - ultimo > HUECO) desde = c;
                ultimo = c;
                const int a = desde == SUAVE / 2 ? 0 : desde;             // pegado al principio: desde 0
                const int largo = c - a + 1;
                if (largo > mejor.largo) mejor = {i0 + a, i0 + a - desfase, largo};
            }
            if (c + SUAVE / 2 < n) suma += d[c + SUAVE / 2] - d[c - SUAVE / 2];
        }
    }
    if (mejor.largo < minimo) mejor = {};
    return mejor;
}

inline Rango aRango(int cuadro, int largo) {
    return {(int)std::lround(cuadro * POR_CUADRO), (int)std::lround((cuadro + largo) * POR_CUADRO)};
}

// Comparando dos capitulos cualesquiera: lo que se repite en "propio"
inline Rango repetido(const Huella& propio, const Huella& otro) {
    const Tramo t = comun(propio, otro, (int)(MIN_S / POR_CUADRO));
    if (!t.largo || t.largo * POR_CUADRO > MAX_S) return {};     // demasiado largo: es el mismo video
    return aRango(t.a, t.largo);
}

// Teniendo el opening ya marcado en otro capitulo: donde suena en "propio"
inline Rango buscar(const Huella& propio, const Huella& otro, const Rango& suyo) {
    const Huella ref = otro.trozo((int)(suyo.inicio / POR_CUADRO), (int)(suyo.fin / POR_CUADRO));
    const Tramo t = comun(propio, ref, std::max((int)(MIN_S / POR_CUADRO), ref.cuadros() / 2));
    if (!t.largo) return {};
    const int cuadro = std::max(0, t.a - t.b);                    // donde empezaria entero
    Rango r = aRango(cuadro, ref.cuadros());
    r.fin = std::min(r.fin, (int)std::lround(propio.cuadros() * POR_CUADRO));
    return r;
}

// ---------------------------------------------------------------- marcas del .mkv

struct Lector {
    FILE* f = nullptr;
    long long pos() const {
#ifdef _WIN32
        return _ftelli64(f);
#else
        return ftello(f);
#endif
    }
    void ir(long long p) {
#ifdef _WIN32
        _fseeki64(f, p, SEEK_SET);
#else
        fseeko(f, p, SEEK_SET);
#endif
    }
    // Numero de tamano variable de EBML. conMarca: los identificadores la conservan
    bool numero(uint64_t& v, bool conMarca) {
        const int c = std::fgetc(f);
        if (c == EOF || !c) return false;
        int largo = 1, marca = 0x80;
        while (!(c & marca)) { marca >>= 1; ++largo; }
        v = conMarca ? c : c & (marca - 1);
        bool todos = !conMarca && v == (uint64_t)(marca - 1);
        for (int i = 1; i < largo; ++i) {
            const int s = std::fgetc(f);
            if (s == EOF) return false;
            v = v << 8 | (unsigned)s;
            todos = todos && s == 0xFF;
        }
        if (todos) v = ~0ull;                              // "tamano desconocido"
        return true;
    }
    bool elemento(uint64_t& id, uint64_t& largo) { return numero(id, true) && numero(largo, false); }
    uint64_t entero(uint64_t largo) {
        uint64_t v = 0;
        for (uint64_t i = 0; i < largo && i < 8; ++i) v = v << 8 | (unsigned)(std::fgetc(f) & 0xFF);
        return v;
    }
    std::string texto(uint64_t largo) {
        std::string s((size_t)std::min<uint64_t>(largo, 200), '\0');
        s.resize(std::fread(&s[0], 1, s.size(), f));
        while (!s.empty() && !s.back()) s.pop_back();
        return s;
    }
};

struct Capitulo { double inicio = 0, fin = 0; std::string nombre; };

// Recorre los hijos de [pos actual, fin) y llama a f(id, largo) en cada uno
template <class F> void hijos(Lector& l, long long fin, F f) {
    uint64_t id, largo;
    for (int n = 0; n < 4000 && l.pos() < fin && l.elemento(id, largo); ++n) {
        if (largo == ~0ull) return;
        const long long sigue = l.pos() + (long long)largo;
        f(id, largo);
        l.ir(sigue);
    }
}

inline std::vector<Capitulo> capitulosMkv(FILE* f) {
    std::vector<Capitulo> o;
    Lector l{f};
    uint64_t id, largo;
    if (!l.elemento(id, largo) || id != 0x1A45DFA3 || largo == ~0ull) return o;
    l.ir(l.pos() + (long long)largo);
    if (!l.elemento(id, largo) || id != 0x18538067) return o;             // Segment
    const long long base = l.pos();
    const long long fin = largo == ~0ull ? 0x7FFFFFFFFFFFll : base + (long long)largo;
    long long donde = -1, capPos = -1, capLargo = 0;
    for (int n = 0; n < 200 && l.pos() < fin && l.elemento(id, largo); ++n) {
        if (id == 0x1F43B675 || largo == ~0ull) break;                     // empiezan los datos
        const long long aqui = l.pos(), sigue = aqui + (long long)largo;
        if (id == 0x1043A770) { capPos = aqui; capLargo = (long long)largo; break; }
        if (id == 0x114D9B74)                                              // indice: donde estan los capitulos
            hijos(l, sigue, [&](uint64_t e, uint64_t n2) {
                if (e != 0x4DBB) return;
                uint64_t cual = 0, pos = 0;
                hijos(l, l.pos() + (long long)n2, [&](uint64_t c, uint64_t n3) {
                    if (c == 0x53AB) cual = l.entero(n3);
                    else if (c == 0x53AC) pos = l.entero(n3);
                });
                if (cual == 0x1043A770) donde = base + (long long)pos;
            });
        l.ir(sigue);
    }
    if (capPos < 0 && donde >= 0) {                                        // estan al final del archivo
        l.ir(donde);
        if (l.elemento(id, largo) && id == 0x1043A770 && largo != ~0ull) { capPos = l.pos(); capLargo = (long long)largo; }
    }
    if (capPos < 0) return o;
    l.ir(capPos);
    bool una = false;
    hijos(l, capPos + capLargo, [&](uint64_t e, uint64_t n) {             // solo la primera edicion
        if (e != 0x45B9 || una) return;
        una = true;
        hijos(l, l.pos() + (long long)n, [&](uint64_t a, uint64_t n2) {
            if (a != 0xB6) return;
            Capitulo c;
            hijos(l, l.pos() + (long long)n2, [&](uint64_t x, uint64_t n3) {
                if (x == 0x91) c.inicio = l.entero(n3) / 1e9;
                else if (x == 0x92) c.fin = l.entero(n3) / 1e9;
                else if (x == 0x80)
                    hijos(l, l.pos() + (long long)n3, [&](uint64_t y, uint64_t n4) {
                        if (y == 0x85 && c.nombre.empty()) c.nombre = l.texto(n4);
                    });
            });
            o.push_back(c);
        });
    });
    for (size_t i = 0; i + 1 < o.size(); ++i)
        if (o[i].fin <= o[i].inicio) o[i].fin = o[i + 1].inicio;
    return o;
}

inline bool esNombreDeOpening(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32;
    auto es = [&](const char* p) {                  // "op", "op 1", "opening (v2)"... pero no "operacion"
        const size_t n = std::string(p).size();
        return s.compare(0, n, p) == 0 && (s.size() == n || !(s[n] >= 'a' && s[n] <= 'z'));
    };
    return es("op") || es("opening") || es("intro") || es("ncop") || s == u8"オープニング";
}

inline Rango marcado(const std::vector<Capitulo>& v) {
    for (const Capitulo& c : v)
        if (esNombreDeOpening(c.nombre) && c.fin - c.inicio >= MIN_S && c.fin - c.inicio <= MAX_S)
            return {(int)std::lround(c.inicio), (int)std::lround(c.fin)};
    return {};
}

}  // namespace op
