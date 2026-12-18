@echo off
rem Soft-body crash test: cars hit a concrete barrier by the start
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --crash-demo 70 --camera 1012 3.5 -530 -61 -12
