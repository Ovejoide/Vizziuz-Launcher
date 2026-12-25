#include "internet.h"
#include "medios.h"
#include "red.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "json.h"
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#endif

namespace fs = std::filesystem;

namespace {

const size_t MAXIMO = 20 * 1024 * 1024;

#ifdef _WIN32
std::wstring ancho(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

}  // namespace

Respuesta http(const std::string& url, const std::vector<std::string>& cabeceras, const std::string* envio, const char* agente) {
    Respuesta r;
    std::wstring w = ancho(url);
    URL_COMPONENTS u = {};
    u.dwStructSize = sizeof u;
    u.dwHostNameLength = u.dwUrlPathLength = u.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return r;
    std::wstring host(u.lpszHostName, u.dwHostNameLength);
    std::wstring camino(u.lpszUrlPath, u.dwUrlPathLength);
    camino.append(u.lpszExtraInfo, u.dwExtraInfoLength);
    HINTERNET s = WinHttpOpen(ancho(agente).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!s) return r;
    WinHttpSetTimeouts(s, 6000, 6000, 8000, 8000);
    HINTERNET c = WinHttpConnect(s, host.c_str(), u.nPort, 0);
    HINTERNET q = c ? WinHttpOpenRequest(c, envio ? L"POST" : L"GET", camino.c_str(), nullptr, nullptr, nullptr,
                                         WINHTTP_FLAG_SECURE) : nullptr;
    if (q) {
        for (const std::string& h : cabeceras)
            WinHttpAddRequestHeaders(q, ancho(h).c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
        DWORD largo = envio ? (DWORD)envio->size() : 0;
        if (WinHttpSendRequest(q, nullptr, 0, envio ? (LPVOID)envio->data() : nullptr, largo, largo, 0) &&
            WinHttpReceiveResponse(q, nullptr)) {
            DWORD estado = 0, n = sizeof estado;
            WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &estado, &n, nullptr);
            r.estado = (int)estado;
            char buf[16384];
            DWORD leido = 0;
            BOOL ok = TRUE;
            while ((ok = WinHttpReadData(q, buf, sizeof buf, &leido)) && leido && r.cuerpo.size() < MAXIMO)
                r.cuerpo.append(buf, leido);
            if (!ok) r.estado = 0;
        }
        WinHttpCloseHandle(q);
    }
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return r;
}
namespace {
std::string base(const char*, const char* real) { return real; }
#else
// Fuera de Windows solo para probar (usa curl)
std::string comillas(const std::string& s) {
    std::string o = "'";
    for (char c : s) o += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return o + "'";
}
}  // namespace
Respuesta http(const std::string& url, const std::vector<std::string>& cabeceras, const std::string* envio, const char* agente) {
    std::string cmd = "curl -s -m 8 -w '\\n%{http_code}' -A " + comillas(agente);
    for (const auto& h : cabeceras) cmd += " -H " + comillas(h);
    if (envio) cmd += " --data-raw " + comillas(*envio);
    cmd += " " + comillas(url);
    Respuesta r;
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return r;
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) r.cuerpo.append(buf, n);
    pclose(p);
    size_t c = r.cuerpo.rfind('\n');
    if (c != std::string::npos) { r.estado = std::atoi(r.cuerpo.c_str() + c + 1); r.cuerpo.resize(c); }
    return r;
}
namespace {
std::string base(const char* var, const char* real) { const char* v = std::getenv(var); return v ? v : real; }
#endif

std::string codificar(const std::string& s) {
    static const char* H = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += H[c >> 4]; o += H[c & 15]; }
    }
    return o;
}

// Solo letras y numeros en minuscula, para comparar nombres
std::string simple(const std::string& s) {
    std::string o;
    for (unsigned char c : s) if (c < 128 && std::isalnum(c)) o += (char)std::tolower(c);
    return o;
}

// Nombre para buscar: sin marcas registradas; en juegos propios separa "MiJuego_v2"
std::string paraBuscar(const Juego& g) {
    std::string s = g.nombre;
    for (const char* marca : {u8"\u2122", u8"\u00ae", u8"\u00a9"})
        for (size_t p; (p = s.find(marca)) != std::string::npos;) s.erase(p, std::string(marca).size());
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = s[i];
        if (g.propio && i && std::isupper(c) &&
            (std::islower((unsigned char)s[i - 1]) || (i + 1 < s.size() && std::islower((unsigned char)s[i + 1]) && std::isupper((unsigned char)s[i - 1]))))
            o += ' ';
        o += (c == '_' || c == '"' || c == '\\') ? ' ' : (char)c;
    }
    return o;
}

// El resultado con el mismo nombre; si no, el primero
const Json* elegir(const Json& lista, const std::string& nombre) {
    if (lista.hijos.empty()) return nullptr;
    for (const Json& j : lista.hijos) if (simple(j["name"].str) == simple(nombre)) return &j;
    return &lista.hijos[0];
}

int colorDominante(const std::vector<unsigned char>& px) {
    double x = 0, y = 0;
    for (size_t i = 0; i + 2 < px.size(); i += 3 * 17) {
        float r = px[i] / 255.f, g = px[i + 1] / 255.f, b = px[i + 2] / 255.f;
        float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
        if (d < .08f) continue;
        float h = mx == r ? std::fmod((g - b) / d + 6, 6.f) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4;
        double a = h * 3.14159265 / 3;
        x += std::cos(a) * d; y += std::sin(a) * d;
    }
    if (x == 0 && y == 0) return 230;
    return ((int)(std::atan2(y, x) * 180 / 3.14159265) + 360) % 360;
}

// Media de los pixeles del rectangulo [x0,x1)x[y0,y1) de una imagen RGB
void promedio(const unsigned char* im, int w, int h, int x0, int y0, int x1, int y1, unsigned char* out) {
    x0 = std::clamp(x0, 0, w - 1); y0 = std::clamp(y0, 0, h - 1);
    x1 = std::clamp(x1, x0 + 1, w); y1 = std::clamp(y1, y0 + 1, h);
    unsigned long long s[3] = {0, 0, 0}, total = 0;
    for (int j = y0; j < y1; ++j)
        for (int i = x0; i < x1; ++i, ++total)
            for (int k = 0; k < 3; ++k) s[k] += im[((size_t)j * w + i) * 3 + k];
    for (int k = 0; k < 3; ++k) out[k] = (unsigned char)(s[k] / total);
}

