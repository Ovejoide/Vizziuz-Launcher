#include "internet.h"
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

// Recorta a 2:3, reduce a 400x600 como maximo (poca memoria) y guarda en JPG
bool guardarPortada(const std::string& bytes, const std::string& destino, int& matiz) {
    int w, h, n;
    unsigned char* im = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 3);
    if (!im) return false;
    int cw = std::min(w, h * 2 / 3), ch = std::min(h, w * 3 / 2);
    int x0 = (w - cw) / 2, y0 = (h - ch) / 2;
    int W = std::min(400, cw), H = W * 3 / 2;
    bool ok = W >= 16 && H <= h;
    std::vector<unsigned char> px(ok ? (size_t)W * H * 3 : 0);
    for (int y = 0; ok && y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int ax = x0 + (int)((long long)x * cw / W), bx = x0 + (int)((long long)(x + 1) * cw / W);
            int ay = y0 + (int)((long long)y * ch / H), by = y0 + (int)((long long)(y + 1) * ch / H);
            bx = std::min(w, std::max(bx, ax + 1)); by = std::min(h, std::max(by, ay + 1));
            unsigned s[3] = {0, 0, 0}, total = 0;
            for (int j = ay; j < by; ++j)
                for (int i = ax; i < bx; ++i, ++total)
                    for (int k = 0; k < 3; ++k) s[k] += im[((size_t)j * w + i) * 3 + k];
            for (int k = 0; k < 3; ++k) px[((size_t)y * W + x) * 3 + k] = (unsigned char)(s[k] / total);
        }
    stbi_image_free(im);
    if (!ok) return false;
    matiz = colorDominante(px);
    std::string jpg;
    stbi_write_jpg_to_func([](void* c, void* d, int t) { ((std::string*)c)->append((const char*)d, t); }, &jpg, W, H, 3, px.data(), 88);
    std::ofstream f(fs::u8path(destino), std::ios::binary);
    f << jpg;
    return f.good();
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
        f << "# Pega cada clave despues del signo =, guarda y pulsa F5 en el launcher.\r\n"
             "# No compartas este archivo.\r\n"
             "# SteamGridDB: steamgriddb.com > Preferences > API\r\n"
             "steamgriddb=\r\n"
             "# RAWG: rawg.io/apidocs > Get API Key\r\n"
             "rawg=\r\n";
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
        fichas[id] = x;
    }
    hilo = std::thread([this] { trabajar(); });
}

void Internet::guardar() const {
    std::ofstream f(fs::u8path(dir) / "info.txt", std::ios::binary);
    for (const auto& p : fichas)
        f << p.first << '\t' << p.second.matiz << '\t' << p.second.anio << '\t' << p.second.portada << '\t'
          << p.second.datos << '\t' << p.second.genero << '\t' << p.second.descripcion << '\n';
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
    }
    return c;
}

std::string Internet::rutaPortada(const std::string& id) const {
    unsigned long long h = 1469598103934665603ull;
    for (unsigned char c : id) h = (h ^ c) * 1099511628211ull;
    char n[24];
    std::snprintf(n, sizeof n, "%016llx.jpg", h);
    return (fs::u8path(dir) / "portadas" / n).u8string();
}

const Ficha* Internet::ficha(const std::string& id) const {
    auto it = fichas.find(id);
    return it == fichas.end() ? nullptr : &it->second;
}

std::string Internet::archivoPortada(const std::string& id) const {
    const Ficha* f = ficha(id);
    return f && f->portada == 1 ? rutaPortada(id) : "";
}

void Internet::pedir(const std::vector<Juego>& juegos, bool reintentar) {
    Claves c = leerClaves();
    bool sgdb = !c.sgdb.empty(), rawg = !c.rawg.empty();
    conClaves = sgdb || rawg;
    ultimo = BIEN;
    if (reintentar) olvidar = true;
    std::lock_guard<std::mutex> g(m);
    for (const Juego& j : juegos) {
        Ficha& f = fichas[j.id];
        if (reintentar && f.portada == 2) f.portada = 0;
        if (reintentar && f.datos == 2) f.datos = 0;
        std::error_code ec;
        if (f.portada == 1 && !fs::exists(fs::u8path(rutaPortada(j.id)), ec)) f.portada = 0;
        Trabajo t{j.id, paraBuscar(j), j.id.rfind("steam:", 0) == 0 ? j.id.substr(6) : "",
                  sgdb && !f.portada, rawg && !f.datos, c};
        if ((t.portada || t.datos) && enCola.insert(j.id).second) { cola.push_back(t); ++faltan; }
    }
    hay.notify_one();
}

