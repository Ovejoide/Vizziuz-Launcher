@echo off
setlocal
cd /d "%~dp0"
rem Compila el launcher y deja el .zip en "dist" y el instalador .exe en "VizziuzInstalador".
rem El numero de version se cambia solo en version.txt
rem "empaquetar.bat auto" no abre carpetas ni espera una tecla al terminar.
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
rem Los temporales van fuera de OneDrive para que no los bloquee
set "OBRA=%LOCALAPPDATA%\VizziuzBuild"
set "AUTO=%~1"
set "VERSION="
set /p VERSION=<version.txt
if not defined VERSION echo Falta el numero en version.txt& goto error

set "SETUP=VizziuzLauncher-%VERSION%-Setup.exe"
if defined AUTO goto abierto
if not exist "VizziuzInstalador\%SETUP%" goto abierto
echo Ya hay un instalador de la version %VERSION%.
echo Si esta es una version nueva, elige N y cambia antes el numero en version.txt
"%SystemRoot%\System32\choice.exe" /C SN /M "Reemplazarlo"
if errorlevel 2 exit /b 1

:abierto
rem No se puede reemplazar un exe abierto
"%SystemRoot%\System32\tasklist.exe" /FI "IMAGENAME eq VizziuzLauncher.exe" 2>nul | "%SystemRoot%\System32\find.exe" /I "VizziuzLauncher.exe" >nul
if errorlevel 1 goto compilar
echo Cierra Vizziuz Launcher para poder empaquetarlo.
if defined AUTO goto error
pause
goto abierto

:compilar
echo.
echo [1/3] Compilando Vizziuz Launcher %VERSION% ...
cmake -S . -B "%OBRA%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto error
cmake --build "%OBRA%"
if errorlevel 1 goto error

echo.
echo [2/3] Creando el .zip ...
cmake "-DRAIZ=%CD%" "-DOBRA=%OBRA%" -P publicar\empaquetar.cmake
if errorlevel 1 goto error

echo.
echo [3/3] Creando el instalador ...
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" goto sininno
"%ISCC%" /Qp "/DSalida=%OBRA%\instalador" publicar\instalador.iss
if errorlevel 1 goto error
if not exist "VizziuzInstalador" mkdir "VizziuzInstalador"
copy /y "%OBRA%\instalador\%SETUP%" "VizziuzInstalador\%SETUP%" >nul
if errorlevel 1 goto error

echo.
echo Listo:
echo   VizziuzInstalador\%SETUP%
echo   dist\VizziuzLauncher-%VERSION%.zip
if defined AUTO exit /b 0
start "" explorer "%CD%\VizziuzInstalador"
pause
exit /b 0

:sininno
echo.
echo El .zip esta listo en "dist", pero falta Inno Setup 6 para sacar el instalador.
echo Instalalo desde https://jrsoftware.org/isdl.php y vuelve a ejecutar empaquetar.bat
if defined AUTO exit /b 1
pause
exit /b 1

:error
echo.
echo Hubo un error. Manda una captura de esta ventana.
if defined AUTO exit /b 1
pause
exit /b 1
