// Doom: se juega con Woof! (programa aparte en app/woof). Aqui solo se leen los WAD
// para saber si son un juego base o un mod y que juego base necesita cada mod.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace doom {
namespace fs = std::filesystem;

struct Wad {
    fs::path ruta;
    std::string nombre;     // nombre de archivo en minusculas
    bool base = false;      // IWAD: juego completo
    int mapas = 0;          // 0: sin mapas, 1: ExMy (Doom), 2: MAPxx (Doom II)
};

inline std::string minusculas(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline bool leer(const fs::path& p, Wad& w) {
    std::ifstream f(p, std::ios::binary);
    unsigned char c[12];
    if (!f.read((char*)c, 12)) return false;
    const bool base = !std::memcmp(c, "IWAD", 4);
    if (!base && std::memcmp(c, "PWAD", 4)) return false;
    auto le = [](const unsigned char* b) {
        return (unsigned)b[0] | (unsigned)b[1] << 8 | (unsigned)b[2] << 16 | (unsigned)b[3] << 24;
    };
    unsigned total = le(c + 4), indice = le(c + 8);
    w = Wad();
    w.ruta = p;
    w.nombre = minusculas(p.filename().u8string());
    w.base = base;
    f.seekg(indice);
    for (unsigned i = 0; i < total && i < 200000 && !w.mapas; ++i) {
        unsigned char l[16];
        if (!f.read((char*)l, 16)) break;
        const char* n = (const char*)l + 8;
        auto cifra = [n](int k) { return std::isdigit((unsigned char)n[k]) != 0; };
        if (!std::memcmp(n, "MAP", 3) && cifra(3) && cifra(4) && !n[5]) w.mapas = 2;
        else if (n[0] == 'E' && cifra(1) && n[2] == 'M' && cifra(3) && !n[4]) w.mapas = 1;
    }
    return true;
}

// Todos los WAD de la carpeta y de sus subcarpetas directas
inline std::vector<Wad> buscar(const fs::path& carpeta) {
    std::vector<Wad> v;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(carpeta, fs::directory_options::skip_permission_denied, ec), fin;
         !ec && it != fin; it.increment(ec)) {
        std::error_code e2;
        if (it.depth() >= 1) it.disable_recursion_pending();
        if (!it->is_regular_file(e2) || minusculas(it->path().extension().u8string()) != ".wad") continue;
        Wad w;
        if (leer(it->path(), w) && w.nombre != "woof.wad" && w.nombre != "prboom.wad") v.push_back(w);
    }
    std::sort(v.begin(), v.end(), [](const Wad& a, const Wad& b) { return a.ruta < b.ruta; });
    return v;
}

// Nombre conocido de un juego base, o "" (ayuda a encontrar la portada)
inline std::string titulo(const std::string& archivo) {
    static const char* const T[][2] = {
        {"doom.wad", "Doom"}, {"doomu.wad", "The Ultimate Doom"}, {"doom1.wad", "Doom Shareware"},
        {"doom2.wad", "Doom II"}, {"doom2f.wad", "Doom II"}, {"tnt.wad", "Final Doom: TNT Evilution"},
        {"plutonia.wad", "Final Doom: The Plutonia Experiment"}, {"chex.wad", "Chex Quest"},
        {"hacx.wad", "HacX"}, {"freedoom1.wad", "Freedoom Phase 1"}, {"freedoom2.wad", "Freedoom Phase 2"},
        {"freedm.wad", "FreeDM"}};
    for (auto& p : T) if (archivo == p[0]) return p[1];
    return "";
}

// Juego base para un mod. Si el mod esta en roms/doom/<tnt|plutonia|doom|doom2|...>/ se usa ese.
// El shareware (doom1.wad) no sirve: no admite mods.
inline const Wad* elegirBase(const Wad& mod, const std::vector<Wad>& todos) {
    auto hallar = [&](const std::string& nombre) -> const Wad* {
        for (const Wad& w : todos) if (w.base && w.nombre == nombre) return &w;
        return nullptr;
    };
    if (const Wad* w = hallar(minusculas(mod.ruta.parent_path().filename().u8string()) + ".wad")) return w;
    static const char* const UNO[] = {"doom.wad", "doomu.wad", "freedoom1.wad"};
    static const char* const DOS[] = {"doom2.wad", "freedoom2.wad", "tnt.wad", "plutonia.wad"};
    static const char* const SIN[] = {"doom2.wad", "doom.wad", "doomu.wad", "freedoom2.wad", "freedoom1.wad"};
    if (mod.mapas == 1) { for (const char* n : UNO) if (const Wad* w = hallar(n)) return w; }
    else if (mod.mapas == 2) { for (const char* n : DOS) if (const Wad* w = hallar(n)) return w; }
    else { for (const char* n : SIN) if (const Wad* w = hallar(n)) return w; }
    return nullptr;
}

// woof.exe en app/woof o en la carpeta que deja el zip al descomprimirlo
inline fs::path programa(const fs::path& carpeta) {
#ifdef _WIN32
    const char* const nombre = "woof.exe";
#else
    const char* const nombre = "woof";
#endif
    std::error_code ec;
    for (fs::recursive_directory_iterator it(carpeta, fs::directory_options::skip_permission_denied, ec), fin;
         !ec && it != fin; it.increment(ec)) {
        std::error_code e2;
        if (it.depth() >= 2) it.disable_recursion_pending();
        if (it->is_regular_file(e2) && minusculas(it->path().filename().u8string()) == nombre) return it->path();
    }
    return {};
}

}  // namespace doom
