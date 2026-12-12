@echo off
setlocal
set "installer=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
if not exist "%installer%\vswhere.exe" goto missing
for /f "delims=" %%v in ('"%installer%\vswhere.exe" -latest -all -products Microsoft.VisualStudio.Product.Community -property installationPath') do set "vsroot=%%v"
if not defined vsroot goto missing
echo Review Desktop development with C++ and its recommended tools in the installer.
echo After installation finishes, run Build.cmd.
cd /d "%TEMP%"
"%installer%\setup.exe" modify --installPath "%vsroot%" --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended
if errorlevel 1 (
    echo Installer exited with code %errorlevel%.
    pause
    exit /b 1
)
exit /b
:missing
echo Install Visual Studio with Desktop development with C++, Windows SDK and CMake tools.
pause
