#include "biblioteca.h"
#include "json.h"
#include <map>
#include "datos.h"
#include "doom.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#endif

namespace fs = std::filesystem;

namespace {

fs::path ruta(const std::string& s) { return fs::u8path(s); }
std::string utf8(const fs::path& p) { return p.u8string(); }

// "Mi_Juego (USA) [!]" -> "Mi Juego"
std::string limpiar(const std::string& base) {
    std::string nombre;
    int dentro = 0;
    for (char c : base) {
        if (c == '(' || c == '[') ++dentro;
        else if ((c == ')' || c == ']') && dentro) --dentro;
        else if (!dentro) nombre += c == '_' ? ' ' : c;
    }
    while (!nombre.empty() && nombre.back() == ' ') nombre.pop_back();
    return nombre.empty() ? base : nombre;
}

std::string minus(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::vector<std::string> partir(const std::string& s, char separador) {
    std::vector<std::string> o;
    size_t a = 0, b;
    while ((b = s.find(separador, a)) != std::string::npos) { o.push_back(s.substr(a, b - a)); a = b + 1; }
    o.push_back(s.substr(a));
    return o;
}

std::string unir(const std::vector<std::string>& v, char separador) {
    std::string o;
    for (const std::string& s : v) { if (!o.empty()) o += separador; o += s; }
    return o;
}

std::string leer(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream o;
    o << f.rdbuf();
    return o.str();
}

std::string entorno(const char* nombre) {
#ifdef _WIN32
    std::wstring w(nombre, nombre + std::char_traits<char>::length(nombre));
    const wchar_t* v = _wgetenv(w.c_str());
    return v ? utf8(fs::path(v)) : "";
#else
    const char* v = std::getenv(nombre);
    return v ? v : "";
#endif
}

// Siguiente cadena entre comillas (sirve para VDF/ACF y JSON)
bool cadena(const std::string& s, size_t& i, std::string& out) {
    i = s.find('"', i);
    if (i == std::string::npos) return false;
    out.clear();
    for (++i; i < s.size() && s[i] != '"'; ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) { out += s[i]; continue; }
        char c = s[++i];
        if (c == 'u' && i + 4 < s.size()) {
            unsigned cp = (unsigned)std::strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16);
            i += 4;
            if (cp < 0x80) out += (char)cp;
            else if (cp < 0x800) { out += (char)(0xC0 | cp >> 6); out += (char)(0x80 | (cp & 63)); }
            else { out += (char)(0xE0 | cp >> 12); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
        } else out += (c == 'n') ? '\n' : (c == 't') ? '\t' : c;
    }
    ++i;
    return true;
}

// Valor de la clave: "clave" "valor"  o  "clave": "valor"
std::string valor(const std::string& s, const std::string& clave, size_t desde = 0) {
    size_t p = s.find("\"" + clave + "\"", desde);
    if (p == std::string::npos) return "";
    size_t i = p + clave.size() + 2;
    while (i < s.size() && (std::isspace((unsigned char)s[i]) || s[i] == ':')) ++i;
    std::string v;
    if (i < s.size() && s[i] == '"') { cadena(s, i, v); return v; }
    while (i < s.size() && std::isalnum((unsigned char)s[i])) v += s[i++];   // true, false, numeros
    return v;
}

std::string carpetaSteam() {
    std::string e = entorno("VIZ_STEAM");
    if (!e.empty()) return e;
#ifdef _WIN32
    wchar_t buf[1024];
    DWORD n = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS)
        return utf8(fs::path(buf));
    return "C:/Program Files (x86)/Steam";
#else
    return "";
#endif
}

// Programa principal de una carpeta: el .exe mas grande que no sea auxiliar
std::string exePrincipal(const fs::path& carpeta) {
    static const char* const NO[] = {"unins", "crash", "redist", "setup", "dxwebsetup", "dotnet", "notification_helper"};
    std::string mejor;
    uintmax_t tam = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(carpeta, fs::directory_options::skip_permission_denied, ec), fin;
         !ec && it != fin; it.increment(ec)) {
        if (it.depth() > 3) { it.disable_recursion_pending(); continue; }
        if (!it->is_regular_file(ec) || minus(utf8(it->path().extension())) != ".exe") continue;
        std::string n = minus(utf8(it->path().filename()));
        if (std::any_of(std::begin(NO), std::end(NO), [&](const char* x) { return n.find(x) != std::string::npos; })) continue;
        uintmax_t t = it->file_size(ec);
        if (!ec && t >= tam) { tam = t; mejor = utf8(it->path()); }
    }
    return mejor;
}

}  // namespace

