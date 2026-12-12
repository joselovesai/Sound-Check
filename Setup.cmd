@echo off
setlocal
set "installer=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
if not exist "%installer%\vswhere.exe" goto missing
for /f "delims=" %%v in ('"%installer%\vswhere.exe" -latest -property installationPath') do set "vsroot=%%v"
if not defined vsroot goto missing
echo Adding the Visual Studio Desktop development with C++ workload and recommended tools.
echo After installation finishes, run Build.cmd.
cd /d "%TEMP%"
"%installer%\setup.exe" modify --installPath "%vsroot%" --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended --passive --norestart
if errorlevel 1 pause
exit /b
:missing
echo Install Visual Studio with Desktop development with C++, Windows SDK and CMake tools.
pause
