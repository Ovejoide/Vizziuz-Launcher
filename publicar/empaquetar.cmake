# Arma dist/VizziuzLauncher-<version>.zip. Solo copia los archivos de esta lista:
# nunca datos (claves), roms, saves, bios ni nucleos.
file(TO_CMAKE_PATH "${RAIZ}" RAIZ)
file(STRINGS "${RAIZ}/version.txt" VERSION LIMIT_COUNT 1)
file(TO_CMAKE_PATH "${OBRA}" OBRA)
set(TEMPORAL "${OBRA}/paquete")
set(CARPETA "${TEMPORAL}/VizziuzLauncher")
file(REMOVE_RECURSE "${TEMPORAL}")
file(MAKE_DIRECTORY "${CARPETA}/bios" "${CARPETA}/cores" "${CARPETA}/woof" "${CARPETA}/roms/doom" "${CARPETA}/roms/arcade" "${CARPETA}/roms/mame"
     "${CARPETA}/roms/dreamcast" "${RAIZ}/dist")

file(STRINGS "${RAIZ}/publicar/LEEME.txt" TITULOS REGEX "^.*VIZZIUZ LAUNCHER [0-9.]+$" ENCODING UTF-8)
foreach(TITULO IN LISTS TITULOS)
    if(NOT TITULO MATCHES "LAUNCHER ${VERSION}$")
        message(WARNING "publicar/LEEME.txt dice otra version: ${TITULO}. Cambiala por ${VERSION}.")
    endif()
endforeach()

function(copiar origen destino)
    if(NOT EXISTS "${RAIZ}/${origen}")
        message(FATAL_ERROR "Falta ${origen}. Ejecuta compilar.bat primero.")
    endif()
    file(COPY "${RAIZ}/${origen}" DESTINATION "${CARPETA}/${destino}")
endfunction()

copiar(app/VizziuzLauncher.exe .)
copiar(app/gamecontrollerdb.txt .)
copiar(app/arcade_nombres.txt .)
copiar(app/descargar_nucleos.bat .)
copiar(publicar/LEEME.txt .)
copiar(publicar/LICENCIA.txt .)
copiar(publicar/AVISOS_DE_TERCEROS.txt .)
copiar(publicar/bios/PON_AQUI_LA_BIOS.txt bios)
copiar(publicar/woof/PON_AQUI_WOOF.txt woof)

set(ZIP "${RAIZ}/dist/VizziuzLauncher-${VERSION}.zip")
file(REMOVE "${ZIP}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${ZIP}" --format=zip VizziuzLauncher
                WORKING_DIRECTORY "${TEMPORAL}" RESULT_VARIABLE fallo)
if(fallo)
    message(FATAL_ERROR "No se pudo crear el zip.")
endif()
message(STATUS "Paquete listo: ${ZIP}")
