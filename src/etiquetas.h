// Lee de cada cancion su album, artista, titulo, pista, ano y genero (MP3, FLAC, OGG/Opus y M4A).
// Solo lee las cabeceras: las caratulas incrustadas se saltan.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

struct Etiquetas {
    std::string album, artistaAlbum, artista, titulo, genero;   // en UTF-8
    int pista = 0, disco = 0, anio = 0;
};

namespace etq {

inline uint32_t be(const unsigned char* p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
inline uint32_t le32(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

inline void punto(std::string& o, uint32_t c) {
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
}

inline bool esUtf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = s[i];
        const int n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!n || i + n > s.size()) return false;
        for (int k = 1; k < n; ++k) if (((unsigned char)s[i + k] & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}

inline std::string limpio(std::string s) {
    s = s.substr(0, s.find('\0'));
    for (char& c : s) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// Muchos MP3 dicen "Latin-1" pero traen UTF-8: si es UTF-8 valido se deja igual
inline std::string latino(const std::string& s) {
    const std::string c = s.substr(0, s.find('\0'));
    if (esUtf8(c)) return limpio(c);
    std::string o;
    for (unsigned char x : c) punto(o, x);
    return limpio(o);
}

// "2012-07-10", "10/07/2012" o "2012": el primer numero de cuatro cifras que parezca un ano
inline int anio(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        size_t j = i;
        while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
        const int n = j - i == 4 || (j - i == 8 && !i) ? std::atoi(s.substr(i, 4).c_str()) : 0;   // 20120710 tambien
        if (n >= 1900 && n <= 2100) return n;
        i = j + 1;
    }
    return 0;
}

inline std::string generoNumero(int n) {
    static const char* const G[] = {
        "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop",
        "Jazz", "Metal", "New Age", "Oldies", "Other", "Pop", "R&B", "Rap",
        "Reggae", "Rock", "Techno", "Industrial", "Alternative", "Ska", "Death Metal", "Pranks",
        "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk", "Fusion", "Trance",
        "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise",
        "Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock",
        "Ethnic", "Gothic", "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream",
        "Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle",
        "Native US", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi",
        "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock"};
    return n >= 0 && n < 80 && n != 12 ? G[n] : "";      // 12 es "Other": no dice nada
}

// Puede venir como "Rock", "17", "(17)" o "(17)Rock"
inline std::string genero(const std::string& s) {
    size_t i = 0;
    int n = -1;
    if (!s.empty() && s[0] == '(') {
        const size_t c = s.find(')');
        if (c != std::string::npos && c > 1 && s.find_first_not_of("0123456789", 1) == c) { n = std::atoi(s.c_str() + 1); i = c + 1; }
    } else if (!s.empty() && s.size() <= 3 && s.find_first_not_of("0123456789") == std::string::npos) return generoNumero(std::atoi(s.c_str()));
    const std::string resto = limpio(s.substr(i));
    if (n >= 0 && (resto.empty() || resto[0] == '(')) return generoNumero(n);
    return resto == "Other" || resto == "Unknown" ? "" : resto;
}

inline std::string textoId3(const std::string& d) {
    if (d.size() < 2) return "";
    const int cod = (unsigned char)d[0];
    if (cod == 0) return latino(d.substr(1));
    if (cod == 3) return limpio(d.substr(1));
    const unsigned char* p = (const unsigned char*)d.data() + 1;
    size_t n = d.size() - 1;
    bool grande = cod == 2;
    if (n >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF))) { grande = p[0] == 0xFE; p += 2; n -= 2; }
    std::string o;
    for (size_t i = 0; i + 1 < n; i += 2) {
        uint32_t c = grande ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i];
        if (!c) break;
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) {
            const uint32_t d2 = grande ? p[i + 2] << 8 | p[i + 3] : p[i + 3] << 8 | p[i + 2];
            c = 0x10000 + ((c - 0xD800) << 10) + (d2 - 0xDC00);
            i += 2;
        }
        punto(o, c);
    }
    return limpio(o);
}

inline std::string bytes(std::istream& f, size_t n) {
    std::string s(n, '\0');
    f.read(&s[0], (std::streamsize)n);
    s.resize((size_t)f.gcount());
    return s;
}

