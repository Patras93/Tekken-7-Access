@echo off
setlocal EnableExtensions
cd /d "%~dp0"

where cl.exe >nul 2>nul
if not errorlevel 1 goto build
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo FAIL: Visual Studio C++ build tools not found.
    echo Install Desktop development with C++ / MSVC x64 tools.
    exit /b 1
)
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%I"
if not defined VSINSTALL (
    echo FAIL: MSVC x64 tools not found.
    exit /b 1
)
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1

:build
if not exist "bin" mkdir "bin" >nul 2>nul
del /q "TekkenAccessibility.dll" >nul 2>nul
del /q "bin\TekkenAccessibility.dll" "bin\TekkenAccessibility.lib" "bin\TekkenAccessibility.exp" >nul 2>nul

echo Building DLL only. No test EXE files will be created.
cl /nologo /std:c++17 /O2 /EHsc /utf-8 /LD TekkenAccessibility.cpp /Fe:"%CD%\bin\TekkenAccessibility.dll" /link /IMPLIB:"%CD%\bin\TekkenAccessibility.lib" > BUILD_LOG.txt 2>&1
if errorlevel 1 (
    echo FAIL: DLL compilation failed.
    type BUILD_LOG.txt
    exit /b 1
)
if not exist "bin\TekkenAccessibility.dll" (
    echo FAIL: DLL file was not created.
    exit /b 1
)
copy /y "bin\TekkenAccessibility.dll" "TekkenAccessibility.dll" >nul
if errorlevel 1 exit /b 1
del /q "bin\TekkenAccessibility.lib" "bin\TekkenAccessibility.exp" >nul 2>nul

echo PASS: DLL compiled
echo DLL: %CD%\TekkenAccessibility.dll
echo DLL: %CD%\bin\TekkenAccessibility.dll
exit /b 0
