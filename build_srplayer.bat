@echo off
setlocal EnableExtensions
pushd "%~dp0" >nul
set "ROOT=%CD%"
set "BUILD_DIR=build-cmake"
set "DEPS_DIR=%ROOT%\local\deps"
set "BUILD_ALL=0"
set "BUILD_TESTS=0"
set "FETCH_DEPS=0"

:parse_args
if "%~1"=="" goto args_done
if /i "%~1"=="--all" goto arg_all
if /i "%~1"=="--tests" goto arg_tests
if /i "%~1"=="--fetch-deps" goto arg_fetch
if /i "%~1"=="--help" goto usage
if /i "%~1"=="-h" goto usage
echo Unknown option: %~1
echo.
goto usage
:arg_all
set "BUILD_ALL=1"
shift
goto parse_args
:arg_tests
set "BUILD_TESTS=1"
shift
goto parse_args
:arg_fetch
set "FETCH_DEPS=1"
shift
goto parse_args

:usage
echo Usage: build_srplayer.bat [options]
echo   --all          build all CMake targets (including tests)
echo   --tests        also build all 16 C++ test executables
echo   --fetch-deps   run tools\fetch_deps.ps1 if local\deps is missing
echo   --help         show this help
echo.
echo Default builds Release targets:
echo   srplayer srimport srvalidate srreplay srchart srdfm srkgo
echo Output directory: %ROOT%\%BUILD_DIR%\Release
popd >nul
exit /b 0

:args_done
set "CMAKE="
where cmake >nul 2>nul
if not errorlevel 1 set "CMAKE=cmake"
if not defined CMAKE if exist "%ProgramFiles%\CMake\bin\cmake.exe" set "CMAKE=%ProgramFiles%\CMake\bin\cmake.exe"
if not defined CMAKE if exist "%ProgramFiles(x86)%\CMake\bin\cmake.exe" set "CMAKE=%ProgramFiles(x86)%\CMake\bin\cmake.exe"
if not defined CMAKE (
  echo [ERROR] CMake was not found in PATH or Program Files.
  echo Install CMake and add it to PATH, then run this script again.
  goto fail
)
echo CMake: %CMAKE%

call :check_deps
if "%DEPS_OK%"=="0" (
  if "%FETCH_DEPS%"=="1" (
    echo local\deps is incomplete; fetching dependencies...
    powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\tools\fetch_deps.ps1"
    if errorlevel 1 goto fail
    call :check_deps
  )
)
if "%DEPS_OK%"=="0" (
  echo [ERROR] local\deps is missing required SDL2 / SDL2_image / ImGui / miniaudio files.
  echo Run this first:
  echo   powershell -ExecutionPolicy Bypass -File tools\fetch_deps.ps1
  echo Or run: build_srplayer.bat --fetch-deps
  goto fail
)

echo.
echo [1/3] Configuring CMake in %BUILD_DIR% ^(Release^)...
if exist "%BUILD_DIR%\CMakeCache.txt" goto configure_existing
"%CMAKE%" -S . -B "%BUILD_DIR%" -DCMAKE_BUILD_TYPE=Release -DSR_DEPS_DIR="%DEPS_DIR%"
if errorlevel 1 goto fail
goto build_start
:configure_existing
"%CMAKE%" -S . -B "%BUILD_DIR%" -DSR_DEPS_DIR="%DEPS_DIR%"
if errorlevel 1 goto fail

:build_start
set "JOBS=%NUMBER_OF_PROCESSORS%"
if not defined JOBS set "JOBS=4"
set "TARGETS=srplayer srimport srvalidate srreplay srchart srdfm srkgo"
if "%BUILD_TESTS%"=="1" set "TARGETS=%TARGETS% sraudio_test srchartparse_test srconfig_test srdfm_test sreffect_test srfreeplay_test srhalo_test srheadless_test srheartbeat_test srjudge_test srkgo_test srmask_test srsongs_test srtimestretch_test srui_test srwater_test"
echo.
if "%BUILD_ALL%"=="1" (
  echo [2/3] Building all CMake targets ^(Release, %JOBS% jobs^)...
  "%CMAKE%" --build "%BUILD_DIR%" --config Release --parallel %JOBS%
) else (
  echo [2/3] Building Release targets ^(Release, %JOBS% jobs^)...
  echo       %TARGETS%
  "%CMAKE%" --build "%BUILD_DIR%" --config Release --parallel %JOBS% --target %TARGETS%
)
if errorlevel 1 goto fail

echo.
echo [3/3] Checking output executables...
set "MISSING=0"
for %%T in (srplayer.exe srimport.exe srvalidate.exe srreplay.exe srchart.exe srdfm.exe srkgo.exe) do (
  if not exist "%BUILD_DIR%\Release\%%T" (
    echo [ERROR] Missing expected output: %BUILD_DIR%\Release\%%T
    set "MISSING=1"
  )
)
if "%MISSING%"=="1" goto fail
for %%T in (srplayer.exe srimport.exe srvalidate.exe srreplay.exe srchart.exe srdfm.exe srkgo.exe) do (
  echo   %ROOT%\%BUILD_DIR%\Release\%%T
)
echo.
echo Build succeeded.
popd >nul
exit /b 0

:check_deps
set "DEPS_OK=1"
if not exist "%DEPS_DIR%\SDL2\include\SDL.h" set "DEPS_OK=0"
if not exist "%DEPS_DIR%\SDL2\lib\x64\SDL2.lib" set "DEPS_OK=0"
if not exist "%DEPS_DIR%\SDL2_image\include\SDL_image.h" set "DEPS_OK=0"
if not exist "%DEPS_DIR%\SDL2_image\lib\x64\SDL2_image.lib" set "DEPS_OK=0"
if not exist "%DEPS_DIR%\imgui\imgui.cpp" set "DEPS_OK=0"
if not exist "%DEPS_DIR%\miniaudio\miniaudio.h" set "DEPS_OK=0"
if not exist "%DEPS_DIR%\miniaudio\stb_vorbis.c" set "DEPS_OK=0"
exit /b 0

:fail
set "RC=%ERRORLEVEL%"
if "%RC%"=="0" set "RC=1"
echo.
echo Build failed ^(exit %RC%^).
popd >nul
pause
exit /b %RC%
