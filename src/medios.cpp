#include "medios.h"
#include "etiquetas.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#else
#include "stb_image.h"
#endif

namespace fs = std::filesystem;

namespace {

fs::path ruta(const std::string& s) { return fs::u8path(s); }
std::string utf8(const fs::path& p) { return p.u8string(); }

std::string minus(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool contiene(const char* lista, const std::string& ext) {
    return !ext.empty() && (" " + std::string(lista) + " ").find(" " + ext + " ") != std::string::npos;
}
const char* const VIDEO = ".mp4 .mkv .avi .mov .wmv .webm .m4v .mpg .mpeg .flv .ts .m2ts .3gp .ogv";
const char* const AUDIO = ".mp3 .flac .wav .ogg .m4a .aac .wma .opus .aiff";

std::string recortar(std::string s) {
    const char* fuera = " \t\r\n-_.";
    const size_t a = s.find_first_not_of(fuera), b = s.find_last_not_of(fuera);
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

const std::regex& calidad() {
    static const std::regex r(R"(\b(2160p|1080p|720p|480p|4k|bluray|bdrip|brrip|webrip|web-dl|webdl|hdtv|dvdrip|x264|x265|h264|h265|hevc)\b)",
                              std::regex::icase);
    return r;
}

// "Inception.2010.1080p.BluRay" -> "Inception" (2010);  "Dark (2017) [Latino]" -> "Dark" (2017)
std::string titulo(const std::string& base, int* anio = nullptr, bool soloParentesis = false) {
    std::string s = base;
    if (s.find(' ') == std::string::npos)
        for (char& c : s) if (c == '.' || c == '_') c = ' ';
    std::smatch m;
    // El ano entre parentesis manda; si no, el ultimo que aparezca ("Blade Runner 2049 (2017)")
    static const std::regex entre(R"([\(\[]((?:19|20)\d\d)[\)\]])"), solo(R"( ((?:19|20)\d\d)(?= |$))");
    size_t corte = std::string::npos;
    int hallado = 0;
    if (std::regex_search(s, m, entre) && m.position(0) > 0) { corte = (size_t)m.position(0); hallado = std::atoi(m[1].str().c_str()); }
    else if (!soloParentesis)        // en "ROAD TO 2002 - 01" el 2002 es parte del nombre
        for (std::sregex_iterator it(s.begin(), s.end(), solo), fin; it != fin; ++it) {
            const int n = std::atoi((*it)[1].str().c_str());
            if (it->position(0) > 0 && n <= 2035) { corte = (size_t)it->position(0); hallado = n; }
        }
    if (hallado) {
        if (anio) *anio = hallado;
        s = s.substr(0, corte);
    }
    if (std::regex_search(s, m, calidad()) && m.position(0) > 0) s = s.substr(0, (size_t)m.position(0));
    std::string o;
    int dentro = 0;
    for (char c : s) {
        if (c == '(' || c == '[') ++dentro;
        else if ((c == ')' || c == ']') && dentro) --dentro;
        else if (!dentro) o += c == '_' ? ' ' : c;
    }
    o = recortar(o);
    return o.empty() ? base : o;
}

struct Numero { int temporada = 0, capitulo = 0; std::string serie, titulo; };

// Nomenclaturas que dicen por si solas de que serie es el archivo
bool conSerie(const std::string& s, Numero& n) {
    static const std::regex propio(R"(^(.*?)\s*-\s*\[\s*(?:t\s*(\d{1,3})\s*)?(?:cap|ep)\.?\s*(\d{1,4})\s*\](.*)$)", std::regex::icase);
    static const std::regex se(R"(^(.*?)(?:^|[\s._\-\[])s(\d{1,2})[\s._\-]?e(\d{1,4})(?!\d)\]?(.*)$)", std::regex::icase);
    static const std::regex equis(R"(^(.*?)(?:^|[\s._\-\[])(\d{1,2})x(\d{2,3})(?!\d)\]?(.*)$)", std::regex::icase);
    std::smatch m;
    for (const std::regex* r : {&propio, &se, &equis}) {
        if (!std::regex_match(s, m, *r)) continue;
        n.serie = recortar(m[1].str());
        n.temporada = m[2].matched ? std::atoi(m[2].str().c_str()) : 0;
        n.capitulo = std::atoi(m[3].str().c_str());
        n.titulo = recortar(m[4].str());
        return true;
    }
    return false;
}

// Dentro de la carpeta de una serie basta el numero: "03", "Capitulo 3", "Dark - 03"
bool soloNumero(const std::string& s, Numero& n) {
    static const std::regex cap("(?:^|[\\s._\\-\\[])(?:capitulo|cap\xc3\xadtulo|cap|episodio|episode|ep)[\\s._\\-]*(\\d{1,4})(?!\\d)\\]?(.*)$",
                                std::regex::icase);
    static const std::regex delante(R"(^(\d{1,3})(?![\dp])(.*)$)");
    static const std::regex detras(R"(^.*\s-\s(\d{1,3})(?:v\d)?(\s*(?:[\[\(].*)?)$)");
    std::smatch m;
    for (const std::regex* r : {&cap, &delante, &detras}) {
        if (!std::regex_search(s, m, *r)) continue;
        n.capitulo = std::atoi(m[1].str().c_str());
        n.titulo = r == &detras ? "" : recortar(m[2].str());
        return true;
    }
    return false;
}

// Nomenclatura "Nombre - 01", "Nombre Cap 3" o "Nombre 01". Solo vale si se repite en dos archivos o mas
bool prefijoNumerado(const std::string& tallo, Numero& n) {
    std::string s = tallo;
    const bool sinEspacios = s.find(' ') == std::string::npos;
    for (char& c : s) if (c == '_' || (c == '.' && sinEspacios && s.find('_') == std::string::npos)) c = ' ';
    static const std::regex grupo(R"(^(\s*\[[^\]]*\]\s*)+)"), conAnio(R"([\(\[](19|20)\d\d[\)\]])");
    s = std::regex_replace(s, grupo, "");
    if (std::regex_search(s, conAnio)) return false;     // "Rocky 2 (1979)" es una pelicula
    static const std::regex guion(R"(^(.+?)\s+-\s+(\d{1,4})(?:v\d)?(\s+-\s+.*|\s*[\[\(].*)?$)");
    static const std::regex cap("^(.+?)[\\s\\-]+(?:capitulo|cap\xc3\xadtulo|cap|episodio|episode|ep)\\.?\\s*(\\d{1,4})(?!\\d)(.*)$",
                                std::regex::icase);
    static const std::regex cero(R"(^(.+?)\s+(0\d{1,2})(?:v\d)?(\s*[\[\(].*)?$)");
    std::smatch m;
    for (const std::regex* r : {&guion, &cap, &cero}) {
        if (!std::regex_match(s, m, *r)) continue;
        const int num = std::atoi(m[2].str().c_str());
        if (num <= 0 || (m[2].length() == 4 && num >= 1900 && num < 2100)) continue;
        n.serie = recortar(m[1].str());
        n.capitulo = num;
        n.titulo = recortar(m[3].str());
        return !n.serie.empty();
    }
    return false;
}

// El nombre de la serie tal como se muestra; "Temporada 2" o "S2" al final pasan a ser la temporada
std::string nombreSerie(const std::string& base, int& temporada, int* anio) {
    std::string s = titulo(base, anio, true);
    static const std::regex fin(R"(^(.*?)[\s\-]+(?:temporada|season|temp|s)\s*(\d{1,2})$)", std::regex::icase);
    std::smatch m;
    if (std::regex_match(s, m, fin) && !recortar(m[1].str()).empty()) {
        if (!temporada) temporada = std::atoi(m[2].str().c_str());
        s = recortar(m[1].str());
    }
    // "CAPTAIN TSUBASA" se ve mejor como "Captain Tsubasa"
    if (s.find(' ') != std::string::npos && std::none_of(s.begin(), s.end(), [](unsigned char c) { return c >= 'a' && c <= 'z'; })) {
        bool inicio = true;
        for (char& c : s) {
            if (!inicio && c >= 'A' && c <= 'Z') c = (char)(c + 32);
            inicio = c == ' ' || c == '-';
        }
    }
    return s;
}

// El titulo del capitulo, sin las etiquetas "[web]" o "(720p)"
std::string tituloCapitulo(const std::string& crudo) {
    static const std::regex etiqueta(R"([\[\(][^\]\)]*[\]\)])");
    const std::string s = recortar(std::regex_replace(crudo, etiqueta, ""));
    std::smatch q;
    if (s.empty() || (std::regex_search(s, q, calidad()) && q.position(0) <= 1)) return "";
    return titulo(s, nullptr, true);
}

int temporadaDeCarpeta(const std::string& nombre) {
    static const std::regex r(R"(^(?:temporada|season|temp|t|s)[\s._\-]*(\d{1,2})$)", std::regex::icase);
    std::smatch m;
    return std::regex_match(nombre, m, r) ? std::atoi(m[1].str().c_str()) : -1;
}

std::string buscarImagen(const fs::path& carpeta, const std::string& base) {
    std::error_code ec;
    for (const char* ext : {".jpg", ".png", ".jpeg"}) {
        const fs::path p = carpeta / ruta(base + ext);
        if (fs::is_regular_file(p, ec)) return utf8(p);
    }
    return "";
}
std::string buscarTexto(const fs::path& carpeta, const std::string& base) {
    std::error_code ec;
    const fs::path p = carpeta / ruta(base + ".txt");
    return fs::is_regular_file(p, ec) ? utf8(p) : "";
}

struct Hallado {                 // un archivo encontrado y a que coleccion va
    Medio medio;
    std::string grupo;
    fs::path carpetaGrupo;       // vacia si el grupo sale del nombre del archivo
    int anio = 0;
    bool numeradoClaro = false;  // con nomenclatura: es serie aunque sea un solo capitulo
    bool debil = false;          // el grupo solo vale si junta dos archivos o mas
    std::string clave;           // lo que une archivos en un mismo grupo
    Numero prefijo;              // nomenclatura del nombre, para carpetas con varias series mezcladas
    std::string album, artista;  // musica: segun las etiquetas de la cancion
    std::string genero;
};

std::string clave(const std::string& nombre) {
    std::string o;
    for (unsigned char c : nombre) if (c >= 128 || std::isalnum(c)) o += (char)std::tolower(c);
    return o.empty() ? nombre : o;
}

// Un archivo que solo esta en la nube (OneDrive) se descargaria entero al leerlo
bool soloEnNube(const fs::path& archivo) {
#ifdef _WIN32
    fs::path p = archivo;
    const DWORD a = GetFileAttributesW(p.make_preferred().c_str());
    return a == INVALID_FILE_ATTRIBUTES || (a & (0x00400000 | 0x00040000 | FILE_ATTRIBUTE_OFFLINE));
#else
    (void)archivo;
    return false;
#endif
}

void ponerCapitulo(Hallado& h, const Numero& n) {
    h.medio.capitulo = n.capitulo;
    if (n.temporada) h.medio.temporada = n.temporada;
    if (n.capitulo) h.medio.nombre = tituloCapitulo(n.titulo);
}

// A que coleccion va un archivo. base: la carpeta agregada (o la suya, si es un video suelto)
void anotarArchivo(const fs::path& archivo, const fs::path& base, bool musica, std::vector<Hallado>& salida) {
    const std::string ext = minus(utf8(archivo.extension()));
    const fs::path padre = archivo.parent_path();
    const std::string tallo = utf8(archivo.stem());
    std::vector<std::string> partes;
    for (const fs::path& p : archivo.lexically_relative(base)) partes.push_back(utf8(p));
    partes.pop_back();                       // queda solo la ruta de carpetas

    Hallado h;
    h.medio.ruta = utf8(archivo);
    h.medio.nombre = musica ? recortar(tallo) : titulo(tallo);
    h.medio.poster = buscarImagen(padre, tallo);
    h.medio.texto = buscarTexto(padre, tallo);

    const std::string nombreRaiz = utf8(base.filename());
    if (musica) {
        Etiquetas e;
        if (!soloEnNube(archivo)) e = leerEtiquetas(archivo, ext);
        const std::string alb = minus(e.album);
        const bool conAlbum = !clave(e.album).empty() && alb != "unknown album" && alb != "unknown" && alb != u8"\u00e1lbum desconocido";
        std::string carpeta;
        for (const std::string& p : partes) carpeta += (carpeta.empty() ? "" : u8" \u00b7 ") + p;
        h.medio.capitulo = e.pista;
        h.medio.temporada = e.disco;
        h.medio.artista = e.artista.empty() ? e.artistaAlbum : e.artista;
        h.genero = e.genero;
        h.anio = e.anio;
        if (!e.titulo.empty()) h.medio.nombre = e.titulo;
        std::smatch m;
        static const std::regex enNombre(R"(^(.+?)\s+-\s+(\d{1,3})\s+-\s+(.+)$)"), pista(R"(^(\d{1,3})\s*[\-._)]\s*(.+)$)");
        if (conAlbum) {
            h.album = h.grupo = e.album;
            h.artista = e.artistaAlbum;
            if (!partes.empty()) h.carpetaGrupo = padre;
        } else if (!carpeta.empty()) {
            h.grupo = carpeta;
            h.carpetaGrupo = padre;
        } else if (std::regex_match(tallo, m, enNombre)) {       // "Album - 01 - Titulo"
            h.grupo = recortar(m[1].str());
            h.medio.capitulo = std::atoi(m[2].str().c_str());
            if (e.titulo.empty()) h.medio.nombre = recortar(m[3].str());
            h.debil = true;
        } else if (std::regex_match(tallo, m, pista)) {          // "01 - Titulo" suelto en la carpeta agregada
            h.grupo = nombreRaiz;
            h.medio.capitulo = std::atoi(m[1].str().c_str());
            h.debil = true;
        } else h.grupo = recortar(tallo);
        h.clave = conAlbum ? "al:" + clave(e.album) + "|" + (e.artistaAlbum.empty() ? "" : clave(e.artistaAlbum)) : clave(h.grupo);
        salida.push_back(h);
        return;
    }

    Numero n;
    const bool explicito = conSerie(tallo, n);
    // La serie es la carpeta mas cercana al archivo, sin contar "Temporada 2": asi "Series/Dark/..." es "Dark"
    std::string carpeta;
    fs::path carpetaSerie;
    int temporada = 0;
    if (!partes.empty()) {
        fs::path camino = base;
        for (const std::string& p : partes) {
            camino /= ruta(p);
            if (temporadaDeCarpeta(p) >= 0) temporada = temporadaDeCarpeta(p);
            else { carpeta = p; carpetaSerie = camino; }
        }
        if (carpeta.empty()) { carpeta = nombreRaiz; carpetaSerie = base; }
    }
    h.medio.temporada = temporada;
    Numero porNombre;
    const bool conPrefijo = !explicito && prefijoNumerado(tallo, porNombre);
    // "01.mp4", "03 - Titulo" o "Capitulo 3" sueltos en la carpeta agregada: ella es la serie
    static const std::regex empieza("^(?:\\d{1,2}$|0\\d|\\d{1,3}\\s*-|(?:capitulo|cap\xc3\xadtulo|cap|episodio|episode|ep)\\.?\\s*\\d)",
                                    std::regex::icase);
    if (explicito && !n.serie.empty()) {     // manda el nombre del archivo
        h.grupo = nombreSerie(n.serie, n.temporada, &h.anio);
        if (!carpeta.empty() && clave(titulo(carpeta)) == clave(h.grupo)) h.carpetaGrupo = carpetaSerie;
        ponerCapitulo(h, n);
    } else if (!carpeta.empty()) {
        int t = 0;
        h.grupo = titulo(carpeta, &h.anio);
        h.grupo = nombreSerie(h.grupo, t, nullptr);
        if (!h.medio.temporada) h.medio.temporada = t;
        h.carpetaGrupo = carpetaSerie;
        if (!explicito) soloNumero(tallo, n);
        ponerCapitulo(h, n);
        if (conPrefijo) {                    // "BB - 01 - Piloto"
            h.prefijo = porNombre;
            if (!n.capitulo) ponerCapitulo(h, porNombre);
        }
    } else if (conPrefijo) {                 // "Nombre - 01" directamente en la carpeta agregada
        h.grupo = nombreSerie(porNombre.serie, porNombre.temporada, &h.anio);
        ponerCapitulo(h, porNombre);
        h.debil = true;
    } else if (explicito || (std::regex_search(tallo, empieza) && soloNumero(tallo, n))) {
        h.grupo = titulo(nombreRaiz, &h.anio);
        h.carpetaGrupo = base;
        ponerCapitulo(h, n);
        h.debil = !explicito;
    } else {
        h.grupo = titulo(tallo, &h.anio);    // pelicula suelta
    }
    h.numeradoClaro = explicito;
    h.clave = clave(h.grupo);
    salida.push_back(h);
}

void recorrer(const std::string& raiz, bool musica, const std::set<std::string>& ocultas, std::vector<Hallado>& salida) {
    std::error_code ec;
    const fs::path base = ruta(raiz);
    for (fs::recursive_directory_iterator it(base, fs::directory_options::skip_permission_denied, ec), fin;
         !ec && it != fin; it.increment(ec)) {
        if (salida.size() >= 20000) break;
        if (it.depth() >= 4) it.disable_recursion_pending();
        std::error_code e2;
        const std::string ext = minus(utf8(it->path().extension()));
        if (!contiene(musica ? AUDIO : VIDEO, ext) || !it->is_regular_file(e2)) continue;
        if (!ocultas.empty() && ocultas.count(minus(utf8(it->path())))) continue;
        anotarArchivo(it->path(), base, musica, salida);
    }
}

// Ajustes que necesitan ver todos los archivos a la vez
void unir(std::vector<Hallado>& v, bool musica) {
    auto carpetaDe = [](const Hallado& h) { return utf8(ruta(h.medio.ruta).parent_path()); };
    if (musica) {
        // Si en un album unas canciones dicen el artista y otras no, siguen siendo el mismo
        std::map<std::string, std::set<std::string>> artistas, enCarpeta;
        for (const Hallado& h : v) if (!h.album.empty() && !h.artista.empty()) artistas[clave(h.album)].insert(clave(h.artista));
        for (Hallado& h : v) {
            if (h.album.empty()) continue;
            const auto a = artistas.find(clave(h.album));
            if (h.artista.empty() && a != artistas.end() && a->second.size() == 1) h.clave += *a->second.begin();
            enCarpeta[carpetaDe(h)].insert(h.clave);
        }
        // Una cancion sin etiquetas en la carpeta de un album es parte de ese album
        for (Hallado& h : v) {
            const auto c = enCarpeta.find(carpetaDe(h));
            if (!h.album.empty() || h.medio.agregado || c == enCarpeta.end() || c->second.size() != 1) continue;
            for (const Hallado& o : v)
                if (o.clave == *c->second.begin()) { h.grupo = o.grupo; h.clave = o.clave; h.debil = false; break; }
        }
    } else {
        // Una subcarpeta con varias series mezcladas ("Anime") se separa por la nomenclatura
        std::map<std::string, std::map<std::string, int>> mezcla;
        for (const Hallado& h : v) if (!h.prefijo.serie.empty()) ++mezcla[carpetaDe(h)][clave(h.prefijo.serie)];
        for (Hallado& h : v) {
            if (h.prefijo.serie.empty()) continue;
            int series = 0;
            for (const auto& p : mezcla[carpetaDe(h)]) series += p.second >= 2;
            if (series < 2 || mezcla[carpetaDe(h)][clave(h.prefijo.serie)] < 2) continue;
            h.anio = 0;
            h.grupo = nombreSerie(h.prefijo.serie, h.prefijo.temporada, &h.anio);
            ponerCapitulo(h, h.prefijo);
            h.carpetaGrupo.clear();
            h.clave = clave(h.grupo);
        }
    }
    // Un archivo solo no forma coleccion: vuelve a llamarse como el
    std::map<std::string, int> cuantos;
    for (const Hallado& h : v) ++cuantos[h.clave];
    for (Hallado& h : v) {
        if (!h.debil || cuantos[h.clave] > 1) continue;
        if (!musica) h.anio = 0;
        const std::string tallo = utf8(ruta(h.medio.ruta).stem());
        h.grupo = musica ? recortar(tallo) : titulo(tallo, &h.anio);
        h.medio.nombre = h.grupo;
        h.medio.capitulo = 0;
        h.carpetaGrupo.clear();
        h.clave = clave(h.grupo);
    }
}

// "Frank Ocean feat. John Mayer" -> "Frank Ocean"
std::string artistaPrincipal(const std::string& a) {
    const std::string m = minus(a);
    size_t fin = a.size();
    for (const char* c : {" feat.", " feat ", " ft.", " ft ", " featuring ", " (feat", " (ft", " [feat", " [ft"})
        fin = std::min(fin, m.find(c));
    return recortar(a.substr(0, fin));
}

// Artista, ano y genero de un album: lo que dicen la mayoria de sus canciones
void resumir(Grupo& g, const std::vector<const Hallado*>& canciones) {
    std::map<std::string, int> delAlbum, artistas, generos;
    std::map<std::string, std::string> nombres;          // en minusculas -> como se escribe
    std::map<int, int> anios;
    auto sumar = [&](std::map<std::string, int>& m, const std::string& s) {
        if (s.empty()) return;
        nombres.emplace(minus(s), s);
        ++m[minus(s)];
    };
    for (const Hallado* h : canciones) {
        sumar(delAlbum, h->artista);
        sumar(artistas, artistaPrincipal(h->medio.artista));
        sumar(generos, h->genero);
        if (h->anio) ++anios[h->anio];
    }
    auto mayor = [](const auto& m) {
        return std::max_element(m.begin(), m.end(), [](const auto& a, const auto& b) { return a.second < b.second; })->first;
    };
    std::string a = delAlbum.empty() ? "" : mayor(delAlbum);
    if (a.empty() && !artistas.empty()) {                // el de mas de la mitad; "Ana Beto" es Ana con un invitado
        const std::string m = mayor(artistas);
        int suyas = 0, todas = 0;
        for (const auto& x : artistas) {
            todas += x.second;
            if (x.first == m || x.first.compare(0, m.size() + 1, m + " ") == 0 || x.first.compare(0, m.size() + 1, m + ",") == 0) suyas += x.second;
        }
        if (suyas * 2 > todas) a = m;
    }
    g.varios = a == "various artists" || a == "various" || a == "varios artistas" || a == "varios" || a == "va" ||
               (a.empty() && artistas.size() > 1);
    if (!g.varios && !a.empty()) g.artista = nombres[a];
    if (!generos.empty()) g.genero = nombres[mayor(generos)];
    g.anio = anios.empty() ? 0 : mayor(anios);
}

std::vector<Grupo> agrupar(const std::vector<std::string>& raices, const std::vector<std::string>& sueltos, bool musica,
                           const std::set<std::string>& ocultas = {}) {
    std::vector<Hallado> hallados;
    for (const std::string& r : raices) recorrer(r, musica, ocultas, hallados);
    std::set<std::string> ya;
    for (const Hallado& h : hallados) ya.insert(minus(h.medio.ruta));
    for (const std::string& r : sueltos) {
        std::error_code ec;
        const fs::path archivo = ruta(r);
        if (!fs::is_regular_file(archivo, ec) || !ya.insert(minus(r)).second) continue;    // movido, borrado o repetido
        anotarArchivo(archivo, archivo.parent_path(), musica, hallados);
        hallados.back().medio.agregado = true;
        hallados.back().carpetaGrupo.clear();            // las imagenes de esa carpeta no son de este video
        Hallado& h = hallados.back();
        if (musica && h.album.empty()) {                 // sin album va sola: su carpeta (Descargas...) no lo es
            h.grupo = recortar(utf8(archivo.stem()));
            h.clave = "su:" + minus(r);
            h.debil = false;
        }
    }
    unir(hallados, musica);
    std::map<std::string, std::vector<const Hallado*>> por;
    std::map<std::string, std::set<std::string>> enCarpeta;      // que grupos hay en cada carpeta
    for (const Hallado& h : hallados) {
        por[h.clave].push_back(&h);
        enCarpeta[utf8(ruta(h.medio.ruta).parent_path())].insert(h.clave);
    }

    std::vector<Grupo> grupos;
    for (const auto& p : por) {
        Grupo g;
        g.musica = musica;
        g.id = (musica ? "mus:" : "vid:") + p.first;
        g.nombre = p.second.front()->grupo;
        fs::path carpeta;
        int numerados = 0;
        bool claro = false, todosSueltos = true;
        for (const Hallado* h : p.second) {
            g.medios.push_back(h->medio);
            todosSueltos = todosSueltos && h->medio.agregado;
            if (!g.anio) g.anio = h->anio;
            if (carpeta.empty()) carpeta = h->carpetaGrupo;
            numerados += h->medio.capitulo > 0;
            claro = claro || h->numeradoClaro;
        }
        if (musica) resumir(g, p.second);
        for (const Hallado* h : p.second) if (g.album.empty()) g.album = h->album;
        g.serie = !musica && (claro || (numerados >= 2));
        std::sort(g.medios.begin(), g.medios.end(), [](const Medio& a, const Medio& b) {
            if (a.temporada != b.temporada) return a.temporada < b.temporada;
            if (a.capitulo != b.capitulo) return a.capitulo < b.capitulo;
            return minus(a.ruta) < minus(b.ruta);
        });
        for (Medio& m : g.medios) {
            if (!g.serie) m.capitulo = m.temporada = 0;
            if (m.nombre.empty() && !m.capitulo) m.nombre = titulo(utf8(ruta(m.ruta).stem()));
        }
        const fs::path padre = ruta(g.medios[0].ruta).parent_path();
        if (carpeta.empty() && !todosSueltos && enCarpeta[utf8(padre)].size() == 1) carpeta = padre;   // toda la carpeta es de este grupo
        // Imagen y descripcion propias: en su carpeta, o con el nombre de la coleccion en la raiz
        if (!carpeta.empty())
            for (const char* n : {"poster", "folder", "cover", "Poster", "Folder", "Cover"}) {
                if (g.poster.empty()) g.poster = buscarImagen(carpeta, n);
            }
        for (const std::string& r : raices)
            if (g.poster.empty()) g.poster = buscarImagen(ruta(r), g.nombre);
        if (!carpeta.empty())
            for (const char* n : {"descripcion", "description"})
                if (g.texto.empty()) g.texto = buscarTexto(carpeta, n);
        for (const std::string& r : raices)
            if (g.texto.empty()) g.texto = buscarTexto(ruta(r), g.nombre);
        if (musica && g.suelto()) g.nombre = g.medios[0].nombre;
        if (g.suelto()) {
            if (g.poster.empty()) g.poster = g.medios[0].poster;
            if (g.texto.empty()) g.texto = g.medios[0].texto;
        }
        grupos.push_back(g);
    }
    std::sort(grupos.begin(), grupos.end(), [](const Grupo& a, const Grupo& b) { return minus(a.nombre) < minus(b.nombre); });
    return grupos;
}

}  // namespace

void Medios::iniciar(const std::string& carpetaDatos) {
    archivo = utf8(ruta(carpetaDatos) / "medios.txt");
    std::ifstream f(ruta(archivo), std::ios::binary);
    std::string l;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t t = l.find('\t');
        if (t == std::string::npos) continue;
        const std::string tipo = l.substr(0, t), r = l.substr(t + 1);
        if (tipo == "fav") { favoritos.insert(r); continue; }
        if (tipo == "visto") {
            const size_t u = r.rfind('\t');
            if (u != std::string::npos) vistos[r.substr(0, u)] = std::atoll(r.c_str() + u + 1);
            continue;
        }
        if (tipo == "lista") {                       // id, nombre; debajo van sus canciones
            const size_t u = r.find('\t');
            if (u != std::string::npos) listas.push_back({std::atoi(r.c_str()), r.substr(u + 1), {}});
            continue;
        }
        if (tipo == "tema") { if (!listas.empty()) listas.back().rutas.push_back(r); continue; }
        if (tipo == "carpetapropia") {               // numero, nombre; debajo van sus videos
            const size_t u = r.find('\t');
            if (u != std::string::npos) carpetas.push_back({std::atoi(r.c_str()), r.substr(u + 1), {}});
            continue;
        }
        if (tipo == "encarpeta") { if (!carpetas.empty()) carpetas.back().rutas.push_back(r); continue; }
        if (tipo == "terminado") { terminados.insert(r); continue; }
        if (tipo == "pista") {                       // a|s, puesto, grupo, nombre
            const size_t u = r.find('\t'), v = u == std::string::npos ? u : r.find('\t', u + 1),
                         x = v == std::string::npos ? v : r.find('\t', v + 1);
            if (x == std::string::npos) continue;
            Preferencia& p = pistas[r.substr(v + 1, x - v - 1)];
            Pista& destino = r[0] == 'a' ? p.audio : p.sub;
            destino.orden = std::atoi(r.c_str() + u + 1);
            destino.nombre = r.substr(x + 1);
            continue;
        }
        if (tipo == "progreso") {
            const size_t u = r.rfind('\t');
            if (u != std::string::npos) progresos[r.substr(0, u)] = std::atoi(r.c_str() + u + 1);
            continue;
        }
        if (tipo == "orden") { porRecientes = r == "recientes"; continue; }
        if (tipo == "caratulas") { caratulas = r != "no"; continue; }
        if (tipo == "orden-musica") { porArtista = r == "artista"; continue; }
        if (tipo == "reproductor") { reproductor = r; continue; }
        if (tipo == "programa") { reproductoresPropios.push_back(r); continue; }
        if (tipo == "reproductor-musica") { reproductorMusica = r; continue; }
        if (tipo == "programa-musica") { propiosMusica.push_back(r); continue; }
        if (tipo == "archivo") { archivosVideo.push_back(r); continue; }
        if (tipo == "oculta") { ocultas.insert(r); continue; }
        if (tipo == "cancion") { archivosMusica.push_back(r); continue; }
        if (tipo == "video") carpetasVideo.push_back(r);
        else if (tipo == "musica") carpetasMusica.push_back(r);
    }
}

void Medios::guardar() const {
    std::ofstream f(ruta(archivo), std::ios::binary);
    for (const std::string& r : carpetasVideo) f << "video\t" << r << "\n";
    for (const std::string& r : carpetasMusica) f << "musica\t" << r << "\n";
    for (const std::string& r : archivosVideo) f << "archivo\t" << r << "\n";
    for (const std::string& r : archivosMusica) f << "cancion\t" << r << "\n";
    for (const std::string& r : ocultas) f << "oculta\t" << r << "\n";
    for (const std::string& id : favoritos) f << "fav\t" << id << "\n";
    for (const ListaPropia& l : listas) {
        f << "lista\t" << l.id << "\t" << l.nombre << "\n";
        for (const std::string& r : l.rutas) f << "tema\t" << r << "\n";
    }
    for (const ListaPropia& l : carpetas) {
        f << "carpetapropia\t" << l.id << "\t" << l.nombre << "\n";
        for (const std::string& r : l.rutas) f << "encarpeta\t" << r << "\n";
    }
    for (const auto& v : vistos) f << "visto\t" << v.first << "\t" << v.second << "\n";
    for (const auto& p : progresos) f << "progreso\t" << p.first << "\t" << p.second << "\n";
    for (const std::string& id : terminados) f << "terminado\t" << id << "\n";
    for (const auto& p : pistas) {
        if (p.second.audio.orden != -2)
            f << "pista\ta\t" << p.second.audio.orden << "\t" << p.first << "\t" << p.second.audio.nombre << "\n";
        if (p.second.sub.orden != -2)
            f << "pista\ts\t" << p.second.sub.orden << "\t" << p.first << "\t" << p.second.sub.nombre << "\n";
    }
    if (porRecientes) f << "orden\trecientes\n";
    if (!caratulas) f << "caratulas\tno\n";
    if (porArtista) f << "orden-musica\tartista\n";
    if (!reproductor.empty()) f << "reproductor\t" << reproductor << "\n";
    for (const std::string& r : reproductoresPropios) f << "programa\t" << r << "\n";
    if (!reproductorMusica.empty()) f << "reproductor-musica\t" << reproductorMusica << "\n";
    for (const std::string& r : propiosMusica) f << "programa-musica\t" << r << "\n";
}

void Medios::progreso(const std::string& id, int segundos, int duracion) {
    if (duracion > 0 && segundos * 10LL >= duracion * 9LL) {
        terminados.insert(id);
        progresos.erase(id);
    } else if (segundos >= 15 && (segundos >= 60 || !terminados.count(id))) {   // abrir y cerrar no cuenta
        progresos[id] = segundos;
        terminados.erase(id);          // lo esta viendo otra vez
    } else return;
    guardar();
}

void Medios::marcar(const std::string& id, bool visto) {
    if (visto) terminados.insert(id);
    else { terminados.erase(id); vistos.erase(id); }
    progresos.erase(id);
    guardar();
}

void Medios::recordarPistas(const std::string& grupo, const Preferencia& p) {
    bool cambio = false;
    auto poner = [&](Pista& guardada, const Pista& nueva) {
        if (nueva.orden == -2 || (guardada.orden == nueva.orden && guardada.nombre == nueva.nombre)) return;
        guardada = nueva;
        cambio = true;
    };
    if (p.audio.orden == -2 && p.sub.orden == -2) return;
    Preferencia& suya = pistas[grupo];
    poner(suya.audio, p.audio);
    poner(suya.sub, p.sub);
    if (cambio) guardar();
}

void Medios::ordenar(bool recientes) { porRecientes = recientes; guardar(); }
void Medios::buscarCaratulas(bool si) { caratulas = si; guardar(); }
void Medios::ordenarMusica(bool artista) { porArtista = artista; guardar(); }
void Medios::elegirReproductor(bool deMusica, const std::string& r) {
    (deMusica ? reproductorMusica : reproductor) = r;
    guardar();
}
void Medios::agregarReproductor(bool deMusica, const std::string& r) {
    (deMusica ? propiosMusica : reproductoresPropios).push_back(r);
    guardar();
}
void Medios::quitarReproductor(bool deMusica, int i) {
    std::vector<std::string>& v = deMusica ? propiosMusica : reproductoresPropios;
    std::string& uso = deMusica ? reproductorMusica : reproductor;
    if (i < 0 || i >= (int)v.size()) return;
    if (uso == v[i]) uso.clear();                    // vuelve a automatico
    v.erase(v.begin() + i);
    guardar();
}

long long Medios::ultimaVez(const Grupo& g) const {
    long long t = 0;
    for (const Medio& a : g.medios) {
        const auto v = vistos.find(a.id());
        if (v != vistos.end() && v->second > t) t = v->second;
    }
    return t;
}

int Medios::continuar(const Grupo& g) const {
    const int n = (int)g.medios.size();
    int ultimo = -1, marcado = -1;
    long long cuando = 0;
    for (int i = 0; i < n; ++i) {
        const std::string id = g.medios[i].id();
        const auto v = vistos.find(id);
        if (v != vistos.end() && v->second > cuando) { cuando = v->second; ultimo = i; }
        if (terminados.count(id)) marcado = i;
    }
    if (ultimo < 0 && marcado < 0) return -1;
    if (ultimo >= 0 && !terminados.count(g.medios[ultimo].id())) return ultimo;   // quedo a medias
    const int desde = (ultimo >= 0 ? ultimo : marcado) + 1;
    for (int k = 0; k < n; ++k) {
        const int i = (desde + k) % n;
        if (!terminados.count(g.medios[i].id())) return i;
    }
    return -1;
}

std::vector<Pendiente> Medios::seguirViendo() const {
    std::vector<std::pair<long long, Pendiente>> v;
    for (int i = 0; i < (int)videos.size(); ++i) {
        const Grupo& g = videos[i];
        int k = -1;
        if (g.serie) k = continuar(g);           // el que quedo a medias o el que toca
        else {                                   // pelicula o carpeta suelta: solo con minuto guardado
            long long ultimo = -1;
            for (int j = 0; j < (int)g.medios.size(); ++j) {
                const std::string id = g.medios[j].id();
                if (!progresos.count(id)) continue;
                const auto t = vistos.find(id);
                const long long cuando = t == vistos.end() ? 0 : t->second;
                if (cuando > ultimo) { ultimo = cuando; k = j; }
            }
        }
        if (k < 0) continue;
        const auto p = progresos.find(g.medios[k].id());
        v.push_back({ultimaVez(g), {i, k, p == progresos.end() ? -1 : p->second}});
    }
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<Pendiente> o;
    for (const auto& x : v) o.push_back(x.second);
    return o;
}

void Medios::favorito(const std::string& id) {
    if (!favoritos.erase(id)) favoritos.insert(id);
    guardar();
    if (escaneado && id.compare(0, 4, "arc:") == 0) armarListas();
}

void Medios::armarListas() {
    musica.erase(std::remove_if(musica.begin(), musica.end(), [](const Grupo& g) { return g.lista != 0; }), musica.end());
    std::vector<Grupo> nuevas;
    auto nueva = [&](int id, const std::string& nombre) -> Grupo& {
        nuevas.emplace_back();
        Grupo& g = nuevas.back();
        g.musica = true;
        g.lista = id;
        g.id = "lis:" + std::to_string(id);
        g.nombre = nombre;
        return g;
    };
    auto copia = [](const Grupo& g, const Medio& m) {
        Medio c = m;
        c.agregado = false;
        c.deGrupo = g.id;
        c.album = g.suelto() ? "" : g.nombre;
        return c;
    };
    Grupo fav = nueva(-1, favoritas);
    nuevas.clear();
    std::map<std::string, std::pair<const Grupo*, const Medio*>> donde;      // solo lo que esta en el launcher ahora
    for (const Grupo& g : musica) {
        if (g.suelto() && favoritos.erase(g.id)) favoritos.insert(g.medios[0].id());    // de versiones anteriores
        for (const Medio& m : g.medios) {
            donde[minus(m.ruta)] = {&g, &m};
            if (favoritos.count(m.id())) fav.medios.push_back(copia(g, m));
        }
    }
    if (!fav.medios.empty()) nuevas.push_back(fav);
    for (const ListaPropia& l : listas) {
        Grupo& n = nueva(l.id, l.nombre);
        for (const std::string& r : l.rutas) {
            const auto d = donde.find(minus(r));
            if (d != donde.end()) n.medios.push_back(copia(*d->second.first, *d->second.second));
        }
    }
    musica.insert(musica.end(), nuevas.begin(), nuevas.end());
}

ListaPropia* Medios::lista(int id) {
    for (ListaPropia& l : listas) if (l.id == id) return &l;
    return nullptr;
}

void Medios::nombrarFavoritas(const std::string& nombre) {
    if (favoritas == nombre) return;
    favoritas = nombre;
    for (Grupo& g : musica) if (g.lista == -1) g.nombre = nombre;
}

int Medios::crearLista(const std::string& nombre) {
    int id = 1;
    for (const ListaPropia& l : listas) id = std::max(id, l.id + 1);
    listas.push_back({id, nombre, {}});
    guardar();
    armarListas();
    return id;
}

int Medios::ponerEnLista(int id, const std::vector<std::string>& rutas) {
    ListaPropia* l = lista(id);
    if (!l) return 0;
    std::set<std::string> ya;
    for (const std::string& r : l->rutas) ya.insert(minus(r));
    int n = 0;
    for (const std::string& r : rutas)
        if (ya.insert(minus(r)).second) { l->rutas.push_back(r); ++n; }
    if (n) { guardar(); armarListas(); }
    return n;
}

void Medios::quitarDeLista(int id, const std::string& r) {
    ListaPropia* l = lista(id);
    if (!l) return;
    const std::string cual = minus(r);
    l->rutas.erase(std::remove_if(l->rutas.begin(), l->rutas.end(), [&](const std::string& x) { return minus(x) == cual; }), l->rutas.end());
    guardar();
    armarListas();
}

void Medios::renombrarLista(int id, const std::string& nombre) {
    if (ListaPropia* l = lista(id)) { l->nombre = nombre; guardar(); armarListas(); }
}

void Medios::borrarLista(int id) {
    listas.erase(std::remove_if(listas.begin(), listas.end(), [id](const ListaPropia& l) { return l.id == id; }), listas.end());
    favoritos.erase("lis:" + std::to_string(id));               // el numero puede volver a usarse
    guardar();
    armarListas();
}

void Medios::visto(const std::string& id) {
    vistos[id] = (long long)std::time(nullptr);
    guardar();
}

void Medios::escanear() {
    videos = agrupar(carpetasVideo, archivosVideo, false);
    musica = agrupar(carpetasMusica, archivosMusica, true, ocultas);
    escaneado = true;
    videosBase = videos;
    armarCarpetas();
    armarListas();
}

void Medios::armarCarpetas() {
    std::map<std::string, size_t> donde;
    for (size_t c = 0; c < carpetas.size(); ++c)
        for (const std::string& r : carpetas[c].rutas) donde[minus(r)] = c;
    std::vector<std::vector<Medio>> dentro(carpetas.size());
    videos = videosBase;
    for (Grupo& g : videos) {
        std::shared_ptr<const Grupo> origen;
        std::vector<Medio> quedan;
        for (int i = 0; i < (int)g.medios.size(); ++i) {
            const Medio& m = g.medios[i];
            const auto it = donde.find(minus(m.ruta));
            if (it == donde.end()) { quedan.push_back(m); continue; }
            if (!origen) origen = std::make_shared<Grupo>(g);
            Medio n = m;
            n.de = origen;
            n.enDe = i;
            if (origen->suelto()) {                  // una pelicula conserva su nombre y sus datos
                n.nombre = origen->nombre;
                n.poster = origen->poster;
                n.texto = origen->texto;
            } else if (origen->serie) {              // un capitulo necesita el nombre de su serie
                std::string cual = m.nombre;
                if (m.capitulo) cual = (m.temporada ? "T" + std::to_string(m.temporada) + " " : std::string()) + "Cap. " + std::to_string(m.capitulo);
                n.nombre = origen->nombre + u8" \u00b7 " + cual;
            }
            n.capitulo = n.temporada = 0;
            n.agregado = false;
            dentro[it->second].push_back(n);
        }
        const bool quedoUno = quedan.size() == 1 && g.medios.size() > 1 && !g.serie;
        g.medios = std::move(quedan);
        if (quedoUno) g.nombre = g.medios[0].nombre;
    }
    videos.erase(std::remove_if(videos.begin(), videos.end(), [](const Grupo& g) { return g.medios.empty(); }), videos.end());
    for (size_t c = 0; c < carpetas.size(); ++c) {
        Grupo g;
        g.carpeta = carpetas[c].id;
        g.id = "car:" + std::to_string(carpetas[c].id);
        g.nombre = carpetas[c].nombre;
        g.medios = std::move(dentro[c]);
        videos.push_back(std::move(g));
    }
    std::stable_sort(videos.begin(), videos.end(), [](const Grupo& a, const Grupo& b) { return minus(a.nombre) < minus(b.nombre); });
}

ListaPropia* Medios::carpeta(int id) {
    for (ListaPropia& l : carpetas) if (l.id == id) return &l;
    return nullptr;
}

const ListaPropia* Medios::carpetaDe(const std::string& r) const {
    for (const ListaPropia& l : carpetas)
        for (const std::string& x : l.rutas) if (minus(x) == minus(r)) return &l;
    return nullptr;
}

int Medios::crearCarpeta(const std::string& nombre) {
    int id = 1;
    for (const ListaPropia& l : carpetas) id = std::max(id, l.id + 1);
    carpetas.push_back({id, nombre, {}});
    guardar();
    armarCarpetas();
    return id;
}

void Medios::ponerEnCarpeta(int id, const std::string& r, bool poner) {
    ListaPropia* destino = carpeta(id);
    if (!destino) return;
    const std::string cual = minus(r);
    auto sacar = [&](ListaPropia& l) {
        l.rutas.erase(std::remove_if(l.rutas.begin(), l.rutas.end(), [&](const std::string& x) { return minus(x) == cual; }), l.rutas.end());
    };
    if (poner) {
        for (ListaPropia& l : carpetas) sacar(l);            // solo puede estar en una
        destino->rutas.push_back(r);
    } else sacar(*destino);
    guardar();
    armarCarpetas();
}

void Medios::renombrarCarpeta(int id, const std::string& nombre) {
    if (ListaPropia* l = carpeta(id)) { l->nombre = nombre; guardar(); armarCarpetas(); }
}

void Medios::borrarCarpeta(int id) {
    carpetas.erase(std::remove_if(carpetas.begin(), carpetas.end(), [id](const ListaPropia& l) { return l.id == id; }), carpetas.end());
    favoritos.erase("car:" + std::to_string(id));            // el numero puede volver a usarse
    guardar();
    armarCarpetas();
}

namespace {
// Si el archivo (ya en minusculas) esta dentro de esa carpeta
bool dentroDe(const std::string& archivo, const std::string& carpeta) {
    std::string c = minus(utf8(ruta(carpeta).make_preferred())), a = minus(utf8(ruta(archivo).make_preferred()));
    if (!c.empty() && c.back() != (char)fs::path::preferred_separator) c += (char)fs::path::preferred_separator;
    return a.compare(0, c.size(), c) == 0;
}
void olvidarDentro(std::set<std::string>& ocultas, const std::string& carpeta) {
    for (auto it = ocultas.begin(); it != ocultas.end();) it = dentroDe(*it, carpeta) ? ocultas.erase(it) : std::next(it);
}
}  // namespace

// Se quita de lo que hay en memoria, sin volver a leer todas las carpetas
void Medios::quitarMusica(const std::vector<std::string>& rutas) {
    std::set<std::string> fuera;
    for (const std::string& r : rutas) {
        const std::string clave = minus(r);
        fuera.insert(clave);
        for (const std::string& c : carpetasMusica) if (dentroDe(clave, c)) { ocultas.insert(clave); break; }
    }
    archivosMusica.erase(std::remove_if(archivosMusica.begin(), archivosMusica.end(),
                                        [&](const std::string& a) { return fuera.count(minus(a)) > 0; }), archivosMusica.end());
    for (Grupo& g : musica) {
        if (g.lista) continue;
        const bool antes = g.suelto();
        g.medios.erase(std::remove_if(g.medios.begin(), g.medios.end(), [&](const Medio& a) { return fuera.count(minus(a.ruta)) > 0; }), g.medios.end());
        if (!antes && g.suelto()) g.nombre = g.medios[0].nombre;       // quedo una sola: se llama como ella
    }
    musica.erase(std::remove_if(musica.begin(), musica.end(), [](const Grupo& g) { return !g.lista && g.medios.empty(); }), musica.end());
    // Una carpeta de la que ya no se ve nada tambien sobra. Agregarla otra vez la trae completa
    for (auto c = carpetasMusica.begin(); c != carpetasMusica.end();) {
        bool queda = false, quitada = false;
        for (const std::string& o : ocultas) quitada = quitada || dentroDe(o, *c);
        for (const Grupo& g : musica) for (const Medio& a : g.medios) queda = queda || (!g.lista && dentroDe(a.ruta, *c));
        if (queda || !quitada) { ++c; continue; }
        olvidarDentro(ocultas, *c);
        c = carpetasMusica.erase(c);
    }
    guardar();
    armarListas();
}

void Medios::mostrarOcultas() {
    ocultas.clear();
    guardar();
}

bool Medios::agregar(bool deMusica, const std::string& carpeta) {
    std::error_code ec;
    if (carpeta.empty() || !fs::is_directory(ruta(carpeta), ec)) return false;
    std::vector<std::string>& v = deMusica ? carpetasMusica : carpetasVideo;
    const size_t habia = ocultas.size();
    if (deMusica) olvidarDentro(ocultas, carpeta);             // elegirla otra vez trae lo que se habia quitado
    if (std::find(v.begin(), v.end(), carpeta) != v.end()) {
        if (ocultas.size() == habia) return false;
        guardar();
        return true;
    }
    v.push_back(carpeta);
    guardar();
    return true;
}

void Medios::quitar(bool deMusica, int i) {
    std::vector<std::string>& v = deMusica ? carpetasMusica : carpetasVideo;
    if (i < 0 || i >= (int)v.size()) return;
    if (deMusica) olvidarDentro(ocultas, v[i]);
    v.erase(v.begin() + i);
    guardar();
}

int Medios::agregarArchivos(bool deMusica, const std::vector<std::string>& rutas) {
    std::set<std::string> ya;                        // los que ya se ven, sueltos o por su carpeta
    std::vector<std::string>& v = deMusica ? archivosMusica : archivosVideo;
    for (const std::string& r : v) ya.insert(minus(r));
    for (const Grupo& g : deMusica ? musica : videos) for (const Medio& a : g.medios) ya.insert(minus(a.ruta));
    int n = 0;
    for (const std::string& r : rutas) {
        std::error_code ec;
        if (!(deMusica ? esAudio(r) : esVideo(r)) || !fs::is_regular_file(ruta(r), ec) || !ya.insert(minus(r)).second) continue;
        if (deMusica) ocultas.erase(minus(r));
        v.push_back(r);
        ++n;
    }
    if (n) guardar();
    return n;
}

void Medios::quitarArchivos(bool deMusica, const std::vector<std::string>& rutas) {
    std::vector<std::string>& v = deMusica ? archivosMusica : archivosVideo;
    for (const std::string& r : rutas)
        v.erase(std::remove_if(v.begin(), v.end(), [&](const std::string& a) { return minus(a) == minus(r); }), v.end());
    guardar();
}

bool esAudio(const std::string& r) { return contiene(AUDIO, minus(utf8(ruta(r).extension()))); }
bool esVideo(const std::string& r) { return contiene(VIDEO, minus(utf8(ruta(r).extension()))); }
bool archivoEnNube(const std::string& r) { return soloEnNube(ruta(r)); }

std::string leerTexto(const std::string& r) {
    if (r.empty()) return "";
    std::ifstream f(ruta(r), std::ios::binary);
    std::string d;
    char c;
    while (d.size() <= 2020 && f.get(c)) {
        const bool blanco = (unsigned char)c <= ' ';
        if (blanco && (d.empty() || d.back() == ' ')) continue;
        d += blanco ? ' ' : c;
    }
    if (d.compare(0, 3, "\xEF\xBB\xBF") == 0) d.erase(0, 3);
    if (d.size() > 2000) {
        const size_t corte = d.rfind(' ', 2000);
        d.resize(corte == std::string::npos ? 2000 : corte);
        d += "...";
    }
    return d;
}

#ifdef _WIN32
bool abrirArchivo(const std::string& r) {
    const std::wstring w = ruta(r).make_preferred().wstring();
    const std::wstring dir = ruta(r).parent_path().make_preferred().wstring();
    return (INT_PTR)ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL) > 32;
}