// Deja la imagen en 2:3 (400x600 como maximo, poca memoria) y la guarda en JPG. Las verticales se recortan;
// las apaisadas y cuadradas (fotogramas, caratulas) se muestran enteras sobre un fondo oscuro de si mismas.
bool guardarPixeles(const unsigned char* im, int w, int h, const std::string& destino, int& matiz, int tope = 400) {
    if (w < 16 || h < 16) return false;
    const bool entera = w * 100 > h * 85;
    const int cw = std::min(w, h * 2 / 3), ch = std::min(h, w * 3 / 2);
    const int x0 = (w - cw) / 2, y0 = (h - ch) / 2;
    const int W = entera ? std::max(400, std::min(tope, w)) : std::min(400, cw), H = W * 3 / 2;
    if (W < 16) return false;
    std::vector<unsigned char> px((size_t)W * H * 3);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            unsigned char* p = &px[((size_t)y * W + x) * 3];
            const int ax = x0 + (int)((long long)x * cw / W), bx = x0 + (int)((long long)(x + 1) * cw / W);
            const int ay = y0 + (int)((long long)y * ch / H), by = y0 + (int)((long long)(y + 1) * ch / H);
            // El fondo se promedia en bloques grandes para que quede borroso
            if (entera) {
                const int b = std::max(1, cw / 14);
                promedio(im, w, h, ax - b, ay - b, bx + b, by + b, p);
                for (int k = 0; k < 3; ++k) p[k] = (unsigned char)(p[k] * 35 / 100);
            } else promedio(im, w, h, ax, ay, bx, by, p);
        }
    if (entera) {
        int fw = W, fh = (int)((long long)h * W / w);
        if (fh > H) { fh = H; fw = (int)((long long)w * H / h); }
        const int ox = (W - fw) / 2, oy = (H - fh) / 2;
        for (int y = 0; y < fh; ++y)
            for (int x = 0; x < fw; ++x)
                promedio(im, w, h, (int)((long long)x * w / fw), (int)((long long)y * h / fh),
                         (int)((long long)(x + 1) * w / fw), (int)((long long)(y + 1) * h / fh),
                         &px[((size_t)(y + oy) * W + x + ox) * 3]);
    }
    matiz = colorDominante(px);
    std::string jpg;
    stbi_write_jpg_to_func([](void* c, void* d, int t) { ((std::string*)c)->append((const char*)d, t); }, &jpg, W, H, 3, px.data(), 88);
    std::ofstream f(fs::u8path(destino), std::ios::binary);
    f << jpg;
    return f.good();
}

bool guardarPortada(const std::string& bytes, const std::string& destino, int& matiz, int tope = 400) {
    int w, h, n;
    unsigned char* im = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 3);
    if (!im) return false;
    const bool ok = guardarPixeles(im, w, h, destino, matiz, tope);
    stbi_image_free(im);
    return ok;
}

std::string leerBytes(const std::string& ruta) {
    std::ifstream f(fs::u8path(ruta), std::ios::binary);
    std::ostringstream o;
    o << f.rdbuf();
    const std::string s = o.str();
    return s.size() > MAXIMO ? std::string() : s;
}

// Minusculas sin tildes ni signos, para comparar titulos
std::string llano(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = s[i];
        if (c < 128) { if (std::isalnum(c)) o += (char)std::tolower(c); continue; }
        if (c == 0xC3 && i + 1 < s.size()) {
            const unsigned char d = (unsigned char)s[++i] | 0x20;     // junta mayusculas y minusculas
            if (d >= 0xA0 && d <= 0xA5) o += 'a';
            else if (d >= 0xA8 && d <= 0xAB) o += 'e';
            else if (d >= 0xAC && d <= 0xAF) o += 'i';
            else if (d == 0xB1) o += 'n';
            else if (d >= 0xB2 && d <= 0xB6) o += 'o';
            else if (d >= 0xB9 && d <= 0xBC) o += 'u';
            continue;
        }
        o += (char)c;
    }
    return o;
}

// Para no poner la ficha de otra cosa: el titulo tiene que parecerse de verdad
bool mismoTitulo(const std::string& buscado, const std::string& hallado) {
    const std::string a = llano(buscado), b = llano(hallado);
    if (a.empty() || b.empty()) return false;
    if (a == b) return true;
    const std::string &corto = a.size() < b.size() ? a : b, &largo = a.size() < b.size() ? b : a;
    return corto.size() >= 4 && corto.size() * 10 >= largo.size() * 6 && largo.find(corto) != std::string::npos;
}

std::string unaLinea(const std::string& texto) {      // maximo ~2000 bytes
    std::string d;
    for (char ch : texto) {
        const bool blanco = (unsigned char)ch <= ' ';
        if (blanco && (d.empty() || d.back() == ' ')) continue;
        d += blanco ? ' ' : ch;
    }
    if (d.size() > 2000) {
        const size_t corte = d.rfind(' ', 2000);
        d.resize(corte == std::string::npos ? 0 : corte);
        d += "...";
    }
    return d;
}

std::string recortar(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n\"'"), b = s.find_last_not_of(" \t\r\n\"'");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

}  // namespace

