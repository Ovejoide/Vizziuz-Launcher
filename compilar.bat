@echo off
setlocal
cd /d "%~dp0"
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
rem Los temporales van fuera de OneDrive para que no los bloquee
set "OBRA=%LOCALAPPDATA%\VizziuzBuild"
cmake -S . -B "%OBRA%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto error
cmake --build "%OBRA%"
if errorlevel 1 goto error
if not exist "app\cores" mkdir "app\cores"
for %%N in (fceumm snes9x2010 gambatte mgba pcsx_rearmed desmume mupen64plus_next genesis_plus_gx mednafen_pce_fast fbneo mame2003_plus flycast) do call :nucleo %%N
rem Lista de mandos conocidos, para los genericos
if not exist "app\gamecontrollerdb.txt" "%SystemRoot%\System32\curl.exe" -f -L -o "app\gamecontrollerdb.txt" https://raw.githubusercontent.com/mdqinc/SDL_GameControllerDB/master/gamecontrollerdb.txt
echo.
echo Listo: app\VizziuzLauncher.exe
start "" "app\VizziuzLauncher.exe"
pause
exit /b 0
:error
echo.
echo Hubo un error. Manda una captura de esta ventana.
pause
exit /b 1

:nucleo
if exist "app\cores\%1_libretro.dll" exit /b 0
echo.
echo Descargando el nucleo %1 desde buildbot.libretro.com ...
"%SystemRoot%\System32\curl.exe" -f -L -o "%OBRA%\%1.zip" https://buildbot.libretro.com/nightly/windows/x86_64/latest/%1_libretro.dll.zip
if errorlevel 1 goto fallonucleo
"%SystemRoot%\System32\tar.exe" -xf "%OBRA%\%1.zip" -C "app\cores"
if errorlevel 1 goto fallonucleo
exit /b 0
:fallonucleo
echo No se pudo descargar %1. Vuelve a ejecutar compilar.bat con internet.
exit /b 0
