@echo off
rem Side jobs: unlocks them as if the opening mission were done, then Esc > JOBS.
call "%~dp0run.bat" --skip-menu --story-set done.out 1
