#include "emulador.h"
#include "stb_image_write.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>

namespace fs = std::filesystem;

namespace {

Emulador* activo = nullptr;     // libretro usa funciones sueltas: solo hay un juego a la vez

bool cbEntorno(unsigned o, void* d) { return activo && activo->entorno(o, d); }
void cbVideo(const void* p, unsigned w, unsigned h, size_t paso) { if (activo) activo->video(p, w, h, paso); }
void cbMuestra(int16_t i, int16_t d) { const int16_t m[2] = {i, d}; if (activo) activo->sonido(m, 1); }
size_t cbSonido(const int16_t* d, size_t n) { return activo ? activo->sonido(d, n) : n; }
void cbSondear() { if (activo) activo->sondear(); }
void cbRegistro(enum retro_log_level, const char*, ...) {}
uintptr_t cbMarco() { return activo ? activo->marcoGl() : 0; }
retro_proc_address_t cbProc(const char* nombre) { return reinterpret_cast<retro_proc_address_t>(SDL_GL_GetProcAddress(nombre)); }
int16_t cbBoton(unsigned p, unsigned t, unsigned i, unsigned id) { return activo ? activo->boton(p, t, i, id) : 0; }

std::vector<uint8_t> leer(const std::string& ruta) {
    std::ifstream f(fs::u8path(ruta), std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// Escribe en un temporal y lo renombra, para no perder la partida si algo falla
bool escribir(const std::string& ruta, const void* datos, size_t n) {
    fs::path fin = fs::u8path(ruta), tmp = fs::u8path(ruta + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary);
        f.write((const char*)datos, (std::streamsize)n);
        f.close();
        if (!f) return false;
    }
    std::error_code ec;
    fs::rename(tmp, fin, ec);
    if (ec) { fs::remove(fin, ec); fs::rename(tmp, fin, ec); }
    return !ec;
}

bool guardarPng(SDL_Surface* s, const std::string& ruta) {
    SDL_Surface* rgb = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_RGB24, 0);
    if (!rgb) return false;
    std::string png;
    stbi_write_png_to_func([](void* c, void* d, int n) { ((std::string*)c)->append((const char*)d, n); },
                           &png, rgb->w, rgb->h, 3, rgb->pixels, rgb->pitch);
    SDL_FreeSurface(rgb);
    return !png.empty() && escribir(ruta, png.data(), png.size());
}

// Reduce a 320x240 como mucho, por mitades para que no se vea dentada. Libera la original.
SDL_Surface* miniatura(SDL_Surface* s) {
    const double k = std::min(1.0, std::min(320.0 / s->w, 240.0 / s->h));
    const int w = std::max(1, (int)(s->w * k + .5)), h = std::max(1, (int)(s->h * k + .5));
    while (s && s->w > w) {
        const int nw = std::max(w, s->w / 2), nh = std::max(h, s->h / 2);
        SDL_Surface* d = SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, s->format->format);
        if (d && SDL_SoftStretchLinear(s, nullptr, d, nullptr) != 0) { SDL_FreeSurface(d); d = nullptr; }
        SDL_FreeSurface(s);
        s = d;
    }
    return s;
}

}  // namespace

