@echo off
rem The gig apps on Teo's phone: DoorDosh, Amazoom Flex and Lyfted all go online
rem at the start, and the first offer pings a few seconds later. Up arrow takes the
rem phone out straight onto the offer; Enter accepts, Down + Enter declines.
rem Drive smoothly: hard braking spills drinks and riders mark you down.
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --gig all