namespace {
std::string dialogo(void* ventana, bool carpeta, bool programa = false) {
    std::string o;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog* d = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&d))) {
        DWORD opciones = 0;
        d->GetOptions(&opciones);
        d->SetOptions(opciones | FOS_FORCEFILESYSTEM | (carpeta ? FOS_PICKFOLDERS : 0));
        if (programa) {
            const COMDLG_FILTERSPEC filtro = {L"Programas (exe)", L"*.exe"};
            d->SetFileTypes(1, &filtro);
        } else if (!carpeta) {
            const COMDLG_FILTERSPEC filtro = {L"Im\u00e1genes (jpg, png, bmp)", L"*.jpg;*.jpeg;*.png;*.bmp"};
            d->SetFileTypes(1, &filtro);
        }
        IShellItem* item = nullptr;
        if (SUCCEEDED(d->Show((HWND)ventana)) && SUCCEEDED(d->GetResult(&item))) {
            PWSTR w = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &w))) {
                o = utf8(fs::path(w));
                CoTaskMemFree(w);
            }
            item->Release();
        }
        d->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return o;
}
}  // namespace

std::string elegirCarpeta(void* ventana) { return dialogo(ventana, true); }
std::string elegirImagen(void* ventana) { return dialogo(ventana, false); }
std::string elegirPrograma(void* ventana) { return dialogo(ventana, false, true); }

