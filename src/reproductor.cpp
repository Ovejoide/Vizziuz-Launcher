#include "reproductor.h"
#include "json.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <functional>
#include <random>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <winhttp.h>
#include <appmodel.h>
#else
#include "red.h"
#include <arpa/inet.h>
#include <csignal>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

void dormir(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::string minusculas(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Que reproductor es segun el nombre de su .exe
Programa reconocer(const std::string& ruta, const std::string& nombre = "") {
    const std::string archivo = minusculas(fs::u8path(ruta).filename().u8string());
    auto empieza = [&](const char* s) { return archivo.rfind(s, 0) == 0; };
    Programa p{nombre, ruta, Control::BASICO};
    if (empieza("vlc")) p = {"VLC", ruta, Control::VLC};
    else if (empieza("mpc-be")) p = {"MPC-BE", ruta, Control::MPC};
    else if (empieza("mpc-hc")) p = {"MPC-HC", ruta, Control::MPC};
    else if (archivo == "mpv" || empieza("mpv.")) p = {"mpv", ruta, Control::MPV};
    else if (empieza("potplayer")) p.nombre = "PotPlayer";
    else if (empieza("wmplayer")) p.nombre = "Windows Media Player Legacy";
    else if (archivo == "aimp.exe") p.nombre = "AIMP";
    else if (archivo == "foobar2000.exe") p.nombre = "foobar2000";
    else if (archivo == "musicbee.exe") p.nombre = "MusicBee";
    else if (archivo == "winamp.exe") p.nombre = "Winamp";
    if (p.nombre.empty()) p.nombre = fs::u8path(ruta).stem().u8string();
    return p;
}

std::string base64(const std::string& s) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    unsigned v = 0;
    int bits = 0;
    for (unsigned char c : s) {
        v = v << 8 | c;
        for (bits += 8; bits >= 6; bits -= 6) o += T[(v >> (bits - 6)) & 63];
    }
    if (bits) o += T[(v << (6 - bits)) & 63];
    while (o.size() % 4) o += '=';
    return o;
}

#ifdef _WIN32
std::wstring ancho(const std::string& s) { return fs::u8path(s).wstring(); }

// ---------------------------------------------------------------- buscar

std::string leerRegistro(HKEY raiz, const wchar_t* clave, const wchar_t* valor, REGSAM vista = 0) {
    HKEY k;
    wchar_t dato[1024] = {};
    DWORD n = sizeof dato - sizeof(wchar_t), tipo = 0;
    if (RegOpenKeyExW(raiz, clave, 0, KEY_READ | vista, &k) != ERROR_SUCCESS) return "";
    const bool ok = RegQueryValueExW(k, valor, nullptr, &tipo, (LPBYTE)dato, &n) == ERROR_SUCCESS &&
                    (tipo == REG_SZ || tipo == REG_EXPAND_SZ);
    RegCloseKey(k);
    if (!ok) return "";
    wchar_t abierto[1024] = {};
    ExpandEnvironmentStringsW(dato, abierto, 1023);
    std::wstring s = abierto;
    if (s.size() > 1 && s.front() == L'"') s = s.substr(1, s.find(L'"', 1) - 1);
    return fs::path(s).u8string();
}

// Programas que Windows ofrece en "Abrir con" para esa extension
void deAbrirCon(const wchar_t* extension, std::vector<std::string>& rutas, std::vector<std::string>& nombres) {
    IEnumAssocHandlers* lista = nullptr;
    if (FAILED(SHAssocEnumHandlers(extension, ASSOC_FILTER_RECOMMENDED, &lista)) || !lista) return;
    IAssocHandler* h = nullptr;
    ULONG n = 0;
    while (lista->Next(1, &h, &n) == S_OK && h) {
        LPWSTR ruta = nullptr, nombre = nullptr;
        if (SUCCEEDED(h->GetName(&ruta)) && ruta) {
            rutas.push_back(fs::path(ruta).u8string());
            nombres.push_back(SUCCEEDED(h->GetUIName(&nombre)) && nombre ? fs::path(nombre).u8string() : "");
        }
        CoTaskMemFree(ruta);
        CoTaskMemFree(nombre);
        h->Release();
        h = nullptr;
    }
    lista->Release();
}

// El Windows Media Player nuevo ("Reproductor multimedia") es una app de la Store: no tiene un
// .exe que se pueda abrir y se activa por su identificador
const char* APP_REPRODUCTOR = "app:Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic";

bool hayReproductorNuevo() {
    const wchar_t* familia = L"Microsoft.ZuneMusic_8wekyb3d8bbwe";
    UINT32 n = 0, largo = 0;
    if (GetPackagesByPackageFamily(familia, &n, nullptr, &largo, nullptr) != ERROR_INSUFFICIENT_BUFFER || !n) return false;
    std::vector<PWSTR> paquetes(n);
    std::vector<wchar_t> texto(largo);
    if (GetPackagesByPackageFamily(familia, &n, paquetes.data(), &largo, texto.data()) != ERROR_SUCCESS) return false;
    for (UINT32 i = 0; i < n; ++i) {                        // "Microsoft.ZuneMusic_11.x..."
        const wchar_t* version = wcschr(paquetes[i], L'_');
        if (version && _wtoi(version + 1) >= 11) return true;      // la 10 era Groove, solo musica
    }
    return false;
}

// ---------------------------------------------------------------- lanzar

// Abre los archivos con esa app y devuelve su proceso
void* lanzarApp(const std::string& id, const std::vector<std::string>& archivos) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    std::vector<PIDLIST_ABSOLUTE> elementos;
    for (const std::string& a : archivos) {
        PIDLIST_ABSOLUTE e = nullptr;
        if (SUCCEEDED(SHParseDisplayName(fs::u8path(a).make_preferred().wstring().c_str(), nullptr, &e, 0, nullptr)))
            elementos.push_back(e);
    }
    IShellItemArray* lista = nullptr;
    IApplicationActivationManager* activador = nullptr;
    DWORD pid = 0;
    if (!elementos.empty() &&
        SUCCEEDED(SHCreateShellItemArrayFromIDLists((UINT)elementos.size(), (PCIDLIST_ABSOLUTE_ARRAY)elementos.data(), &lista)) &&
        SUCCEEDED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                   IID_PPV_ARGS(&activador)))) {
        CoAllowSetForegroundWindow(activador, nullptr);
        if (FAILED(activador->ActivateForFile(ancho(id).c_str(), lista, L"open", &pid))) pid = 0;
    }
    if (activador) activador->Release();
    if (lista) lista->Release();
    for (PIDLIST_ABSOLUTE e : elementos) CoTaskMemFree(e);
    if (com) CoUninitialize();
    return pid ? OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
}

std::wstring citar(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
    std::wstring o = L"\"";
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] == L'"') o += L'\\';
        o += a[i];
    }
    if (!a.empty() && a.back() == L'\\') o += L'\\';
    return o + L"\"";
}

std::wstring lineaDe(const std::string& exe, const std::vector<std::string>& args, const std::string& archivo) {
    std::wstring o = citar(ancho(exe));
    for (const std::string& a : args) o += L" " + citar(ancho(a));
    fs::path video = fs::u8path(archivo);
    return o + L" " + citar(video.make_preferred().wstring());
}