void Biblioteca::iniciar(const std::string& carpetaDatos) {
    std::error_code ec;
    fs::create_directories(ruta(carpetaDatos), ec);
    archivo = utf8(ruta(carpetaDatos) / "biblioteca.txt");
    roms = utf8(ruta(carpetaDatos).parent_path() / "roms");
    for (const Consola& c : CONSOLAS) fs::create_directories(ruta(roms) / c.carpeta, ec);
    fs::create_directories(ruta(carpetaDatos).parent_path() / "bios" / "dc", ec);   // Flycast escribe ahi
    woof = utf8(ruta(carpetaDatos).parent_path() / "woof");
    fs::create_directories(ruta(roms) / "doom", ec);
    fs::create_directories(ruta(woof), ec);
    // Formato: id <tab> favorito <tab> segundos <tab> exe <tab> nombre <tab> ultima <tab> colecciones (con |)
    std::istringstream f(leer(ruta(archivo)));
    std::string l;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const std::vector<std::string> c = partir(l, '\t');
        if (c.size() == 2 && c[0] == "idioma") idioma = c[1];
        if (c.size() == 2 && c[0] == "ds_apiladas") dsApiladas = c[1] == "1";
        if (c.size() == 2 && c[0] == "ps1_cruceta") ps1Cruceta = c[1] == "1";
        if (c.size() == 2 && c[0] == "coleccion" && !c[1].empty()) propias.push_back(c[1]);
        if (c.size() >= 5) {                      // las bibliotecas anteriores traen solo 5 columnas
            Dato d = {std::atoll(c[2].c_str()), c[1] == "1", c[3], c[4]};
            if (c.size() > 5) d.ultima = std::atoll(c[5].c_str());
            if (c.size() > 6 && !c[6].empty()) d.colecciones = partir(c[6], '|');
            datos[c[0]] = d;
        }
    }
}

std::vector<std::string> Biblioteca::todasColecciones() const {
    std::vector<std::string> v = {PENDIENTES, TERMINADOS};
    v.insert(v.end(), propias.begin(), propias.end());
    return v;
}

bool Biblioteca::en(const Juego& g, const std::string& coleccion) {
    return std::find(g.colecciones.begin(), g.colecciones.end(), coleccion) != g.colecciones.end();
}

void Biblioteca::alternar(Juego& g, const std::string& coleccion) {
    auto it = std::find(g.colecciones.begin(), g.colecciones.end(), coleccion);
    if (it != g.colecciones.end()) g.colecciones.erase(it);
    else g.colecciones.push_back(coleccion);
    guardar();
}

std::string Biblioteca::crearColeccion(const std::string& nombre) {
    std::string n;
    for (char c : nombre) if ((unsigned char)c >= 32 && c != '|') n += c;
    while (!n.empty() && n.front() == ' ') n.erase(n.begin());
    while (!n.empty() && n.back() == ' ') n.pop_back();
    if (n.empty() || n.front() == '@') return "";
    const std::string m = minus(n);                        // sin repetir las que ya hay
    if (m == "pendientes" || m == "backlog") return PENDIENTES;
    if (m == "terminados" || m == "finished") return TERMINADOS;
    for (const std::string& p : propias) if (minus(p) == m) return p;
    propias.push_back(n);
    guardar();
    return n;
}

void Biblioteca::borrarColeccion(const std::string& coleccion) {
    auto it = std::find(propias.begin(), propias.end(), coleccion);
    if (it == propias.end()) return;                       // las de serie no se borran
    const std::string clave = *it;
    propias.erase(it);
    auto sacar = [&](std::vector<std::string>& v) { v.erase(std::remove(v.begin(), v.end(), clave), v.end()); };
    for (Juego& g : juegos) sacar(g.colecciones);
    for (auto& p : datos) sacar(p.second.colecciones);
    guardar();
}