std::vector<std::string> elegirArchivosDe(void* ventana, bool musica) {
    std::vector<std::string> o;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog* d = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void**)&d))) {
        DWORD opciones = 0;
        d->GetOptions(&opciones);
        d->SetOptions(opciones | FOS_FORCEFILESYSTEM | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST);
        std::wstring patron;
        std::istringstream extensiones{std::string(musica ? AUDIO : VIDEO)};
        for (std::string e; extensiones >> e;) patron += (patron.empty() ? L"*" : L";*") + std::wstring(e.begin(), e.end());
        const COMDLG_FILTERSPEC filtro = {musica ? L"M\u00fasica" : L"Videos", patron.c_str()};
        d->SetFileTypes(1, &filtro);
        IShellItemArray* lista = nullptr;
        if (SUCCEEDED(d->Show((HWND)ventana)) && SUCCEEDED(d->GetResults(&lista))) {
            DWORD n = 0;
            lista->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* item = nullptr;
                PWSTR w = nullptr;
                if (FAILED(lista->GetItemAt(i, &item))) continue;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &w))) {
                    o.push_back(utf8(fs::path(w)));
                    CoTaskMemFree(w);
                }
                item->Release();
            }
            lista->Release();
        }
        d->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return o;
}

namespace {
// Media Foundation se carga al vuelo: en los Windows "N" no viene y el launcher debe abrir igual
struct Mf {
    HRESULT (WINAPI* arrancar)(ULONG, DWORD) = nullptr;
    HRESULT (WINAPI* atributos)(IMFAttributes**, UINT32) = nullptr;
    HRESULT (WINAPI* tipo)(IMFMediaType**) = nullptr;
    HRESULT (WINAPI* lector)(LPCWSTR, IMFAttributes*, IMFSourceReader**) = nullptr;
    bool lista = false;
} mf;

template <class F> void funcion(HMODULE m, const char* nombre, F& f) {
    f = m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, nombre))) : nullptr;
}

