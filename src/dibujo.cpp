#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include "dibujo.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

uint32_t siguienteCodigo(const std::string& s, size_t& i) {
    unsigned char c = s[i++];
    if (c < 0x80) return c;
    int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
    uint32_t cp = c & (0x3F >> extra);
    while (extra-- && i < s.size()) cp = (cp << 6) | (s[i++] & 0x3F);
    return cp;
}

SDL_Color hsl(float h, float s, float l, Uint8 a) {
    h = std::fmod(std::fmod(h, 360.f) + 360.f, 360.f) / 30.f;
    float k = s * std::min(l, 1 - l);
    auto f = [&](float n) {
        float m = std::fmod(n + h, 12.f);
        float v = l - k * std::max(-1.f, std::min({m - 3, 9 - m, 1.f}));
        return (Uint8)std::lround(v * 255);
    };
    return {f(0), f(8), f(4), a};
}

bool Fuente::cargar(const std::vector<std::string>& rutas) {
    for (const std::string& ruta : rutas) {
        SDL_RWops* f = SDL_RWFromFile(ruta.c_str(), "rb");
        if (!f) continue;
        Sint64 n = SDL_RWsize(f);
        datos.resize(n > 0 ? (size_t)n : 0);
        bool ok = n > 0 && SDL_RWread(f, datos.data(), 1, (size_t)n) == (size_t)n;
        SDL_RWclose(f);
        if (ok && stbtt_InitFont(&info, datos.data(), stbtt_GetFontOffsetForIndex(datos.data(), 0))) return true;
    }
    return false;
}

float Fuente::ancho(const std::string& t, float px, float espaciado) const {
    float s = stbtt_ScaleForMappingEmToPixels(&info, px), x = 0;
    for (size_t i = 0; i < t.size();) {
        int av, lsb;
        stbtt_GetCodepointHMetrics(&info, siguienteCodigo(t, i), &av, &lsb);
        x += av * s + espaciado;
    }
    return x;
}

// Pinta texto en un lienzo RGBA (mezcla sobre lo que haya). y = parte superior de la linea.
static void pintarTexto(std::vector<Uint8>& lienzo, int W, int H, const Fuente& fu,
                        const std::string& t, float x, float y, float px, SDL_Color c, float espaciado) {
    float s = stbtt_ScaleForMappingEmToPixels(&fu.info, px);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&fu.info, &asc, &desc, &gap);
    int base = (int)std::lround(y + asc * s);
    for (size_t i = 0; i < t.size();) {
        uint32_t cp = siguienteCodigo(t, i);
        int av, lsb, x0, y0, x1, y1;
        stbtt_GetCodepointHMetrics(&fu.info, cp, &av, &lsb);
        float frac = x - std::floor(x);
        stbtt_GetCodepointBitmapBoxSubpixel(&fu.info, cp, s, s, frac, 0, &x0, &y0, &x1, &y1);
        int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0) {
            std::vector<unsigned char> g(gw * gh);
            stbtt_MakeCodepointBitmapSubpixel(&fu.info, g.data(), gw, gh, gw, s, s, frac, 0, cp);
            int ox = (int)std::floor(x) + x0, oy = base + y0;
            for (int j = 0; j < gh; ++j)
                for (int k = 0; k < gw; ++k) {
                    int dx = ox + k, dy = oy + j;
                    if (dx < 0 || dy < 0 || dx >= W || dy >= H) continue;
                    float a = g[j * gw + k] / 255.f * c.a / 255.f;
                    if (a <= 0) continue;
                    Uint8* p = &lienzo[(dy * W + dx) * 4];
                    float da = p[3] / 255.f, oa = a + da * (1 - a);
                    const Uint8 col[3] = {c.r, c.g, c.b};
                    for (int n = 0; n < 3; ++n) p[n] = (Uint8)((col[n] * a + p[n] * da * (1 - a)) / oa);
                    p[3] = (Uint8)(oa * 255);
                }
        }
        x += av * s + espaciado;
    }
}