void Biblioteca::jugado(Juego& g) {
    g.ultima = (long long)std::time(nullptr);
    guardar();
}

void Biblioteca::guardar() const {
    std::map<std::string, Dato> todo = datos;
    for (const Juego& g : juegos) todo[g.id] = {g.segundos, g.favorito, g.propio ? g.destino : "", g.nombre, g.ultima, g.colecciones};
    fs::path temporal = ruta(archivo + ".tmp");
    {
        std::ofstream f(temporal, std::ios::binary);
        f << "idioma\t" << idioma << "\n";
        f << "ds_apiladas\t" << dsApiladas << "\n";
        f << "ps1_cruceta\t" << ps1Cruceta << "\n";
        for (const std::string& n : propias) f << "coleccion\t" << n << "\n";
        for (const auto& p : todo)
            f << p.first << '\t' << p.second.favorito << '\t' << p.second.segundos << '\t'
              << p.second.exe << '\t' << p.second.nombre << '\t' << p.second.ultima << '\t'
              << unir(p.second.colecciones, '|') << '\n';
        if (!f.good()) return;          // no pisar el archivo bueno si fallo la escritura
    }
#ifdef _WIN32
    MoveFileExW(temporal.c_str(), ruta(archivo).c_str(), MOVEFILE_REPLACE_EXISTING);
#else
    std::error_code ec;
    fs::rename(temporal, ruta(archivo), ec);
#endif
}

void Biblioteca::anadir(Juego g) {
    for (const Juego& x : juegos) if (x.id == g.id) return;
    std::replace(g.nombre.begin(), g.nombre.end(), '\t', ' ');
    std::replace(g.nombre.begin(), g.nombre.end(), '\n', ' ');
    auto it = datos.find(g.id);
    if (it != datos.end()) {
        g.segundos = it->second.segundos; g.favorito = it->second.favorito;
        g.ultima = it->second.ultima; g.colecciones = it->second.colecciones;
    }
    unsigned h = 2166136261u;                             // color y figura segun el nombre
    for (unsigned char c : g.nombre) h = (h ^ c) * 16777619u;
    g.matiz = (int)(h % 360);
    g.forma = (int)((h >> 9) % 5);
    juegos.push_back(g);
}

void Biblioteca::escanear() {
    if (!juegos.empty()) guardar();
    // Recarga lo guardado en memoria antes de reconstruir la lista
    for (const Juego& g : juegos) datos[g.id] = {g.segundos, g.favorito, g.propio ? g.destino : "", g.nombre, g.ultima, g.colecciones};
    juegos.clear();
    buscarSteam();
    buscarEpic();
    buscarEpicNuevo();
    buscarItch();
    buscarRoms();
    buscarDoom();
    std::error_code ec;
    for (const auto& p : datos) {
        if (p.second.exe.empty() || !fs::exists(ruta(p.second.exe), ec)) continue;
        Juego g;
        g.id = p.first; g.nombre = p.second.nombre; g.propio = true;
        g.destino = p.second.exe; g.carpeta = utf8(ruta(p.second.exe).parent_path());
        anadir(g);
    }
    std::sort(juegos.begin(), juegos.end(),
              [](const Juego& a, const Juego& b) { return minus(a.nombre) < minus(b.nombre); });
}

