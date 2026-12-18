@echo off
rem Act 2 "The Climb" (as if Act 1 were done): starts "The Regulars" at Gus Varrano's club in Bridgehill.
call "%~dp0run.bat" --skip-menu --story-set done.out 1 --story-set done.calle26 1 --story-set done.loose_ends 1 --mission the_regulars
