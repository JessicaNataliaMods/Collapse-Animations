@echo off
setlocal EnableExtensions
cd /d "%~dp0"

if "%PLUGIN_SDK_DIR%"=="" set "PLUGIN_SDK_DIR=C:\Modding\plugin_sdk"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do (
    set "MSBUILD=%%i"
)

if not defined MSBUILD (
    echo [ERROR] MSBuild.exe not found!
    exit /b 1
)

echo [INFO] Building CollapseAnimations.asi...
"%MSBUILD%" CollapseAnimations.vcxproj /p:Configuration=Release /p:Platform=Win32 /m /v:minimal /nologo
if errorlevel 1 exit /b 1

echo [OK] Build complete: bin\CollapseAnimations.asi
