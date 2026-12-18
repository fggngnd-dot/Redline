@echo off
rem Night: the nearest substation trips and its district goes dark (a repair crew comes)
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --time 3 --substation 0 25 --blackout 0