HANDLE crear(const std::wstring& exe, std::wstring orden) {
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe.c_str(), &orden[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return nullptr;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

void* lanzar(const std::string& exe, const std::vector<std::string>& args, const std::string& archivo) {
    return crear(ancho(exe), lineaDe(exe, args, archivo));
}

BOOL CALLBACK cerrarVentana(HWND w, LPARAM pid) {
    DWORD suyo = 0;
    GetWindowThreadProcessId(w, &suyo);
    if (suyo == (DWORD)pid && IsWindowVisible(w)) PostMessageW(w, WM_CLOSE, 0, 0);
    return TRUE;
}
void pedirCierre(long pid) { EnumWindows(cerrarVentana, (LPARAM)pid); }
long numero(void* p) { return (long)GetProcessId((HANDLE)p); }
bool sigueAbierto(void* p) { return WaitForSingleObject((HANDLE)p, 0) == WAIT_TIMEOUT; }
void soltarProceso(void* p) { CloseHandle((HANDLE)p); }

// status.json de VLC; solo en este equipo, sin proxy
std::string consultar(int puerto, const std::string& clave, const std::string& orden, const char* que = "status") {
    std::string cuerpo;
    HINTERNET s = WinHttpOpen(L"VizziuzLauncher", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
    if (!s) return cuerpo;
    WinHttpSetTimeouts(s, 500, 500, 500, 800);
    HINTERNET c = WinHttpConnect(s, L"127.0.0.1", (INTERNET_PORT)puerto, 0);
    const std::wstring camino = L"/requests/" + ancho(que) + L".json" + std::wstring(orden.begin(), orden.end());
    HINTERNET q = c ? WinHttpOpenRequest(c, L"GET", camino.c_str(), nullptr, nullptr, nullptr, 0) : nullptr;
    if (q) {
        const std::string credencial = base64(":" + clave);
        const std::wstring cab = L"Authorization: Basic " + std::wstring(credencial.begin(), credencial.end());
        DWORD estado = 0, n = sizeof estado;
        if (WinHttpSendRequest(q, cab.c_str(), (DWORD)-1, nullptr, 0, 0, 0) && WinHttpReceiveResponse(q, nullptr) &&
            WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &estado, &n, nullptr) &&
            estado == 200) {
            char buf[8192];
            DWORD leido = 0;
            while (WinHttpReadData(q, buf, sizeof buf, &leido) && leido && cuerpo.size() < 8000000) cuerpo.append(buf, leido);
        }
        WinHttpCloseHandle(q);
    }
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return cuerpo;
}

// Canal de mpv
struct Canal {
    HANDLE h = INVALID_HANDLE_VALUE;
    bool abrir(const std::string& nombre) {
        h = CreateFileA(nombre.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        return h != INVALID_HANDLE_VALUE;
    }
    bool escribir(const std::string& s) {
        DWORD n = 0;
        return WriteFile(h, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size();
    }
    std::string leer() {                          // lo que haya llegado, sin esperar
        DWORD hay = 0, n = 0;
        char buf[4096];
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &hay, nullptr) || !hay) return "";
        return ReadFile(h, buf, std::min<DWORD>(hay, sizeof buf), &n, nullptr) ? std::string(buf, n) : "";
    }
    ~Canal() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
std::string nombreCanal(unsigned n) { return "\\\\.\\pipe\\vizziuz-mpv-" + std::to_string(n); }

// Control remoto de VLC (texto por un puerto local)
struct Enchufe {
    SOCKET f = INVALID_SOCKET;
    bool abrir(int puerto) {
        WSADATA d;
        static const bool listo = WSAStartup(MAKEWORD(2, 2), &d) == 0;
        if (!listo) return false;
        f = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)puerto);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (f != INVALID_SOCKET && connect(f, (sockaddr*)&a, sizeof a) == 0) return true;
        if (f != INVALID_SOCKET) closesocket(f);
        f = INVALID_SOCKET;
        return false;
    }
    void escribir(const std::string& s) { send(f, s.data(), (int)s.size(), 0); }
    std::string leer() {
        u_long hay = 0;
        char buf[4096];
        if (ioctlsocket(f, FIONREAD, &hay) != 0 || !hay) return "";
        const int n = recv(f, buf, (int)std::min<u_long>(hay, sizeof buf), 0);
        return n > 0 ? std::string(buf, n) : "";
    }
    ~Enchufe() { if (f != INVALID_SOCKET) closesocket(f); }
};

#else   // ------------------------------------------------ fuera de Windows: solo para probar

bool sigueAbierto(void* p) { int s; return waitpid((pid_t)(long)p, &s, WNOHANG) == 0; }
void soltarProceso(void*) {}
void pedirCierre(long pid) { kill((pid_t)pid, SIGTERM); }
long numero(void* p) { return (long)p; }
void* lanzar(const std::string& exe, const std::vector<std::string>& args, const std::string& archivo) {
    std::vector<char*> v = {const_cast<char*>(exe.c_str())};
    for (const std::string& a : args) v.push_back(const_cast<char*>(a.c_str()));
    v.push_back(const_cast<char*>(archivo.c_str()));
    v.push_back(nullptr);
    const pid_t p = fork();
    if (p == 0) { execv(exe.c_str(), v.data()); _exit(127); }
    return p > 0 ? (void*)(long)p : nullptr;
}
std::string consultar(int puerto, const std::string& clave, const std::string& orden, const char* que = "status") {
    const Respuesta r = http("http://127.0.0.1:" + std::to_string(puerto) + "/requests/" + std::string(que) + ".json" + orden,
                             {"Authorization: Basic " + base64(":" + clave)});
    return r.estado == 200 ? r.cuerpo : "";
}
struct Canal {
    int f = -1;
    bool abrir(const std::string& nombre) {
        f = socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un a = {};
        a.sun_family = AF_UNIX;
        std::strncpy(a.sun_path, nombre.c_str(), sizeof a.sun_path - 1);
        if (connect(f, (sockaddr*)&a, sizeof a) == 0) return true;
        close(f);
        f = -1;
        return false;
    }
    bool escribir(const std::string& s) { return send(f, s.data(), s.size(), MSG_NOSIGNAL) == (ssize_t)s.size(); }
    std::string leer() {
        char buf[4096];
        const ssize_t n = recv(f, buf, sizeof buf, MSG_DONTWAIT);
        return n > 0 ? std::string(buf, n) : "";
    }
    ~Canal() { if (f >= 0) close(f); }
};
std::string nombreCanal(unsigned n) { return "/tmp/vizziuz-mpv-" + std::to_string(n) + ".sock"; }

struct Enchufe {
    int f = -1;
    bool abrir(int puerto) {
        f = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a = {};
        a.sin_family = AF_INET;
        a.sin_port = htons((uint16_t)puerto);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(f, (sockaddr*)&a, sizeof a) == 0) return true;
        close(f);
        f = -1;
        return false;
    }
    void escribir(const std::string& s) { send(f, s.data(), s.size(), MSG_NOSIGNAL); }
    std::string leer() {
        char buf[4096];
        const ssize_t n = recv(f, buf, sizeof buf, MSG_DONTWAIT);
        return n > 0 ? std::string(buf, n) : "";
    }
    ~Enchufe() { if (f >= 0) close(f); }
};
#endif

// Saca de "texto" la primera lista completa de pistas de VLC. ids y nombres van a la par; activa: puesto o -1
bool listaVlc(std::string& texto, bool& deAudio, std::vector<int>& ids, std::vector<std::string>& nombres, int& activa) {
    const size_t a = texto.find("+----[ audio-es ]"), s = texto.find("+----[ spu-es ]");
    const size_t desde = std::min(a, s);
    if (desde == std::string::npos) return false;
    deAudio = desde == a;
    const size_t fin = texto.find(deAudio ? "+----[ end of audio-es ]" : "+----[ end of spu-es ]", desde);
    if (fin == std::string::npos) return false;
    ids.clear();
    nombres.clear();
    activa = -1;
    for (size_t i = texto.find('\n', desde); i < fin; i = texto.find('\n', i + 1)) {
        const size_t j = texto.find('\n', i + 1);
        std::string l = texto.substr(i + 1, (j == std::string::npos ? fin : j) - i - 1);
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        const size_t guion = l.find(" - ");
        if (l.rfind("| ", 0) != 0 || guion == std::string::npos) continue;
        const bool puesta = l.size() > 2 && l.compare(l.size() - 2, 2, " *") == 0;
        if (puesta) l.resize(l.size() - 2);
        const int id = std::atoi(l.c_str() + 2);
        if (id < 0) continue;                       // "Desactivar"
        if (puesta) activa = (int)ids.size();
        ids.push_back(id);
        nombres.push_back(l.substr(guion + 3));
    }
    texto.erase(0, fin + 10);
    return true;
}

}  // namespace

std::string exeDeVerdad(const std::string& ruta) {
    const std::string nombre = minusculas(fs::u8path(ruta).filename().u8string());
    if (nombre.size() < 12 || nombre.compare(nombre.size() - 12, 12, "portable.exe") != 0) return ruta;
    std::error_code ec;
    for (const char* camino : {"App/vlc/vlc.exe", "App/MPC-BE64/mpc-be64.exe", "App/MPC-BE/mpc-be.exe",
                               "App/MPC-HC64/mpc-hc64.exe", "App/MPC-HC/mpc-hc64.exe", "App/MPC-HC/mpc-hc.exe",
                               "App/mpv/mpv.exe"}) {
        const fs::path p = fs::u8path(ruta).parent_path() / fs::u8path(camino);
        if (fs::is_regular_file(p, ec)) return fs::path(p).make_preferred().u8string();
    }
    return ruta;
}

