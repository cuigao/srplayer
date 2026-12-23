@echo off
setlocal
pushd "%~dp0" >nul
set "PLAYER=build-cmake\Release\srplayer.exe"
set "IMPORTER=build-cmake\Release\srimport.exe"
set "GAME_DIR=archive\Symphonic Rain"
set "UI_DIR=assets\ui\original"
if not exist "%PLAYER%" (
  echo srplayer.exe not found: %PLAYER%
  echo Build first: cmake --build build-cmake --config Release --target srplayer
  popd >nul
  pause
  exit /b 1
)
if exist "%UI_DIR%\ui.json" goto launch
if not exist "%IMPORTER%" goto manual
if not exist "%GAME_DIR%\Game.pak" goto manual
echo Original UI pack is local-only; importing once from %GAME_DIR% ...
"%IMPORTER%" --ui --game "%GAME_DIR%" --out "%UI_DIR%"
if errorlevel 1 (
  echo Failed to import original UI pack.
  popd >nul
  pause
  exit /b 1
)
goto launch
:manual
echo Original UI pack not found: %UI_DIR%\ui.json
echo Import it once from your local game copy:
echo   %IMPORTER% --ui --game "%GAME_DIR%" --out "%UI_DIR%"
popd >nul
pause
exit /b 1
:launch
"%PLAYER%" --songs "data\songs" --ui "%UI_DIR%" --language zh %*
set "RC=%ERRORLEVEL%"
popd >nul
if not "%RC%"=="0" pause
exit /b %RC%
