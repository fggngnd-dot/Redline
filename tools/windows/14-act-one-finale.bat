@echo off
rem Act 1 finale (as if "Loose Ends" were done): "Pop's Truck" starts at Pop's taco truck, then "The Two-Flat" starts from its blip at the Mill Ave rental garages.
call "%~dp0run.bat" --skip-menu --story-set done.out 1 --story-set done.calle26 1 --story-set done.loose_ends 1 --mission pops_truck
