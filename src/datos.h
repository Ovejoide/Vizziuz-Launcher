// Sistemas y textos de la interfaz.
#pragma once
#include <string>

// Consolas emuladas: carpeta de ROMs y de partidas, extensiones y nucleo libretro
struct Consola { const char *sistema, *carpeta, *exts, *nucleo; };   // exts separadas por espacio
static const Consola CONSOLAS[] = {
    {"NES",  "nes",  ".nes",            "fceumm"},
    {"SNES", "snes", ".sfc .smc",       "snes9x2010"},
    {"GB",   "gb",   ".gb",             "gambatte"},
    {"GBC",  "gbc",  ".gbc",            "gambatte"},
    {"GBA",  "gba",  ".gba",            "mgba"},
    {"PS1",  "ps1",  ".cue .chd .pbp .bin .img",  "pcsx_rearmed"},
    {"DS",   "ds",   ".nds",            "desmume"},
    {"N64",  "n64",  ".z64 .n64 .v64",  "mupen64plus_next"},
    {"MD",   "megadrive",    ".md .gen .smd .bin",  "genesis_plus_gx"},
    {"SMS",  "mastersystem", ".sms",                "genesis_plus_gx"},
    {"GG",   "gamegear",     ".gg",                 "genesis_plus_gx"},
    {"PCE",  "pcengine",     ".pce .cue .chd",      "mednafen_pce_fast"},
    {"Arcade", "arcade",     ".zip",                "fbneo"},
    {"MAME",   "mame",       ".zip",                "mame2003_plus"},
    {"DC",     "dreamcast",  ".chd .cdi .gdi .cue .m3u .elf", "flycast"},
};
inline const Consola* consola(const std::string& sistema) {
    for (const Consola& c : CONSOLAS)
        if (sistema == c.sistema) return &c;
    return nullptr;
}

static const char* const SISTEMAS[] = {"all","fav","rec","col","vid","mus","NES","SNES","GB","GBC","GBA","DS","N64","PS1","MD","SMS","GG","PCE","Arcade","MAME","DC","DOOM","PC"};
static const int N_SISTEMAS = (int)(sizeof(SISTEMAS) / sizeof(SISTEMAS[0]));

struct Textos {
    const char *todos, *favoritos, *buscar, *jugar, *jugado, *sinJugar, *vacio, *vacioPc, *emulacion, *abriendo, *jugando,
               *aviso, *favorito, *mover, *consola, *actualizar, *quitar, *preguntaQuitar, *si, *no, *fallo, *propio, *idioma,
               *claves, *bajando, *sinRed, *claveSgdb, *claveRawg, *ponClaves,
               *ponRoms, *sinNucleo, *malaRom, *pausa, *seguir, *guardarEst, *cargarEst, *salir, *guardado, *cargadoEst, *noEstado, *controles, *controlesPs1, *controlesDs, *pantallasH, *pantallasV, *partidaGuardada, *partidaCargada, *noGuardado, *stickAnalogico, *stickCruceta, *mandoConectado, *mandoSin, *ayudaPausa, *juegoMando, *juegoMandoDs, *juegoMandoPs1, *sinGl, *controlesN64, *juegoMandoN64, *ponWads, *sinWoof, *sinBase;
};

