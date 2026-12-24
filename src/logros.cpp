#include "logros.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "emulador.h"
#include "red.h"
#include "rc_hash.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

const Emulador* emuMemoria = nullptr;      // para la funcion sin contexto que pide rcheevos

void infoMemoria(uint32_t id, rc_libretro_core_memory_info_t* info) {
    info->data = nullptr;
    info->size = 0;
    if (emuMemoria) emuMemoria->zonaMemoria(id, info->data, info->size);
}

// rcheevos lee los juegos para identificarlos: rutas en UTF-8 tambien en Windows
void* abrirArchivo(const char* ruta) {
#ifdef _WIN32
    return _wfopen(fs::u8path(ruta).wstring().c_str(), L"rb");
#else
    return std::fopen(ruta, "rb");
#endif
}
void moverArchivo(void* f, int64_t pos, int origen) {
#ifdef _WIN32
    _fseeki64((FILE*)f, pos, origen);
#else
    fseeko((FILE*)f, (off_t)pos, origen);
#endif
}
int64_t dondeArchivo(void* f) {
#ifdef _WIN32
    return _ftelli64((FILE*)f);
#else
    return (int64_t)ftello((FILE*)f);
#endif
}
size_t leerArchivo(void* f, void* destino, size_t n) { return std::fread(destino, 1, n, (FILE*)f); }
void cerrarArchivo(void* f) { std::fclose((FILE*)f); }

std::string extension(const std::string& ruta) {
    std::string e = fs::u8path(ruta).extension().u8string();
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

uint32_t consolaDe(const std::string& sistema, const std::string& rom) {
    if (sistema == "NES") return RC_CONSOLE_NINTENDO;
    if (sistema == "SNES") return RC_CONSOLE_SUPER_NINTENDO;
    if (sistema == "GB") return RC_CONSOLE_GAMEBOY;
    if (sistema == "GBC") return RC_CONSOLE_GAMEBOY_COLOR;
    if (sistema == "GBA") return RC_CONSOLE_GAMEBOY_ADVANCE;
    if (sistema == "PS1") return RC_CONSOLE_PLAYSTATION;
    if (sistema == "DS") return RC_CONSOLE_NINTENDO_DS;
    if (sistema == "N64") return RC_CONSOLE_NINTENDO_64;
    if (sistema == "MD") return RC_CONSOLE_MEGA_DRIVE;
    if (sistema == "SMS") return RC_CONSOLE_MASTER_SYSTEM;
    if (sistema == "GG") return RC_CONSOLE_GAME_GEAR;
    if (sistema == "PCE") return extension(rom) == ".pce" ? RC_CONSOLE_PC_ENGINE : RC_CONSOLE_PC_ENGINE_CD;
    if (sistema == "Arcade") return RC_CONSOLE_ARCADE;
    if (sistema == "DC") return RC_CONSOLE_DREAMCAST;
    return 0;
}

}  // namespace

void Logros::iniciar(const std::string& carpetaDatos, std::function<void()> avisarVentana) {
    despertar = avisarVentana;
    archivo = (fs::u8path(carpetaDatos) / "logros.txt").u8string();
    cliente = rc_client_create(cbLeer, cbServidor);
    if (!cliente) return;
    rc_client_set_userdata(cliente, this);
    rc_client_set_hardcore_enabled(cliente, 0);
    rc_client_set_event_handler(cliente, cbEvento);
    rc_hash_callbacks_t h{};
    h.filereader = {abrirArchivo, moverArchivo, dondeArchivo, leerArchivo, cerrarArchivo};
    rc_client_set_hash_callbacks(cliente, &h);
#ifndef _WIN32
    if (const char* v = std::getenv("VIZ_RA_HOST")) rc_client_set_host(cliente, v);     // solo para probar
#endif
    char clausula[64] = "";
    rc_client_get_user_agent_clause(cliente, clausula, sizeof clausula);
    agente = std::string("VizziuzLauncher/0.4 (Windows) ") + clausula;
    hilo = std::thread([this] { trabajar(); });

    std::ifstream f(fs::u8path(archivo), std::ios::binary);
    std::string l;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("usuario=", 0) == 0) guardado = l.substr(8);
        else if (l.rfind("ficha=", 0) == 0) ficha = l.substr(6);
    }
    entrarConFicha();
}