inline void id3(std::istream& f, Etiquetas& e) {
    const std::string c = bytes(f, 10);
    if (c.size() == 10 && c.compare(0, 3, "ID3") == 0) {
        const unsigned char* h = (const unsigned char*)c.data();
        const int version = h[3];
        const size_t fin = 10 + ((h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127));
        if (h[5] & 0x40) {                              // cabecera extendida
            const std::string x = bytes(f, 4);
            if (x.size() == 4) {
                const unsigned char* p = (const unsigned char*)x.data();
                const uint32_t n = version == 4 ? (p[0] << 21 | p[1] << 14 | p[2] << 7 | p[3]) - 4 : be(p, 4);
                f.seekg(n, std::ios::cur);
            }
        }
        const int largo = version == 2 ? 6 : 10;
        while (f && (size_t)f.tellg() + largo <= fin) {
            const std::string m = bytes(f, largo);
            if ((int)m.size() < largo || !m[0]) break;
            const unsigned char* p = (const unsigned char*)m.data();
            const std::string id = m.substr(0, version == 2 ? 3 : 4);
            const uint32_t n = version == 2 ? be(p + 3, 3)
                             : version == 4 ? (uint32_t)(p[4] << 21 | p[5] << 14 | p[6] << 7 | p[7]) : be(p + 4, 4);
            if (!n || n > fin) break;
            if (id[0] == 'T' && n <= 4096) {
                const std::string t = textoId3(bytes(f, n));
                if (id == "TALB" || id == "TAL") e.album = t;
                else if (id == "TIT2" || id == "TT2") e.titulo = t;
                else if (id == "TPE2" || id == "TP2") e.artistaAlbum = t;
                else if (id == "TPE1" || id == "TP1") e.artista = t;
                else if (id == "TCON" || id == "TCO") e.genero = genero(t);
                else if (id == "TDRC" || id == "TYER" || id == "TYE") { if (!e.anio) e.anio = anio(t); }
                else if (id == "TRCK" || id == "TRK") e.pista = std::atoi(t.c_str());
                else if (id == "TPOS" || id == "TPA") e.disco = std::atoi(t.c_str());
            } else f.seekg(n, std::ios::cur);
        }
    }
    if (!e.album.empty() && !e.artista.empty()) return;
    f.clear();                                          // ID3v1: los ultimos 128 bytes
    f.seekg(-128, std::ios::end);
    const std::string v = bytes(f, 128);
    if (v.size() != 128 || v.compare(0, 3, "TAG") != 0) return;
    if (e.titulo.empty()) e.titulo = latino(v.substr(3, 30));
    if (e.artista.empty()) e.artista = latino(v.substr(33, 30));
    if (e.album.empty()) e.album = latino(v.substr(63, 30));
    if (!e.anio) e.anio = anio(v.substr(93, 4));
    if (e.genero.empty()) e.genero = generoNumero((unsigned char)v[127]);
    if (!e.pista && !v[125]) e.pista = (unsigned char)v[126];
}

// Comentarios Vorbis: los usan FLAC, OGG y Opus
inline void vorbis(const std::string& d, size_t i, Etiquetas& e) {
    const unsigned char* p = (const unsigned char*)d.data();
    if (i + 4 > d.size()) return;
    i += 4 + (size_t)le32(p + i);                       // nombre del programa
    if (i + 4 > d.size()) return;
    uint32_t cuantos = le32(p + i);
    for (i += 4; cuantos-- && i + 4 <= d.size();) {
        const size_t n = le32(p + i);
        i += 4;
        if (n > d.size() - i) return;
        const std::string c = d.substr(i, std::min<size_t>(n, 1024));
        i += n;
        const size_t ig = c.find('=');
        if (ig == std::string::npos) continue;
        std::string k = c.substr(0, ig);
        for (char& x : k) if (x >= 'a' && x <= 'z') x -= 32;
        const std::string val = limpio(c.substr(ig + 1));
        if (k == "ALBUM") e.album = val;
        else if (k == "TITLE") e.titulo = val;
        else if (k == "ALBUMARTIST" || k == "ALBUM ARTIST") e.artistaAlbum = val;
        else if (k == "ARTIST") { if (e.artista.empty()) e.artista = val; }       // puede haber varios: el principal
        else if (k == "GENRE") { if (e.genero.empty()) e.genero = genero(val); }
        else if (k == "DATE" || k == "YEAR") { if (!e.anio) e.anio = anio(val); }
        else if (k == "TRACKNUMBER") e.pista = std::atoi(val.c_str());
        else if (k == "DISCNUMBER") e.disco = std::atoi(val.c_str());
    }
}