static SDL_Texture* subir(SDL_Renderer* r, const std::vector<Uint8>& px, int w, int h) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), w * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

bool Dibujo::iniciar(SDL_Renderer* render) {
    r = render;
    bool a = normal.cargar({"C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf",
                            "/usr/share/fonts/opentype/inter/Inter-Regular.otf",
                            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"});
    bool b = negrita.cargar({"C:/Windows/Fonts/segoeuib.ttf", "C:/Windows/Fonts/arialbd.ttf",
                             "/usr/share/fonts/opentype/inter/Inter-Bold.otf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"});
    if (!a || !b) return false;

    // Sombra suave (se estira) y degradado radial del fondo (se tinta)
    const int N = 128;
    std::vector<Uint8> s(N * N * 4), m(N * N * 4);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float fx = (x + .5f) / N * 2 - 1, fy = (y + .5f) / N * 2 - 1;
            float ex = std::max(0.f, std::fabs(fx) - .6f), ey = std::max(0.f, std::fabs(fy) - .6f);
            float d = std::sqrt(ex * ex + ey * ey) / .4f;
            float as = std::max(0.f, 1 - d);
            float am = std::max(0.f, 1 - std::sqrt(fx * fx + fy * fy));
            Uint8* ps = &s[(y * N + x) * 4];
            ps[0] = ps[1] = ps[2] = 0; ps[3] = (Uint8)(as * as * 255);
            Uint8* pm = &m[(y * N + x) * 4];
            pm[0] = pm[1] = pm[2] = 255; pm[3] = (Uint8)(std::min(1.f, am * 1.33f) * 255);
        }
    for (int llena = 0; llena < 2; ++llena) {
        std::vector<Uint8> e(N * N * 4, 255);
        auto dentro = [](float px, float py, float radio) {
            float vx[10], vy[10];
            for (int i = 0; i < 10; ++i) {
                float a = i * 3.14159265f / 5 - 3.14159265f / 2, rr = (i % 2 ? .44f : 1.f) * radio;
                vx[i] = std::cos(a) * rr; vy[i] = std::sin(a) * rr;
            }
            bool in = false;
            for (int i = 0, j = 9; i < 10; j = i++)
                if ((vy[i] > py) != (vy[j] > py) && px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) + vx[i]) in = !in;
            return in;
        };
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                int n = 0;
                for (int k = 0; k < 16; ++k) {
                    float px = (x + (k % 4 + .5f) / 4) / N * 2 - 1, py = (y + (k / 4 + .5f) / 4) / N * 2 - 1;
                    n += dentro(px, py, 1.f) && (llena || !dentro(px, py, .72f));
                }
                e[(y * N + x) * 4 + 3] = (Uint8)(n * 255 / 16);
            }
        astro[llena] = subir(r, e, N, N);
    }
    halo = subir(r, s, N, N);
    mancha = subir(r, m, N, N);
    return halo && mancha;
}

void Dibujo::cambiarEscala(float e) {
    if (e == escala) return;
    escala = e;
    liberar();
}

// Libera lo que depende de la escala
void Dibujo::liberar() {
    for (auto& t : textosCache) SDL_DestroyTexture(t.second.tex);
    for (auto& t : portadas) SDL_DestroyTexture(t.second);
    for (auto& t : formas) SDL_DestroyTexture(t.second);
    textosCache.clear(); portadas.clear(); formas.clear();
}

float Dibujo::medir(const std::string& t, float tam, bool bold, float espaciado) const {
    return (bold ? negrita : normal).ancho(t, tam * escala, espaciado * escala) / escala;
}