std::vector<Programa> buscarReproductores(const std::vector<std::string>& propios) {
    std::vector<Programa> v;
    std::error_code ec;
    auto sumar = [&](const std::string& ruta, const std::string& nombre) {
        if (ruta.empty() || !fs::is_regular_file(fs::u8path(ruta), ec)) return;
        const Programa p = reconocer(ruta, nombre);
        for (const Programa& q : v)
            if (minusculas(q.ruta) == minusculas(ruta) || (p.completo() && q.nombre == p.nombre)) return;
        v.push_back(p);
    };
#ifdef _WIN32
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    std::vector<std::string> raices;
    for (const wchar_t* var : {L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)"})
        if (const wchar_t* d = _wgetenv(var)) raices.push_back(fs::path(d).u8string());
    if (const wchar_t* d = _wgetenv(L"LOCALAPPDATA")) raices.push_back((fs::path(d) / "Programs").u8string());

    for (REGSAM vista : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
        const std::string vlc = leerRegistro(HKEY_LOCAL_MACHINE, L"SOFTWARE\\VideoLAN\\VLC", L"InstallDir", vista);
        if (!vlc.empty()) sumar((fs::u8path(vlc) / "vlc.exe").u8string(), "VLC");
    }
    for (const wchar_t* exe : {L"vlc.exe", L"mpc-be64.exe", L"mpc-be.exe", L"mpc-hc64.exe", L"mpc-hc.exe", L"mpv.exe",
                               L"PotPlayerMini64.exe", L"PotPlayerMini.exe"}) {
        const std::wstring clave = std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + exe;
        sumar(leerRegistro(HKEY_LOCAL_MACHINE, clave.c_str(), nullptr), "");
        sumar(leerRegistro(HKEY_CURRENT_USER, clave.c_str(), nullptr), "");
    }
    sumar(leerRegistro(HKEY_CURRENT_USER, L"SOFTWARE\\MPC-BE", L"ExePath"), "MPC-BE");
    sumar(leerRegistro(HKEY_CURRENT_USER, L"SOFTWARE\\MPC-HC\\MPC-HC", L"ExePath"), "MPC-HC");
    for (const std::string& r : raices)
        for (const char* camino : {"VideoLAN/VLC/vlc.exe", "MPC-BE/mpc-be64.exe", "MPC-BE x64/mpc-be64.exe",
                                   "MPC-BE/mpc-be.exe", "MPC-BE x86/mpc-be.exe", "MPC-HC/mpc-hc64.exe",
                                   "MPC-HC x64/mpc-hc64.exe", "MPC-HC/mpc-hc.exe",
                                   "K-Lite Codec Pack/MPC-HC64/mpc-hc64.exe", "mpv/mpv.exe",
                                   "DAUM/PotPlayer/PotPlayerMini64.exe", "DAUM/PotPlayer/PotPlayerMini.exe"})
            sumar((fs::u8path(r) / fs::u8path(camino)).make_preferred().u8string(), "");
    if (hayReproductorNuevo()) v.push_back({"Windows Media Player", APP_REPRODUCTOR, Control::BASICO});

    // El resto: lo que Windows ofrece para abrir videos, sin navegadores ni editores
    std::vector<std::string> rutas, nombres;
    deAbrirCon(L".mp4", rutas, nombres);
    deAbrirCon(L".mkv", rutas, nombres);
    for (size_t i = 0; i < rutas.size(); ++i) {
        const std::string todo = minusculas(fs::u8path(rutas[i]).filename().u8string() + " " + nombres[i]);
        bool no = todo.find(".exe") == std::string::npos;
        for (const char* x : {"chrome", "msedge", "firefox", "opera", "brave", "iexplore", "photo", "foto", "premiere",
                              "after effects", "afterfx", "resolve", "capcut", "filmora", "handbrake", "obs",
                              "audacity", "editor", "notepad", "paint", "rundll", "explorer", "openwith", "beats",
                              "vizziuz", "microsoft.media.player", "clipchamp", "blender", "vegas", "shotcut", "kdenlive"})
            if (todo.find(x) != std::string::npos) no = true;
        if (!no) sumar(rutas[i], nombres[i]);
    }
    if (com) CoUninitialize();
#else
    // Para probar: VIZ_REPRODUCTORES="/ruta/a/vlc.sh:/ruta/a/mpv"
    if (const char* env = std::getenv("VIZ_REPRODUCTORES")) {
        std::string s = env;
        for (size_t a = 0, b; a <= s.size(); a = b + 1) {
            b = s.find(':', a);
            if (b == std::string::npos) b = s.size();
            sumar(s.substr(a, b - a), "");
        }
    }
#endif
    // Los agregados a mano entran aunque ya haya otro igual instalado
    for (const std::string& ruta : propios) {
        if (!fs::is_regular_file(fs::u8path(ruta), ec)) continue;          // p. ej. un USB sin conectar
        bool esta = false;
        for (const Programa& q : v)
            if (minusculas(q.ruta) == minusculas(ruta)) esta = true;
        if (esta) continue;
        v.push_back(reconocer(ruta));
        v.back().propio = true;
    }
    std::stable_sort(v.begin(), v.end(), [](const Programa& a, const Programa& b) { return (int)a.control < (int)b.control; });
    return v;
}

std::vector<Programa> buscarReproductoresMusica(const std::vector<std::string>& propios) {
    std::vector<Programa> v;
    std::error_code ec;
    auto sumar = [&](const std::string& ruta, const std::string& nombre, bool propio = false) {
        if (ruta.empty() || !fs::is_regular_file(fs::u8path(ruta), ec)) return;
        Programa p = reconocer(ruta, nombre);
        p.propio = propio;
        for (const Programa& q : v)          // los agregados a mano entran aunque ya haya otro igual
            if (minusculas(q.ruta) == minusculas(ruta) || (!propio && q.nombre == p.nombre)) return;
        v.push_back(p);
    };
#ifdef _WIN32
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    if (hayReproductorNuevo()) v.push_back({"Windows Media Player", APP_REPRODUCTOR, Control::BASICO});
    for (const wchar_t* exe : {L"AIMP.exe", L"foobar2000.exe", L"MusicBee.exe", L"winamp.exe", L"vlc.exe"}) {
        const std::wstring clave = std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + exe;
        sumar(leerRegistro(HKEY_LOCAL_MACHINE, clave.c_str(), nullptr), "");
        sumar(leerRegistro(HKEY_CURRENT_USER, clave.c_str(), nullptr), "");
    }
    for (const wchar_t* var : {L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)"})
        if (const wchar_t* d = _wgetenv(var))
            for (const char* camino : {"AIMP/AIMP.exe", "foobar2000/foobar2000.exe", "MusicBee/MusicBee.exe",
                                       "Winamp/winamp.exe", "VideoLAN/VLC/vlc.exe"})
                sumar((fs::path(d) / fs::u8path(camino)).make_preferred().u8string(), "");
    // De los de video, los que tambien abren listas de musica (no editores ni conversores)
    for (const Programa& p : buscarReproductores())
        if (p.completo() || p.nombre == "PotPlayer" || p.nombre == "Windows Media Player Legacy") sumar(p.ruta, p.nombre);
    if (com) CoUninitialize();
#else
    v = buscarReproductores();
#endif
    for (const std::string& ruta : propios) sumar(ruta, "", true);
    return v;
}

namespace {
#ifdef _WIN32
// Identificador de la app de la Store que abre ese tipo de archivo; "" si es un programa normal
std::string appPredeterminada(const std::string& archivo) {
    wchar_t id[512] = {};
    DWORD n = 511;
    const std::wstring ext = fs::u8path(archivo).extension().wstring();
    if (FAILED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_APPID, ext.c_str(), nullptr, id, &n))) return "";
    const std::string s = fs::path(id).u8string();
    return s.find('!') == std::string::npos ? "" : "app:" + s;
}
#endif

// Lista para el reproductor: .m3u8 (la entienden casi todos) o .wpl (el Windows Media Player antiguo)
std::string escribirLista(const std::vector<std::string>& canciones, const std::string& carpeta, bool wpl,
                          const char* nombre = nullptr) {
    const fs::path destino = fs::absolute(fs::u8path(carpeta)) / (nombre ? nombre : wpl ? "musica.wpl" : "musica.m3u8");
    std::ofstream f(destino, std::ios::binary);
    if (wpl) f << "<?wpl version=\"1.0\"?>\r\n<smil><head><title>Vizziuz Launcher</title></head><body><seq>\r\n";
    else f << "#EXTM3U\r\n";
    for (const std::string& c : canciones) {
        const std::string ruta = fs::u8path(c).make_preferred().u8string();
        if (!wpl) { f << ruta << "\r\n"; continue; }
        f << "<media src=\"";
        for (char x : ruta) {
            if (x == '&') f << "&amp;";
            else if (x == '\'') f << "&apos;";
            else f << x;
        }
        f << "\"/>\r\n";
    }
    if (wpl) f << "</seq></body></smil>\r\n";
    f.close();
    return f ? fs::path(destino).make_preferred().u8string() : "";
}
}  // namespace

bool abrirMusica(const Programa& p, const std::vector<std::string>& canciones, const std::string& carpeta) {
    std::error_code ec;
    if (canciones.empty()) return false;
    std::string ruta = p.ruta;
#ifdef _WIN32
    if (p.control == Control::SISTEMA) {
        ruta = appPredeterminada(canciones[0]);
        if (ruta.empty()) ruta = programaPredeterminado(canciones[0]);
    }
    const bool app = ruta.rfind("app:", 0) == 0;
#else
    if (p.control == Control::SISTEMA) ruta = programaPredeterminado(canciones[0]);
    const bool app = false;
#endif
    if (ruta.empty() || (!app && !fs::is_regular_file(fs::u8path(ruta), ec))) return false;
    const std::string exe = app ? "" : minusculas(fs::u8path(ruta).filename().u8string());
    // A las apps de la Store van los archivos sueltos: la de Windows no lee listas con tildes en las rutas
    const std::string archivo = app || canciones.size() == 1 ? canciones[0]
                                                      : escribirLista(canciones, carpeta, exe == "wmplayer.exe");
    if (archivo.empty()) return false;
    void* h = nullptr;
#ifdef _WIN32
    if (app) h = lanzarApp(ruta.substr(4), canciones);
#endif
    // mpv abre siempre otra ventana: la de antes se cierra, para que no suenen dos a la vez
    static long mpvAnterior = 0;
    static void* mpvProceso = nullptr;
    if (mpvProceso) {
        if (sigueAbierto(mpvProceso)) pedirCierre(mpvAnterior);
        soltarProceso(mpvProceso);
        mpvProceso = nullptr;
    }
    if (!app) {
        const Control c = reconocer(ruta).control;
        std::vector<std::string> args;
        if (c == Control::VLC) args = {"--one-instance", "--no-playlist-enqueue", "--no-random"};
        else if (c == Control::MPV) args = {"--force-window=yes", "--no-shuffle"};
        h = lanzar(ruta, args, archivo);
        if (h && c == Control::MPV) {
            mpvProceso = h;
            mpvAnterior = numero(h);
            return true;
        }
    }
    if (!h) return false;
    soltarProceso(h);
    return true;
}

std::string programaPredeterminado(const std::string& archivo) {
#ifdef _WIN32
    wchar_t exe[1024] = {};
    DWORD n = 1023;
    const std::wstring ext = fs::u8path(archivo).extension().wstring();
    if (FAILED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, ext.c_str(), nullptr, exe, &n))) return "";
    return fs::path(exe).u8string();
