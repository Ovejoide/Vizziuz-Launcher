<p align="center"><img src="logo/Vizziuz_Launcher_Logo.png" alt="Logo de Vizziuz Launcher" width="180"></p>

# Vizziuz Launcher

Launcher de juegos y emulador ligero para Windows 10 o superior (64 bits). [English below](#english).

## Descargar

Baja el `.zip` desde [Releases](../../releases/latest), descomprímelo, ejecuta `descargar_nucleos.bat` una vez (con internet) y abre `VizziuzLauncher.exe`. La guía completa está en `LEEME.txt`, dentro del zip.

## Qué hace

- Juegos de PC: Steam, Epic, itch.io y propios.
- Consolas: NES, SNES, GB, GBC, GBA, DS, N64, PS1, Mega Drive, Master System, Game Gear, PC Engine, Arcade (FinalBurn Neo), MAME 2003-Plus y Dreamcast.
- Doom con Woof! (se descarga aparte).
- Ranuras de guardado con miniatura, avance rápido, capturas, recientes, colecciones, favoritos y tiempo jugado.
- Logros de RetroAchievements (opcional), portadas de SteamGridDB y datos de RAWG.
- Teclado, mouse y mando. Español e inglés.
- Avisa cuando hay una versión nueva: al abrirse consulta GitHub, sin descargar ni instalar nada solo.

No incluye juegos ni BIOS. Usa solo copias de lo que te pertenece.

## Compilar

1. Instala [MSYS2](https://www.msys2.org) en `C:\msys64`.
2. En MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2`
3. Ejecuta `compilar.bat`. Para armar el zip, `empaquetar.bat`.

## Licencia

El código del launcher es MIT (ver `LICENSE`). Los núcleos se descargan aparte y cada uno tiene su licencia; algunos no permiten uso comercial. Detalles en [publicar/AVISOS_DE_TERCEROS.txt](publicar/AVISOS_DE_TERCEROS.txt).

---

## English

Lightweight game launcher and emulator for Windows 10 or later (64-bit).

**Download:** get the `.zip` from [Releases](../../releases/latest), extract it, run `descargar_nucleos.bat` once (with internet) and open `VizziuzLauncher.exe`. The full guide is in `LEEME.txt`, inside the zip.

**Features:** PC games (Steam, Epic, itch.io and your own); NES, SNES, GB, GBC, GBA, DS, N64, PS1, Mega Drive, Master System, Game Gear, PC Engine, Arcade (FinalBurn Neo), MAME 2003-Plus and Dreamcast; Doom through Woof! (separate download); save slots with thumbnails, fast forward, screenshots, recents, collections, favorites and play time; optional RetroAchievements, SteamGridDB covers and RAWG data; keyboard, mouse and gamepad; Spanish and English. On start it asks GitHub whether there is a new version; nothing is downloaded or installed by itself.

No games or BIOS files are included. Use only copies of what you own.

**Build:** install MSYS2 and the packages above, then run `compilar.bat` (and `empaquetar.bat` to create the zip).

**License:** the launcher code is MIT. Cores are downloaded separately under their own licenses; some forbid commercial use. See [publicar/AVISOS_DE_TERCEROS.txt](publicar/AVISOS_DE_TERCEROS.txt).