void Biblioteca::buscarSteam() {
    std::string raiz = carpetaSteam();
    if (raiz.empty()) return;
    std::vector<std::string> librerias = {raiz};
    std::string vdf = leer(ruta(raiz) / "steamapps" / "libraryfolders.vdf");
    for (size_t p = vdf.find("\"path\""); p != std::string::npos; p = vdf.find("\"path\"", p + 6))
        librerias.push_back(valor(vdf, "path", p));
    for (const std::string& lib : librerias) {
        std::error_code ec;
        fs::path apps = ruta(lib) / "steamapps";
        for (fs::directory_iterator it(apps, ec), fin; !ec && it != fin; it.increment(ec)) {
            std::string n = utf8(it->path().filename());
            if (n.rfind("appmanifest_", 0) != 0 || it->path().extension() != ".acf") continue;
            std::string s = leer(it->path());
            std::string appid = valor(s, "appid"), nombre = valor(s, "name"), dir = valor(s, "installdir");
            if (appid.empty() || nombre.empty() || dir.empty()) continue;
            // Herramientas de Steam que no son juegos
            if (appid == "228980" || nombre.rfind("Proton", 0) == 0 || nombre.rfind("Steam Linux Runtime", 0) == 0) continue;
            Juego g;
            g.id = "steam:" + appid; g.nombre = nombre; g.tienda = "Steam";
            g.carpeta = utf8(apps / "common" / ruta(dir));
            g.destino = "steam://rungameid/" + appid;
            if (fs::exists(ruta(g.carpeta), ec)) anadir(g);
            ec.clear();
        }
    }
}

void Biblioteca::buscarEpic() {
    std::string dir = entorno("VIZ_EPIC");
    if (dir.empty()) {
        std::string pd = entorno("PROGRAMDATA");
        if (pd.empty()) return;
        dir = utf8(ruta(pd) / "Epic" / "EpicGamesLauncher" / "Data" / "Manifests");
    }
    std::error_code ec;
    for (fs::directory_iterator it(ruta(dir), ec), fin; !ec && it != fin; it.increment(ec)) {
        if (it->path().extension() != ".item") continue;
        std::string s = leer(it->path());
        std::string app = valor(s, "AppName"), nombre = valor(s, "DisplayName"), donde = valor(s, "InstallLocation");
        std::string principal = valor(s, "MainGameAppName");
        if (app.empty() || nombre.empty() || donde.empty() || valor(s, "bIsIncompleteInstall") == "true") continue;
        if (!principal.empty() && principal != app) continue;             // contenido extra (DLC)
        size_t cat = s.find("\"AppCategories\"");
        if (cat != std::string::npos && s.substr(cat, s.find(']', cat) - cat).find("\"games\"") == std::string::npos) continue;
        std::error_code e2;
        if (!fs::exists(ruta(donde), e2)) continue;
        Juego g;
        g.id = "epic:" + app; g.nombre = nombre; g.tienda = "Epic"; g.carpeta = donde;
        g.destino = "com.epicgames.launcher://apps/" + valor(s, "CatalogNamespace") + "%3A" +
                    valor(s, "CatalogItemId") + "%3A" + app + "?action=launch&silent=true";
        anadir(g);
    }
}

// Desde finales de 2026 Epic se instala por usuario y ya no deja archivos .item: anota cada cambio como una linea
// JSON en installations.jsonl, y de cada juego vale la ultima
void Biblioteca::buscarEpicNuevo() {
    std::string dir = entorno("VIZ_EPIC2");
    if (dir.empty()) {
        const std::string local = entorno("LOCALAPPDATA");
        if (local.empty()) return;
        dir = utf8(ruta(local) / "com.epicgames.eglv2");
    }
    std::istringstream lineas(leer(ruta(dir) / "installations.jsonl"));
    std::map<std::string, Json> juegosEpic;
    for (std::string l; std::getline(lineas, l);) {
        const Json j = Json::leer(l);
        if (!j["installationId"].str.empty()) juegosEpic[j["installationId"].str] = j;
    }
    if (juegosEpic.empty()) return;
    const Json catalogo = Json::leer(leer(ruta(dir) / "cache" / "prod" / "catalog-cache.json"));     // nombres y categorias
    for (const auto& p : juegosEpic) {
        const Json& j = p.second;
        const std::string app = j["artifactId"].str, donde = j["dir"].str, exe = j["launchExecutable"].str, item = j["itemId"].str;
        // Sin .exe propio o con "padre" es contenido extra. "version" vacia: aun no se termino de instalar
        if (app.empty() || donde.empty() || exe.empty() || j["version"].str.empty() || !j["parentInstallationId"].str.empty() ||
            j["isFab"].num != 0) continue;
        std::error_code ec;
        if (!fs::is_regular_file(ruta(donde) / ruta(exe), ec)) continue;             // desinstalado
        const Json& ficha = catalogo["items"][item.c_str()]["item"];
        std::string nombre = ficha["title"].str;
        const std::vector<Json>& categorias = ficha["categories"].hijos;
        bool juego = categorias.empty() ? app.rfind("UE_", 0) != 0 : false;          // el motor Unreal no es un juego
        for (const Json& c : categorias) juego = juego || c["path"].str == "games" || c.str == "games";
        if (!juego) continue;
        if (nombre.empty()) nombre = valor(leer(ruta(dir) / "import-scan" / "v1-items" / (p.first + ".item")), "DisplayName");
        if (nombre.empty()) nombre = utf8(ruta(donde).filename());
        Juego g;
        g.id = "epic:" + app; g.nombre = nombre; g.tienda = "Epic"; g.carpeta = donde;
        g.destino = "com.epicgames.launcher://apps/" + j["namespace"].str + "%3A" + item + "%3A" + app + "?action=launch&silent=true";
        anadir(g);
    }
}

