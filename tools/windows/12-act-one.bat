@echo off
rem Act 1 after the opening mission (as if Teo left the money and ran): starts "Calle 26" at Pop's taco truck.
call "%~dp0run.bat" --skip-menu --story-set done.out 1 --story-set choice.out.teller 3 --mission calle26
