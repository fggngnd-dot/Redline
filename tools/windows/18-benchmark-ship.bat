@echo off
rem The same 40 s fly-through benchmark as 9-benchmark.bat, on the x64 Ship build (link-time +
rem profile-guided optimisation: tools\pgo\train.ps1). Run both and compare the two reports.
set "REDLINE_BUILD=x64-ship"
call "%~dp09-benchmark.bat"
