// Lector JSON minimo para las respuestas de SteamGridDB, Twitch e IGDB.
#pragma once
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

struct Json {
    enum Tipo { NADA, BOOL, NUMERO, CADENA, LISTA, OBJETO } tipo = NADA;
    double num = 0;
    std::string str;
    std::vector<std::string> claves;   // solo en objetos, paralelo a "hijos"
    std::vector<Json> hijos;

    const Json& operator[](const char* k) const {
        for (size_t i = 0; i < claves.size(); ++i) if (claves[i] == k) return hijos[i];
        static const Json vacio;
        return vacio;
    }

    static Json leer(const std::string& s) { size_t i = 0; return valor(s, i, 0); }

private:
    static void blancos(const std::string& s, size_t& i) {
        while (i < s.size() && (std::isspace((unsigned char)s[i]) || s[i] == ',' || s[i] == ':')) ++i;
    }
    static std::string cadena(const std::string& s, size_t& i) {
        std::string o;
        for (++i; i < s.size() && s[i] != '"'; ++i) {
            if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
            char c = s[++i];
            if (c == 'u' && i + 4 < s.size()) {
                unsigned cp = (unsigned)std::strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16);
                i += 4;
                if (cp < 0x80) o += (char)cp;
                else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 63)); }
                else { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
            } else o += (c == 'n' || c == 't' || c == 'r') ? ' ' : c;
        }
        if (i < s.size()) ++i;
        return o;
    }
    static Json valor(const std::string& s, size_t& i, int nivel) {
        Json j;
        blancos(s, i);
        if (i >= s.size() || nivel > 32) { i = s.size(); return j; }
        char c = s[i];
        if (c == '{' || c == '[') {
            j.tipo = c == '{' ? OBJETO : LISTA;
            char fin = c == '{' ? '}' : ']';
            for (++i;;) {
                blancos(s, i);
                if (i >= s.size()) break;
                if (s[i] == fin) { ++i; break; }
                if (s[i] == '}' || s[i] == ']') { i = s.size(); break; }      // mal formado
                if (j.tipo == OBJETO) {
                    if (s[i] != '"') { i = s.size(); break; }
                    j.claves.push_back(cadena(s, i));
                }
                j.hijos.push_back(valor(s, i, nivel + 1));
            }
        } else if (c == '"') { j.tipo = CADENA; j.str = cadena(s, i); }
        else if (c == 't' || c == 'f') { j.tipo = BOOL; j.num = c == 't'; i += c == 't' ? 4 : 5; }
        else if (c == 'n') i += 4;
        else {
            char* fin = nullptr;
            j.num = std::strtod(s.c_str() + i, &fin);
            if (fin == s.c_str() + i) i = s.size();
            else { j.tipo = NUMERO; i = fin - s.c_str(); }
        }
        return j;
    }
};
