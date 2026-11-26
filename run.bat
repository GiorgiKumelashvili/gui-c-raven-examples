@echo off
rem ---------------------------------------------------------------------------
rem  run.bat - builds the app when needed and starts it (Windows 10 and 11).
rem
rem    run.bat                 Debug, Visual C++ (a console shows stderr)
rem    run.bat release         Release, Visual C++ (a window only)
rem    run.bat mingw           Debug, MinGW-w64 GCC + Ninja
rem    run.bat mingw release   Release, MinGW-w64 GCC + Ninja
rem    run.bat --build-only    build, do not start
rem
rem  Environment variables for debugging (see README.md): APP_PAGE, APP_THEME,
rem  APP_SHOT, APP_TEST. Example:  set APP_PAGE=custom.nativemenu ^& run.bat
rem ---------------------------------------------------------------------------
setlocal EnableExtensions
cd /d "%~dp0"

set "CONFIG=Debug"
set "TOOLCHAIN=msvc"
set "START=1"

:parse
if "%~1"=="" goto parsed
if /I "%~1"=="debug"        ( set "CONFIG=Debug" & shift & goto parse )
if /I "%~1"=="release"      ( set "CONFIG=Release" & shift & goto parse )
if /I "%~1"=="msvc"         ( set "TOOLCHAIN=msvc" & shift & goto parse )
if /I "%~1"=="mingw"        ( set "TOOLCHAIN=mingw" & shift & goto parse )
if /I "%~1"=="--build-only" ( set "START=0" & shift & goto parse )
echo [run] unknown option: %~1
exit /b 2
:parsed

where cmake >nul 2>nul || ( echo [run] cmake is not in the PATH: winget install Kitware.CMake & exit /b 1 )

if "%TOOLCHAIN%"=="msvc" (
	set "CONFIGURE=windows-msvc"
	if "%CONFIG%"=="Debug" ( set "BUILD=windows-msvc-debug" ) else ( set "BUILD=windows-msvc-release" )
	set "EXE=build\windows-msvc\%CONFIG%\raven_app.exe"
) else (
	if "%CONFIG%"=="Debug" ( set "CONFIGURE=windows-mingw-debug" ) else ( set "CONFIGURE=windows-mingw-release" )
	if "%CONFIG%"=="Debug" ( set "BUILD=windows-mingw-debug" ) else ( set "BUILD=windows-mingw-release" )
	if "%CONFIG%"=="Debug" ( set "EXE=build\windows-mingw-debug\raven_app.exe" ) else ( set "EXE=build\windows-mingw-release\raven_app.exe" )
)

if not exist "build\%CONFIGURE%\CMakeCache.txt" (
	cmake --preset %CONFIGURE% || exit /b 1
)
cmake --build --preset %BUILD% --parallel || exit /b 1

if "%START%"=="0" exit /b 0
"%EXE%"
exit /b %ERRORLEVEL%
