@echo off
rem Same game on the OpenGL renderer, to compare if Direct3D 12 looks wrong
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --opengl