#else
    (void)archivo;
    const char* v = std::getenv("VIZ_PREDETERMINADO");
    return v ? v : "";
#endif
}

// ---------------------------------------------------------------- seguir

#ifdef _WIN32
namespace {
LRESULT CALLBACK ventanaAnfitriona(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COPYDATA) {
        auto* r = (Reproductor*)GetWindowLongPtrW(w, GWLP_USERDATA);
        const auto* c = (const COPYDATASTRUCT*)lp;
        if (r && c->lpData && c->cbData >= sizeof(wchar_t)) {
            const std::wstring texto((const wchar_t*)c->lpData, c->cbData / sizeof(wchar_t));
            r->mensajeMpc((unsigned)c->dwData, texto.c_str(), (void*)wp);
        }
        return TRUE;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
void enviarMpc(void* destino, HWND origen, unsigned comando, const std::wstring& texto = L"") {
    if (!destino) return;
    COPYDATASTRUCT c = {comando, (DWORD)((texto.size() + 1) * sizeof(wchar_t)), (void*)texto.c_str()};
    DWORD_PTR r = 0;
    SendMessageTimeoutW((HWND)destino, WM_COPYDATA, (WPARAM)origen, (LPARAM)&c, SMTO_ABORTIFHUNG, 400, &r);
}
}  // namespace

void Reproductor::mensajeMpc(unsigned comando, const wchar_t* texto, void* de) {
    if (comando == 0x50000000) { ventanaMpc = de; return; }              // saludo
    std::lock_guard<std::mutex> g(m);
    if (comando == 0x50000009) { e.fin = true; return; }                  // llego al final
    if (comando == 0x50000007 || comando == 0x50000008) {                // posicion
        const int t = (int)_wtof(texto);
        if (t > 0) e.segundos = t;               // al detenerse informa 0
        return;
    }
    if (comando == 0x50000003 || comando == 0x50000004 || comando == 0x50000005) {
        std::vector<std::wstring> campos(1);                              // separados por |, escapado \|
        for (const wchar_t* p = texto; *p; ++p)
            if (p[0] == L'\\' && p[1] == L'|') campos.back() += *++p;
            else if (*p == L'|') campos.emplace_back();
            else campos.back() += *p;
        if (comando == 0x50000004) listaSub = campos;
        else if (comando == 0x50000005) listaAudio = campos;
        else if (campos.size() >= 5) e.duracion = _wtoi(campos[4].c_str());
    }
}

void Reproductor::seguirMpc(std::string exe, std::vector<std::string> args, std::string ruta) {
    static const wchar_t* CLASE = L"VizziuzAnfitrion";
    WNDCLASSW wc = {};
    wc.lpfnWndProc = ventanaAnfitriona;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = CLASE;
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(0, CLASE, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    if (w) SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)this);
    ventanaMpc = nullptr;
    listaAudio.clear();
    listaSub.clear();
    // Con /slave el reproductor saluda a esa ventana; su numero cabe en 32 bits
    if (w) { args.push_back("/slave"); args.push_back(std::to_string((int)(INT_PTR)w)); }
    HANDLE proceso = w ? (HANDLE)lanzar(exe, args, ruta) : nullptr;
    pid = proceso ? numero(proceso) : 0;
    fallo = !proceso;
    lanzado = true;
    if (!proceso) { if (w) DestroyWindow(w); return; }

    DWORD ultimo = 0, ultimaPista = 0, conVideo = 0, abierto = GetTickCount();
    std::vector<Orden> ordenes;
    bool cambiarAudio = false, cambiarSub = false;     // ordenes del mando que esperan la lista
    while (!salir) {
        MsgWaitForMultipleObjects(1, &proceso, FALSE, 100, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!sigueAbierto(proceso)) {
            std::lock_guard<std::mutex> g(m);
            // Sin saludo y cerrado enseguida: le paso el video a una ventana suya ya abierta
            if (!ventanaMpc && GetTickCount() - abierto < 5000) e.suelto = true;
            else e.cerrado = true;
            pid = 0;
            break;
        }
        if (ventanaMpc && GetTickCount() - ultimo >= 400) {
            ultimo = GetTickCount();
            enviarMpc(ventanaMpc, w, 0xA0003004);                        // pedir posicion
        }
        if (sacar(ordenes))
            for (Orden o : ordenes) {
                if (o == Orden::PAUSA) enviarMpc(ventanaMpc, w, 0xA0000003);
                else if (o == Orden::ATRAS) enviarMpc(ventanaMpc, w, 0xA0003005, L"-10");
                else if (o == Orden::ADELANTE) enviarMpc(ventanaMpc, w, 0xA0003005, L"10");
                else if (o == Orden::SALTAR && destinoSalto >= 0) enviarMpc(ventanaMpc, w, 0xA0002000, std::to_wstring(destinoSalto.load()));
                else if (o == Orden::SALTAR) enviarMpc(ventanaMpc, w, 0xA0003005, std::to_wstring(SALTO_OPENING));
                else if (o == Orden::SUBIR) enviarMpc(ventanaMpc, w, 0xA0004003);
                else if (o == Orden::BAJAR) enviarMpc(ventanaMpc, w, 0xA0004004);
                else {                                                   // primero la lista, luego la siguiente
                    (o == Orden::AUDIO ? cambiarAudio : cambiarSub) = true;
                    enviarMpc(ventanaMpc, w, o == Orden::AUDIO ? 0xA0003001 : 0xA0003000);
                }
            }
        // Las pistas, cada segundo y pasado un momento desde que hay video
        bool hayVideo;
        { std::lock_guard<std::mutex> g(m); hayVideo = e.duracion > 0; }
        if (hayVideo && !conVideo) conVideo = GetTickCount();
        if (ventanaMpc && conVideo && GetTickCount() - conVideo >= 1500 && GetTickCount() - ultimaPista >= 1000) {
            ultimaPista = GetTickCount();
            enviarMpc(ventanaMpc, w, 0xA0003001);
            enviarMpc(ventanaMpc, w, 0xA0003000);
        }
        for (const bool deAudio : {true, false}) {
            std::vector<std::wstring> lista;
            { std::lock_guard<std::mutex> g(m); lista.swap(deAudio ? listaAudio : listaSub); }
            if (lista.size() < 2) continue;                              // nombres... y al final la activa
            const int n = (int)lista.size() - 1, activa = _wtoi(lista.back().c_str());
            bool& cambiar = deAudio ? cambiarAudio : cambiarSub;
            int poner = -2;
            if (cambiar) {                                               // los subtitulos tambien se apagan (-1)
                cambiar = false;
                poner = deAudio ? (activa + 1) % n : (activa + 1 >= n ? -1 : activa + 1);
            } else if (conVideo && GetTickCount() - conVideo >= 1500) {
                std::vector<std::string> nombres;
                for (int i = 0; i < n; ++i) nombres.push_back(fs::path(lista[i]).u8string());
                poner = revisarPista(deAudio, nombres, activa);
            }
            if (poner != -2) enviarMpc(ventanaMpc, w, deAudio ? 0xA0002004 : 0xA0002005, std::to_wstring(poner));
        }
    }
    soltarProceso(proceso);
    DestroyWindow(w);
}
#endif

bool Reproductor::sacar(std::vector<Orden>& ordenes) {
    std::lock_guard<std::mutex> g(m);
    ordenes.clear();
    ordenes.swap(cola);
    return !ordenes.empty();
}

int Reproductor::revisarPista(bool deAudio, const std::vector<std::string>& nombres, int activa) {
    int poner = -2;
    Pista nueva;
    if (deAudio && activa < 0) return poner;          // sin audio no es algo que convenga repetir
    if ((deAudio ? audio : subtitulos).leer(nombres, activa, poner, nueva)) {
        std::lock_guard<std::mutex> g(m);
        (deAudio ? e.elegidas.audio : e.elegidas.sub) = nueva;
    }
    return poner;
}

void Reproductor::anotar(int segundos, int duracion) {
    std::lock_guard<std::mutex> g(m);
    e.segundos = segundos;
    e.duracion = duracion;
}

