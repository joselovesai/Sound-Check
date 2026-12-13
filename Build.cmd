@echo off
setlocal
cd /d "%~dp0"
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" goto missing
for /f "delims=" %%v in ('"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "vsroot=%%v"
if not defined vsroot goto missing
call "%vsroot%\VC\Auxiliary\Build\vcvars64.bat" || goto failed
where cmake >nul 2>nul || goto missing
cmake -S . -B build\native -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release || goto failed
cmake --build build\native || goto failed
ctest --test-dir build\native --output-on-failure || goto failed
if /i "%~1"=="--check" exit /b 0
start "" "build\native\SoundCheck.exe"
exit /b 0
:missing
echo Install Desktop development with C++ including the Windows SDK and CMake tools in Visual Studio Installer.
:failed
if /i not "%~1"=="--check" pause
exit /b 1