Emulador::Error Emulador::abrir(SDL_Renderer* r, const std::string& nucleo, const std::string& rom,
                                const std::string& carpetaPartidas, const std::string& carpetaBios) {
    cerrar();
    render = r;
    // DeSmuME no acepta "/" en las rutas de Windows: con barras mezcladas no guardaria nada
    dirPartidas = fs::u8path(carpetaPartidas).make_preferred().u8string();
    dirBios = fs::u8path(carpetaBios).make_preferred().u8string();
    ds = tocando = arrastrando = soltarUnCuadro = false;
    std::error_code ec;
    fs::create_directories(fs::u8path(dirPartidas), ec);
    fs::create_directories(fs::u8path(dirBios), ec);

    biblioteca = SDL_LoadObject(nucleo.c_str());
    if (!biblioteca) return SIN_NUCLEO;
    bool ok = true;
    auto pedir = [&](auto& f, const char* nombre) {
        f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(SDL_LoadFunction(biblioteca, nombre));
        ok = ok && f;
    };
#define PEDIR(x) pedir(n.x, "retro_" #x)
    PEDIR(set_environment); PEDIR(set_video_refresh); PEDIR(set_audio_sample); PEDIR(set_audio_sample_batch);
    PEDIR(set_input_poll); PEDIR(set_input_state); PEDIR(init); PEDIR(deinit); PEDIR(get_system_info);
    PEDIR(get_system_av_info); PEDIR(run); PEDIR(load_game); PEDIR(unload_game); PEDIR(serialize_size);
    PEDIR(serialize); PEDIR(unserialize); PEDIR(get_memory_data); PEDIR(get_memory_size);
    PEDIR(set_controller_port_device);
#undef PEDIR
    if (!ok) { SDL_UnloadObject(biblioteca); biblioteca = nullptr; return SIN_NUCLEO; }

    const std::string nombreRom = fs::u8path(rom).stem().u8string();
    archivoDs = (fs::u8path(dirPartidas) / fs::u8path(nombreRom + ".dsv")).u8string();
    const bool habiaDs = !leer(archivoDs).empty();     // antes de que el nucleo lo cree
    activo = this;
    formato = SDL_PIXELFORMAT_ARGB1555;
    usaGl = sinGl = volteado = false;
    giro = 0;
    salir = false;
    porDefecto.clear();
    descriptores.clear();
    mapaMem = {};
    n.set_environment(cbEntorno);
    n.init();
    n.set_video_refresh(cbVideo);
    n.set_audio_sample(cbMuestra);
    n.set_audio_sample_batch(cbSonido);
    n.set_input_poll(cbSondear);
    n.set_input_state(cbBoton);

    retro_system_info info{};
    n.get_system_info(&info);
    ds = info.library_name && std::strstr(info.library_name, "DeSmuME");
    ps1 = info.library_name && std::strstr(info.library_name, "PCSX");
    n64 = info.library_name && std::strstr(info.library_name, "Mupen64Plus");
    dc = info.library_name && std::strstr(info.library_name, "Flycast");
    analogico = esperarSuelta = apretabaMando = false;
    punteroMandoX = 128; punteroMandoY = 96;
    punteroVisible = 0;
    cuadrosMando = 0;
    datosRom.clear();
    if (!info.need_fullpath) datosRom = leer(rom);     // un disco de PS1 lo lee el propio nucleo
    retro_game_info juego{};
    juego.path = rom.c_str();
    if (!info.need_fullpath) { juego.data = datosRom.data(); juego.size = datosRom.size(); }
    std::error_code noEsta;
    const bool legible = info.need_fullpath ? fs::exists(fs::u8path(rom), noEsta) : !datosRom.empty();
    if (!legible || !n.load_game(&juego)) {
        n.deinit();
        SDL_UnloadObject(biblioteca);
        biblioteca = nullptr;
        activo = nullptr;
        gl.destruir();
        return sinGl ? SIN_GL : SIN_JUEGO;
    }
    cargado = true;
    n.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);      // algunos nucleos no leen el mando sin esto

    retro_system_av_info av{};
    n.get_system_av_info(&av);
    fps = av.timing.fps > 1 ? av.timing.fps : 60;
    proporcion = av.geometry.aspect_ratio > 0 ? av.geometry.aspect_ratio
                 : giro & 1 ? (float)av.geometry.base_height / std::max(1u, av.geometry.base_width)
                            : (float)av.geometry.base_width / std::max(1u, av.geometry.base_height);
    imgW = imgH = 0;
    pendiente = MARGEN;
    posicion = 0;
    previa[0] = previa[1] = 0;

    SDL_InitSubSystem(SDL_INIT_AUDIO);
    SDL_AudioSpec quiero{}, hay{};
    quiero.freq = (int)(av.timing.sample_rate + .5);
    quiero.format = AUDIO_S16SYS;
    quiero.channels = 2;
    quiero.samples = 512;
    audio = SDL_OpenAudioDevice(nullptr, 0, &quiero, &hay, 0);     // sin audio tambien funciona
    hz = quiero.freq;
    if (audio) SDL_PauseAudioDevice(audio, 0);

    const std::string base = fs::u8path(rom).stem().u8string();
    archivoPartida = (fs::u8path(dirPartidas) / fs::u8path(base + ".srm")).u8string();
    archivoEstado = (fs::u8path(dirPartidas) / fs::u8path(base + ".state")).u8string();
    ranura = 0;                                  // la guardada mas reciente
    rapido = sinVideo = false;
    fs::file_time_type reciente{};
    bool alguna = false;
    for (int i = 0; i < RANURAS; ++i) {
        std::error_code falta;
        const auto cuando = fs::last_write_time(fs::u8path(archivoRanura(i)), falta);
        if (!falta && (!alguna || cuando > reciente)) { reciente = cuando; ranura = i; alguna = true; }
    }
    void* mem = n.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t tam = n.get_memory_size(RETRO_MEMORY_SAVE_RAM);
    std::vector<uint8_t> g = leer(archivoPartida);
    if (mem && tam && !g.empty()) std::memcpy(mem, g.data(), std::min(tam, g.size()));
    ultimaPartida.assign((uint8_t*)mem, (uint8_t*)mem + (mem ? tam : 0));
    archivoReloj = (fs::u8path(dirPartidas) / fs::u8path(base + ".rtc")).u8string();
    void* reloj = n.get_memory_data(RETRO_MEMORY_RTC);
    size_t tamReloj = n.get_memory_size(RETRO_MEMORY_RTC);
    std::vector<uint8_t> rg = leer(archivoReloj);
    if (reloj && tamReloj && !rg.empty()) std::memcpy(reloj, rg.data(), std::min(tamReloj, rg.size()));
    habiaPartida = ds ? habiaDs : mem && tam && !g.empty();
    vistaPartida = avisadaPartida = contenidoPartida();
    cambiandoPartida = false;
    omitirRevisiones = 0;
    if (usaGl) {
        gl.tamano((int)av.geometry.max_width, (int)av.geometry.max_height);
        gl.activar();
        hw.context_reset();
    }
    return BIEN;
}

