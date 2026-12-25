#include "saltar.h"
#include "medios.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr int ESCUCHAR = 480;           // se busca en los primeros 8 minutos

FILE* abrirBinario(const std::string& r) {
#ifdef _WIN32
    return _wfopen(fs::u8path(r).make_preferred().c_str(), L"rb");
#else
    return std::fopen(r.c_str(), "rb");
#endif
}

op::Rango marcadoEnArchivo(const std::string& r) {
    FILE* f = abrirBinario(r);
    if (!f) return {};
    const op::Rango o = op::marcado(op::capitulosMkv(f));
    std::fclose(f);
    return o;
}

#ifdef _WIN32
// Media Foundation se carga a mano, como en las miniaturas
struct Mf {
    decltype(&MFStartup) arrancar = nullptr;
    decltype(&MFCreateMediaType) tipo = nullptr;
    decltype(&MFCreateSourceReaderFromURL) lector = nullptr;
    bool lista = false;
} mfa;

template <class F> void cargar(HMODULE m, const char* nombre, F& f) {
    if (m) f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, nombre)));
}

// Los primeros "segundos" del audio, en mono a 8 kHz
void leerAudio(const std::string& r, int segundos, std::vector<float>& o, const std::atomic<bool>& salir) {
    IMFSourceReader* lector = nullptr;
    if (!mfa.lista || FAILED(mfa.lector(fs::u8path(r).make_preferred().c_str(), nullptr, &lector))) return;
    const DWORD audio = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    lector->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    lector->SetStreamSelection(audio, TRUE);
    IMFMediaType* t = nullptr;
    HRESULT hr = mfa.tipo(&t);
    if (SUCCEEDED(hr)) {
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        hr = lector->SetCurrentMediaType(audio, nullptr, t);
        t->Release();
    }
    UINT32 hz = 0, canales = 0, bits = 0;
    auto mirarTipo = [&]() {
        IMFMediaType* a = nullptr;
        hz = canales = bits = 0;
        if (FAILED(lector->GetCurrentMediaType(audio, &a))) return;
        a->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &hz);
        a->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &canales);
        a->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
        if (bits != 16 && bits != 24 && bits != 32) canales = 0;       // formato que no se entiende
        a->Release();
    };
    if (SUCCEEDED(hr)) mirarTipo();
    const size_t tope = (size_t)segundos * op::FRECUENCIA;
    float suma = 0;
    int cuantas = 0;
    unsigned fase = 0;
    while (SUCCEEDED(hr) && hz >= (UINT32)op::FRECUENCIA && canales && o.size() < tope && !salir) {
        DWORD banderas = 0;
        IMFSample* muestra = nullptr;
        if (FAILED(lector->ReadSample(audio, 0, nullptr, &banderas, nullptr, &muestra))) break;
        if (banderas & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) mirarTipo();
        IMFMediaBuffer* b = nullptr;
        if (muestra && canales && SUCCEEDED(muestra->ConvertToContiguousBuffer(&b))) {
            BYTE* datos = nullptr;
            DWORD largo = 0;
            if (SUCCEEDED(b->Lock(&datos, nullptr, &largo))) {
                const UINT32 ancho = bits / 8;
                const size_t n = largo / ancho / canales;
                for (size_t i = 0; i < n && o.size() < tope; ++i) {
                    float v = 0;
                    for (UINT32 c = 0; c < canales; ++c) {          // de cada muestra bastan los 16 bits altos
                        const BYTE* p = datos + (i * canales + c) * ancho + ancho - 2;
                        v += (short)(p[0] | p[1] << 8) / 32768.0f;
                    }
                    suma += v / canales;
                    ++cuantas;
                    fase += op::FRECUENCIA;
                    if (fase >= hz) {
                        fase -= hz;
                        o.push_back(suma / cuantas);
                        suma = 0;
                        cuantas = 0;
                    }
                }
                b->Unlock();
            }
            b->Release();
        }
        if (muestra) muestra->Release();
        if (banderas & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    lector->Release();
}
#else
// Fuera de Windows solo para probar: se usa ffmpeg
void leerAudio(const std::string& r, int segundos, std::vector<float>& o, const std::atomic<bool>& salir) {
    std::string q = "'";
    for (char c : r) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    q += "'";
    FILE* p = popen(("ffmpeg -v quiet -nostdin -t " + std::to_string(segundos) + " -i " + q +
                     " -map 0:a:0 -ac 1 -ar 8000 -f f32le -").c_str(), "r");
    if (!p) return;
    float buf[4096];
    size_t n;
    while (!salir && (n = std::fread(buf, sizeof(float), 4096, p)) > 0) o.insert(o.end(), buf, buf + n);
    pclose(p);
}
#endif
}  // namespace