void Dibujo::texto(const std::string& t, float x, float y, float tam, SDL_Color c, bool bold, float espaciado) {
    if (t.empty()) return;
    int px = std::max(6, (int)std::lround(tam * escala));
    char k[48];
    std::snprintf(k, sizeof k, "%d|%d|%d|", px, bold, (int)std::lround(espaciado * escala));
    std::string clave = k + t;
    auto it = textosCache.find(clave);
    if (it == textosCache.end()) {
        if (textosCache.size() > 400) {           // evita crecer sin limite al buscar
            for (auto& e : textosCache) SDL_DestroyTexture(e.second.tex);
            textosCache.clear();
        }
        const Fuente& fu = bold ? negrita : normal;
        float esp = std::lround(espaciado * escala);
        int w = (int)std::ceil(fu.ancho(t, (float)px, esp)) + 4, h = (int)(px * 1.5f) + 2;
        std::vector<Uint8> buf(w * h * 4, 255);
        for (int i = 3; i < (int)buf.size(); i += 4) buf[i] = 0;
        pintarTexto(buf, w, h, fu, t, 1, 0, (float)px, {255, 255, 255, 255}, esp);
        it = textosCache.emplace(clave, Texto{subir(r, buf, w, h), w, h}).first;
    }
    const Texto& tx = it->second;
    SDL_SetTextureColorMod(tx.tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tx.tex, c.a);
    SDL_Rect d = {(int)std::lround(x * escala) - 1, (int)std::lround(y * escala), tx.w, tx.h};
    SDL_RenderCopy(r, tx.tex, nullptr, &d);
}

// Cuarto de circulo suavizado (grosor 0 = relleno)
SDL_Texture* Dibujo::esquina(int radio, int grosor) {
    auto clave = std::make_pair(radio, grosor);
    auto it = formas.find(clave);
    if (it != formas.end()) return it->second;
    std::vector<Uint8> p(radio * radio * 4, 255);
    for (int y = 0; y < radio; ++y)
        for (int x = 0; x < radio; ++x) {
            float d = std::hypot(radio - x - .5f, radio - y - .5f);
            float a = std::clamp(radio - d + .5f, 0.f, 1.f);
            if (grosor > 0) a *= std::clamp(d - (radio - grosor) + .5f, 0.f, 1.f);
            p[(y * radio + x) * 4 + 3] = (Uint8)(a * 255);
        }
    return formas[clave] = subir(r, p, radio, radio);
}

void Dibujo::formaRedonda(float x, float y, float w, float h, float radio, int grosor, SDL_Color c) {
    int X = (int)std::lround(x * escala), Y = (int)std::lround(y * escala);
    int W = (int)std::lround((x + w) * escala) - X, H = (int)std::lround((y + h) * escala) - Y;
    int R = std::min({(int)std::lround(radio * escala), W / 2, H / 2});
    R = std::max(R, 1);
    SDL_Texture* t = esquina(R, grosor);
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    const SDL_Rect e[4] = {{X, Y, R, R}, {X + W - R, Y, R, R}, {X, Y + H - R, R, R}, {X + W - R, Y + H - R, R, R}};
    const SDL_RendererFlip f[4] = {SDL_FLIP_NONE, SDL_FLIP_HORIZONTAL, SDL_FLIP_VERTICAL,
                                   (SDL_RendererFlip)(SDL_FLIP_HORIZONTAL | SDL_FLIP_VERTICAL)};
    for (int i = 0; i < 4; ++i) SDL_RenderCopyEx(r, t, nullptr, &e[i], 0, nullptr, f[i]);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    if (grosor == 0) {
        const SDL_Rect m[3] = {{X + R, Y, W - 2 * R, R}, {X, Y + R, W, H - 2 * R}, {X + R, Y + H - R, W - 2 * R, R}};
        for (const SDL_Rect& q : m) if (q.w > 0 && q.h > 0) SDL_RenderFillRect(r, &q);
    } else {
        int g = grosor;
        const SDL_Rect m[4] = {{X + R, Y, W - 2 * R, g}, {X + R, Y + H - g, W - 2 * R, g},
                               {X, Y + R, g, H - 2 * R}, {X + W - g, Y + R, g, H - 2 * R}};
        for (const SDL_Rect& q : m) if (q.w > 0 && q.h > 0) SDL_RenderFillRect(r, &q);
    }
}