void Emulador::cerrar() {
    if (!biblioteca) return;
    if (cargado) {
        guardarPartida();
        if (usaGl) {
            gl.activar();
            if (hw.context_destroy) hw.context_destroy();
        }
        n.unload_game();
        n.deinit();
    }
    cargado = false;
    activo = nullptr;
    gl.destruir();
    usaGl = volteado = false;
    SDL_UnloadObject(biblioteca);
    biblioteca = nullptr;
    if (audio) SDL_CloseAudioDevice(audio);
    audio = 0;
    if (textura) SDL_DestroyTexture(textura);
    textura = nullptr;
    texW = texH = 0;
    datosRom.clear();
    datosRom.shrink_to_fit();
}

bool Emulador::guardarPartida() {
    if (!cargado) return false;
    const void* reloj = n.get_memory_data(RETRO_MEMORY_RTC);
    const size_t tamReloj = n.get_memory_size(RETRO_MEMORY_RTC);
    if (reloj && tamReloj) escribir(archivoReloj, reloj, tamReloj);
    const uint8_t* mem = (const uint8_t*)n.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t tam = n.get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!mem || !tam) return true;
    std::vector<uint8_t> ahora(mem, mem + tam);
    if (ahora == ultimaPartida) return true;
    if (!escribir(archivoPartida, ahora.data(), ahora.size())) return false;
    ultimaPartida.swap(ahora);
    return true;
}

std::vector<uint8_t> Emulador::contenidoPartida() const {
    if (ds) return leer(archivoDs);
    const uint8_t* mem = (const uint8_t*)n.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    const size_t tam = n.get_memory_size(RETRO_MEMORY_SAVE_RAM);
    size_t util = mem ? tam : 0;
    // mGBA cambia el tamano de esta memoria cuando detecta el tipo: el relleno del final no cuenta
    while (util && (mem[util - 1] == 0xFF || mem[util - 1] == 0x00)) --util;
    return std::vector<uint8_t>(mem, mem + util);
}

// Avisa cuando la partida cambio y ya dejo de cambiar (el guardado termino). Los juegos que
// usan esa memoria como memoria de trabajo no paran nunca y no generan avisos.
int Emulador::revisarPartida() {
    if (!cargado) return 0;
    std::vector<uint8_t> ahora = contenidoPartida();
    if (omitirRevisiones > 0) {
        --omitirRevisiones;
        vistaPartida = avisadaPartida = ahora;
        cambiandoPartida = false;
        return 0;
    }
    if (ahora != vistaPartida) {
        vistaPartida.swap(ahora);
        cambiandoPartida = true;
        return 0;
    }
    if (!cambiandoPartida) return 0;
    cambiandoPartida = false;
    if (ahora.empty() || ahora == avisadaPartida) return 0;
    avisadaPartida.swap(ahora);
    return ds || guardarPartida() ? 1 : -1;
}