void Internet::iniciar(const std::string& carpetaDatos, std::function<void()> avisar) {
    dir = carpetaDatos;
    aviso = avisar;
    std::error_code ec;
    fs::create_directories(fs::u8path(dir) / "portadas", ec);
    if (!fs::exists(fs::u8path(dir) / "claves.txt", ec)) {
        std::ofstream f(fs::u8path(dir) / "claves.txt", std::ios::binary);
        f << "# Pega cada clave despues del signo =, guarda y actualiza el launcher (F5 de fabrica).\r\n"
             "# No compartas este archivo.\r\n"
             "# SteamGridDB: steamgriddb.com > Preferences > API\r\n"
             "steamgriddb=\r\n"
             "# RAWG: rawg.io/apidocs > Get API Key\r\n"
             "rawg=\r\n";
    }
    // Quien ya tenia el archivo recibe la linea nueva al final, sin tocar las demas
    if (leerBytes((fs::u8path(dir) / "claves.txt").u8string()).find("tmdb=") == std::string::npos) {
        std::ofstream f(fs::u8path(dir) / "claves.txt", std::ios::binary | std::ios::app);
        f << "\r\n# TMDB (videos): themoviedb.org > Ajustes > API. Sirve la \"API Key\" o el token de lectura\r\n"
             "tmdb=\r\n";
    }
    {
        std::ifstream f(fs::u8path(dir) / "ajustes_portadas.txt", std::ios::binary);
        std::string l;
        while (std::getline(f, l)) {      // id, indice, nombre
            std::istringstream s(l);
            std::string id, n;
            Ajuste a;
            if (!std::getline(s, id, '\t') || !std::getline(s, n, '\t')) continue;
            a.indice = std::atoi(n.c_str());
            std::getline(s, a.nombre);
            ajustes[id] = a;
        }
    }
    claves = leerClaves();
    {
        std::ifstream f(fs::u8path(dir) / "videos.txt", std::ios::binary);
        std::string l;
        while (std::getline(f, l)) {      // id, segundos, ancho, alto
            std::istringstream s(l);
            std::string id;
            DetalleVideo v;
            if (std::getline(s, id, '\t') && s >> v.segundos >> v.ancho >> v.alto) detalles[id] = v;
        }
    }
    std::ifstream f(fs::u8path(dir) / "info.txt", std::ios::binary);
    std::string l;
    while (std::getline(f, l)) {      // id, matiz, anio, portada, datos, genero
        std::istringstream s(l);
        std::string id, v[4];
        Ficha x;
        if (!std::getline(s, id, '\t')) continue;
        bool ok = true;
        for (auto& c : v) ok = ok && (bool)std::getline(s, c, '\t');
        if (!ok) continue;
        std::getline(s, x.genero, '\t');
        std::getline(s, x.descripcion);
        x.matiz = std::atoi(v[0].c_str()); x.anio = std::atoi(v[1].c_str());
        x.portada = std::atoi(v[2].c_str()); x.datos = std::atoi(v[3].c_str());
        // Antes se guardaban cortadas a 400: se vuelven a pedir enteras (sin red queda la corta)
        const size_t n = x.descripcion.size();
        if (x.datos == 1 && n > 340 && n <= 403 && x.descripcion.compare(n - 3, 3, "...") == 0) x.datos = 0;
        fichas[id] = x;
    }
    reintentarNoHallados();
    hilo = std::thread([this] { trabajar(); });
}

// "No encontrado" no es para siempre: TMDB pudo anadir el titulo o el launcher buscar mejor
void Internet::buscarCaratulas(bool si) {
    if (caratulas == si) return;
    caratulas = si;
    for (auto it = intentados.begin(); it != intentados.end();)
        it = it->compare(0, 4, "mus:") == 0 ? intentados.erase(it) : std::next(it);
}

void Internet::reintentarNoHallados(bool musica) {
    auto deMedios = [musica](const std::string& id) { return id.compare(0, 4, "vid:") == 0 || (musica && id.compare(0, 4, "mus:") == 0) || id.compare(0, 4, "arc:") == 0; };
    for (auto& p : fichas) {
        if (!deMedios(p.first)) continue;
        if (p.second.portada == 2) p.second.portada = 0;
        if (p.second.datos == 2) p.second.datos = 0;
    }
    for (auto it = intentados.begin(); it != intentados.end();)
        it = deMedios(*it) ? intentados.erase(it) : std::next(it);
    olvidar = true;
}

void Internet::guardar() const {
    std::ofstream f(fs::u8path(dir) / "info.txt", std::ios::binary);
    for (const auto& p : fichas)
        f << p.first << '\t' << p.second.matiz << '\t' << p.second.anio << '\t' << p.second.portada << '\t'
          << p.second.datos << '\t' << p.second.genero << '\t' << p.second.descripcion << '\n';
}

void Internet::guardarDetalles() const {
    std::ofstream f(fs::u8path(dir) / "videos.txt", std::ios::binary);
    for (const auto& p : detalles)
        f << p.first << '\t' << p.second.segundos << '\t' << p.second.ancho << '\t' << p.second.alto << '\n';
}

Internet::Claves Internet::leerClaves() const {
    Claves c;
    std::ifstream f(fs::u8path(dir) / "claves.txt", std::ios::binary);
    std::string l;
    while (std::getline(f, l)) {
        if (l.compare(0, 3, "\xEF\xBB\xBF") == 0) l.erase(0, 3);
        size_t p = l.find('=');
        if (l.empty() || l[0] == '#' || p == std::string::npos) continue;
        std::string k = recortar(l.substr(0, p)), v = recortar(l.substr(p + 1));
        if (k == "steamgriddb") c.sgdb = v;
        else if (k == "rawg") c.rawg = v;
        else if (k == "tmdb") c.tmdb = v;
    }
    return c;
}

std::string Internet::rutaPortada(const std::string& id, const char* sufijo) const {
    unsigned long long h = 1469598103934665603ull;
    for (unsigned char c : id) h = (h ^ c) * 1099511628211ull;
    char n[32];
    std::snprintf(n, sizeof n, "%016llx%s.jpg", h, sufijo);
    return (fs::u8path(dir) / "portadas" / n).u8string();
}

const Ficha* Internet::ficha(const std::string& id) const {
    auto it = fichas.find(id);
    return it == fichas.end() ? nullptr : &it->second;
}

// Primero la elegida a mano; despues la imagen propia de la carpeta, la descargada y la miniatura
std::string Internet::archivoPortada(const std::string& id) const {
    const auto it = vistas.find(id);
    return it != vistas.end() ? it->second : vistas.emplace(id, buscarPortada(id)).first->second;
}

std::string Internet::buscarPortada(const std::string& id) const {
    std::error_code ec;
    std::string r = rutaPortada(id, "_mia");
    if (fs::exists(fs::u8path(r), ec)) return r;
    r = rutaPortada(id, "_local");
    if (fs::exists(fs::u8path(r), ec)) return r;
    const Ficha* f = ficha(id);
    if (f && f->portada == 1) return rutaPortada(id);
    r = rutaPortada(id, "_fot");
    return fs::exists(fs::u8path(r), ec) ? r : "";
}

void Internet::guardarAjustes() const {
    std::ofstream f(fs::u8path(dir) / "ajustes_portadas.txt", std::ios::binary);
    for (const auto& p : ajustes)
        if (p.second.indice || !p.second.nombre.empty()) f << p.first << '\t' << p.second.indice << '\t' << p.second.nombre << '\n';
}

std::string Internet::nombreBuscado(const std::string& id) const {
    const auto it = ajustes.find(id);
    return it == ajustes.end() ? "" : it->second.nombre;
}

