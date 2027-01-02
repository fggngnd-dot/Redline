@echo off
rem Performance benchmark: 40 s fly-through of Shy Town, then a report saved
rem next to the game as benchmark.txt (average and 1%% low FPS, draw calls,
rem where the CPU time goes). Paste the report into the chat.
rem Double-click to run (build x64 Release in Visual Studio first).
call "%~dp0run.bat" --skip-menu --novsync --bench benchmark.txt --bench-label "fly-through" --bench-flythrough
if "%REDLINE_BUILD%"=="" set "REDLINE_BUILD=x64-release"
set "BIN=%~dp0..\..\out\build\%REDLINE_BUILD%\bin"
if exist "%BIN%\benchmark.txt" (
  type "%BIN%\benchmark.txt"
  echo.
  echo Saved as %BIN%\benchmark.txt
)
rem The memory budget (tools\perf\memory_budget.json): fails past 6 GB on the card, counting what Windows
rem moved out to system RAM. Needs Python; skipped without it.
where python >nul 2>&1 && python "%~dp0..\perf\check_perf.py" "%BIN%\benchmark.txt.json"

pause
