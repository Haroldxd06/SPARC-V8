cmake_minimum_required(VERSION 3.16)

# Proyecto educativo para simular un subconjunto de instrucciones SPARC V8.
# El nucleo se compila como una libreria para compartirlo entre la CLI y la GUI.
project(SPARCV8Simulator VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(sparc_core
    src/Parser.cpp
    src/Simulator.cpp
)

target_include_directories(sparc_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_executable(sparc_cli
    src/main_cli.cpp
)

target_link_libraries(sparc_cli
    PRIVATE
        sparc_core
)

if(MINGW)
    target_link_options(sparc_cli
        PRIVATE
            -static-libgcc
            -static-libstdc++
    )
endif()

# La interfaz grafica usa Win32 puro para no depender de Qt, wxWidgets u otras
# librerias externas. Solo se crea cuando el proyecto se compila en Windows.
if(WIN32)
    add_executable(sparc_gui WIN32
        src/main_gui_win32.cpp
    )

    target_link_libraries(sparc_gui
        PRIVATE
            sparc_core
    )

    target_compile_definitions(sparc_gui
        PRIVATE
            WIN32_LEAN_AND_MEAN
            NOMINMAX
    )

    if(MINGW)
        target_link_options(sparc_gui
            PRIVATE
                -static-libgcc
                -static-libstdc++
        )
    endif()
endif()