Internet::Trabajo Internet::trabajo(const Pedido& p) {
    Trabajo t;
    t.p = p;
    t.claves = claves;
    t.es = espanol;
    // Los capitulos se buscan con el nombre corregido de su serie
    const std::string de = p.tipo == Pedido::CAPITULO ? p.serie : p.id;
    const auto it = ajustes.find(de);
    if (it != ajustes.end() && !it->second.nombre.empty()) {
        t.p.nombre = it->second.nombre;
        t.p.steam.clear();
        t.p.anio = 0;
        t.libre = true;
    }
    const auto yo = ajustes.find(p.id);
    if (yo != ajustes.end()) t.indice = yo->second.indice;
    return t;
}

void Internet::encolar(Trabajo t, bool delante) {
    std::lock_guard<std::mutex> g(m);
    if (!enCola.insert(t.p.id).second) return;
    if (delante) cola.push_front(t);
    else cola.push_back(t);
    ++faltan;
    hay.notify_one();
}

Pedido Internet::pedidoJuego(const Juego& j) const {
    Pedido p;
    p.id = j.id;
    p.nombre = paraBuscar(j);
    p.steam = j.id.rfind("steam:", 0) == 0 ? j.id.substr(6) : "";
    return p;
}

void Internet::pedir(const std::vector<Juego>& juegos, bool reintentar) {
    claves = leerClaves();
    const bool sgdb = !claves.sgdb.empty(), rawg = !claves.rawg.empty();
    conClaves = sgdb || rawg || !claves.tmdb.empty();
    ultimo = BIEN;
    if (reintentar) {
        olvidar = true;
        intentados.clear();
        vistas.clear();
        std::error_code ec;
        for (auto& p : fichas) {
            if (p.second.portada == 2) p.second.portada = 0;
            if (p.second.datos == 2) p.second.datos = 0;
        }
    }
    for (const Juego& j : juegos) {
        Ficha& f = fichas[j.id];
        std::error_code ec;
        if (f.portada == 1 && !fs::exists(fs::u8path(rutaPortada(j.id)), ec)) f.portada = 0;
        Trabajo t = trabajo(pedidoJuego(j));
        t.portada = sgdb && !f.portada;
        t.datos = rawg && !f.datos;
        if (t.portada || t.datos) encolar(t, false);
    }
}

void Internet::pedirMedio(const Pedido& p) {
    if (!intentados.insert(p.id).second) return;
    std::error_code ec;
    Ficha& f = fichas[p.id];
    if (f.portada == 1 && !fs::exists(fs::u8path(rutaPortada(p.id)), ec)) f.portada = 0;
    Trabajo t = trabajo(p);
    // La imagen propia de la carpeta: se rehace si cambio
    const fs::path local = fs::u8path(rutaPortada(p.id, "_local"));
    if (p.poster.empty()) fs::remove(local, ec);
    const bool rehacer = !p.poster.empty() &&
        (!fs::exists(local, ec) || fs::last_write_time(fs::u8path(p.poster), ec) > fs::last_write_time(local, ec));
    const bool sinImagen = p.poster.empty() && f.portada != 1 && !fs::exists(fs::u8path(rutaPortada(p.id, "_mia")), ec);
    const bool album = p.tipo == Pedido::ALBUM;
    const bool enLinea = p.tipo != Pedido::ARCHIVO && !album && !claves.tmdb.empty();
    t.portada = enLinea && sinImagen && !f.portada;
    t.datos = enLinea && !f.datos;
    // De un album solo se pregunta fuera si no trae caratula y se sabe de quien es
    if (album) t.portada = caratulas && sinImagen && !f.portada && !p.nombre.empty() && !p.artista.empty() &&
                           !fs::exists(fs::u8path(rutaPortada(p.id, "_fot")), ec);
    t.video = p.tipo != Pedido::SERIE && !album && !p.archivo.empty() && (esVideo(p.archivo) || esAudio(p.archivo)) && !detalles.count(p.id);
    if (t.portada || t.datos || rehacer || t.video ||
        (sinImagen && !p.archivo.empty() && !fs::exists(fs::u8path(rutaPortada(p.id, "_fot")), ec)))
        encolar(t, true);           // lo que se esta mirando va primero
}

bool Internet::ponerPortada(const std::string& id, const std::string& imagen) {
    int matiz = 230;
    if (!guardarPortada(leerBytes(imagen), rutaPortada(id, "_mia"), matiz)) return false;
    fichas[id].matiz = matiz;
    vistas.clear();
    guardar();
    return true;
}

bool Internet::tienePortadaPropia(const std::string& id) const {
    std::error_code ec;
    return fs::exists(fs::u8path(rutaPortada(id, "_mia")), ec);
}

// La siguiente portada en linea. Lo que ya se ve se queda hasta que llegue la nueva
bool Internet::otraPortada(Pedido p) {
    claves = leerClaves();
    if (p.tipo == Pedido::ARCHIVO || (p.tipo != Pedido::ALBUM && (p.tipo == Pedido::JUEGO ? claves.sgdb.empty() : claves.tmdb.empty()))) return false;
    ++ajustes[p.id].indice;
    guardarAjustes();
    olvidar = true;
    Trabajo t = trabajo(p);
    t.portada = true;
    t.otra = true;
    encolar(t, true);
    return true;
}

bool Internet::buscarComo(Pedido p, const std::string& nombre) {
    claves = leerClaves();
    if (p.tipo == Pedido::ARCHIVO ||
        (p.tipo != Pedido::ALBUM && (p.tipo == Pedido::JUEGO ? claves.sgdb.empty() && claves.rawg.empty() : claves.tmdb.empty())))
        return false;
    ajustes[p.id].nombre = nombre;
    ajustes[p.id].indice = 0;
    guardarAjustes();
    std::error_code ec;
    fs::remove(fs::u8path(rutaPortada(p.id, "_mia")), ec);
    reiniciar(p);
    return true;
}

// Quita la imagen elegida; solo vuelve a descargar si se habia cambiado la busqueda
void Internet::restaurar(Pedido p) {
    claves = leerClaves();
    std::error_code ec;
    fs::remove(fs::u8path(rutaPortada(p.id, "_mia")), ec);
    vistas.clear();
    intentados.erase(p.id);
    if (!ajustes.erase(p.id)) return;
    guardarAjustes();
    reiniciar(p);
}