// La ranura 1 usa el nombre de siempre, para no perder los estados ya guardados
std::string Emulador::archivoRanura(int i) const {
    return i ? archivoEstado + std::to_string(i + 1) : archivoEstado;
}

SDL_Surface* Emulador::foto() {
    if (!cargado || !textura || !imgW) return nullptr;
    int pw = 0, ph = 0;
    SDL_GetRendererOutputSize(render, &pw, &ph);
    SDL_Rect zona;
    if (ds) {
        SDL_Rect arriba, abajo;
        pantallasDs(pw, ph, arriba, abajo);
        SDL_UnionRect(&arriba, &abajo, &zona);
    } else {
        int h = ph, w = (int)(h * proporcion + .5f);
        if (w > pw) { w = pw; h = (int)(w / proporcion + .5f); }
        zona = {(pw - w) / 2, (ph - h) / 2, w, h};
    }
    if (zona.w <= 0 || zona.h <= 0) return nullptr;
    const Uint32 puntero = punteroVisible;       // sin el aro de la tactil
    const bool toque = tocando;
    punteroVisible = 0;
    tocando = false;
    dibujar(render, pw, ph);
    punteroVisible = puntero;
    tocando = toque;
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, zona.w, zona.h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s && SDL_RenderReadPixels(render, &zona, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) != 0) {
        SDL_FreeSurface(s);
        s = nullptr;
    }
    return s;
}

bool Emulador::capturar(const std::string& archivo) {
    SDL_Surface* s = foto();
    if (!s) return false;
    std::error_code ec;
    fs::create_directories(fs::u8path(archivo).parent_path(), ec);
    const bool ok = guardarPng(s, archivo);
    SDL_FreeSurface(s);
    return ok;
}

bool Emulador::guardarEstado() {
    if (!cargado) return false;
    if (usaGl) gl.activar();
    std::vector<uint8_t> e(n.serialize_size());
    if (e.empty() || !n.serialize(e.data(), e.size()) || !escribir(archivoRanura(ranura), e.data(), e.size())) return false;
    std::error_code ec;
    fs::remove(fs::u8path(fotoRanura(ranura)), ec);      // que no quede la miniatura del estado anterior
    if (SDL_Surface* s = foto()) {
        if ((s = miniatura(s))) {
            guardarPng(s, fotoRanura(ranura));
            SDL_FreeSurface(s);
        }
    }
    return true;
}

bool Emulador::cargarEstado() {
    if (!cargado) return false;
    std::vector<uint8_t> e = leer(archivoRanura(ranura));
    if (usaGl) gl.activar();
    if (e.empty() || !n.unserialize(e.data(), e.size())) return false;
    omitirRevisiones = 2;
    return true;
}

void Emulador::pausar() {
    pendiente = MARGEN;
    tocando = arrastrando = soltarUnCuadro = false;
    if (audio) SDL_ClearQueuedAudio(audio);
}

int Emulador::avanzar(double segundos) {
    if (!cargado || salir) return 0;
    // Con sincronia vertical cada refresco dura "casi" un cuadro (o medio, a 120 Hz). Se redondea
    // para que las pequenas variaciones del reloj no salten ni repitan cuadros al jugar.
    double cuadros = segundos * fps;
    // Los juegos europeos (PAL, 50 cuadros) no se redondean: 0.83 pasaba a 1 y corrian un 20 % rapido.
    const double entero = std::floor(cuadros + .5);
    if (fps > 55) {
        if (entero >= 1 && std::fabs(cuadros - entero) < .2) cuadros = entero;
        else if (std::fabs(cuadros - .5) < .06) cuadros = .5;
    }
    // si el equipo se atasca, no acumular
    pendiente = std::min(pendiente + cuadros * (rapido ? 4 : 1), rapido ? 8.0 : 3.0);
    int hechos = 0;
    if (usaGl && pendiente >= 1) gl.activar();
    const Uint64 empieza = SDL_GetPerformanceCounter();
    while (pendiente >= 1) {
        pendiente -= 1;
        bool ultimo = true;
        if (rapido && pendiente >= 1) {          // al ir rapido solo se dibuja el ultimo
            const double ms = (SDL_GetPerformanceCounter() - empieza) * 1000.0 / SDL_GetPerformanceFrequency();
            if (hechos && ms * (hechos + 2) / hechos > 14) pendiente = 0;     // no alcanza para mas
            else ultimo = false;
        }
        sinVideo = !ultimo;
        activo = this;
        n.run();
        ++hechos;
        if (trasCuadro) trasCuadro();
        if (salir) break;
    }
    sinVideo = false;
    return hechos;
}