// ---------------------------------------------------------------- busqueda

void Openings::iniciar(const std::string& carpetaDatos) {
    archivo = carpetaDatos + "/openings.txt";
    std::ifstream f(fs::u8path(archivo));
    for (std::string l; std::getline(f, l);) {
        std::istringstream s(l);
        op::Rango r;
        std::string ruta;
        if (s >> r.inicio >> r.fin && s.get() == '\t' && std::getline(s, ruta) && r.hay()) hechos[ruta] = r;
    }
}

void Openings::pedir(std::vector<PedidoOpening> pedidos) {
    {
        std::lock_guard<std::mutex> g(m);
        cola.assign(pedidos.begin(), pedidos.end());
    }
    if (!hilo.joinable()) hilo = std::thread(&Openings::trabajar, this);
    hayTrabajo.notify_one();
}

Openings::Estado Openings::estado(const std::string& ruta, op::Rango& r) {
    std::lock_guard<std::mutex> g(m);
    const auto h = hechos.find(ruta);
    if (h == hechos.end()) return BUSCANDO;
    r = h->second;
    return r.hay() ? HAY : NO_HAY;
}

void Openings::parar() {
    {
        std::lock_guard<std::mutex> g(m);
        salir = true;
    }
    hayTrabajo.notify_one();
    if (hilo.joinable()) hilo.join();
}

void Openings::trabajar() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);    // que no estorbe al video
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const HMODULE plataforma = LoadLibraryW(L"mfplat.dll"), lectura = LoadLibraryW(L"mfreadwrite.dll");
    cargar(plataforma, "MFStartup", mfa.arrancar);
    cargar(plataforma, "MFCreateMediaType", mfa.tipo);
    cargar(lectura, "MFCreateSourceReaderFromURL", mfa.lector);
    mfa.lista = mfa.arrancar && mfa.tipo && mfa.lector && SUCCEEDED(mfa.arrancar(MF_VERSION, MFSTARTUP_LITE));
#endif
    while (true) {
        PedidoOpening p;
        {
            std::unique_lock<std::mutex> g(m);
            hayTrabajo.wait(g, [this]() { return salir || !cola.empty(); });
            if (salir) break;
            p = std::move(cola.front());
            cola.pop_front();
            if (hechos.count(p.ruta)) continue;
        }
        const op::Rango r = resolver(p);
        if (salir) break;
        std::lock_guard<std::mutex> g(m);
        hechos[p.ruta] = r;
        if (r.hay()) std::ofstream(fs::u8path(archivo), std::ios::app) << r.inicio << '\t' << r.fin << '\t' << p.ruta << '\n';
    }
#ifdef _WIN32
    CoUninitialize();
#endif
}

const op::Huella& Openings::oir(const std::string& ruta, int segundos) {
    Oido& o = oidos[ruta];
    if (o.segundos < segundos) {
        std::vector<float> audio;
        if (!archivoEnNube(ruta)) leerAudio(ruta, segundos, audio, salir);     // en la nube: no descargarlo
        o.h = op::huella(audio);
        o.segundos = segundos;
    }
    return o.h;
}

op::Rango Openings::resolver(const PedidoOpening& p) {
    if (archivoEnNube(p.ruta)) return {};
    op::Rango r = marcadoEnArchivo(p.ruta);
    if (r.hay() || p.otros.empty()) return r;
    const op::Huella propio = oir(p.ruta, ESCUCHAR);
    if (!propio.cuadros()) return {};
    // Primero con capitulos que traen el opening marcado: es lo mas exacto
    int probados = 0;
    for (size_t i = 0; i < p.otros.size() && i < 12 && probados < 2 && !salir; ++i) {
        if (archivoEnNube(p.otros[i])) continue;
        const op::Rango suyo = marcadoEnArchivo(p.otros[i]);
        if (!suyo.hay()) continue;
        ++probados;
        r = op::buscar(propio, oir(p.otros[i], suyo.fin + 2), suyo);
        if (r.hay()) return r;
    }
    // Si no, lo que se repite con los capitulos vecinos
    probados = 0;
    for (size_t i = 0; i < p.otros.size() && probados < 2 && !salir; ++i) {
        const op::Huella& otro = oir(p.otros[i], ESCUCHAR);
        if (!otro.cuadros()) continue;
        ++probados;
        r = op::repetido(propio, otro);
        if (r.hay()) return r;
    }
    return {};
}