void Internet::borrar(const std::string& id) {
    std::error_code ec;
    for (const char* s : {"", "_local", "_min", "_fot"}) fs::remove(fs::u8path(rutaPortada(id, s)), ec);
    intentados.erase(id);
    vistas.clear();
    if (fichas.erase(id)) guardar();
}

void Internet::reiniciar(const Pedido& p) {
    borrar(p.id);
    olvidar = true;
    if (p.tipo == Pedido::ALBUM && !nombreBuscado(p.id).empty()) {      // pedido a mano: aunque no se busque solo
        intentados.insert(p.id);
        Trabajo t = trabajo(p);
        t.portada = true;
        encolar(t, true);
        return;
    }
    if (p.tipo != Pedido::JUEGO) { pedirMedio(p); return; }
    Trabajo t = trabajo(p);
    t.portada = !claves.sgdb.empty();
    t.datos = !claves.rawg.empty();
    if (t.portada || t.datos) encolar(t, true);
}

bool Internet::recoger(bool* cambiaImagen) {
    std::vector<Resultado> r;
    {
        std::lock_guard<std::mutex> g(m);
        r.swap(listos);
    }
    if (!r.empty()) vistas.clear();
    bool videoNuevo = false;
    for (const Resultado& x : r) {
        if (x.video.segundos || x.video.ancho) { detalles[x.id] = x.video; videoNuevo = true; }
        Ficha& f = fichas[x.id];
        if (x.f.portada) { f.portada = x.f.portada; f.matiz = x.f.matiz; }
        else if (x.f.matiz >= 0 && f.portada != 1 && !tienePortadaPropia(x.id)) f.matiz = x.f.matiz;
        if (x.f.datos) { f.datos = x.f.datos; f.anio = x.f.anio; f.genero = x.f.genero; f.descripcion = x.f.descripcion; }
        if (x.imagen && cambiaImagen) *cambiaImagen = true;
    }
    if (!r.empty()) guardar();
    if (videoNuevo) guardarDetalles();
    return !r.empty();
}

void Internet::parar() {
    salir = true;
    { std::lock_guard<std::mutex> g(m); }
    hay.notify_one();
    if (hilo.joinable()) hilo.join();
    recoger();
}

void Internet::trabajar() {
    prepararHiloMiniaturas();
    bool sgdbMal = false, rawgMal = false, tmdbMal = false;
    std::string sgdbUsada, rawgUsada, tmdbUsada;
    while (!salir) {
        Trabajo t;
        {
            std::unique_lock<std::mutex> g(m);
            hay.wait(g, [this] { return salir || !cola.empty(); });
            if (salir) return;
            t = cola.front();
            cola.pop_front();
        }
        // Si el usuario cambio una clave que fallaba, se vuelve a probar
        if (t.claves.sgdb != sgdbUsada) { sgdbMal = false; sgdbUsada = t.claves.sgdb; }
        if (t.claves.rawg != rawgUsada) { rawgMal = false; rawgUsada = t.claves.rawg; }
        if (t.claves.tmdb != tmdbUsada) { tmdbMal = false; tmdbUsada = t.claves.tmdb; }

        if (olvidar.exchange(false)) { fallosMusica = 0; sgdbMal = rawgMal = tmdbMal = false; series.clear(); respuestas.clear(); }
        Resultado r;
        r.id = t.p.id;
        bool red = true, enLinea = false;
        if (t.p.tipo == Pedido::JUEGO) {
            if (t.portada && !sgdbMal) { enLinea = true; red = bajarPortada(t, r.f); }
            if (red && t.datos && !rawgMal) { enLinea = true; red = bajarDatos(t, r.f); }
        } else if (t.p.tipo == Pedido::ALBUM) {
            if (!t.soloRed) miniatura(t, r);
            if (t.portada && (t.otra || t.libre || !r.imagen)) {
                std::unique_lock<std::mutex> g(m);
                if (!t.soloRed && !cola.empty()) {       // primero, lo que no necesita internet
                    t.soloRed = true;
                    cola.push_back(t);
                    if (r.imagen) listos.push_back(r);
                    continue;
                }
                g.unlock();
                bajarCaratula(t, r.f);
                if (!r.f.portada && ++t.intentos < 4 && fallosMusica < 8 && !salir) {      // ocupado: detras de lo demas
                    t.soloRed = true;
                    g.lock();
                    cola.push_back(t);
                    if (r.imagen) listos.push_back(r);
                    continue;
                }
            }
        } else {
            if ((t.portada || t.datos) && !tmdbMal) { enLinea = true; bajarMedio(t, r, red); }
            miniatura(t, r);
        }
        if (ultimo == CLAVE_SGDB) sgdbMal = true;
        if (ultimo == CLAVE_RAWG) rawgMal = true;
        if (ultimo == CLAVE_TMDB) tmdbMal = true;
        if (t.otra && r.f.portada == 2) r.f.portada = 0;          // no habia otra: se queda la anterior
        if ((t.otra || (t.libre && t.p.tipo == Pedido::ALBUM)) && r.f.portada == 1) {   // pedida a mano: pasa por delante de la imagen elegida o de la carpeta
            std::error_code ec;
            const fs::path mia = fs::u8path(rutaPortada(t.p.id, "_mia"));
            if (!t.p.poster.empty() || fs::exists(mia, ec))
                fs::copy_file(fs::u8path(rutaPortada(t.p.id)), mia, fs::copy_options::overwrite_existing, ec);
        }
        if (r.f.portada == 1) r.imagen = true;
        {
            std::lock_guard<std::mutex> g(m);
            if (r.f.portada || r.f.datos || r.imagen || r.f.matiz >= 0 || r.video.segundos || r.video.ancho) listos.push_back(r);
            enCola.erase(t.p.id);
            --faltan;
            if (!red) {                                   // sin internet: se reintenta con F5 o al reabrir
                ultimo = SIN_RED;
                for (auto it = cola.begin(); it != cola.end();) {
                    if (it->p.tipo == Pedido::JUEGO) { enCola.erase(it->p.id); it = cola.erase(it); --faltan; }
                    else if (it->p.tipo == Pedido::ALBUM) ++it;                  // lleva su propia cuenta de fallos
                    else { it->portada = it->datos = false; ++it; }      // las miniaturas no necesitan red
                }
            }
        }
        aviso();
        if (enLinea) std::this_thread::sleep_for(std::chrono::milliseconds(300));   // sin saturar los servicios
    }
}

