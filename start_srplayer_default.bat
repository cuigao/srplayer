@echo off
setlocal
pushd "%~dp0" >nul
set "PLAYER=build-cmake\Release\srplayer.exe"
if not exist "%PLAYER%" (
  echo srplayer.exe not found: %PLAYER%
  echo Build first: cmake --build build-cmake --config Release --target srplayer
  popd >nul
  pause
  exit /b 1
)
"%PLAYER%" --songs "data\songs" --ui "assets\ui\default" --language zh %*
set "RC=%ERRORLEVEL%"
popd >nul
if not "%RC%"=="0" pause
exit /b %RC%
