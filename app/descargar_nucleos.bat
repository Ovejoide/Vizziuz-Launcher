@echo off
setlocal
cd /d "%~dp0"
if not exist "cores" mkdir "cores"
for %%N in (fceumm snes9x2010 gambatte mgba pcsx_rearmed desmume mupen64plus_next genesis_plus_gx mednafen_pce_fast fbneo mame2003_plus flycast) do call :nucleo %%N
echo.
echo Terminado. Si no hubo errores, abre VizziuzLauncher.exe
pause
exit /b 0

:nucleo
if exist "cores\%1_libretro.dll" exit /b 0
echo.
echo Descargando %1 desde buildbot.libretro.com ...
"%SystemRoot%\System32\curl.exe" -f -L -o "%TEMP%\vizziuz_%1.zip" https://buildbot.libretro.com/nightly/windows/x86_64/latest/%1_libretro.dll.zip
if errorlevel 1 goto fallo
"%SystemRoot%\System32\tar.exe" -xf "%TEMP%\vizziuz_%1.zip" -C "cores"
if errorlevel 1 goto fallo
del "%TEMP%\vizziuz_%1.zip"
exit /b 0
:fallo
echo No se pudo descargar %1. Revisa tu internet y vuelve a ejecutar este archivo.
exit /b 0