// Imagen propia de la carpeta o, si no hay otra cosa, un fotograma del video (o lo que sepa mostrar Windows)
void Internet::miniatura(const Trabajo& t, Resultado& r) {
    std::error_code ec;
    int matiz = -1;
    const bool local = !t.p.poster.empty() && !t.otra;
    if (local && guardarPortada(leerBytes(t.p.poster), rutaPortada(t.p.id, "_local"), matiz)) { r.imagen = true; r.f.matiz = matiz; }
    if (t.p.archivo.empty()) return;
    const bool falta = !local && r.f.portada != 1 && !fs::exists(fs::u8path(rutaPortada(t.p.id, "_fot")), ec) &&
                       !fs::exists(fs::u8path(rutaPortada(t.p.id)), ec);
    const bool audio = esAudio(t.p.archivo), video = audio || esVideo(t.p.archivo);   // del audio, solo la duracion
    if (!falta && !(video && t.video)) return;
    std::vector<unsigned char> rgb;
    int w = 0, h = 0;
    DetalleVideo d;
    if (video) mirarVideo(t.p.archivo, d, falta && !audio ? &rgb : nullptr, w, h);
    r.video = d;
    if (!falta) return;
    bool hallada = !rgb.empty() || miniaturaSistema(t.p.archivo, rgb, w, h);
    for (const std::string& otra : t.p.mas) hallada = hallada || miniaturaSistema(otra, rgb, w, h);
    if (!hallada) return;
    if (guardarPixeles(rgb.data(), w, h, rutaPortada(t.p.id, "_fot"), matiz, 560)) {
        r.imagen = true;
        r.f.matiz = matiz;
        fs::remove(fs::u8path(rutaPortada(t.p.id, "_min")), ec);      // la miniatura de versiones anteriores
    }
}

// Caratula de un album: MusicBrainz dice cual es y Cover Art Archive tiene la imagen. No hace falta clave
void Internet::bajarCaratula(const Trabajo& t, Ficha& f) {
    static const char* AGENTE = "GameLauncher/1.0";
    if (fallosMusica >= 8) return;                       // no responde: se deja para otra vez
    // MusicBrainz admite una consulta por segundo
    static std::chrono::steady_clock::time_point ultima;
    auto preguntar = [&](const std::string& consulta) {
        const std::string url = base("VIZ_MB", "https://musicbrainz.org/ws/2") + "/release-group?fmt=json&limit=15&query=" + codificar(consulta);
        Respuesta r;
        for (int i = 0; i < 2 && !salir; ++i) {
            const auto toca = ultima + std::chrono::milliseconds(i || t.intentos ? 3000 : 1100);
            while (!salir && std::chrono::steady_clock::now() < toca) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            ultima = std::chrono::steady_clock::now();
            r = http(url, {"Accept: application/json"}, nullptr, AGENTE);
            if (r.estado != 503 && r.estado != 429) break;
        }
        return r;
    };
    auto sinSignos = [](std::string s) {                 // lo que tiene significado en la busqueda
        for (char& c : s) if (std::string("\"\\+-!(){}[]^~*?:/&|").find(c) != std::string::npos) c = ' ';
        return s;
    };
    // "Discovery (Deluxe Edition) [CD1]" -> "Discovery"
    std::string album = t.p.nombre;
    for (const char* c : {" (", " ["}) {
        const size_t p = album.find(c);
        if (p != std::string::npos && p > 0) album.resize(p);
    }
    const std::string consulta = t.libre ? sinSignos(t.p.nombre)
        : "releasegroup:\"" + sinSignos(album) + "\" AND artist:\"" + sinSignos(t.p.artista) + "\"";
    const Respuesta r = preguntar(consulta);
    if (r.estado != 200) { ++fallosMusica; return; }
    fallosMusica = 0;
    const Json j = Json::leer(r.cuerpo);
    std::vector<std::string> iguales, parecidos;
    for (const Json& g : j["release-groups"].hijos) {
        const std::string id = g["id"].str, titulo = g["title"].str;
        if (id.size() != 36 || id.find_first_not_of("0123456789abcdef-") != std::string::npos) continue;
        if (t.libre) { iguales.push_back(id); continue; }
        std::string todos;
        bool suyo = false;
        for (const Json& a : g["artist-credit"].hijos) {
            todos += a["name"].str;
            suyo = suyo || mismoTitulo(t.p.artista, a["name"].str) || mismoTitulo(t.p.artista, a["artist"]["name"].str);
        }
        if (!suyo && !mismoTitulo(t.p.artista, todos)) continue;
        if (llano(titulo) == llano(album) || llano(titulo) == llano(t.p.nombre)) iguales.push_back(id);
        else if (mismoTitulo(album, titulo)) parecidos.push_back(id);
    }
    iguales.insert(iguales.end(), parecidos.begin(), parecidos.end());
    const size_t n = std::min<size_t>(iguales.size(), 6);
    bool dudas = false;
    for (size_t i = 0; i < n && !salir; ++i) {
        const Respuesta img = http(base("VIZ_CAA", "https://coverartarchive.org") + "/release-group/" + iguales[(i + (size_t)t.indice) % n] + "/front-500",
                                   {}, nullptr, AGENTE);
        int matiz = 230;
        if (img.estado == 200 && guardarPortada(img.cuerpo, rutaPortada(t.p.id), matiz, 560)) { f.portada = 1; f.matiz = matiz; return; }
        if (img.estado != 404 && img.estado != 200) dudas = true;      // un fallo del servicio no es "no existe"
    }
    if (!dudas && !salir) f.portada = 2;
}

// Una consulta a TMDB; las repetidas de una misma sesion salen de memoria
int Internet::tmdb(const std::string& camino, const std::string& parametros, const Trabajo& t, Json& j) {
    std::string url = base("VIZ_TMDB", "https://api.themoviedb.org/3") + camino + "?" + parametros;
    const auto guardada = respuestas.find(url);
    if (guardada != respuestas.end()) { j = Json::leer(guardada->second); return 200; }
    std::vector<std::string> cab;
    std::string completa = url;
    if (t.claves.tmdb.size() > 40) cab.push_back("Authorization: Bearer " + t.claves.tmdb);
    else completa += "&api_key=" + codificar(t.claves.tmdb);
    const Respuesta r = http(completa, cab);
    if (r.estado == 401 || r.estado == 403) ultimo = CLAVE_TMDB;
    if (r.estado == 200) {
        j = Json::leer(r.cuerpo);
        if (respuestas.size() > 200) respuestas.clear();
        respuestas[url] = r.cuerpo;
    }
    return r.estado;
}