bool Emulador::entorno(unsigned orden, void* dato) {
    switch (orden) {
        case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*)dato = true; return true;
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char**)dato = dirBios.c_str(); return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**)dato = dirPartidas.c_str(); return true;
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            auto f = *(const retro_pixel_format*)dato;
            formato = f == RETRO_PIXEL_FORMAT_XRGB8888 ? SDL_PIXELFORMAT_RGB888
                    : f == RETRO_PIXEL_FORMAT_RGB565 ? SDL_PIXELFORMAT_RGB565 : SDL_PIXELFORMAT_ARGB1555;
            return true;
        }
        case RETRO_ENVIRONMENT_SHUTDOWN: salir = true; return true;
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: {
            const retro_memory_map* mm = (const retro_memory_map*)dato;
            descriptores.assign(mm->descriptors, mm->descriptors + mm->num_descriptors);
            for (retro_memory_descriptor& d : descriptores) d.addrspace = nullptr;
            mapaMem = {descriptores.data(), (unsigned)descriptores.size()};
            return true;
        }
        case RETRO_ENVIRONMENT_SET_ROTATION: giro = (int)(*(const unsigned*)dato & 3); return true;
        case RETRO_ENVIRONMENT_SET_GEOMETRY: {
            auto g = (const retro_game_geometry*)dato;
            if (g->aspect_ratio > 0) proporcion = g->aspect_ratio;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((retro_log_callback*)dato)->log = cbRegistro; return true;
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            auto av = (const retro_system_av_info*)dato;
            if (av->timing.fps > 1) fps = av->timing.fps;
            if (av->geometry.aspect_ratio > 0) proporcion = av->geometry.aspect_ratio;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            auto v = (retro_variable*)dato;
            // Sin esto el nucleo de PS1 deja la memory card desactivada y no se guarda nada
            if (v->key && std::strcmp(v->key, "pcsx_rearmed_memcard1") == 0) { v->value = "libretro"; return true; }
            // PS1: L3 + R3 hace de boton "Analog" del DualShock
            if (v->key && std::strcmp(v->key, "pcsx_rearmed_analog_combo") == 0) { v->value = "l3+r3"; return true; }
            // DS: la tactil con el mouse viene apagada
            if (v->key && std::strcmp(v->key, "desmume_pointer_mouse") == 0) { v->value = "enabled"; return true; }
            if (v->key && std::strcmp(v->key, "desmume_pointer_type") == 0) { v->value = "touch"; return true; }
            if (v->key && std::strcmp(v->key, "desmume_firmware_language") == 0) { v->value = espanol ? "Spanish" : "English"; return true; }
            // N64: el nucleo necesita que se le devuelvan sus valores iniciales
            if (v->key && std::strncmp(v->key, "mupen64plus-", 12) == 0) {
                if (std::strcmp(v->key, "mupen64plus-pak1") == 0) { v->value = "memory"; return true; }
                const auto it = porDefecto.find(v->key);
                if (it != porDefecto.end()) { v->value = it->second.c_str(); return true; }
            }
            // Dreamcast: valores iniciales, idioma de la consola y una memoria (VMU) por juego en saves
            if (v->key && std::strncmp(v->key, "flycast_", 8) == 0) {
                if (std::strcmp(v->key, "flycast_language") == 0) { v->value = espanol ? "Spanish" : "English"; return true; }
                if (std::strcmp(v->key, "flycast_per_content_vmus") == 0) { v->value = "VMU A1"; return true; }
                const auto it = porDefecto.find(v->key);
                if (it != porDefecto.end()) { v->value = it->second.c_str(); return true; }
            }
            // MAME: valores iniciales (sin ellos arranca sin sonido) y directo al juego, sin avisos previos
            if (v->key && std::strncmp(v->key, "mame2003-plus_", 14) == 0) {
                if (std::strcmp(v->key, "mame2003-plus_skip_disclaimer") == 0 ||
                    std::strcmp(v->key, "mame2003-plus_skip_warnings") == 0) { v->value = "enabled"; return true; }
                const auto it = porDefecto.find(v->key);
                if (it != porDefecto.end()) { v->value = it->second.c_str(); return true; }
            }
            v->value = nullptr;
            return false;
        }
        case RETRO_ENVIRONMENT_SET_VARIABLES: {     // "Descripcion; inicial|otro|otro"
            for (auto v = (const retro_variable*)dato; v && v->key && v->value; ++v) {
                const char* lista = std::strstr(v->value, "; ");
                if (!lista) continue;
                const std::string opciones = lista + 2;
                porDefecto[v->key] = opciones.substr(0, opciones.find('|'));
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_HW_RENDER: {
            auto pedido = (retro_hw_render_callback*)dato;
            if (pedido->context_type != RETRO_HW_CONTEXT_OPENGL && pedido->context_type != RETRO_HW_CONTEXT_OPENGL_CORE)
                return false;
            if (!gl.crear(*pedido)) { sinGl = true; return false; }
            pedido->get_current_framebuffer = cbMarco;
            pedido->get_proc_address = cbProc;
            hw = *pedido;
            usaGl = true;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)dato = false; return true;
        default: return false;       // el resto usa los valores por defecto del nucleo
    }
}