inline void flac(std::istream& f, Etiquetas& e) {
    if (bytes(f, 4) != "fLaC") return;
    for (int i = 0; i < 64 && f; ++i) {
        const std::string c = bytes(f, 4);
        if (c.size() != 4) return;
        const uint32_t n = be((const unsigned char*)c.data() + 1, 3);
        if ((c[0] & 127) == 4) { vorbis(bytes(f, std::min<uint32_t>(n, 1u << 20)), 0, e); return; }
        if (c[0] & 0x80) return;
        f.seekg(n, std::ios::cur);
    }
}

// Junta los paquetes de las primeras paginas OGG y busca el de comentarios
inline void ogg(std::istream& f, Etiquetas& e) {
    std::string junto;
    while (f && junto.size() < (1u << 18)) {
        const std::string c = bytes(f, 27);
        if (c.size() != 27 || c.compare(0, 4, "OggS") != 0) break;
        const std::string tabla = bytes(f, (unsigned char)c[26]);
        size_t n = 0;
        for (unsigned char x : tabla) n += x;
        junto += bytes(f, n);
    }
    size_t i = junto.find("\x03vorbis");
    if (i != std::string::npos) vorbis(junto, i + 7, e);
    else if ((i = junto.find("OpusTags")) != std::string::npos) vorbis(junto, i + 8, e);
}

// Atomos MP4: moov > udta > meta > ilst
inline void mp4(std::istream& f, uint64_t fin, int nivel, Etiquetas& e) {
    while (f && (uint64_t)f.tellg() + 8 <= fin) {
        const uint64_t aqui = (uint64_t)f.tellg();
        const std::string c = bytes(f, 8);
        if (c.size() != 8) return;
        uint64_t n = be((const unsigned char*)c.data(), 4), cab = 8;
        if (n == 1) {
            const std::string x = bytes(f, 8);
            if (x.size() != 8) return;
            n = (uint64_t)be((const unsigned char*)x.data(), 4) << 32 | be((const unsigned char*)x.data() + 4, 4);
            cab = 16;
        }
        if (!n) n = fin - aqui;
        if (n < cab || aqui + n > fin) return;
        const std::string id = c.substr(4, 4);
        if (nivel < 3 && id == (nivel == 0 ? "moov" : nivel == 1 ? "udta" : "meta")) {
            if (id == "meta") f.seekg(4, std::ios::cur);
            mp4(f, aqui + n, nivel + 1, e);
        } else if (nivel == 3 && id == "ilst") mp4(f, aqui + n, 4, e);
        else if (nivel == 4 && n > cab + 16 && n < 4096) {
            const std::string d = bytes(f, (size_t)(n - cab));
            if (d.size() > 16 && d.compare(4, 4, "data") == 0) {
                const std::string v = d.substr(16);
                if (id == "\xA9""alb") e.album = limpio(v);
                else if (id == "\xA9""nam") e.titulo = limpio(v);
                else if (id == "aART") e.artistaAlbum = limpio(v);
                else if (id == "\xA9""ART") e.artista = limpio(v);
                else if (id == "\xA9""gen") e.genero = genero(limpio(v));
                else if (id == "gnre" && v.size() >= 2) { if (e.genero.empty()) e.genero = generoNumero((int)be((const unsigned char*)v.data(), 2) - 1); }
                else if (id == "\xA9""day") e.anio = anio(v);
                else if (id == "trkn" && v.size() >= 4) e.pista = be((const unsigned char*)v.data() + 2, 2);
                else if (id == "disk" && v.size() >= 4) e.disco = be((const unsigned char*)v.data() + 2, 2);
            }
        }
        f.clear();
        f.seekg((std::streamoff)(aqui + n));
    }
}

}  // namespace etq

inline Etiquetas leerEtiquetas(const std::filesystem::path& archivo, const std::string& ext) {
    Etiquetas e;
    std::ifstream f(archivo, std::ios::binary);
    if (!f) return e;
    if (ext == ".mp3" || ext == ".aac") etq::id3(f, e);
    else if (ext == ".flac") etq::flac(f, e);
    else if (ext == ".ogg" || ext == ".opus") etq::ogg(f, e);
    else if (ext == ".m4a") {
        std::error_code ec;
        const uint64_t n = std::filesystem::file_size(archivo, ec);
        if (!ec) etq::mp4(f, n, 0, e);
    }
    return e;
}