void Biblioteca::buscarItch() {
    std::string dir = entorno("VIZ_ITCH");
    if (dir.empty()) {
        std::string ad = entorno("APPDATA");
        if (ad.empty()) return;
        dir = utf8(ruta(ad) / "itch" / "apps");
    }
    std::error_code ec;
    for (fs::directory_iterator it(ruta(dir), ec), fin; !ec && it != fin; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_directory(e2)) continue;
        std::string exe = exePrincipal(it->path());
        if (exe.empty()) continue;
        std::string slug = utf8(it->path().filename()), nombre = slug;
        std::replace(nombre.begin(), nombre.end(), '-', ' ');
        std::replace(nombre.begin(), nombre.end(), '_', ' ');
        bool inicio = true;
        for (char& c : nombre) {
            if (inicio) c = (char)std::toupper((unsigned char)c);
            inicio = c == ' ';
        }
        Juego g;
        g.id = "itch:" + slug; g.nombre = nombre; g.tienda = "itch.io";
        g.carpeta = utf8(it->path()); g.destino = exe;
        anadir(g);
    }
}

// Un .bin o .img que ya figura en un .cue de su carpeta se abre desde el .cue, no suelto
static bool estaEnCue(const fs::path& imagen) {
    const std::string nombre = minus(utf8(imagen.filename()));
    std::error_code ec;
    for (fs::directory_iterator it(imagen.parent_path(), ec), fin; !ec && it != fin; it.increment(ec)) {
        if (minus(utf8(it->path().extension())) != ".cue") continue;
        const std::string cue = minus(leer(it->path()));
        if (cue.find("\"" + nombre + "\"") != std::string::npos ||        // FILE "juego.bin"
            cue.find("file " + nombre + " ") != std::string::npos) return true;  // sin comillas
    }
    return false;
}

