@echo off
setlocal
cd /d "%~dp0"

tasklist /FI "IMAGENAME eq PvZBetaDiyReader.exe" 2>NUL | find /I "PvZBetaDiyReader.exe" >NUL
if not errorlevel 1 (
    echo Closing the running PvZBetaDiyReader.exe...
    taskkill /F /IM PvZBetaDiyReader.exe >NUL 2>&1
)

if not exist "build" mkdir "build"

windres --codepage=65001 "resources\resource.rc" -I "include" -O coff -o "build\resource.o"
if errorlevel 1 (
    echo Resource build failed.
    pause
    exit /b 1
)
g++ -std=c++17 -O2 -static -static-libgcc -static-libstdc++ ^
    -I "include" ^
    "src\main.cpp" "src\diy_parser.cpp" "src\app_config.cpp" "src\file_io.cpp" "src\binary_utils.cpp" "src\coordinate_utils.cpp" "src\text_utils.cpp" ^
    "src\parser_names.cpp" "src\level_text.cpp" "src\level_records.cpp" ^
    "src\feature_rules.cpp" "src\default_diy_data.cpp" "src\default_zombie_properties.cpp" "src\advanced_zombie_defaults.cpp" "src\advanced_placement_reader.cpp" "src\advanced_placement.cpp" ^
    "build\resource.o" ^
    -o "PvZBetaDiyReader.exe" ^
    -lcomdlg32 -lshell32 -lcrypt32 -lgdi32
if errorlevel 1 (
    echo Build failed.
    pause
    exit /b 1
)
del /q "build\resource.o"
echo Build succeeded: PvZBetaDiyReader.exe
pause
