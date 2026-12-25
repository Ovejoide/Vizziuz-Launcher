cmake_minimum_required(VERSION 3.16)
# El numero de version se cambia solo en version.txt
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" VZ_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt")
project(VizziuzLauncher VERSION ${VZ_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL2 REQUIRED)

add_executable(VizziuzLauncher WIN32 src/main.cpp src/dibujo.cpp src/biblioteca.cpp src/internet.cpp src/medios.cpp src/reproductor.cpp src/emulador.cpp src/video_gl.cpp src/logros.cpp src/saltar.cpp)
target_include_directories(VizziuzLauncher PRIVATE "${CMAKE_SOURCE_DIR}/terceros")
target_compile_definitions(VizziuzLauncher PRIVATE VZ_VERSION="${VZ_VERSION}")
set_target_properties(VizziuzLauncher PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/app")

if(TARGET SDL2::SDL2main)
    target_link_libraries(VizziuzLauncher PRIVATE SDL2::SDL2main)
endif()

# Libreria oficial de RetroAchievements (MIT)
file(GLOB RCHEEVOS "${CMAKE_SOURCE_DIR}/terceros/rcheevos/src/*/*.c")
add_library(rcheevos STATIC ${RCHEEVOS})
target_include_directories(rcheevos PUBLIC "${CMAKE_SOURCE_DIR}/terceros/rcheevos/include"
                           "${CMAKE_SOURCE_DIR}/terceros/rcheevos/src/libretro" "${CMAKE_SOURCE_DIR}/terceros")
target_compile_definitions(rcheevos PUBLIC RC_CLIENT_SUPPORTS_HASH RC_HASH_NO_ZIP RC_HASH_NO_ENCRYPTED)
target_link_libraries(VizziuzLauncher PRIVATE rcheevos)

# Icono del programa. Se copia a la carpeta de compilacion y se compila aparte,
# porque windres puede fallar con rutas que tienen espacios ("game launcher").
if(WIN32)
    enable_language(RC)
    configure_file("${CMAKE_SOURCE_DIR}/logo/Vizziuz_Launcher_Logo.ico" "${CMAKE_BINARY_DIR}/icono.ico" COPYONLY)
    file(WRITE "${CMAKE_BINARY_DIR}/icono.rc" "1 ICON \"icono.ico\"\n")
    add_library(icono OBJECT "${CMAKE_BINARY_DIR}/icono.rc")
    target_link_libraries(VizziuzLauncher PRIVATE icono)
endif()

# Titulos de los juegos de arcade, junto al programa
file(COPY "${CMAKE_SOURCE_DIR}/terceros/arcade_nombres.txt" DESTINATION "${CMAKE_SOURCE_DIR}/app")

# En Windows se enlaza todo dentro del exe (portable, sin DLL sueltas)
if(WIN32 AND TARGET SDL2::SDL2-static)
    target_link_libraries(VizziuzLauncher PRIVATE SDL2::SDL2-static winhttp ws2_32 ole32 shell32 shlwapi gdi32 uuid mfuuid)
    target_link_options(VizziuzLauncher PRIVATE -static -s)   # -s: sin simbolos, exe mas pequeno
else()
    target_link_libraries(VizziuzLauncher PRIVATE SDL2::SDL2)
endif()