void Reproductor::seguirVlc(void* proceso, int puerto, std::string clave, int puertoPistas) {
    std::vector<Orden> ordenes;
    Enchufe control;
    bool conectado = false;
    std::string texto;
    int sonando = 0;                                   // vueltas desde que empezo a verse
    auto leer = [&](const std::string& orden) {
        const std::string cuerpo = consultar(puerto, clave, orden);
        if (cuerpo.empty()) return;
        const Json j = Json::leer(cuerpo);
        const std::string& como = j["state"].str;
        const int t = (int)j["time"].num, largo = (int)j["length"].num;
        // Al detenerse VLC informa 0: se queda con lo ultimo visto
        if ((como == "playing" || como == "paused") && largo > 0) {
            anotar(t, largo);
            if (!sonando) sonando = 1;
        }
    };
    for (int vuelta = 0; !salir; ++vuelta) {
        if (!sigueAbierto(proceso)) {
            std::lock_guard<std::mutex> g(m);
            e.cerrado = true;
            pid = 0;
            break;
        }
        if (sacar(ordenes))
            for (Orden o : ordenes) {
                if (o == Orden::SALTAR) {
                    leer(destinoSalto >= 0 ? "?command=seek&val=" + std::to_string(destinoSalto.load())
                                           : "?command=seek&val=%2B" + std::to_string(SALTO_OPENING));
                    continue;
                }
                const char* c = o == Orden::PAUSA ? "pl_pause" : o == Orden::ATRAS ? "seek&val=-10"
                              : o == Orden::ADELANTE ? "seek&val=%2B10" : o == Orden::SUBIR ? "volume&val=%2B13"
                              : o == Orden::BAJAR ? "volume&val=-13" : o == Orden::AUDIO ? "key&val=audio-track"
                                                                     : "key&val=subtitle-track";
                leer(std::string("?command=") + c);
            }
        if (vuelta % 4 == 0) leer("");
        // Las pistas tardan un momento en quedar puestas: se miran pasado 1,5 s y luego cada segundo
        if (sonando) ++sonando;
        if (sonando > 15) {
            if (!conectado) conectado = sonando % 10 == 6 && control.abrir(puertoPistas);
            if (conectado) {
                for (std::string s = control.leer(); !s.empty(); s = control.leer()) texto += s;
                bool deAudio;
                std::vector<int> ids;
                std::vector<std::string> nombres;
                int activa;
                while (listaVlc(texto, deAudio, ids, nombres, activa)) {
                    const int poner = revisarPista(deAudio, nombres, activa);
                    if (poner != -2)
                        control.escribir((deAudio ? "atrack " : "strack ") + std::to_string(poner < 0 ? -1 : ids[poner]) + "\n");
                }
                if (texto.size() > 60000) texto.clear();
                if (sonando % 10 == 7) control.escribir("atrack\nstrack\n");
            }
        }
        dormir(100);
    }
    soltarProceso(proceso);
}

void Reproductor::seguirMpv(void* proceso, std::string nombre) {
    Canal canal;
    bool conectado = false;
    std::string resto;
    double posicion = -1;
    std::vector<Orden> ordenes;
    for (int vuelta = 0; !salir; ++vuelta) {
        const bool abierto = sigueAbierto(proceso);
        if (conectado) {                                    // respuestas y avisos, una linea cada uno
            for (std::string s = canal.leer(); !s.empty(); s = canal.leer()) resto += s;
            for (size_t n; (n = resto.find('\n')) != std::string::npos; resto.erase(0, n + 1)) {
                const Json j = Json::leer(resto.substr(0, n));
                const int id = (int)j["request_id"].num;
                if (id == 3 && j["error"].str == "success") {                  // lista de pistas
                    for (const bool deAudio : {true, false}) {
                        std::vector<int> ids;
                        std::vector<std::string> nombres;
                        int activa = -1;
                        for (const Json& p : j["data"].hijos) {
                            if (p["type"].str != (deAudio ? "audio" : "sub")) continue;
                            if (p["selected"].num > 0 && activa < 0) activa = (int)ids.size();
                            ids.push_back((int)p["id"].num);
                            nombres.push_back(p["lang"].str + " " + p["title"].str);
                        }
                        const int poner = revisarPista(deAudio, nombres, activa);
                        if (poner != -2)
                            canal.escribir(std::string("{\"command\":[\"set_property\",\"") + (deAudio ? "aid" : "sid") + "\"," +
                                           (poner < 0 ? "\"no\"" : std::to_string(ids[poner])) + "]}\n");
                    }
                    continue;
                }
                if (j["event"].str == "end-file" && j["reason"].str == "eof") {
                    std::lock_guard<std::mutex> g(m);
                    e.fin = true;
                } else if (id == 1 && j["error"].str == "success") posicion = j["data"].num;
                else if (id == 2 && j["error"].str == "success" && posicion >= 0) anotar((int)posicion, (int)j["data"].num);
            }
        }
        if (!abierto) {
            std::lock_guard<std::mutex> g(m);
            e.cerrado = true;
            pid = 0;
            break;
        }
        if (!conectado) conectado = canal.abrir(nombre);
        else {
            if (sacar(ordenes))
                for (Orden o : ordenes) {
                    if (o == Orden::SALTAR) {                       // con la barra a la vista
                        canal.escribir("{\"command\":[\"osd-auto\",\"seek\"," +
                                       (destinoSalto >= 0 ? std::to_string(destinoSalto.load()) + ",\"absolute\""
                                                          : std::to_string(SALTO_OPENING)) + "]}\n");
                        continue;
                    }
                    const char* c = o == Orden::PAUSA ? "\"cycle\",\"pause\"" : o == Orden::ATRAS ? "\"seek\",-10"
                                  : o == Orden::ADELANTE ? "\"seek\",10" : o == Orden::SUBIR ? "\"add\",\"volume\",5"
                                  : o == Orden::BAJAR ? "\"add\",\"volume\",-5" : o == Orden::AUDIO ? "\"cycle\",\"audio\""
                                                                               : "\"cycle\",\"sub\"";
                    canal.escribir("{\"command\":[" + std::string(c) + "]}\n");
                }
            if (vuelta % 4 == 0)
                canal.escribir("{\"command\":[\"get_property\",\"time-pos\"],\"request_id\":1}\n"
                               "{\"command\":[\"get_property\",\"duration\"],\"request_id\":2}\n");
            // Las pistas, cada segundo y solo con el video ya cargado
            if (vuelta % 10 == 5 && posicion >= 0)
                canal.escribir("{\"command\":[\"get_property\",\"track-list\"],\"request_id\":3}\n");
        }
        dormir(100);
    }
    soltarProceso(proceso);
}

// Reproductor sin forma de consultarlo: solo se sabe cuando se cierra
void Reproductor::seguirProceso(void* proceso) {
    const auto desde = std::chrono::steady_clock::now();
    while (!salir) {
        if (!sigueAbierto(proceso)) {
            const bool enseguida = std::chrono::steady_clock::now() - desde < std::chrono::seconds(5);
            std::lock_guard<std::mutex> g(m);
            (enseguida ? e.suelto : e.cerrado) = true;
            pid = 0;
            break;
        }
        dormir(200);
    }
    soltarProceso(proceso);
}

bool Reproductor::abrir(const Programa& p, const std::string& ruta, int desde, const Preferencia& pistas) {
    soltar();
    audio.empezar(pistas.audio);
    subtitulos.empezar(pistas.sub);
    std::error_code ec;
    const bool app = p.ruta.rfind("app:", 0) == 0;          // app de la Store, no un .exe
    if (p.control == Control::SISTEMA || (!app && !fs::is_regular_file(fs::u8path(p.ruta), ec)) ||
        !fs::is_regular_file(fs::u8path(ruta), ec))
        return false;
    std::random_device azar;
    {
        std::lock_guard<std::mutex> g(m);
        e = EstadoVideo{};
        e.activo = true;
        e.segundos = desde;
        cola.clear();
    }
    salir = false;
    std::vector<std::string> args;
    if (p.control == Control::MPC) {
#ifdef _WIN32
        args = {"/new", "/play", "/fullscreen", "/close"};
        if (desde > 0) { args.push_back("/start"); args.push_back(std::to_string(desde * 1000LL)); }
        lanzado = false;
        hilo = std::thread(&Reproductor::seguirMpc, this, p.ruta, args, ruta);
        while (!lanzado) dormir(5);
        if (fallo) { soltar(); return false; }
        return true;
#else
        return false;
#endif
    }
    const int puerto = 49200 + (int)(azar() % 700);
    const int puertoPistas = puerto + 700;
    const std::string clave = std::to_string(azar()) + std::to_string(azar());
    const std::string canal = nombreCanal(azar());
    if (p.control == Control::VLC) {
        // Ventana propia aunque VLC este abierto, y sin su "continuar donde lo dejaste": eso lo lleva el launcher
        args = {"--no-one-instance", "--play-and-exit", "--fullscreen", "--no-video-title-show", "--qt-continue=0",
                "--no-repeat", "--no-loop", "--extraintf=http:luarc", "--http-host=127.0.0.1",
                "--http-port=" + std::to_string(puerto), "--http-password=" + clave,
                "--rc-host=127.0.0.1:" + std::to_string(puertoPistas)};
        if (desde > 0) args.push_back("--start-time=" + std::to_string(desde));
    } else if (p.control == Control::MPV) {
        args = {"--fullscreen", "--keep-open=no", "--no-resume-playback", "--input-ipc-server=" + canal};
        if (desde > 0) args.push_back("--start=" + std::to_string(desde));
    }
    void* proceso = nullptr;
#ifdef _WIN32
    if (app) proceso = lanzarApp(p.ruta.substr(4), {ruta});
    else
#endif
        proceso = lanzar(p.ruta, args, ruta);
    if (!proceso) return false;
    pid = numero(proceso);
    if (p.control == Control::VLC) hilo = std::thread(&Reproductor::seguirVlc, this, proceso, puerto, clave, puertoPistas);
    else if (p.control == Control::MPV) hilo = std::thread(&Reproductor::seguirMpv, this, proceso, canal);
    else hilo = std::thread(&Reproductor::seguirProceso, this, proceso);
    return true;
}

EstadoVideo Reproductor::estado() {
    std::lock_guard<std::mutex> g(m);
    return e;
}

void Reproductor::mandar(Orden o, int destino) {
    std::lock_guard<std::mutex> g(m);
    // Cerca del final no queda opening: saltar daria el capitulo por visto sin querer
    if (o == Orden::SALTAR && (destino >= 0 ? destino : e.segundos + SALTO_OPENING) + 5 >= e.duracion) return;
    if (o == Orden::SALTAR) destinoSalto = destino;
    if (e.activo && !e.cerrado && cola.size() < 8) cola.push_back(o);
}

void Reproductor::cerrar() {
    const long p = pid;
    if (p) pedirCierre(p);
    soltar();
}