// ---------------------------------------------------------------- boton flotante

#ifdef _WIN32
namespace {
bool clicBoton = false;
bool botonEnEspanol = true;

int escala(int v) {
    static const int ppp = [] {
        HDC dc = GetDC(nullptr);
        const int v = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(nullptr, dc);
        return v > 0 ? v : 96;
    }();
    return MulDiv(v, ppp, 96);
}

LRESULT CALLBACK procBoton(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;                 // el video no pierde el foco
        case WM_LBUTTONUP: clicBoton = true; return 0;
        case WM_SETCURSOR: SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(w, &ps);
            RECT r;
            GetClientRect(w, &r);
            HBRUSH fondo = CreateSolidBrush(RGB(20, 20, 26));
            FillRect(dc, &r, fondo);
            DeleteObject(fondo);
            HPEN borde = CreatePen(PS_SOLID, escala(2), RGB(255, 255, 255));
            HGDIOBJ antesPluma = SelectObject(dc, borde), antesBrocha = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, 1, 1, r.right - 1, r.bottom - 1, escala(12), escala(12));
            HFONT letra = CreateFontW(-escala(19), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            HGDIOBJ antesLetra = SelectObject(dc, letra);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            DrawTextW(dc, botonEnEspanol ? L"Saltar opening  \u25B6\u25B6" : L"Skip intro  \u25B6\u25B6", -1, &r,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, antesLetra);
            SelectObject(dc, antesPluma);
            SelectObject(dc, antesBrocha);
            DeleteObject(letra);
            DeleteObject(borde);
            EndPaint(w, &ps);
            return 0;
        }
    }
    return DefWindowProcW(w, msg, wp, lp);
}
}  // namespace

BotonFlotante::~BotonFlotante() {
    if (ventana) DestroyWindow((HWND)ventana);
}

// Las llamadas a mostrar() y los mensajes de la ventana van por el hilo principal (los reparte SDL)
void BotonFlotante::mostrar(bool es) {
    HWND frente = GetForegroundWindow();
    RECT r;
    if (!frente || IsIconic(frente) || !GetWindowRect(frente, &r)) return;
    const int w = escala(220), h = escala(52);
    HMONITOR mon = MonitorFromWindow(frente, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(mon, &mi)) {                  // maximizada: el borde puede salirse de la pantalla
        RECT visibleR;
        if (IntersectRect(&visibleR, &r, &mi.rcMonitor)) r = visibleR;
    }
    if (r.right - r.left < escala(480) || r.bottom - r.top < escala(270)) {     // un menu o los controles sueltos
        if (visible) return;
        r = mi.rcWork;
    }
    const int nx = r.right - w - escala(36), ny = r.bottom - h - escala(120);
    if (!ventana) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = procBoton;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VizziuzBoton";
        RegisterClassW(&wc);
        ventana = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"VizziuzBoton", L"", WS_POPUP,
                                  nx, ny, w, h, nullptr, nullptr, wc.hInstance, nullptr);
        if (!ventana) return;
        SetWindowRgn((HWND)ventana, CreateRoundRectRgn(0, 0, w + 1, h + 1, escala(12), escala(12)), FALSE);
    }
    if (visible && nx == x && ny == y && botonEnEspanol == es) return;
    botonEnEspanol = es;
    x = nx;
    y = ny;
    visible = true;
    clicBoton = false;
    SetWindowPos((HWND)ventana, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect((HWND)ventana, nullptr, FALSE);
}

void BotonFlotante::ocultar() {
    if (ventana && visible) ShowWindow((HWND)ventana, SW_HIDE);
    visible = false;
    clicBoton = false;
}

bool BotonFlotante::pulsado() {
    const bool c = clicBoton && visible;
    clicBoton = false;
    return c;
}
#else
// Para probar: VIZ_BOTON anota cuando sale y se quita; crear el archivo VIZ_CLIC hace de clic
namespace {
void anotarBoton(const char* que) {
    if (const char* log = std::getenv("VIZ_BOTON")) std::ofstream(log, std::ios::app) << que << "\n";
}
}
BotonFlotante::~BotonFlotante() {}
void BotonFlotante::mostrar(bool) {
    if (!visible) anotarBoton("sale");
    visible = true;
}
void BotonFlotante::ocultar() {
    if (visible) anotarBoton("se quita");
    visible = false;
}
bool BotonFlotante::pulsado() {
    const char* v = std::getenv("VIZ_CLIC");
    return visible && v && std::remove(v) == 0;
}
#endif