bool Internet::recoger() {
    std::vector<Resultado> r;
    {
        std::lock_guard<std::mutex> g(m);
        r.swap(listos);
    }
    for (const Resultado& x : r) {
        Ficha& f = fichas[x.id];
        if (x.f.portada) { f.portada = x.f.portada; f.matiz = x.f.matiz; }
        if (x.f.datos) { f.datos = x.f.datos; f.anio = x.f.anio; f.genero = x.f.genero; f.descripcion = x.f.descripcion; }
    }
    if (!r.empty()) guardar();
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
    bool sgdbMal = false, rawgMal = false;
    std::string sgdbUsada, rawgUsada;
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

        if (olvidar.exchange(false)) { sgdbMal = rawgMal = false; }
        Resultado r{t.id, Ficha()};
        bool red = true;
        if (t.portada && !sgdbMal) red = bajarPortada(t, r.f);
        if (red && t.datos && !rawgMal) red = bajarDatos(t, r.f);
        if (ultimo == CLAVE_SGDB) sgdbMal = true;
        if (ultimo == CLAVE_RAWG) rawgMal = true;
        {
            std::lock_guard<std::mutex> g(m);
            if (r.f.portada || r.f.datos) listos.push_back(r);
            enCola.erase(t.id);
            --faltan;
            if (!red) {                                   // sin internet: se reintenta con F5 o al reabrir
                ultimo = SIN_RED;
                cola.clear(); enCola.clear(); faltan = 0;
            }
        }
        aviso();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));   // sin saturar los servicios
    }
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
    if (!t.steam.empty()) {
        e = pedirJson(api + "/grids/steam/" + t.steam + filtro, j);
        if (e != 200 && e != 404) return e != 0;
    }
    if (j["data"].hijos.empty()) {                        // por nombre
        Json b;
        e = pedirJson(api + "/search/autocomplete/" + codificar(t.nombre), b);
        if (e != 200 && e != 404) return e != 0;
        const Json* juego = elegir(b["data"], t.nombre);
        if (!juego) { f.portada = 2; return true; }
        j = Json();
        e = pedirJson(api + "/grids/game/" + std::to_string((long long)(*juego)["id"].num) + filtro, j);
        if (e != 200 && e != 404) return e != 0;
    }
    if (j["data"].hijos.empty()) { f.portada = 2; return true; }
    Respuesta img = http(j["data"].hijos[0]["url"].str, {});
    if (img.estado != 200) return img.estado != 0;
    int matiz = 230;
    if (guardarPortada(img.cuerpo, rutaPortada(t.id), matiz)) { f.portada = 1; f.matiz = matiz; }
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
    int e = pedirJson(api + "?" + clave + "&page_size=10&search=" + codificar(t.nombre), b);
    if (e != 200) return e != 0;
    // Solo si el nombre coincide: una descripcion de otro juego confunde
    const Json* juego = elegir(b["results"], t.nombre);
    std::string buscado = simple(t.nombre), hallado = juego ? simple((*juego)["name"].str) : "";
    if (hallado.empty() || (hallado.find(buscado) == std::string::npos && buscado.find(hallado) == std::string::npos)) {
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
    std::string d;                                        // una sola linea, maximo ~400 bytes
    for (char ch : j["description_raw"].str) {
        bool blanco = (unsigned char)ch <= ' ';
        if (blanco && (d.empty() || d.back() == ' ')) continue;
        d += blanco ? ' ' : ch;
    }
    if (d.size() > 400) {
        size_t corte = d.rfind(' ', 400);
        d.resize(corte == std::string::npos ? 0 : corte);
        d += "...";
    }
    f.descripcion = d;
    return true;
}

void Internet::abrirClaves() const {
#ifdef _WIN32
    std::wstring ruta = L"\"" + (fs::u8path(dir) / "claves.txt").make_preferred().wstring() + L"\"";
    ShellExecuteW(nullptr, L"open", L"notepad.exe", ruta.c_str(), nullptr, SW_SHOWNORMAL);
#endif
}
