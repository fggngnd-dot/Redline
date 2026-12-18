@echo off
rem Runs the x64 Release build of the game with any extra flags, e.g.  run.bat --time 3 --wet
set "BIN=%~dp0..\..\out\build\x64-release\bin"
if not exist "%BIN%\RedlineSandbox.exe" (
  echo RedlineSandbox.exe not found in %BIN%
  echo Build it first: Visual Studio, configuration "x64 Release", Build ^> Build All.
  pause
  exit /b 1
)
pushd "%BIN%"
RedlineSandbox.exe %*
set "CODE=%ERRORLEVEL%"
popd
if not "%CODE%"=="0" pause
exit /b %CODE%