void Dibujo::caja(float x, float y, float w, float h, float radio, SDL_Color c) {
    formaRedonda(x, y, w, h, radio, 0, c);
}

void Dibujo::borde(float x, float y, float w, float h, float radio, float grosor, SDL_Color c) {
    formaRedonda(x, y, w, h, radio, std::max(1, (int)std::lround(grosor * escala)), c);
}

void Dibujo::sombra(float x, float y, float w, float h, Uint8 alfa) {
    SDL_SetTextureAlphaMod(halo, alfa);
    SDL_FRect d = {(x - w * .14f) * escala, (y - h * .06f) * escala, w * 1.28f * escala, h * 1.2f * escala};
    SDL_RenderCopyF(r, halo, nullptr, &d);
}

void Dibujo::estrella(float x, float y, float tam, SDL_Color c, bool llena) {
    SDL_Texture* t = astro[llena];
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_FRect q = {x * escala, y * escala, tam * escala, tam * escala};
    SDL_RenderCopyF(r, t, nullptr, &q);
}

void Dibujo::fondo(float matiz, float wl, float hl) {
    SDL_SetRenderDrawColor(r, 8, 10, 17, 255);
    SDL_RenderClear(r);
    SDL_Color c = hsl(matiz, .55f, .30f);
    SDL_SetTextureColorMod(mancha, c.r, c.g, c.b);
    SDL_FRect d = {(wl * .5f - wl * .72f) * escala, (hl * .3f - hl * .85f) * escala, wl * 1.44f * escala, hl * 1.7f * escala};
    SDL_RenderCopyF(r, mancha, nullptr, &d);
}