// El siguiente fotograma, en RGB y con sus proporciones reales
bool fotograma(IMFSourceReader* lector, int visibleW, int visibleH, UINT32 pn, UINT32 pd,
               std::vector<unsigned char>& rgb, int& w, int& h) {
    const DWORD video = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    IMFSample* muestra = nullptr;
    for (int i = 0; i < 64 && !muestra; ++i) {
        DWORD banderas = 0;
        if (FAILED(lector->ReadSample(video, 0, nullptr, &banderas, nullptr, &muestra))) return false;
        if (banderas & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    if (!muestra) return false;
    UINT32 W = 0, H = 0, s = 0;
    LONG paso = 0;
    IMFMediaType* t = nullptr;
    if (SUCCEEDED(lector->GetCurrentMediaType(video, &t))) {
        MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &W, &H);
        if (SUCCEEDED(t->GetUINT32(MF_MT_DEFAULT_STRIDE, &s))) paso = (LONG)s;
        t->Release();
    }
    bool ok = false;
    auto copiar = [&](const BYTE* base, LONG salto) {        // base: primera fila de arriba
        const int cw = std::min<int>(visibleW, (int)W), ch = std::min<int>(visibleH, (int)H);
        const int sw = (int)std::min<long long>(8192, (long long)cw * pn / pd);
        if (cw < 16 || ch < 16 || sw < 16) return;
        w = sw; h = ch;
        rgb.resize((size_t)w * h * 3);
        for (int y = 0; y < h; ++y) {
            const BYTE* fila = base + (ptrdiff_t)salto * y;
            unsigned char* o = &rgb[(size_t)y * w * 3];
            for (int x = 0; x < w; ++x, o += 3) {
                const BYTE* p = fila + (size_t)((long long)x * cw / w) * 4;      // BGRA
                o[0] = p[2]; o[1] = p[1]; o[2] = p[0];
            }
        }
        ok = true;
    };
    IMFMediaBuffer* b = nullptr;
    if (W && H && W <= 8192 && H <= 8192 && SUCCEEDED(muestra->ConvertToContiguousBuffer(&b))) {
        IMF2DBuffer* dos = nullptr;
        BYTE* base = nullptr;
        LONG salto = 0;
        DWORD largo = 0;
        if (SUCCEEDED(b->QueryInterface(IID_IMF2DBuffer, (void**)&dos)) && SUCCEEDED(dos->Lock2D(&base, &salto))) {
            copiar(base, salto);
            dos->Unlock2D();
        } else if (SUCCEEDED(b->Lock(&base, nullptr, &largo))) {
            salto = paso ? paso : (LONG)W * 4;
            const size_t fila = (size_t)(salto < 0 ? -salto : salto);
            if (fila >= (size_t)W * 4 && largo >= fila * H) copiar(salto < 0 ? base + fila * (H - 1) : base, salto);
            b->Unlock();
        }
        if (dos) dos->Release();
        b->Release();
    }
    muestra->Release();
    return ok;
}

bool oscuro(const std::vector<unsigned char>& rgb) {     // un fundido a negro no sirve de miniatura
    unsigned long long suma = 0, n = 0;
    for (size_t i = 0; i < rgb.size(); i += 3 * 31, ++n) suma += rgb[i] + rgb[i + 1] + rgb[i + 2];
    return n && suma / n < 3 * 18;
}
}  // namespace