void Logros::parar() {
    if (!cliente) return;
    descargar();
    const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    for (;;) {
        atender();
        {
            std::lock_guard<std::mutex> g(m);
            if (cola.empty() && listos.empty() && !trabajando) break;
        }
        if (std::chrono::steady_clock::now() > limite) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    {
        std::lock_guard<std::mutex> g(m);
        fin = true;
        cola.clear();
    }
    hay.notify_all();
    if (hilo.joinable()) hilo.join();
    rc_client_destroy(cliente);
    cliente = nullptr;
}

void Logros::trabajar() {
    for (;;) {
        Pedido p;
        {
            std::unique_lock<std::mutex> g(m);
            hay.wait(g, [this] { return fin || !cola.empty(); });
            if (fin) return;
            p = std::move(cola.front());
            cola.pop_front();
            trabajando = true;
        }
        std::vector<std::string> cabeceras;
        if (p.post) cabeceras.push_back("Content-Type: application/x-www-form-urlencoded");
        Respuesta r = http(p.url, cabeceras, p.post ? &p.envio : nullptr, agente.c_str());
        std::fill(p.envio.begin(), p.envio.end(), '\0');     // puede llevar la contrasena
        p.estado = r.estado;
        p.cuerpo = std::move(r.cuerpo);
        {
            std::lock_guard<std::mutex> g(m);
            listos.push_back(std::move(p));
            trabajando = false;
        }
        if (despertar) despertar();
    }
}

void Logros::cbServidor(const rc_api_request_t* r, rc_client_server_callback_t aviso, void* dato, rc_client_t* c) {
    Logros* yo = (Logros*)rc_client_get_userdata(c);
    Pedido p;
    p.url = r->url;
    p.post = r->post_data != nullptr;
    if (p.post) p.envio = r->post_data;
    p.aviso = aviso;
    p.dato = dato;
    {
        std::lock_guard<std::mutex> g(yo->m);
        yo->cola.push_back(std::move(p));
    }
    yo->hay.notify_one();
}

void Logros::atender() {
    if (!cliente) return;
    std::deque<Pedido> hechos;
    {
        std::lock_guard<std::mutex> g(m);
        hechos.swap(listos);
    }
    for (Pedido& p : hechos) {
        rc_api_server_response_t r{};
        r.body = p.cuerpo.c_str();
        r.body_length = p.cuerpo.size();
        // Sin conexion: rcheevos reintenta los logros pendientes
        r.http_status_code = p.estado ? p.estado : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
        p.aviso(&r, p.dato);
    }
}

void Logros::reposo() { if (cliente) rc_client_idle(cliente); }

// --- Cuenta ---

void Logros::guardarCuenta() const {
    std::ofstream f(fs::u8path(archivo), std::ios::binary);
    f << "# Cuenta de RetroAchievements. No compartas este archivo.\r\n"
      << "usuario=" << guardado << "\r\nficha=" << ficha << "\r\n";
}

void Logros::entrarConFicha() {
    if (!cliente || enEntrada || conectado() || guardado.empty() || ficha.empty()) return;
    enEntrada = true;
    rc_client_begin_login_with_token(cliente, guardado.c_str(), ficha.c_str(), cbEntrada, this);
}

void Logros::entrar(const std::string& nombre, std::string& clave) {
    if (cliente && !enEntrada && !nombre.empty() && !clave.empty()) {
        fallo.clear();
        enEntrada = true;
        rc_client_begin_login_with_password(cliente, nombre.c_str(), clave.c_str(), cbEntrada, this);
    }
    std::fill(clave.begin(), clave.end(), '\0');
    clave.clear();
}

void Logros::cbEntrada(int resultado, const char* texto, rc_client_t* c, void* dato) {
    Logros* yo = (Logros*)dato;
    yo->enEntrada = false;
    if (resultado == RC_OK) {
        if (const rc_client_user_t* u = rc_client_get_user_info(c)) {
            yo->guardado = u->username;
            yo->ficha = u->token;
            yo->fallo.clear();
            yo->guardarCuenta();
        }
        return;
    }
    if (resultado == RC_ABORTED) return;
    yo->fallo = texto && *texto ? texto : (yo->es ? "No se pudo entrar" : "Could not sign in");
    if (resultado == RC_INVALID_CREDENTIALS || resultado == RC_EXPIRED_TOKEN || resultado == RC_ACCESS_DENIED) {
        yo->ficha.clear();                 // la ficha ya no sirve: hay que volver a entrar
        yo->guardarCuenta();
    }
}

void Logros::salir() {
    if (!cliente) return;
    descargar();
    rc_client_logout(cliente);
    enEntrada = false;
    guardado.clear();
    ficha.clear();
    fallo.clear();
    std::error_code ec;
    fs::remove(fs::u8path(archivo), ec);
}

bool Logros::conectado() const { return cliente && rc_client_get_user_info(cliente); }

std::string Logros::usuario() const {
    const rc_client_user_t* u = cliente ? rc_client_get_user_info(cliente) : nullptr;
    return u ? u->display_name : "";
}

int Logros::puntos() const {
    const rc_client_user_t* u = cliente ? rc_client_get_user_info(cliente) : nullptr;
    return u ? (int)u->score_casual : 0;
}

// --- Juego ---

void Logros::cargar(const std::string& sistema, const std::string& rom, const Emulador* e) {
    descargar();
    if (!cliente) return;
    consola = consolaDe(sistema, rom);
    if (!consola) return;
    entrarConFicha();                      // por si no habia conexion al abrir el programa
    if (!conectado() && !enEntrada) return;
    const std::string ext = extension(rom);
    if (ext == ".chd" || ext == ".cdi" || ext == ".pbp") {
        avisar(es ? "Sin logros para este archivo" : "No achievements for this file",
               (es ? "Los discos " : "") + ext + (es ? u8" todavía no se pueden identificar" : " discs cannot be identified yet"));
        return;
    }
    emu = e;
    rc_client_begin_identify_and_load_game(cliente, consola, rom.c_str(), nullptr, 0, cbCarga, (void*)++generacion);
}

void Logros::cbCarga(int resultado, const char* texto, rc_client_t* c, void* dato) {
    Logros* yo = (Logros*)rc_client_get_userdata(c);
    if ((uintptr_t)dato != yo->generacion || resultado == RC_ABORTED) return;
    const bool es = yo->es;
    if (resultado == RC_NO_GAME_LOADED) {
        yo->avisar("RetroAchievements", es ? "Este juego no tiene logros reconocidos" : "No achievements recognised for this game");
        return;
    }
    if (resultado != RC_OK) {
        yo->avisar(es ? "Logros no disponibles" : "Achievements unavailable", texto ? texto : "");
        return;
    }
    rc_client_user_game_summary_t s{};
    rc_client_get_user_game_summary(c, &s);
    const std::string nombre = yo->titulo();
    if (!s.num_promoted_achievements)
        yo->avisar(nombre, es ? u8"Este juego todavía no tiene logros" : "This game has no achievements yet");
    else if (s.num_unsupported_achievements >= s.num_promoted_achievements)
        yo->avisar(nombre, es ? "No se puede leer la memoria: los logros no van a saltar" : "Memory cannot be read: achievements will not unlock");
    else
        yo->avisar(nombre, std::to_string(s.num_unlocked_achievements) + (es ? " de " : " of ") +
                               std::to_string(s.num_promoted_achievements) + (es ? " logros  ·  softcore" : " achievements  ·  softcore"));
}

void Logros::cuadro() { if (cliente) rc_client_do_frame(cliente); }

void Logros::descargar() {
    ++generacion;
    if (cliente) rc_client_unload_game(cliente);
    if (hayMemoria) rc_libretro_memory_destroy(&memoria);
    hayMemoria = false;
    emu = nullptr;
    emuMemoria = nullptr;
}

bool Logros::hayJuego() const {
    return cliente && emu && rc_client_is_game_loaded(cliente) && rc_client_has_achievements(cliente);
}

std::string Logros::titulo() const {
    const rc_client_game_t* g = cliente ? rc_client_get_game_info(cliente) : nullptr;
    return g && g->title ? g->title : "";
}

void Logros::resumen(int& hechos, int& total, int& puntosHechos, int& puntosTotal) const {
    rc_client_user_game_summary_t s{};
    if (cliente) rc_client_get_user_game_summary(cliente, &s);
    hechos = (int)s.num_unlocked_achievements;
    total = (int)s.num_promoted_achievements;
    puntosHechos = (int)s.points_unlocked;
    puntosTotal = (int)s.points_available;
}

std::vector<Logro> Logros::lista() const {
    std::vector<Logro> v;
    if (!hayJuego()) return v;
    rc_client_achievement_list_t* l = rc_client_create_achievement_list(
        cliente, RC_CLIENT_ACHIEVEMENT_CATEGORY_PROMOTED, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_PROGRESS);
    if (!l) return v;
    for (uint32_t b = 0; b < l->num_buckets; ++b)
        for (uint32_t i = 0; i < l->buckets[b].num_achievements; ++i) {
            const rc_client_achievement_t* a = l->buckets[b].achievements[i];
            Logro x;
            x.titulo = a->title;
            x.descripcion = a->description;
            x.progreso = a->measured_progress;
            x.puntos = (int)a->points;
            x.hecho = a->unlocked != 0;
            x.compatible = a->state != RC_CLIENT_ACHIEVEMENT_STATE_DISABLED;
            v.push_back(x);
        }
    rc_client_destroy_achievement_list(l);
    return v;
}

std::vector<uint8_t> Logros::progreso() const {
    std::vector<uint8_t> v;
    if (!hayJuego()) return v;
    v.resize(rc_client_progress_size(cliente));
    if (v.empty() || rc_client_serialize_progress_sized(cliente, v.data(), v.size()) != RC_OK) v.clear();
    return v;
}

void Logros::restaurar(const std::vector<uint8_t>& datos) {
    if (hayJuego()) rc_client_deserialize_progress_sized(cliente, datos.empty() ? nullptr : datos.data(), datos.size());
}

uint32_t Logros::cbLeer(uint32_t direccion, uint8_t* destino, uint32_t n, rc_client_t* c) {
    return ((Logros*)rc_client_get_userdata(c))->leer(direccion, destino, n);
}

uint32_t Logros::leer(uint32_t direccion, uint8_t* destino, uint32_t n) {
    if (!emu || !emu->abierto()) return 0;
    if (!hayMemoria) {
        emuMemoria = emu;
        rc_libretro_memory_init(&memoria, emu->mapaMemoria(), infoMemoria, consola);
        hayMemoria = memoria.total_size > 0;
        if (!hayMemoria) { rc_libretro_memory_destroy(&memoria); return 0; }
    }
    return rc_libretro_memory_read(&memoria, direccion, destino, n);
}

// --- Avisos ---

void Logros::avisar(const std::string& titulo, const std::string& detalle, bool desbloqueo) {
    if (mensajes.size() < 12) mensajes.push_back({titulo, detalle, desbloqueo});
}

bool Logros::recogerMensaje(MensajeLogro& m_) {
    if (mensajes.empty()) return false;
    m_ = mensajes.front();
    mensajes.pop_front();
    return true;
}

void Logros::cbEvento(const rc_client_event_t* e, rc_client_t* c) {
    Logros* yo = (Logros*)rc_client_get_userdata(c);
    const bool es = yo->es;
    switch (e->type) {
        case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
            if (e->achievement->id >= 101000000)       // avisos del servidor con forma de logro
                yo->avisar(e->achievement->title, e->achievement->description);
            else
                yo->avisar(std::string(e->achievement->title) + "  (" + std::to_string(e->achievement->points) + ")",
                           e->achievement->description, true);
            break;
        case RC_CLIENT_EVENT_GAME_COMPLETED:
            yo->avisar(es ? u8"¡Juego completado!" : "Game completed!",
                       es ? "Tienes todos los logros de este juego" : "You have every achievement in this game", true);
            break;
        case RC_CLIENT_EVENT_SERVER_ERROR:
            yo->avisar("RetroAchievements", e->server_error && e->server_error->error_message ? e->server_error->error_message : "");
            break;
        case RC_CLIENT_EVENT_DISCONNECTED:
            yo->avisar(es ? u8"Sin conexión" : "Offline",
                       es ? u8"Los logros pendientes se enviarán al volver internet" : "Pending achievements will be sent once online");
            break;
        case RC_CLIENT_EVENT_RECONNECTED:
            yo->avisar("RetroAchievements", es ? "Logros pendientes enviados" : "Pending achievements sent");
            break;
        case RC_CLIENT_EVENT_RESET:
            rc_client_reset(c);
            break;
    }
}
