@echo off
rem Runs the x64 Release build of the game with any extra flags, e.g.  run.bat --time 3 --wet
rem set REDLINE_BUILD=x64-ship first to run the x64 Ship build (link-time + profile-guided optimisation).
if "%REDLINE_BUILD%"=="" set "REDLINE_BUILD=x64-release"
set "BIN=%~dp0..\..\out\build\%REDLINE_BUILD%\bin"
if not exist "%BIN%\RedlineSandbox.exe" (
  echo RedlineSandbox.exe not found in %BIN%
  echo Build it first: Visual Studio, configuration "x64 Release" (or "x64 Ship"), Build ^> Build All.
  pause
  exit /b 1
)
pushd "%BIN%"
RedlineSandbox.exe %*
set "CODE=%ERRORLEVEL%"
popd
if not "%CODE%"=="0" pause
exit /b %CODE%
