@echo off
rem Configures and builds everything into build\bin; unit tests run as part of the build.
rem Needs Visual Studio 2022 or its Build Tools with "Desktop development with C++".
setlocal
set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist %VSWHERE% for /f "usebackq delims=" %%i in (`call %VSWHERE% -products * -version "[17,18)" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VS=%%i
if not defined VS echo Visual Studio 2022 with C++ was not found& exit /b 1
set CMAKE="%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist %CMAKE% set CMAKE=cmake
cd /d "%~dp0"
%CMAKE% -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE="%CD:\=/%/build/bin" || exit /b 1
%CMAKE% --build build --config Release --parallel || exit /b 1
echo Done: %CD%\build\bin
