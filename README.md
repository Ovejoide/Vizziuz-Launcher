<p align="center"><img src="logo/Vizziuz_Launcher_Logo.png" alt="Logo de Vizziuz Launcher" width="180"></p>

# Vizziuz Launcher

Launcher de juegos y emulador ligero para Windows 10 o superior (64 bits). [English below](#english).

## Descargar

Desde [Releases](../../releases/latest):

- **Instalador:** baja `VizziuzLauncher-…-Setup.exe` y sigue sus pasos.
- **Portable:** baja el `.zip`, descomprímelo, ejecuta `descargar_nucleos.bat` una vez (con internet) y abre `VizziuzLauncher.exe`.

La guía completa está en `LEEME.txt`.

## Qué hace

- Juegos de PC: Steam, Epic, itch.io y propios.
- Consolas: NES, SNES, GB, GBC, GBA, DS, N64, PS1, Mega Drive, Master System, Game Gear, PC Engine, Arcade (FinalBurn Neo), MAME 2003-Plus y Dreamcast.
- Doom con Woof! (se descarga aparte).
- Videos: series y películas agrupadas solas, "Seguir viendo", carpetas personales, siguiente capítulo y salto de opening con VLC, MPC-BE, MPC-HC o mpv. Sinopsis desde TMDB (opcional, con tu clave) y portadas editables.
- Música: álbumes, artistas, favoritas y listas propias, con reproductor integrado usando VLC o MPC-BE, teclas multimedia mientras juegas y carátulas de MusicBrainz y Cover Art Archive.
- TMDB: This product uses the TMDB API but is not endorsed or certified by TMDB.
- Ranuras de guardado con miniatura, avance rápido, capturas, recientes, colecciones y tiempo jugado.
- Buscador general por título o nombre de archivo, y Favoritos con juegos, colecciones, series, películas, videos, listas y canciones.
- Logros de RetroAchievements (opcional), portadas de SteamGridDB y datos de RAWG.
- Teclado, mouse y mando, con controles configurables y teclado en pantalla. Español e inglés.
- Avisa cuando hay una versión nueva: al abrirse consulta GitHub, sin descargar ni instalar nada solo.

No incluye juegos ni BIOS. Usa solo copias de lo que te pertenece.

## Compilar

1. Instala [MSYS2](https://www.msys2.org) en `C:\msys64`.
2. En MSYS2 UCRT64: `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2`
3. Ejecuta `compilar.bat`. Para sacar el zip y el instalador, `empaquetar.bat` (el instalador necesita [Inno Setup 6](https://jrsoftware.org/isdl.php)).

## Licencia

El código del launcher es MIT (ver `LICENSE`). Los núcleos se descargan aparte y cada uno tiene su licencia; algunos no permiten uso comercial. Detalles en [publicar/AVISOS_DE_TERCEROS.txt](publicar/AVISOS_DE_TERCEROS.txt).

---

## English

Lightweight game launcher and emulator for Windows 10 or later (64-bit).

**Download:** from [Releases](../../releases/latest), run the `Setup.exe` installer, or get the `.zip`, extract it, run `descargar_nucleos.bat` once (with internet) and open `VizziuzLauncher.exe`. The full guide is in `LEEME.txt`.

**Features:** PC games (Steam, Epic, itch.io and your own); NES, SNES, GB, GBC, GBA, DS, N64, PS1, Mega Drive, Master System, Game Gear, PC Engine, Arcade (FinalBurn Neo), MAME 2003-Plus and Dreamcast; Doom through Woof! (separate download); save slots with thumbnails, fast forward, screenshots, recents, collections and play time; one search for everything, by title or file name; favorites for games, collections, series, movies, videos, playlists and songs; video library with personal folders, continue watching, next episode and intro skipping (VLC, MPC-BE, MPC-HC or mpv); music library with artists, favorites, playlists, a built-in player through VLC or MPC-BE, media keys while you play and covers from MusicBrainz and the Cover Art Archive; optional RetroAchievements, SteamGridDB covers, RAWG and TMDB data (this product uses the TMDB API but is not endorsed or certified by TMDB); keyboard, mouse and gamepad with configurable controls and an on-screen keyboard; Spanish and English. On start it asks GitHub whether there is a new version; nothing is downloaded or installed by itself.

No games or BIOS files are included. Use only copies of what you own.

**Build:** install MSYS2 and the packages above, then run `compilar.bat` (and `empaquetar.bat` to create the zip and, with Inno Setup 6, the installer).

**License:** the launcher code is MIT. Cores are downloaded separately under their own licenses; some forbid commercial use. See [publicar/AVISOS_DE_TERCEROS.txt](publicar/AVISOS_DE_TERCEROS.txt).
