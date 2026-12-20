@echo off
rem Teo's phone and the city talking: a night's news is waiting (a shooting and a
rem manhunt round Teo, a crash, the city's chatter). The phone comes out on the news app.
rem Arrows and Enter open stories; Backspace goes back to the home screen, where Squawk and
rem Flexagram are. Post from Squawk's top row, or from a photo in Pix (Enter, Post to Flexagram).
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --city-news 40 --phone 60 --phone-app news
