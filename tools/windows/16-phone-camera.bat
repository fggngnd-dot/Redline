@echo off
rem Teo's phone camera: the phone comes out a second in with the selfie camera open.
rem Click or Enter takes a photo, F flips to the back camera, arrows pick filters and poses,
rem Backspace closes. Photos land in %APPDATA%\Redline\Photos; Pix on the phone shows them.
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --phone 60 --phone-app selfie --phone-pose 1