void Reproductor::pedirSalir() {
    const long p = pid;
    if (p) pedirCierre(p);
}

bool Reproductor::enFrente() const {
    const long p = pid;
    if (!p) return false;
#ifdef _WIN32
    DWORD suyo = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &suyo);
    return suyo == (DWORD)p;
#else
    const char* v = std::getenv("VIZ_ENFRENTE");
    return !v || v[0] != '0';
#endif
}

#ifdef _WIN32
namespace {
struct Buscada { DWORD pid; HWND w; long area; };
BOOL CALLBACK mayorVentana(HWND w, LPARAM p) {          // la del video: la mas grande de las suyas
    Buscada& b = *(Buscada*)p;
    DWORD suyo = 0;
    RECT r;
    GetWindowThreadProcessId(w, &suyo);
    if (suyo != b.pid || !IsWindowVisible(w) || IsIconic(w) || !GetWindowRect(w, &r)) return TRUE;
    const long area = (r.right - r.left) * (r.bottom - r.top);
    if (area > b.area) { b.area = area; b.w = w; }
    return TRUE;
}
}  // namespace
#endif

bool Reproductor::aLaVista() const {
    if (enFrente()) return true;
#ifdef _WIN32
    const long p = pid;
    if (!p) return false;
    DWORD suyo = 0;
    const HWND activa = GetForegroundWindow();
    GetWindowThreadProcessId(activa, &suyo);
    if (suyo != GetCurrentProcessId() && activa) {      // el boton de saltar el opening es del launcher
        // Otra cosa a pantalla completa puede ser un juego: esos botones son suyos
        wchar_t clase[64] = {};
        GetClassNameW(activa, clase, 63);
        RECT r;
        MONITORINFO mi = {};
        mi.cbSize = sizeof mi;
        const bool escritorio = !wcscmp(clase, L"Progman") || !wcscmp(clase, L"WorkerW");
        if (!escritorio && GetWindowRect(activa, &r) && GetMonitorInfoW(MonitorFromWindow(activa, MONITOR_DEFAULTTONEAREST), &mi) &&
            r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom &&
            !IsZoomed(activa))
            return false;
    }
    Buscada b{(DWORD)p, nullptr, 0};
    EnumWindows(mayorVentana, (LPARAM)&b);
    RECT r;
    if (!b.w || !GetWindowRect(b.w, &r)) return false;
    // Si en alguno de estos puntos se ve el video, no esta tapado
    for (int fy : {2, 1, 3})
        for (int fx : {2, 1, 3}) {
            const POINT q = {r.left + (r.right - r.left) * fx / 4, r.top + (r.bottom - r.top) * fy / 4};
            const HWND w = WindowFromPoint(q);
            suyo = 0;
            if (w) GetWindowThreadProcessId(w, &suyo);
            if (suyo == (DWORD)p) return true;
        }
#endif
    return false;
}

void Reproductor::soltar() {
    salir = true;
    if (hilo.joinable()) hilo.join();
    pid = 0;
    std::lock_guard<std::mutex> g(m);
    e = EstadoVideo{};
    cola.clear();
}

// --- Musica en VLC ---
#ifdef _WIN32
namespace {
// El proceso se cierra cuando se cierre lo que devuelve, tambien si el launcher falla. nullptr si no se pudo
HANDLE atar(HANDLE proceso) {
    HANDLE t = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limite = {};
    limite.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (t && SetInformationJobObject(t, JobObjectExtendedLimitInformation, &limite, sizeof limite) && AssignProcessToJobObject(t, proceso)) return t;
    if (t) CloseHandle(t);
    return nullptr;
}

// Volumen de un programa en el mezclador de Windows, de 0 a 1. poner < 0: solo leerlo. -1 si aun no suena
float volumenDe(DWORD pid, float poner) {
    float hay = -1;
    IMMDeviceEnumerator* todos = nullptr;
    IMMDevice* salida = nullptr;
    IAudioSessionManager2* gestor = nullptr;
    IAudioSessionEnumerator* sesiones = nullptr;
    int n = 0;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&todos)) &&
        SUCCEEDED(todos->GetDefaultAudioEndpoint(eRender, eMultimedia, &salida)) &&
        SUCCEEDED(salida->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)&gestor)) &&
        SUCCEEDED(gestor->GetSessionEnumerator(&sesiones)) && SUCCEEDED(sesiones->GetCount(&n)))
        for (int i = 0; i < n; ++i) {
            IAudioSessionControl* una = nullptr;
            IAudioSessionControl2* mas = nullptr;
            ISimpleAudioVolume* v = nullptr;
            DWORD suyo = 0;
            if (SUCCEEDED(sesiones->GetSession(i, &una)) && SUCCEEDED(una->QueryInterface(__uuidof(IAudioSessionControl2), (void**)&mas)) &&
                SUCCEEDED(mas->GetProcessId(&suyo)) && suyo == pid && SUCCEEDED(mas->QueryInterface(__uuidof(ISimpleAudioVolume), (void**)&v))) {
                if (poner >= 0) v->SetMasterVolume(std::min(poner, 1.f), nullptr);
                v->GetMasterVolume(&hay);
            }
            if (v) v->Release();
            if (mas) mas->Release();
            if (una) una->Release();
        }
    if (sesiones) sesiones->Release();
    if (gestor) gestor->Release();
    if (salida) salida->Release();
    if (todos) todos->Release();
    return hay;
}

// Lo que va contando MPC-BE. Solo lo toca su hilo
struct ConMpc {
    HWND ventana = nullptr;
    int carga = 0;                    // 0 nada, 1 abriendo, 2 abierta, 3 cerrando
    bool fin = false, pausa = false;
    bool intento = false, mala = false;   // empezo a abrir la cancion, y no pudo
    double segundos = 0;
    int duracion = 0;
};
// Sus avisos ("no se puede abrir...") no los ve nadie y lo dejarian esperando
BOOL CALLBACK cerrarAviso(HWND w, LPARAM) {
    wchar_t clase[16] = {};
    GetClassNameW(w, clase, 15);
    if (!wcscmp(clase, L"#32770") && IsWindowVisible(w)) PostMessageW(w, WM_CLOSE, 0, 0);
    return TRUE;
}
LRESULT CALLBACK oyenteMpc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg != WM_COPYDATA) return DefWindowProcW(w, msg, wp, lp);
    auto* c = (ConMpc*)GetWindowLongPtrW(w, GWLP_USERDATA);
    const auto* d = (const COPYDATASTRUCT*)lp;
    if (!c || !d->lpData || d->cbData < sizeof(wchar_t)) return TRUE;
    std::wstring s((const wchar_t*)d->lpData, d->cbData / sizeof(wchar_t));
    s.resize(wcslen(s.c_str()));
    switch (d->dwData) {
        case 0x50000000: c->ventana = (HWND)wp; break;
        case 0x50000001:
            c->carga = _wtoi(s.c_str());
            if (c->carga == 1) c->intento = true;
            else if (c->carga == 2) c->mala = false;
            else if (c->intento && (c->carga == 0 || c->carga > 3)) c->mala = true;
            break;
        case 0x50000002: c->pausa = _wtoi(s.c_str()) == 1; break;
        case 0x50000003: c->duracion = _wtoi(s.c_str() + (s.rfind(L'|') == std::wstring::npos ? 0 : s.rfind(L'|') + 1)); break;
        case 0x50000007: case 0x50000008: if (c->carga == 2) c->segundos = _wtof(s.c_str()); break;
        case 0x50000009: if (c->carga == 2) c->fin = true; break;        // al cambiar de archivo tambien avisa: ese no cuenta
    }
    return TRUE;
}
}  // namespace