void Biblioteca::buscarRoms() {
    // FinalBurn Neo y MAME exigen nombres cortos ("mslug.zip"): la lista da el titulo completo
    std::map<std::string, std::string> arcade;
    auto tituloArcade = [&](const std::string& corto) {
        if (arcade.empty()) {
            std::istringstream f(leer(ruta(roms).parent_path() / "arcade_nombres.txt"));
            std::string l;
            while (std::getline(f, l)) {
                const size_t t = l.find('\t');
                if (t != std::string::npos) arcade[l.substr(0, t)] = l.substr(t + 1);
            }
        }
        const auto it = arcade.find(minus(corto));
        return it == arcade.end() ? corto : it->second;
    };
    // Las BIOS de arcade van en la misma carpeta pero no son juegos
    static const std::string BIOS_ARCADE = " neogeo pgm cvs decocass isgsm midssio nmk004 skns stvbios ym2608 cchip "
                                           "namcoc69 namcoc70 namcoc75 bubsys neocdz coleco fdsbios msx spectrum channelf ngp "
                                           "cpzn1 cpzn2 tps taitofx1 konamigx playch10 megaplay megatech ";
    for (const Consola& c : CONSOLAS) {
    std::error_code ec;
    const fs::path raiz = ruta(roms) / c.carpeta;
    for (fs::recursive_directory_iterator it(raiz, ec), fin; !ec && it != fin; it.increment(ec)) {
        std::error_code e2;
        const std::string ext = minus(utf8(it->path().extension()));
        if (it.depth() >= 1) it.disable_recursion_pending();       // solo un nivel de subcarpetas
        if (!it->is_regular_file(e2) || ext.empty() ||
            (" " + std::string(c.exts) + " ").find(" " + ext + " ") == std::string::npos) continue;
        const std::string archivo = utf8(it->path().stem());
        const bool esArcade = std::string(c.sistema) == "Arcade" || std::string(c.sistema) == "MAME";
        if (esArcade && BIOS_ARCADE.find(" " + minus(archivo) + " ") != std::string::npos) continue;
        if (std::string(c.sistema) == "PS1" && (ext == ".bin" || ext == ".img") &&
            (minus(archivo).rfind("scph", 0) == 0 || estaEnCue(it->path()))) continue;   // BIOS o ya listado
        Juego g;
        g.id = std::string(c.carpeta) + ":" + utf8(it->path().lexically_relative(raiz));
        // Dreamcast en .gdi/.cue suele llamarse "disc": el nombre bueno es el de la carpeta
        const bool porCarpeta = std::string(c.sistema) == "DC" && it.depth() == 1 && (ext == ".gdi" || ext == ".cue");
        g.nombre = limpiar(esArcade ? tituloArcade(archivo)
                                    : porCarpeta ? utf8(it->path().parent_path().filename()) : archivo);
        g.sistema = c.sistema;
        g.destino = utf8(it->path());
        anadir(g);
    }
    }
}

void Biblioteca::buscarDoom() {
    const fs::path raiz = ruta(roms) / "doom";
    const fs::path exe = doom::programa(ruta(woof));
    for (const doom::Wad& w : doom::buscar(raiz)) {
        Juego g;
        g.id = "doom:" + utf8(w.ruta.lexically_relative(raiz));
        g.nombre = w.base ? doom::titulo(w.nombre) : "";
        if (g.nombre.empty()) g.nombre = limpiar(utf8(w.ruta.stem()));
        g.sistema = "DOOM";
        g.destino = utf8(w.ruta);
        g.carpeta = utf8(exe.empty() ? ruta(woof) : exe.parent_path());
        anadir(g);
    }
}

Doom Biblioteca::prepararDoom(Juego& g, std::vector<std::string>& argumentos, std::string& falta) const {
    const fs::path exe = doom::programa(ruta(woof));
    if (exe.empty()) return Doom::SIN_WOOF;
    g.carpeta = utf8(exe.parent_path());
    doom::Wad w;
    falta = "DOOM2.WAD";
    if (!doom::leer(ruta(g.destino), w)) return Doom::SIN_BASE;
    argumentos.clear();
    if (w.base) argumentos = {"-iwad", g.destino};
    else {
        const std::vector<doom::Wad> todos = doom::buscar(ruta(roms) / "doom");
        const doom::Wad* base = doom::elegirBase(w, todos);
        if (w.mapas == 1) falta = "DOOM.WAD";
        if (!base) return Doom::SIN_BASE;
        argumentos = {"-iwad", utf8(base->ruta), "-file", g.destino};
        // Parche con el mismo nombre que el mod
        for (const char* ext : {".deh", ".bex", ".DEH", ".BEX"}) {
            fs::path parche = ruta(g.destino);
            parche.replace_extension(ext);
            std::error_code ec;
            if (fs::is_regular_file(parche, ec)) { argumentos.push_back("-deh"); argumentos.push_back(utf8(parche)); break; }
        }
    }
    // Cada WAD guarda sus partidas aparte, en saves/doom/<nombre>
    std::string carpeta = g.id.substr(5);
    carpeta = carpeta.substr(0, carpeta.find_last_of('.'));
    std::replace(carpeta.begin(), carpeta.end(), '/', '_');
    std::replace(carpeta.begin(), carpeta.end(), '\\', '_');
    const fs::path partidas = ruta(roms).parent_path() / "saves" / "doom" / ruta(carpeta);
    std::error_code ec;
    fs::create_directories(partidas, ec);
    argumentos.push_back("-save");
    argumentos.push_back(utf8(partidas));
    return Doom::LISTO;
}

