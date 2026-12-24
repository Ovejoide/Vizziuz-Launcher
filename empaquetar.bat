@echo off
setlocal
cd /d "%~dp0"
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
set "OBRA=%LOCALAPPDATA%\VizziuzBuild"
rem Cierra el launcher antes: no se puede reemplazar un exe abierto
cmake -S . -B "%OBRA%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto error
cmake --build "%OBRA%"
if errorlevel 1 goto error
cmake "-DRAIZ=%CD%" "-DOBRA=%OBRA%" -P publicar\empaquetar.cmake
if errorlevel 1 goto error
start "" explorer "%CD%\dist"
pause
exit /b 0
:error
echo.
echo Hubo un error. Manda una captura de esta ventana.
pause
exit /b 1