void Internet::bajarMedio(const Trabajo& t, Resultado& r, bool& red) {
    const std::string idioma = std::string("language=") + (t.es ? "es-MX" : "en-US");
    const std::string imagenes = base("VIZ_TMDBIMG", "https://image.tmdb.org/t/p");
    Ficha& f = r.f;
    auto sin = [&](int e) {                 // true si hay que dejarlo aqui
        if (e == 200 || e == 404) return false;
        if (e == 0) red = false;
        return true;
    };
    auto noExiste = [&] { if (t.portada) f.portada = 2; if (t.datos) f.datos = 2; };
    auto bajar = [&](const std::string& camino, const char* tam) {
        if (camino.empty()) { f.portada = 2; return; }
        const Respuesta img = http(imagenes + "/" + tam + camino, {});
        if (img.estado == 0) { red = false; return; }
        int matiz = 230;
        if (img.estado == 200 && guardarPortada(img.cuerpo, rutaPortada(t.p.id), matiz)) { f.portada = 1; f.matiz = matiz; }
        else f.portada = 2;
    };
    // El resultado cuyo titulo coincide; uno escrito a mano acepta el primero
    auto elegirResultado = [&](const Json& lista, const char* campo, const char* original) -> const Json* {
        for (const Json& x : lista.hijos)
            if (llano(x[campo].str) == llano(t.p.nombre) || llano(x[original].str) == llano(t.p.nombre)) return &x;
        if (!t.p.exacto || t.libre)
            for (const Json& x : lista.hijos)
                if (mismoTitulo(t.p.nombre, x[campo].str) || mismoTitulo(t.p.nombre, x[original].str)) return &x;
        return t.libre && !lista.hijos.empty() ? &lista.hijos[0] : nullptr;
    };
    // La portada numero "indice" entre las que tiene TMDB (0 = la principal)
    auto variante = [&](const std::string& camino, const char* lista, const std::string& principal) -> std::string {
        if (!t.indice) return principal;
        Json j;
        if (sin(tmdb(camino, "include_image_language=es,en,null", t, j))) return "";
        std::vector<std::string> v;
        if (!principal.empty()) v.push_back(principal);
        for (const Json& x : j[lista].hijos) if (x["file_path"].str != principal) v.push_back(x["file_path"].str);
        return v.empty() ? "" : v[t.indice % v.size()];
    };
    std::string buscado = t.p.nombre;               // "Serie - Subtitulo" se busca sin el guion suelto
    for (size_t g; (g = buscado.find(" - ")) != std::string::npos;) buscado.replace(g, 3, " ");
    const std::string consulta = "query=" + codificar(buscado) + "&include_adult=false&" + idioma;

    if (t.p.tipo == Pedido::PELICULA) {
        Json b;
        int e = tmdb("/search/movie", consulta + (t.p.anio ? "&year=" + std::to_string(t.p.anio) : ""), t, b);
        if (sin(e)) return;
        const Json* x = elegirResultado(b["results"], "title", "original_title");
        if (!x) { noExiste(); return; }
        const long long id = (long long)(*x)["id"].num;
        Json d;
        if (sin(tmdb("/movie/" + std::to_string(id), idioma, t, d))) return;
        if (t.datos) {
            std::string texto = d["overview"].str;
            if (texto.empty()) {
                Json en;
                if (!sin(tmdb("/movie/" + std::to_string(id), "language=en-US", t, en))) texto = en["overview"].str;
            }
            f.datos = 1;
            f.anio = std::atoi(d["release_date"].str.c_str());
            if (!d["genres"].hijos.empty()) f.genero = d["genres"].hijos[0]["name"].str;
            f.descripcion = unaLinea(texto);
        }
        if (t.portada) bajar(variante("/movie/" + std::to_string(id) + "/images", "posters", d["poster_path"].str), "w500");
        return;
    }

    // Serie (tambien para saber de que serie es un capitulo)
    const std::string claveSerie = llano(t.p.nombre) + "|" + std::to_string(t.p.anio);
    auto it = series.find(claveSerie);
    Json detalles;
    if (it == series.end()) {
        Json b;
        int e = tmdb("/search/tv", consulta + (t.p.anio ? "&first_air_date_year=" + std::to_string(t.p.anio) : ""), t, b);
        if (sin(e)) return;
        const Json* x = elegirResultado(b["results"], "name", "original_name");
        Serie s;
        if (x) s.id = (long long)(*x)["id"].num;
        // TMDB encuentra la serie pero devuelve el titulo en espanol y el original (p. ej. en japones):
        // el nombre del archivo puede ser el ingles o uno alternativo, como el romaji
        if (!s.id && t.es) {
            Json en;
            if (sin(tmdb("/search/tv", "query=" + codificar(buscado) + "&include_adult=false&language=en-US", t, en))) return;
            if (const Json* y = elegirResultado(en["results"], "name", "original_name")) s.id = (long long)(*y)["id"].num;
        }
        int mirados = 0;
        for (const Json& c : b["results"].hijos) {
            if (s.id || mirados++ >= 3) break;
            const long long otro = (long long)c["id"].num;
            Json alt;
            if (sin(tmdb("/tv/" + std::to_string(otro) + "/alternative_titles", "language=en-US", t, alt))) return;
            for (const Json& a : alt["results"].hijos)
                if (llano(a["title"].str) == llano(t.p.nombre)) { s.id = otro; break; }
        }
        // Un nombre largo con un solo resultado no deja dudas, aunque figure con otro titulo
        if (!s.id && b["results"].hijos.size() == 1 && std::count(buscado.begin(), buscado.end(), ' ') >= 3)
            s.id = (long long)b["results"].hijos.front()["id"].num;
        it = series.emplace(claveSerie, s).first;
    }
    Serie& s = it->second;
    if (!s.id) { noExiste(); return; }
    const std::string ruta = "/tv/" + std::to_string(s.id);
    if (sin(tmdb(ruta, idioma, t, detalles))) return;
    if (s.temporadas.empty())
        for (const Json& x : detalles["seasons"].hijos)
            if ((int)x["season_number"].num > 0)
                s.temporadas.push_back({(int)x["season_number"].num, (int)x["episode_count"].num});
    std::sort(s.temporadas.begin(), s.temporadas.end());

    if (t.p.tipo == Pedido::SERIE) {
        if (t.datos) {
            std::string texto = detalles["overview"].str;
            if (texto.empty()) {
                Json en;
                if (!sin(tmdb(ruta, "language=en-US", t, en))) texto = en["overview"].str;
            }
            f.datos = 1;
            f.anio = std::atoi(detalles["first_air_date"].str.c_str());
            if (!detalles["genres"].hijos.empty()) f.genero = detalles["genres"].hijos[0]["name"].str;
            f.descripcion = unaLinea(texto);
        }
        if (t.portada) bajar(variante(ruta + "/images", "posters", detalles["poster_path"].str), "w500");
        return;
    }

    // Capitulo. Sin temporada indicada la numeracion es corrida: se cuenta a traves de las temporadas
    int temporada = t.p.temporada, numero = t.p.capitulo, posicion = -1;
    if (!temporada) {
        temporada = 1;
        int resto = numero;
        for (const auto& par : s.temporadas) {
            temporada = par.first;
            if (resto <= par.second) break;
            resto -= par.second;
        }
        posicion = resto - 1;
    }
    Json lista;
    const std::string camino = ruta + "/season/" + std::to_string(temporada);
    if (sin(tmdb(camino, idioma, t, lista))) return;
    const Json* cap = nullptr;
    const std::vector<Json>& todos = lista["episodes"].hijos;
    if (posicion >= 0) { if (posicion < (int)todos.size()) cap = &todos[posicion]; }
    else for (const Json& x : todos) if ((int)x["episode_number"].num == numero) cap = &x;
    if (!cap) { noExiste(); return; }
    if (t.datos) {
        std::string texto = (*cap)["overview"].str;
        if (texto.empty() && t.es) {
            Json en;
            if (!sin(tmdb(camino, "language=en-US", t, en)))
                for (const Json& x : en["episodes"].hijos)
                    if (x["episode_number"].num == (*cap)["episode_number"].num) texto = x["overview"].str;
        }
        f.datos = 1;
        f.anio = std::atoi((*cap)["air_date"].str.c_str());
        f.genero = unaLinea((*cap)["name"].str);
        f.descripcion = unaLinea(texto);
    }
    if (t.portada)
        bajar(variante(camino + "/episode/" + std::to_string((long long)(*cap)["episode_number"].num) + "/images",
                       "stills", (*cap)["still_path"].str), "w780");
}

