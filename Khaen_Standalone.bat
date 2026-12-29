@echo off
:: Khaen_Standalone.bat — Launch the Standalone (.exe) version of Khaen
:: Double-click to open

echo.
echo  Khaen Physical Model Synthesizer - Standalone
echo  =============================================
echo.

:: One build folder per CMake preset; use the first one that has been built
for %%P in (vs2026 vs2022 ninja-msvc) do (
    if exist "%~dp0build\%%P\Khaen_artefacts\Release\Standalone\Khaen.exe" (
        echo Launching Khaen Standalone from build\%%P ...
        start "" "%~dp0build\%%P\Khaen_artefacts\Release\Standalone\Khaen.exe"
        exit /b 0
    )
)

echo [ERROR] Standalone executable not found.
echo Please compile the project first by running build.bat or .\build.ps1
pause