void prepararHiloMiniaturas() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HMODULE plataforma = LoadLibraryW(L"mfplat.dll"), lectura = LoadLibraryW(L"mfreadwrite.dll");
    funcion(plataforma, "MFStartup", mf.arrancar);
    funcion(plataforma, "MFCreateAttributes", mf.atributos);
    funcion(plataforma, "MFCreateMediaType", mf.tipo);
    funcion(lectura, "MFCreateSourceReaderFromURL", mf.lector);
    mf.lista = mf.arrancar && mf.atributos && mf.tipo && mf.lector && SUCCEEDED(mf.arrancar(MF_VERSION, MFSTARTUP_LITE));
}

bool mirarVideo(const std::string& r, DetalleVideo& d, std::vector<unsigned char>* rgb, int& w, int& h) {
    fs::path p = ruta(r);
    p.make_preferred();
    if (!mf.lista || soloEnNube(p)) return false;        // leerlo lo descargaria
    IMFAttributes* at = nullptr;
    if (FAILED(mf.atributos(&at, 1))) return false;
    at->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    IMFSourceReader* lector = nullptr;
    const HRESULT abierto = mf.lector(p.c_str(), at, &lector);
    at->Release();
    if (FAILED(abierto)) return false;

    PROPVARIANT v;
    PropVariantInit(&v);
    long long largo = 0;                                 // en unidades de 100 ns
    if (SUCCEEDED(lector->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &v)) && v.vt == VT_UI8)
        largo = (long long)v.uhVal.QuadPart;
    PropVariantClear(&v);
    d.segundos = (int)(largo / 10000000);

    const DWORD video = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    UINT32 aw = 0, ah = 0, pn = 1, pd = 1, giro = 0;
    IMFMediaType* t = nullptr;
    if (SUCCEEDED(lector->GetNativeMediaType(video, 0, &t))) {
        MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &aw, &ah);
        if (FAILED(MFGetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, &pn, &pd)) || !pn || !pd) pn = pd = 1;
        if (FAILED(t->GetUINT32(MF_MT_VIDEO_ROTATION, &giro))) giro = 0;
        t->Release();
    }
    d.ancho = (int)(giro == 90 || giro == 270 ? ah : aw);
    d.alto = (int)(giro == 90 || giro == 270 ? aw : ah);

    // Los videos girados (de celular) se dejan a la miniatura de Windows, que ya los endereza
    if (rgb && aw && ah && !giro && SUCCEEDED(mf.tipo(&t))) {
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        lector->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
        lector->SetStreamSelection(video, TRUE);
        const HRESULT hr = lector->SetCurrentMediaType(video, nullptr, t);
        t->Release();
        for (int parte : {35, 60}) {
            if (FAILED(hr)) break;
            if (largo) {
                PROPVARIANT donde;
                PropVariantInit(&donde);
                donde.vt = VT_I8;
                donde.hVal.QuadPart = largo / 100 * parte;
                lector->SetCurrentPosition(GUID_NULL, donde);
            }
            if (!fotograma(lector, (int)aw, (int)ah, pn, pd, *rgb, w, h) || !oscuro(*rgb) || !largo) break;
        }
    }
    lector->Release();
    return true;
}