// MPC-BE no tiene modo sin ventana: se abre en un escritorio de Windows que no se ve. La cola la lleva el launcher,
// que le da las canciones de una en una
void ReproductorMusica::seguirMpcBe(std::string exe, std::vector<std::string> canciones) {
    static std::atomic<int> cuantos{0};
    const std::wstring nombre = L"VizziuzMusica" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(++cuantos);
    HDESK escritorio = CreateDesktopW(nombre.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    ConMpc mpc;
    HWND w = nullptr;
    PROCESS_INFORMATION pi = {};
    if (escritorio && SetThreadDesktop(escritorio)) {        // los mensajes no pasan de un escritorio a otro: este hilo va alli
        WNDCLASSW wc = {};
        wc.lpfnWndProc = oyenteMpc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VizziuzMusicaMpc";
        RegisterClassW(&wc);
        w = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    }
    if (w) {
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&mpc);
        std::wstring orden_ = citar(ancho(exe)) + L" /new /minimized /nofocus /slave " + std::to_wstring((int)(INT_PTR)w);
        STARTUPINFOW si = {};
        si.cb = sizeof si;
        si.lpDesktop = (LPWSTR)nombre.c_str();
        if (CreateProcessW(ancho(exe).c_str(), &orden_[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            atado = atar(pi.hProcess);
            if (!atado) TerminateProcess(pi.hProcess, 0);
        }
    }
    fallo = !atado;
    lanzado = true;
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const int n = (int)canciones.size();
    std::vector<int> orden(n);
    for (int i = 0; i < n; ++i) orden[i] = i;
    std::mt19937 azar{std::random_device{}()};
    int va = 0, malas = 0;
    bool pedida = false, conVolumen = false;
    DWORD desde = GetTickCount(), ultimo = 0, ultimoVolumen = 0, ultimoAviso = 0;
    auto poner = [&](int cual) {
        va = cual;
        mpc.fin = mpc.intento = mpc.mala = false;
        mpc.carga = 0;
        mpc.segundos = 0;
        mpc.duracion = 0;
        enviarMpc(mpc.ventana, w, 0xA0000000, fs::u8path(canciones[orden[va]]).make_preferred().wstring());
        desde = GetTickCount();
    };
    auto terminar = [&] {
        std::lock_guard<std::mutex> g(m);
        e.cerrado = true;
    };
    // La que sigue sola; false si ya no hay
    auto seguirCola = [&] {
        if (repetir == 2) poner(va);
        else if (va + 1 < n) poner(va + 1);
        else if (repetir == 1) poner(0);
        else return false;
        return true;
    };
    while (!salir && !fallo) {
        MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, 60, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        const DWORD ahora = GetTickCount();
        if (!sigueAbierto(pi.hProcess) || (!mpc.ventana && ahora - desde > 10000)) { terminar(); break; }
        if (!mpc.ventana) continue;
        if (!pedida) { pedida = true; poner(0); continue; }
        if (mpc.carga != 2 && ahora - ultimoAviso > 200) { ultimoAviso = ahora; EnumDesktopWindows(escritorio, cerrarAviso, 0); }
        if (mpc.carga == 2) malas = 0;
        else if ((mpc.mala && ahora - desde > 500) || ahora - desde > 8000) {             // no se pudo abrir: la siguiente, y si fallan todas, se acabo
            if (++malas >= n || (repetir == 2 && malas > 1) || !seguirCola()) { terminar(); break; }
            continue;
        }
        if (mpc.fin) {
            mpc.fin = false;
            if (!seguirCola()) { terminar(); break; }
            continue;
        }
        std::vector<Orden> ordenes;
        {
            std::lock_guard<std::mutex> g(m);
            ordenes.swap(cola);
        }
        if (const int s = destino.exchange(-1); s >= 0) enviarMpc(mpc.ventana, w, 0xA0002000, std::to_wstring(s));
        int nuevo = volumenPedido.exchange(-1);
        if (nuevo >= 0) nuevo = std::clamp(nuevo, 0, 100) * 256 / 100;
        for (Orden o : ordenes) switch (o) {
            case PAUSA: enviarMpc(mpc.ventana, w, 0xA0000003); break;
            case CALLAR: enviarMpc(mpc.ventana, w, 0xA0000005); break;
            case ANTERIOR:                          // en la primera vuelve a empezar, salvo que se repita todo
                if (va == 0 && repetir != 1) enviarMpc(mpc.ventana, w, 0xA0002000, L"0");
                else poner((va + n - 1) % n);
                break;
            case SIGUIENTE: poner((va + 1) % n); break;
            case ATRAS: enviarMpc(mpc.ventana, w, 0xA0003005, L"-10"); break;
            case ADELANTE: enviarMpc(mpc.ventana, w, 0xA0003005, L"10"); break;
            case SUBIR: case BAJAR: nuevo = std::clamp((nuevo >= 0 ? nuevo : std::max(0, volumen.load())) + (o == SUBIR ? 13 : -13), 0, 256); break;
            case REPETIR: repetir = (repetir + 1) % 3; break;
            case MEZCLAR:
                if (n - va > 2) {
                    const std::vector<int> antes = orden;
                    while (orden == antes) std::shuffle(orden.begin() + va + 1, orden.end(), azar);
                }
                break;
        }
        // Windows recuerda el volumen de cada programa; al empezar se pone el que ya tenia la musica
        if (nuevo >= 0) { volumen = nuevo; volumenDe(pi.dwProcessId, nuevo / 256.f); }
        else if (mpc.carga == 2 && ahora - ultimoVolumen > (conVolumen ? 1000u : 150u)) {
            ultimoVolumen = ahora;
            const float v = volumenDe(pi.dwProcessId, !conVolumen && volumen >= 0 ? volumen / 256.f : -1.f);
            if (v >= 0) { volumen = (int)std::lround(v * 256); conVolumen = true; }
        }
        if (mpc.carga == 2 && ahora - ultimo > 300) { ultimo = ahora; enviarMpc(mpc.ventana, w, 0xA0003004); }
        std::lock_guard<std::mutex> g(m);
        e.sono = e.sono || mpc.carga == 2;
        e.pausa = mpc.pausa;
        e.indice = orden[va];
        e.puesto = va + 1;
        e.repetir = repetir;
        e.siguiente = repetir == 2 ? orden[va] : va + 1 < n ? orden[va + 1] : repetir == 1 ? orden[0] : -1;
        e.segundos = (int)mpc.segundos;
        e.duracion = mpc.duracion;
        e.volumen = volumen < 0 ? -1 : (int)(volumen * 100 / 256. + .5);
    }
    if (atado) { CloseHandle((HANDLE)atado); atado = nullptr; }          // lo cierra
    if (pi.hProcess) { WaitForSingleObject(pi.hProcess, 2000); CloseHandle(pi.hProcess); }
    if (com) CoUninitialize();
    if (w) DestroyWindow(w);
    if (escritorio) CloseDesktop(escritorio);
}
#endif

bool ReproductorMusica::abrir(const Programa& p, const std::vector<std::string>& canciones, const std::string& carpeta) {
    std::error_code ec;
    if (canciones.empty()) return false;
    std::string exe = p.ruta;
    if (p.control == Control::SISTEMA) {
#ifdef _WIN32
        if (!appPredeterminada(canciones[0]).empty()) return false;
#endif
        exe = programaPredeterminado(canciones[0]);
    }
    if (exe.empty() || !fs::is_regular_file(fs::u8path(exe), ec)) return false;
    const Programa cual = reconocer(exe);
#ifdef _WIN32
    if (cual.nombre == "MPC-BE") {
        cerrar();
        {
            std::lock_guard<std::mutex> g(m);
            e = EstadoMusica{};
            e.activa = true;
            cola.clear();
        }
        salir = lanzado = fallo = false;
        hilo = std::thread(&ReproductorMusica::seguirMpcBe, this, exe, canciones);
        while (!lanzado) dormir(5);
        if (!fallo) return true;
        cerrar();
        return false;
    }
#endif
    if (cual.control != Control::VLC) return false;
    const std::string archivo = canciones.size() == 1 ? canciones[0] : escribirLista(canciones, carpeta, false);
    if (archivo.empty()) return false;
    cerrar();                                       // que no suenen dos a la vez
    std::random_device azar;
    const int puerto = 50600 + (int)(azar() % 700);
    const std::string clave = std::to_string(azar()) + std::to_string(azar());
    void* proceso = lanzar(exe, {"--intf=dummy", "--dummy-quiet", "--no-interact", "--no-video", "--no-one-instance", "--play-and-exit",
                                 "--no-random", "--no-repeat", "--no-loop", "--extraintf=http",
                                 "--http-host=127.0.0.1", "--http-port=" + std::to_string(puerto), "--http-password=" + clave}, archivo);
    if (!proceso) return false;
#ifdef _WIN32
    atado = atar((HANDLE)proceso);
    if (!atado) {
        TerminateProcess((HANDLE)proceso, 0);       // un VLC invisible no puede quedarse suelto
        soltarProceso(proceso);
        cerrar();
        return false;
    }
#endif
    {
        std::lock_guard<std::mutex> g(m);
        e = EstadoMusica{};
        e.activa = true;
        cola.clear();
    }
    salir = false;
    pid = numero(proceso);
    hilo = std::thread(&ReproductorMusica::seguir, this, proceso, puerto, clave, canciones, carpeta);
    return true;
}

namespace {
// "file:///C:/M%C3%BAsica/1.mp3" y "C:\Música\1.mp3" quedan igual
std::string comparable(std::string r) {
    if (r.rfind("file://", 0) == 0) {
        r.erase(0, 7);
        if (r.size() > 2 && r[0] == '/' && r[2] == ':') r.erase(0, 1);
        std::string o;
        for (size_t i = 0; i < r.size(); ++i) {
            if (r[i] == '%' && i + 2 < r.size()) { o += (char)std::strtol(r.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
            else o += r[i];
        }
        r = o;
    }
    std::replace(r.begin(), r.end(), '\\', '/');
    return minusculas(r);
}
std::string paraUrl(const std::string& s) {
    static const char* H = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c;
        else { o += '%'; o += H[c >> 4]; o += H[c & 15]; }
    }
    return o;
}
}  // namespace

void ReproductorMusica::seguir(void* proceso, int puerto, std::string clave, std::vector<std::string> canciones, std::string carpeta) {
    std::map<std::string, int> cual;                // archivo -> su puesto en "canciones"
    for (int i = 0; i < (int)canciones.size(); ++i) cual.emplace(comparable(canciones[i]), i);
    std::vector<int> orden(canciones.size());       // como van a sonar
    for (int i = 0; i < (int)orden.size(); ++i) orden[i] = i;
    std::map<int, int> ids;                         // numero de VLC -> cancion
    std::vector<int> sobran;                        // numeros de VLC por quitar, tras mezclar
    int nueva = -1;                                 // numero de la parte mezclada, mientras se quita lo demas
    int actual = -1;                                // numero de VLC de la que suena
    bool sono = false, bucle = false, una = false;  // repetir todo y repetir una, segun VLC
    int fijo = 0;                                   // lecturas en que VLC aun puede dar el volumen de antes
    std::mt19937 azar{std::random_device{}()};
    auto numeroDe = [](const Json& j) { return j.str.empty() ? (int)j.num : std::atoi(j.str.c_str()); };
    // La cola de VLC en orden: numero y archivo
    auto cola_ = [&] {
        std::vector<std::pair<int, std::string>> v;
        const Json todo = Json::leer(consultar(puerto, clave, "", "playlist"));
        std::function<void(const Json&)> hojas = [&](const Json& j) {
            if (j["type"].str == "leaf") v.push_back({numeroDe(j["id"]), comparable(j["uri"].str)});
            for (const Json& h : j["children"].hijos) hojas(h);
        };
        if (!todo["children"].hijos.empty()) hojas(todo["children"].hijos[0]);
        return v;
    };
    auto leer = [&](const std::string& orden_) {
        const std::string cuerpo = consultar(puerto, clave, orden_);
        if (cuerpo.empty()) return;
        const Json j = Json::leer(cuerpo);
        const std::string& como = j["state"].str;
        if (como != "playing" && como != "paused") return;
        actual = numeroDe(j["currentplid"]);
        if (!ids.count(actual))                     // la lista tarda un momento en cargarse, y al mezclar cambia
            for (const auto& h : cola_()) {
                const auto c = cual.find(h.second);
                if (c != cual.end()) ids[h.first] = c->second;
            }
        // Repetir: VLC solo sabe alternar, asi que se cambia lo que no coincida
        bucle = j["loop"].tipo == Json::BOOL && j["loop"].num != 0;
        una = j["repeat"].tipo == Json::BOOL && j["repeat"].num != 0;
        const int quiero = repetir;
        if (una != (quiero == 2)) consultar(puerto, clave, "?command=pl_repeat");
        else if (bucle != (quiero == 1)) consultar(puerto, clave, "?command=pl_loop");
        const int suVolumen = (int)j["volume"].num;
        if (!sono && volumen >= 0 && volumen != suVolumen) {
            fijo = 3;
            consultar(puerto, clave, "?command=volume&val=" + std::to_string(volumen.load()));
        }
        else if (fijo > 0) --fijo;
        else volumen = suVolumen;
        sono = true;
        const auto c = ids.find(actual);
        const int cancion = c == ids.end() ? -1 : c->second;
        const int va = (int)(std::find(orden.begin(), orden.end(), cancion) - orden.begin());
        std::lock_guard<std::mutex> g(m);
        e.sono = true;
        e.pausa = como == "paused";
        if (cancion >= 0) {
            e.indice = cancion;
            e.puesto = va + 1;
            e.siguiente = quiero == 2 ? cancion : va + 1 < (int)orden.size() ? orden[va + 1] : quiero == 1 ? orden[0] : -1;
        }
        e.repetir = quiero;
        e.segundos = (int)j["time"].num;
        e.duracion = std::max(0, (int)j["length"].num);
        e.volumen = (int)(volumen * 100 / 256. + .5);
    };
    auto mezclar = [&] {
        const auto c = ids.find(actual);
        if (c == ids.end() || !sobran.empty()) return;
        const auto va = std::find(orden.begin(), orden.end(), c->second);
        if (orden.end() - va < 3) return;           // con una sola por delante no hay nada que mezclar
        std::vector<int> resto(va + 1, orden.end());
        const std::vector<int> antes = resto;
        while (resto == antes) std::shuffle(resto.begin(), resto.end(), azar);
        std::vector<std::string> rutas;
        for (int i : resto) rutas.push_back(canciones[i]);
        const std::string archivo = escribirLista(rutas, carpeta, false, "musica_cola.m3u8");
        std::vector<int> quitar;
        bool pasada = false;
        for (const auto& h : cola_()) {
            if (pasada) quitar.push_back(h.first);
            pasada = pasada || h.first == actual;
        }
        if (archivo.empty() || !pasada) return;
        // Primero se agregan en su orden nuevo y despues se quitan las de antes: la que suena no se corta
        if (consultar(puerto, clave, "?command=in_enqueue&input=" + paraUrl(archivo)).empty()) return;
        const auto ahora = cola_();
        if (ahora.empty()) return;
        nueva = ahora.back().first;
        sobran.assign(quitar.rbegin(), quitar.rend());
        std::copy(resto.begin(), resto.end(), va + 1);
    };
    for (int vuelta = 0; !salir; ++vuelta) {
        if (!sigueAbierto(proceso)) {
            std::lock_guard<std::mutex> g(m);
            e.cerrado = true;
            pid = 0;
            break;
        }
        std::vector<Orden> ordenes;
        {
            std::lock_guard<std::mutex> g(m);
            ordenes.swap(cola);
        }
        if (const int s = destino.exchange(-1); s >= 0) leer("?command=seek&val=" + std::to_string(s));
        if (const int v = volumenPedido.exchange(-1); v >= 0) {
            volumen = std::clamp(v, 0, 100) * 256 / 100;
            fijo = 3;
            leer("?command=volume&val=" + std::to_string(volumen.load()));
        }
        for (Orden o : ordenes) {
            if (o == SUBIR || o == BAJAR) {
                volumen = std::clamp(std::max(0, volumen.load()) + (o == SUBIR ? 13 : -13), 0, 256);
                fijo = 3;
                consultar(puerto, clave, "?command=volume&val=" + std::to_string(volumen.load()));
                continue;
            }
            if (o == REPETIR) { repetir = (repetir + 1) % 3; continue; }
            if (o == MEZCLAR) { mezclar(); continue; }
            // En la primera, VLC saltaria a la ultima: vuelve a empezar, salvo que se repita todo
            const auto c = ids.find(actual);
            if (o == ANTERIOR && repetir != 1 && c != ids.end() && c->second == orden[0]) { leer("?command=seek&val=0"); continue; }
            if (o == SIGUIENTE && !sobran.empty()) { leer("?command=pl_play&id=" + std::to_string(nueva)); continue; }
            leer(std::string("?command=") + (o == PAUSA ? "pl_pause" : o == CALLAR ? "pl_forcepause" : o == ANTERIOR ? "pl_previous"
                 : o == SIGUIENTE ? "pl_next" : o == ATRAS ? "seek&val=-10" : "seek&val=%2B10"));
        }
        for (int i = 0; i < 6 && !sobran.empty(); ++i) {       // de a pocas, para seguir atendiendo los botones
            if (sobran.back() != actual) consultar(puerto, clave, "?command=pl_delete&id=" + std::to_string(sobran.back()));
            sobran.pop_back();
        }
        if (vuelta % 4 == 0 || !ordenes.empty()) leer("");
        dormir(sobran.empty() ? 100 : 5);
    }
    soltarProceso(proceso);
}

EstadoMusica ReproductorMusica::estado() {
    std::lock_guard<std::mutex> g(m);
    return e;
}

void ReproductorMusica::mandar(Orden o) {
    std::lock_guard<std::mutex> g(m);
    if (e.activa && !e.cerrado && cola.size() < 8) cola.push_back(o);
}

#ifdef _WIN32
// Windows avisa de cada tecla a este hilo aunque la ventana activa sea otra; otro programa no la recibe mientras tanto
void ReproductorMusica::escucharTeclas() {
    static const struct { UINT tecla; Orden orden; } TECLAS[] = {
        {VK_MEDIA_PLAY_PAUSE, PAUSA}, {VK_MEDIA_NEXT_TRACK, SIGUIENTE}, {VK_MEDIA_PREV_TRACK, ANTERIOR}, {VK_MEDIA_STOP, CALLAR}};
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);     // crea la cola de mensajes de este hilo
    idTeclas = GetCurrentThreadId();
    auto soltarlas = [&] { for (int i = 0; i < 4; ++i) UnregisterHotKey(nullptr, i + 1); };
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_APP) {                    // wParam: tomarlas o soltarlas
            soltarlas();
            int tomadas = 0;
            for (int i = 0; i < 4 && msg.wParam; ++i) tomadas += RegisterHotKey(nullptr, i + 1, MOD_NOREPEAT, TECLAS[i].tecla) != 0;
            std::lock_guard<std::mutex> g(m);
            e.teclas = tomadas >= 3;                    // otro programa puede tenerlas ya
        } else if (msg.message == WM_HOTKEY && msg.wParam >= 1 && msg.wParam <= 4) mandar(TECLAS[msg.wParam - 1].orden);
    }
    soltarlas();
}
#else
void ReproductorMusica::escucharTeclas() {}
#endif

void ReproductorMusica::usarTeclas(bool si) {
#ifdef _WIN32
    if (si == conTeclas) return;
    if (!hiloTeclas.joinable()) {
        if (!si) return;
        hiloTeclas = std::thread(&ReproductorMusica::escucharTeclas, this);
        while (!idTeclas) dormir(1);
    }
    conTeclas = si;
    PostThreadMessageW(idTeclas, WM_APP, si, 0);
#else
    conTeclas = si;
#endif
}

void ReproductorMusica::cerrar() {
#ifdef _WIN32
    if (hiloTeclas.joinable()) {
        PostThreadMessageW(idTeclas, WM_QUIT, 0, 0);
        hiloTeclas.join();
        idTeclas = 0;
        conTeclas = false;
    }
#endif
    salir = true;
    if (hilo.joinable()) hilo.join();
#ifdef _WIN32
    if (atado) CloseHandle((HANDLE)atado);          // sin ventana no hay a quien pedirselo: Windows lo cierra
    atado = nullptr;
#else
    if (pid) pedirCierre(pid);
#endif
    pid = 0;
    std::lock_guard<std::mutex> g(m);
    e = EstadoMusica{};
    cola.clear();
}
