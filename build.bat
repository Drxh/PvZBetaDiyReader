@echo off
setlocal
cd /d "%~dp0"
windres resource.rc -O coff -o resource.o
if errorlevel 1 (
    echo Resource build failed.
    pause
    exit /b 1
)
g++ -std=c++17 -O2 -static -static-libgcc -static-libstdc++ main.cpp resource.o -o "PvZBetaDiyReader.exe" -lcomdlg32 -lshell32 -lcrypt32 -lgdi32
if errorlevel 1 (
    echo Build failed.
    pause
    exit /b 1
)
del /q resource.o
echo Build succeeded: PvZBetaDiyReader.exe
pause