// Devuelven false solo si no hay conexion
bool Internet::bajarPortada(const Trabajo& t, Ficha& f) {
    std::string api = base("VIZ_SGDB", "https://www.steamgriddb.com/api/v2");
    std::vector<std::string> cab = {"Authorization: Bearer " + t.claves.sgdb};
    const std::string filtro = "?dimensions=600x900&types=static&mimes=image/png,image/jpeg";

    auto pedirJson = [&](const std::string& url, Json& j) -> int {
        Respuesta r = http(url, cab);
        if (r.estado == 401 || r.estado == 403) ultimo = CLAVE_SGDB;
        if (r.estado == 200) j = Json::leer(r.cuerpo);
        return r.estado;
    };

    Json j;
    int e = 0;
    if (!t.p.steam.empty()) {
        e = pedirJson(api + "/grids/steam/" + t.p.steam + filtro, j);
        if (e != 200 && e != 404) return e != 0;
    }
    if (j["data"].hijos.empty()) {                        // por nombre
        Json b;
        e = pedirJson(api + "/search/autocomplete/" + codificar(t.p.nombre), b);
        if (e != 200 && e != 404) return e != 0;
        const Json* juego = elegir(b["data"], t.p.nombre);
        if (!juego) { f.portada = 2; return true; }
        j = Json();
        e = pedirJson(api + "/grids/game/" + std::to_string((long long)(*juego)["id"].num) + filtro, j);
        if (e != 200 && e != 404) return e != 0;
    }
    if (j["data"].hijos.empty()) { f.portada = 2; return true; }
    Respuesta img = http(j["data"].hijos[(size_t)t.indice % j["data"].hijos.size()]["url"].str, {});
    if (img.estado != 200) return img.estado != 0;
    int matiz = 230;
    if (guardarPortada(img.cuerpo, rutaPortada(t.p.id), matiz)) { f.portada = 1; f.matiz = matiz; }
    else f.portada = 2;
    return true;
}

bool Internet::bajarDatos(const Trabajo& t, Ficha& f) {
    std::string api = base("VIZ_RAWG", "https://api.rawg.io/api/games");
    std::string clave = "key=" + codificar(t.claves.rawg);
    auto pedirJson = [&](const std::string& url, Json& j) -> int {
        Respuesta r = http(url, {});
        if (r.estado == 401 || r.estado == 403) ultimo = CLAVE_RAWG;
        if (r.estado == 200) j = Json::leer(r.cuerpo);
        return r.estado;
    };
    Json b;
    int e = pedirJson(api + "?" + clave + "&page_size=10&search=" + codificar(t.p.nombre), b);
    if (e != 200) return e != 0;
    // Solo si el nombre coincide: una descripcion de otro juego confunde
    const Json* juego = elegir(b["results"], t.p.nombre);
    std::string buscado = simple(t.p.nombre), hallado = juego ? simple((*juego)["name"].str) : "";
    if (hallado.empty() || (!t.libre && hallado.find(buscado) == std::string::npos && buscado.find(hallado) == std::string::npos)) {
        f.datos = 2;
        return true;
    }
    Json j;                                               // la descripcion va en la ficha del juego
    e = pedirJson(api + "/" + std::to_string((long long)(*juego)["id"].num) + "?" + clave, j);
    if (e != 200) return e != 0;
    f.datos = 1;
    f.anio = std::atoi(j["released"].str.c_str());
    for (const Json& g : j["genres"].hijos)               // "Indie" solo si no hay otro
        if (f.genero.empty() || f.genero == "Indie") f.genero = g["name"].str;
    f.descripcion = unaLinea(j["description_raw"].str);
    return true;
}

void Internet::abrirClaves() const {
#ifdef _WIN32
    std::wstring ruta = L"\"" + (fs::u8path(dir) / "claves.txt").make_preferred().wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"notepad.exe", ruta.c_str(), nullptr, SW_SHOWNORMAL);
#endif
}