int Biblioteca::agregarExe(const std::string& exe) {
    std::error_code ec;
    fs::path p = ruta(exe);
    if (minus(utf8(p.extension())) != ".exe" || !fs::is_regular_file(p, ec)) return -1;
    Juego g;
    g.id = "exe:" + exe; g.nombre = utf8(p.stem()); g.propio = true;
    g.destino = exe; g.carpeta = utf8(p.parent_path());
    anadir(g);
    guardar();
    for (int i = 0; i < (int)juegos.size(); ++i) if (juegos[i].id == g.id) return i;
    return -1;
}

void Biblioteca::quitar(int i) {
    if (i < 0 || i >= (int)juegos.size() || !juegos[i].propio) return;
    datos.erase(juegos[i].id);
    juegos.erase(juegos.begin() + i);
    guardar();
}

#ifdef _WIN32
namespace {
HANDLE proceso = nullptr;    // el de Woof!, para saber cuando se cierra
void soltarProceso() {
    if (proceso) CloseHandle(proceso);
    proceso = nullptr;
}
}  // namespace

int estadoPrograma() {
    if (!proceso) return -1;
    const DWORD r = WaitForSingleObject(proceso, 0);
    if (r == WAIT_TIMEOUT) return 1;
    soltarProceso();
    return r == WAIT_OBJECT_0 ? 0 : -1;
}

bool ejecutar(const Juego& g, const std::vector<std::string>& argumentos) {
    // Doom: el programa es Woof! y el WAD va en los argumentos
    soltarProceso();
    std::wstring parametros;
    for (const std::string& a : argumentos) parametros += L"\"" + ruta(a).wstring() + L"\" ";
    if (!argumentos.empty()) {
        const std::wstring exe = doom::programa(ruta(g.carpeta)).wstring();
        const std::wstring dir = ruta(g.carpeta).wstring();
        if (exe.empty()) return false;
        SHELLEXECUTEINFOW info = {};
        info.cbSize = sizeof info;
        info.fMask = SEE_MASK_NOCLOSEPROCESS;
        info.lpVerb = L"open";
        info.lpFile = exe.c_str();
        info.lpParameters = parametros.c_str();
        info.lpDirectory = dir.c_str();
        info.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&info)) return false;
        proceso = info.hProcess;
        return true;
    }
    bool direccion = g.destino.find("://") != std::string::npos;
    std::wstring que = direccion ? std::wstring(g.destino.begin(), g.destino.end()) : ruta(g.destino).wstring();
    std::wstring dir = ruta(g.carpeta).wstring();
    auto r = (INT_PTR)ShellExecuteW(nullptr, L"open", que.c_str(), nullptr,
                                    direccion ? nullptr : dir.c_str(), SW_SHOWNORMAL);
    return r > 32;
}

bool hayProcesoEn(const std::string& carpeta) {
    std::wstring base = ruta(carpeta).make_preferred().wstring();
    if (base.empty()) return false;
    if (base.back() != L'\\') base += L'\\';
    HANDLE foto = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (foto == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W p;
    p.dwSize = sizeof p;
    bool hay = false;
    for (BOOL ok = Process32FirstW(foto, &p); ok && !hay; ok = Process32NextW(foto, &p)) {
        if (p.th32ProcessID == GetCurrentProcessId()) continue;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.th32ProcessID);
        if (!h) continue;
        wchar_t nombre[2048];
        DWORD n = 2048;
        if (QueryFullProcessImageNameW(h, 0, nombre, &n) && n >= base.size())
            hay = CompareStringOrdinal(nombre, (int)base.size(), base.c_str(), (int)base.size(), TRUE) == CSTR_EQUAL;
        CloseHandle(h);
    }
    CloseHandle(foto);
    return hay;
}
#else
// Fuera de Windows solo para probar la interfaz
bool ejecutar(const Juego&, const std::vector<std::string>&) { return true; }
int estadoPrograma() { return -1; }
bool hayProcesoEn(const std::string&) { return std::getenv("VIZ_PROCESO") != nullptr; }
#endif
