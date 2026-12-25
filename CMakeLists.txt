cmake_minimum_required(VERSION 3.16)
project(Chippy LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CHIPPY_CORE_SOURCES
    src/core/ChipEngine.cpp
    src/core/BuiltinSnesBank.cpp
    src/io/MidiParser.cpp
    src/io/Sf2Loader.cpp
    src/io/GameMusicImporter.cpp
    src/io/WavWriter.cpp
    src/ui/PixelCanvas.cpp
    src/ui/TrackerUI.cpp
)

if(WIN32)
    add_executable(Chippy WIN32
        ${CHIPPY_CORE_SOURCES}
        src/platform/main_win32.cpp
    )
    target_link_libraries(Chippy PRIVATE winmm comdlg32 gdi32 user32)
endif()

add_executable(chippy_cli
    ${CHIPPY_CORE_SOURCES}
    src/cli/main_cli.cpp
)
