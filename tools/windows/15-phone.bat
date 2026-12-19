@echo off
rem Teo's phone: Ma calls a few seconds in (Up arrow answers). Up arrow takes it out,
rem arrows and Enter use it, Backspace goes back and puts it away.
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --phone-ring 300