SDL_Texture* Dibujo::portada(const char* nombre, const char* sistema, int matiz, int forma, const std::string& archivo) {
    std::string clave = archivo.empty() ? std::string(nombre) + "|" + sistema : archivo;
    auto it = portadas.find(clave);
    if (it != portadas.end()) return it->second;

    if (portadas.size() > 30) {                       // bibliotecas grandes: no acumular memoria
        for (auto& p : portadas) SDL_DestroyTexture(p.second);
        portadas.clear();
    }
    const int W = std::clamp((int)std::lround(330 * escala), 240, 540), H = W * 3 / 2;
    if (!archivo.empty()) {                            // portada descargada
        std::ifstream f(std::filesystem::u8path(archivo), std::ios::binary);
        std::ostringstream o;
        o << f.rdbuf();
        std::string b = o.str();
        int iw, ih, n;
        unsigned char* im = stbi_load_from_memory((const unsigned char*)b.data(), (int)b.size(), &iw, &ih, &n, 4);
        if (im) {
            std::vector<Uint8> p(im, im + (size_t)iw * ih * 4);
            stbi_image_free(im);
            const float rad = iw * .055f;              // esquinas redondeadas
            for (int y = 0; y < ih; ++y)
                for (int x = 0; x < iw; ++x) {
                    float ex = std::max({rad - x - .5f, x + .5f - (iw - rad), 0.f});
                    float ey = std::max({rad - y - .5f, y + .5f - (ih - rad), 0.f});
                    p[((size_t)y * iw + x) * 4 + 3] = (Uint8)(std::clamp(rad - std::hypot(ex, ey) + .5f, 0.f, 1.f) * 255);
                }
            return portadas[clave] = subir(r, p, iw, ih);
        }
    }
    std::vector<Uint8> px(W * H * 4);
    SDL_Color c1 = hsl(matiz, .62f, .48f), c2 = hsl(matiz + 45, .55f, .17f), cf = hsl(matiz + 160, .80f, .72f);
    const float radio = W * .055f;
    const float ang = -24 * 3.14159265f / 180;

    auto dentro = [&](float x, float y) -> bool {      // figura decorativa
        switch (forma) {
            case 0: return std::hypot(x - W * .5f, y - (H * .14f + W * .35f)) <= W * .35f;
            case 1: {
                float dx = x - W * .5f, dy = y - H * .41f;
                float u = dx * std::cos(-ang) - dy * std::sin(-ang), v = dx * std::sin(-ang) + dy * std::cos(-ang);
                return std::fabs(u) <= W * .6f && std::fabs(v) <= H * .11f;
            }
            case 2: return std::fabs(x - W * .5f) + std::fabs(y - (H * .18f + W * .31f)) <= W * .31f * 1.4142f;
            case 3: {
                float t = (y - H * .16f) / (H * .52f);
                return t >= 0 && t <= 1 && std::fabs(x - W * .5f) <= W * .4f * t;
            }
            default: return y >= H * .14f && y <= H * .60f && std::fmod(x, W * .20f) < W * .11f;
        }
    };

    const float ux = std::sin(160 * 3.14159265f / 180), uy = -std::cos(160 * 3.14159265f / 180);
    const float largo = std::fabs(W * ux) + std::fabs(H * uy);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float t = std::clamp(((x - W * .5f) * ux + (y - H * .5f) * uy) / largo + .5f, 0.f, 1.f);
            float col[3] = {c1.r + (c2.r - c1.r) * t, c1.g + (c2.g - c1.g) * t, c1.b + (c2.b - c1.b) * t};
            int n = dentro(x + .25f, y + .25f) + dentro(x + .75f, y + .25f) + dentro(x + .25f, y + .75f) + dentro(x + .75f, y + .75f);
            float a = n / 4.f * .85f;
            col[0] += (cf.r - col[0]) * a; col[1] += (cf.g - col[1]) * a; col[2] += (cf.b - col[2]) * a;
            float ex = std::max({radio - x - .5f, x + .5f - (W - radio), 0.f});
            float ey = std::max({radio - y - .5f, y + .5f - (H - radio), 0.f});
            Uint8* p = &px[(y * W + x) * 4];
            p[0] = (Uint8)col[0]; p[1] = (Uint8)col[1]; p[2] = (Uint8)col[2];
            p[3] = (Uint8)(std::clamp(radio - std::hypot(ex, ey) + .5f, 0.f, 1.f) * 255);
        }

    // Titulo (parte en lineas) y sistema
    const float tam = W * .12f, margen = W * .08f;
    std::vector<std::string> lineas;
    std::string linea, palabra, todo = std::string(nombre) + " ";
    for (char ch : todo) {
        if (ch != ' ') { palabra += ch; continue; }
        std::string prueba = linea.empty() ? palabra : linea + " " + palabra;
        if (!linea.empty() && negrita.ancho(prueba, tam) > W - 2 * margen) { lineas.push_back(linea); linea = palabra; }
        else linea = prueba;
        palabra.clear();
    }
    lineas.push_back(linea);
    float y = H - W * .14f - lineas.size() * tam * 1.08f;
    for (const std::string& l : lineas) {
        pintarTexto(px, W, H, negrita, l, margen + 1, y + 3, tam, {0, 0, 0, 120}, 0);
        pintarTexto(px, W, H, negrita, l, margen, y, tam, {255, 255, 255, 255}, 0);
        y += tam * 1.08f;
    }
    pintarTexto(px, W, H, normal, sistema, margen, H - W * .12f, W * .065f, {255, 255, 255, 190}, W * .009f);

    return portadas[clave] = subir(r, px, W, H);
}

void Dibujo::imagen(SDL_Texture* t, float x, float y, float w, float h, Uint8 alfa, Uint8 luz) {
    SDL_SetTextureAlphaMod(t, alfa);
    SDL_SetTextureColorMod(t, luz, luz, luz);
    SDL_FRect d = {x * escala, y * escala, w * escala, h * escala};
    SDL_RenderCopyF(r, t, nullptr, &d);
}
