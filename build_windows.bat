@echo off
setlocal
echo Building CHIPPY Native Windows C++ Tracker...

where g++ >nul 2>nul
if %ERRORLEVEL%==0 (
    echo Using MinGW-w64 g++...
    g++ -std=c++17 -O2 -mwindows ^
        src/core/ChipEngine.cpp ^
        src/io/MidiParser.cpp ^
        src/io/Sf2Loader.cpp ^
        src/io/GameMusicImporter.cpp ^
        src/io/WavWriter.cpp ^
        src/ui/PixelCanvas.cpp ^
        src/ui/TrackerUI.cpp ^
        src/platform/main_win32.cpp ^
        -lwinmm -lcomdlg32 -lgdi32 -luser32 ^
        -o Chippy.exe
    if %ERRORLEVEL%==0 (
        echo Build succeeded: Chippy.exe
    ) else (
        echo Build FAILED.
    )
    exit /b %ERRORLEVEL%
)

where cl >nul 2>nul
if %ERRORLEVEL%==0 (
    echo Using MSVC cl.exe...
    cl /std:c++17 /O2 /EHsc /Fe:Chippy.exe ^
        src/core/ChipEngine.cpp ^
        src/io/MidiParser.cpp ^
        src/io/Sf2Loader.cpp ^
        src/io/GameMusicImporter.cpp ^
        src/io/WavWriter.cpp ^
        src/ui/PixelCanvas.cpp ^
        src/ui/TrackerUI.cpp ^
        src/platform/main_win32.cpp ^
        /link /SUBSYSTEM:WINDOWS winmm.lib comdlg32.lib gdi32.lib user32.lib
    if %ERRORLEVEL%==0 (
        echo Build succeeded: Chippy.exe
    ) else (
        echo Build FAILED.
    )
    exit /b %ERRORLEVEL%
)

echo Neither g++ (MinGW-w64) nor cl.exe (MSVC) was found in PATH.
echo Use CMake: cmake -B build && cmake --build build --config Release
exit /b 1