void Emulador::video(const void* px, unsigned w, unsigned h, size_t paso) {
    if (sinVideo || !px || !w || !h) return;    // avance rapido o cuadro repetido
    if (px == RETRO_HW_FRAME_BUFFER_VALID) {    // la imagen esta en la tarjeta de video
        px = usaGl ? gl.leer((int)w, (int)h) : nullptr;
        if (!px) return;
        paso = (size_t)w * 4;
        volteado = hw.bottom_left_origin;
        if (formato != SDL_PIXELFORMAT_RGB888) { formato = SDL_PIXELFORMAT_RGB888; soltarTextura(); }
    }
    if ((int)w > texW || (int)h > texH || !textura) {
        if (textura) SDL_DestroyTexture(textura);
        texW = std::max<int>(w, texW);
        texH = std::max<int>(h, texH);
        textura = SDL_CreateTexture(render, formato, SDL_TEXTUREACCESS_STREAMING, texW, texH);
        if (!textura) { texW = texH = 0; return; }
        SDL_SetTextureScaleMode(textura, usaGl ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        SDL_SetTextureBlendMode(textura, SDL_BLENDMODE_NONE);
    }
    imgW = (int)w; imgH = (int)h;
    SDL_Rect zona = {0, 0, imgW, imgH};
    SDL_UpdateTexture(textura, &zona, px, (int)paso);
}

void Emulador::dibujar(SDL_Renderer* r, int pw, int ph) {
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    if (!textura || !imgW) return;
    if (ds) {
        SDL_Rect arriba, abajo;
        pantallasDs(pw, ph, arriba, abajo);
        SDL_Rect sa = {0, 0, imgW, imgH / 2}, sb = {0, imgH / 2, imgW, imgH / 2};
        SDL_RenderCopy(r, textura, &sa, &arriba);
        SDL_RenderCopy(r, textura, &sb, &abajo);
        const bool puntero = SDL_GetTicks() < punteroVisible;
        if (tocando || puntero) {      // aro donde se esta tocando o donde apunta el mando
            const int px = tocando ? toqueX : (int)punteroMandoX, py = tocando ? toqueY : (int)punteroMandoY;
            const float cx = abajo.x + (px + .5f) * abajo.w / 256, cy = abajo.y + (py + .5f) * abajo.h / 192;
            const float radio = abajo.w / 40.f;
            for (int anillo = 0; anillo < 4; ++anillo) {
                const Uint8 tono = anillo < 2 ? 255 : 0;        // blanco por dentro, borde oscuro
                SDL_SetRenderDrawColor(r, tono, tono, tono, 255);
                SDL_FPoint aro[33];
                for (int i = 0; i <= 32; ++i) {
                    const float a = i * 6.2831853f / 32;
                    aro[i] = {cx + (radio + anillo) * std::cos(a), cy + (radio + anillo) * std::sin(a)};
                }
                SDL_RenderDrawLinesF(r, aro, 33);
            }
        }
        return;
    }
    int h = ph, w = (int)(h * proporcion + .5f);
    if (w > pw) { w = pw; h = (int)(w / proporcion + .5f); }
    SDL_Rect de = {0, 0, imgW, imgH}, a = {(pw - w) / 2, (ph - h) / 2, w, h};
    if (giro & 1) a = {a.x + (a.w - a.h) / 2, a.y + (a.h - a.w) / 2, a.h, a.w};     // girada ocupa lo mismo
    SDL_RenderCopyEx(r, textura, &de, &a, -90.0 * giro, nullptr, volteado ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
}

// El juego va al ritmo de la pantalla (60 Hz en vez de 60.1), asi que el audio se estira o encoge
// como mucho un 0.5 % para mantener unos 60 ms en cola sin cortes ni retraso.
size_t Emulador::sonido(const int16_t* datos, size_t cuadros) {
    if (!audio || !cuadros || rapido) return cuadros;      // sin sonido al ir rapido
    const double meta = hz * .06;
    double cola = SDL_GetQueuedAudioSize(audio) / 4.0;
    if (cola == 0) {                                            // arranque o corte: colchon de silencio
        std::vector<int16_t> silencio((size_t)meta * 2, 0);
        SDL_QueueAudio(audio, silencio.data(), (Uint32)(silencio.size() * 2));
        cola = meta;
    }
    if (cola > meta * 3) return cuadros;
    const double paso = 1.0 - .005 * std::max(-1.0, std::min(1.0, (meta - cola) / meta));
    mezcla.clear();
    while (posicion < (double)cuadros) {
        const size_t i = (size_t)posicion;
        const double f = posicion - (double)i;
        for (int c = 0; c < 2; ++c) {
            const int a = i ? datos[(i - 1) * 2 + c] : previa[c], b = datos[i * 2 + c];
            mezcla.push_back((int16_t)(a + (b - a) * f));
        }
        posicion += paso;
    }
    posicion -= (double)cuadros;
    previa[0] = datos[(cuadros - 1) * 2];
    previa[1] = datos[(cuadros - 1) * 2 + 1];
    SDL_QueueAudio(audio, mezcla.data(), (Uint32)(mezcla.size() * 2));
    return cuadros;
}

// Las dos pantallas de la DS (4:3 cada una) lo mas grandes posible dentro de la ventana
void Emulador::pantallasDs(int pw, int ph, SDL_Rect& arriba, SDL_Rect& abajo) const {
    if (apiladas) {
        int h = ph, w = h * 2 / 3;
        if (w > pw) { w = pw; h = w * 3 / 2; }
        const int x = (pw - w) / 2, y = (ph - h) / 2, alto = h / 2;
        arriba = {x, y, w, alto};
        abajo = {x, y + alto, w, alto};
    } else {
        const int hueco = pw / 160;
        int w = (pw - hueco) / 2, h = w * 3 / 4;
        if (h > ph) { h = ph; w = h * 4 / 3; }
        const int x = (pw - 2 * w - hueco) / 2, y = (ph - h) / 2;
        arriba = {x, y, w, h};                 // izquierda: pantalla superior
        abajo = {x + w + hueco, y, w, h};      // derecha: pantalla tactil
    }
}

SDL_Point Emulador::enPantalla(int mx, int my) const {
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(SDL_RenderGetWindow(render), &ww, &wh);
    SDL_GetRendererOutputSize(render, &pw, &ph);
    return {ww > 0 ? mx * pw / ww : mx, wh > 0 ? my * ph / wh : my};
}

// El toque empieza con el evento del clic: un toque rapido de touchpad baja y sube entre
// dos cuadros, y mirando solo el estado del mouse se perderia.
void Emulador::pulsar(int mx, int my) {
    if (!cargado || !ds || !render) return;
    int pw, ph;
    SDL_GetRendererOutputSize(render, &pw, &ph);
    SDL_Rect arriba, abajo;
    pantallasDs(pw, ph, arriba, abajo);
    const SDL_Point p = enPantalla(mx, my);
    if (!SDL_PointInRect(&p, &abajo)) return;
    soltarUnCuadro = tocando;       // dos toques seguidos no deben unirse en uno
    arrastrando = true;
    cuadrosMinimos = 4;             // el juego necesita verlo durante unos cuadros
    punteroVisible = 0;
    raton = {mx, my};
}

void Emulador::ponerToque(int x, int y) {
    toqueX = std::max(0, std::min(255, x));
    toqueY = std::max(0, std::min(191, y));
    // libretro mide sobre la imagen completa del nucleo (256 x 384), de -0x8000 a 0x7fff
    punteroX = (int16_t)((toqueX * 0x10000 + 0x8000) / 256 - 0x8000);
    punteroY = (int16_t)(((192 + toqueY) * 0x10000 + 0x8000) / 384 - 0x8000);
    tocando = true;
}

void Emulador::sondear() {
    tocando = false;
    if (esperarSuelta && (!mando || !mando->algunoPulsado())) esperarSuelta = false;
    if (!ds || !render) return;
    if (mando && mando->hay() && !esperarSuelta) {
        const float x = mando->eje(SDL_CONTROLLER_AXIS_RIGHTX) / 32767.f, y = mando->eje(SDL_CONTROLLER_AXIS_RIGHTY) / 32767.f;
        const float m = std::sqrt(x * x + y * y);
        if (m > .2f) {                                   // inclinar poco: lento y preciso
            const float k = std::min(1.f, (m - .2f) / .8f), paso = 1.f + 5.f * k * k;
            punteroMandoX = std::max(0.f, std::min(255.f, punteroMandoX + x / m * paso));
            punteroMandoY = std::max(0.f, std::min(191.f, punteroMandoY + y / m * paso));
            punteroVisible = SDL_GetTicks() + 3000;
        }
        const bool aprieta = mando->gatillo(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) || mando->boton(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
        if (aprieta && !apretabaMando) cuadrosMando = 4;
        apretabaMando = aprieta;
        if (aprieta || cuadrosMando > 0) {
            if (cuadrosMando > 0) --cuadrosMando;
            ponerToque((int)punteroMandoX, (int)punteroMandoY);
            punteroVisible = SDL_GetTicks() + 3000;
            return;
        }
    }
    if (!arrastrando) return;
    if (soltarUnCuadro) { soltarUnCuadro = false; return; }
    int mx, my;
    if (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK) raton = {mx, my};
    else if (cuadrosMinimos <= 0) { arrastrando = false; return; }
    if (cuadrosMinimos > 0) --cuadrosMinimos;
    int pw, ph;
    SDL_GetRendererOutputSize(render, &pw, &ph);
    SDL_Rect arriba, abajo;
    pantallasDs(pw, ph, arriba, abajo);
    if (abajo.w <= 0 || abajo.h <= 0) return;
    const SDL_Point p = enPantalla(raton.x, raton.y);
    // Al arrastrar fuera de la pantalla tactil el toque se queda en su borde
    ponerToque((p.x - abajo.x) * 256 / abajo.w, (p.y - abajo.y) * 192 / abajo.h);
}

void Emulador::palancaPs1(bool analogica) {
    if (!cargado || !ps1) return;
    analogico = analogica;
    n.set_controller_port_device(0, analogica ? RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1)   // DualShock
                                              : RETRO_DEVICE_JOYPAD);
}

int16_t Emulador::boton(unsigned puerto, unsigned tipo, unsigned indice, unsigned id) const {
    if (puerto != 0) return 0;
    if (ds && tipo == RETRO_DEVICE_POINTER)
        return id == RETRO_DEVICE_ID_POINTER_PRESSED ? tocando : id == RETRO_DEVICE_ID_POINTER_X ? punteroX
             : id == RETRO_DEVICE_ID_POINTER_Y ? punteroY : 0;
    const Mandos* m = mando && mando->hay() && !esperarSuelta ? mando : nullptr;
    if (!mapa) return 0;
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    // Dreamcast: los gatillos del mando son analogicos (con 0 el nucleo usa el boton digital)
    if (dc && tipo == RETRO_DEVICE_ANALOG && indice == RETRO_DEVICE_INDEX_ANALOG_BUTTON) {
        if (!m || (id != RETRO_DEVICE_ID_JOYPAD_L2 && id != RETRO_DEVICE_ID_JOYPAD_R2)) return 0;
        return (int16_t)std::max(0, m->eje(id == RETRO_DEVICE_ID_JOYPAD_L2 ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    }
    if (tipo == RETRO_DEVICE_ANALOG) {
        if (indice > RETRO_DEVICE_INDEX_ANALOG_RIGHT || id > RETRO_DEVICE_ID_ANALOG_Y) return 0;
        if (mapa->tienePalanca((int)indice)) return mapa->palanca((int)indice, (int)id, k, m);   // N64
        if (!m) return 0;
        const int eje = indice == RETRO_DEVICE_INDEX_ANALOG_LEFT ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX;
        return (int16_t)std::max(-32767, m->eje((SDL_GameControllerAxis)(eje + id)));
    }
    if (tipo != RETRO_DEVICE_JOYPAD) return 0;
    return mapa->pulsado(id, k, m, !(ps1 && analogico));
}