inline const Textos& textos(bool es) {
    static const Textos ES = {"Todos","Favoritos","Buscar juego","Jugar","Tiempo jugado","Sin jugar",
        u8"No hay juegos aquí", u8"No se encontraron juegos. Copia tus juegos en app\\roms y pulsa {act}, o arrastra un .exe a esta ventana.",
        u8"Esta consola todavía no está disponible.", "Abriendo", "Jugando",
        u8"Esc o clic para volver. El tiempo se sigue contando mientras el launcher esté abierto.",
        "Favorito","Mover","Consola","Actualizar","Quitar",u8"¿Quitar este juego de la lista? No se borra ningún archivo.",
        u8"Sí","No","No se pudo abrir el juego.","Propio","ES | en",
        "Claves","Descargando, faltan",u8"Sin conexión. Pulsa {act} para reintentar.","La clave de SteamGridDB no es válida. Pulsa {claves} para revisarla.",
        "La clave de RAWG no es válida. Pulsa {claves} para revisarla.","Pulsa {claves} para poner tus claves y ver las portadas.",
        u8"Pon tus juegos {ext} en app\\roms\\{dir} y pulsa {act}.",u8"Falta el núcleo de esta consola. Ejecuta descargar_nucleos.bat con internet.",u8"No se pudo abrir esta ROM.",
        "Pausa","Seguir","Guardar estado","Cargar estado","Salir","Estado guardado","Estado cargado",u8"No hay un estado guardado",
        u8"Flechas: mover  ·  Z: B  ·  X: A{mas}  ·  Enter: Start  ·  Shift derecho: Select  ·  Esc: pausa",
        u8"Flechas  ·  Z: Cruz  ·  X: Círculo  ·  A: Cuadrado  ·  S: Triángulo  ·  Q/W: L1/R1  ·  E/R: L2/R2  ·  Enter: Start  ·  Shift der.: Select  ·  Esc: pausa",
        u8"Mouse: táctil  ·  Tab: cambiar pantallas  ·  Z: B  ·  X: A  ·  A: Y  ·  S: X  ·  Q/W: L/R  ·  Enter: Start  ·  Shift der.: Select  ·  M: micrófono  ·  Esc: pausa",
        "Pantallas: horizontal", "Pantallas: vertical", "Partida guardada", "Partida cargada", "No se pudo guardar",
        u8"Stick izquierdo: analógico", u8"Stick izquierdo: cruceta", "Mando conectado", "Mando desconectado",
        u8"{si}: elegir  ·  {no}: volver", u8"{pausa}: menú de pausa",
        u8"Stick derecho: puntero táctil  ·  R2: tocar  ·  L3: micrófono  ·  {pausa}: menú de pausa",
        u8"L3 + R3: botón Analog  ·  {pausa}: menú de pausa",
        u8"Este juego necesita una tarjeta de video con OpenGL 3.3 y no se pudo iniciar.",
        u8"Flechas: stick  ·  Z: A  ·  X: B  ·  E: Z  ·  Q/W: L/R  ·  I J K L: botones C  ·  T F G H: cruceta  ·  Enter: Start  ·  Esc: pausa",
        u8"Stick derecho: botones C  ·  L2 o R2: Z  ·  {pausa}: menú de pausa",
        u8"Pon tus .wad en app\\roms\\doom y Woof! en app\\woof, y pulsa {act}.",
        u8"Falta Woof!. Descomprime el zip win64 en la carpeta app\\woof.",
        u8"Este juego necesita {wad} (o su versión de Freedoom) en app\\roms\\doom."};
    static const Textos EN = {"All","Favorites","Search games","Play","Play time","Not played",
        "No games here", "No games found. Copy your games into app\\roms and press {act}, or drag an .exe onto this window.",
        "This system is not available yet.", "Opening", "Playing",
        "Esc or click to go back. Time keeps counting while the launcher is open.",
        "Favorite","Move","System","Refresh","Remove","Remove this game from the list? No files are deleted.",
        "Yes","No","The game could not be opened.","Own","es | EN",
        "Keys","Downloading, left:","No connection. Press {act} to retry.","The SteamGridDB key is not valid. Press {claves} to check it.",
        "The RAWG key is not valid. Press {claves} to check it.","Press {claves} to add your keys and get covers.",
        "Put your {ext} games in app\\roms\\{dir} and press {act}.","The core for this system is missing. Run descargar_nucleos.bat with internet.","This ROM could not be opened.",
        "Paused","Resume","Save state","Load state","Quit","State saved","State loaded","There is no saved state",
        "Arrows: move  ·  Z: B  ·  X: A{mas}  ·  Enter: Start  ·  Right Shift: Select  ·  Esc: pause",
        u8"Arrows  ·  Z: Cross  ·  X: Circle  ·  A: Square  ·  S: Triangle  ·  Q/W: L1/R1  ·  E/R: L2/R2  ·  Enter: Start  ·  R-Shift: Select  ·  Esc: pause",
        u8"Mouse: touch  ·  Tab: switch screens  ·  Z: B  ·  X: A  ·  A: Y  ·  S: X  ·  Q/W: L/R  ·  Enter: Start  ·  R-Shift: Select  ·  M: microphone  ·  Esc: pause",
        "Screens: horizontal", "Screens: vertical", "Game saved", "Save loaded", "Could not save",
        "Left stick: analog", "Left stick: d-pad", "Controller connected", "Controller disconnected",
        u8"{si}: select  ·  {no}: back", u8"{pausa}: pause menu",
        u8"Right stick: touch pointer  ·  R2: tap  ·  L3: microphone  ·  {pausa}: pause menu",
        u8"L3 + R3: Analog button  ·  {pausa}: pause menu",
        "This game needs a graphics card with OpenGL 3.3 and it could not be started.",
        u8"Arrows: stick  ·  Z: A  ·  X: B  ·  E: Z  ·  Q/W: L/R  ·  I J K L: C buttons  ·  T F G H: d-pad  ·  Enter: Start  ·  Esc: pause",
        u8"Right stick: C buttons  ·  L2 or R2: Z  ·  {pausa}: pause menu",
        "Put your .wad files in app\\roms\\doom and Woof! in app\\woof, then press {act}.",
        "Woof! is missing. Extract the win64 zip into the app\\woof folder.",
        "This game needs {wad} (or its Freedoom version) in app\\roms\\doom."};
    return es ? ES : EN;
}

// RAWG entrega los generos en ingles
inline std::string genero(const std::string& g, bool es) {
    static const char* const T[][2] = {{"Action","Acción"},{"Adventure","Aventura"},{"RPG","Rol"},{"Strategy","Estrategia"},
        {"Shooter","Disparos"},{"Simulation","Simulación"},{"Puzzle","Puzles"},{"Platformer","Plataformas"},{"Racing","Carreras"},
        {"Massively Multiplayer","Multijugador masivo"},{"Sports","Deportes"},{"Fighting","Lucha"},{"Family","Familiar"},
        {"Board Games","Juegos de mesa"},{"Card","Cartas"},{"Educational","Educativo"}};
    if (es) for (auto& p : T) if (g == p[0]) return p[1];
    return g;
}