bool miniaturaSistema(const std::string& r, std::vector<unsigned char>& rgb, int& w, int& h) {
    const std::wstring camino = ruta(r).make_preferred().wstring();
    if (soloEnNube(ruta(r))) return false;               // pedir la miniatura lo descargaria
    IShellItemImageFactory* f = nullptr;
    if (FAILED(SHCreateItemFromParsingName(camino.c_str(), nullptr, IID_IShellItemImageFactory, (void**)&f))) return false;
    HBITMAP mapa = nullptr;
    const SIZE lado = {640, 640};
    const HRESULT hr = f->GetImage(lado, (SIIGBF)(SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK), &mapa);
    f->Release();
    if (FAILED(hr) || !mapa) return false;
    BITMAP b = {};
    GetObjectW(mapa, sizeof b, &b);
    bool ok = b.bmWidth > 0 && b.bmHeight > 0 && b.bmWidth <= 4096 && b.bmHeight <= 4096;
    if (ok) {
        w = b.bmWidth; h = b.bmHeight;
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;            // de arriba hacia abajo
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        std::vector<unsigned char> bgra((size_t)w * h * 4);
        HDC dc = GetDC(nullptr);
        ok = GetDIBits(dc, mapa, 0, h, bgra.data(), &info, DIB_RGB_COLORS) == h;
        ReleaseDC(nullptr, dc);
        rgb.resize((size_t)w * h * 3);
        for (size_t i = 0; ok && i < (size_t)w * h; ++i) {
            rgb[i * 3] = bgra[i * 4 + 2]; rgb[i * 3 + 1] = bgra[i * 4 + 1]; rgb[i * 3 + 2] = bgra[i * 4];
        }
    }
    DeleteObject(mapa);
    return ok;
}
#else
// Fuera de Windows solo para probar la interfaz
bool abrirArchivo(const std::string& r) {
    if (const char* log = std::getenv("VIZ_ABIERTO")) std::ofstream(log, std::ios::app) << r << "\n";
    return true;
}
std::string elegirCarpeta(void*) { const char* v = std::getenv("VIZ_CARPETA"); return v ? v : ""; }
std::string elegirImagen(void*) { const char* v = std::getenv("VIZ_IMAGEN"); return v ? v : ""; }
std::string elegirPrograma(void*) { const char* v = std::getenv("VIZ_PROGRAMA"); return v ? v : ""; }
std::vector<std::string> elegirArchivosDe(void*, bool) {            // para probar: VIZ_ARCHIVOS="/a.mp4:/b.mkv"
    std::vector<std::string> o;
    const char* v = std::getenv("VIZ_ARCHIVOS");
    std::istringstream s(v ? v : "");
    for (std::string r; std::getline(s, r, ':');) if (!r.empty()) o.push_back(r);
    return o;
}
void prepararHiloMiniaturas() {}
bool miniaturaSistema(const std::string&, std::vector<unsigned char>& rgb, int& w, int& h);
bool mirarVideo(const std::string& r, DetalleVideo& d, std::vector<unsigned char>* rgb, int& w, int& h) {
    const char* v = std::getenv("VIZ_DETALLE");          // "segundos ancho alto"
    if (!v) return false;
    std::istringstream(v) >> d.segundos >> d.ancho >> d.alto;
    if (rgb) miniaturaSistema(r, *rgb, w, h);
    return true;
}
bool miniaturaSistema(const std::string&, std::vector<unsigned char>& rgb, int& w, int& h) {
    const char* v = std::getenv("VIZ_MINIATURA");
    int n;
    unsigned char* im = v ? stbi_load(v, &w, &h, &n, 3) : nullptr;
    if (!im) return false;
    rgb.assign(im, im + (size_t)w * h * 3);
    stbi_image_free(im);
    return true;
}
#endif
