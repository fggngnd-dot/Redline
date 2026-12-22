# Time car: what it is based on

The car (`assets/cars/aeon/`) is drawn by the scripts in this folder with Blender. There are no downloaded models, textures or fonts beyond Blender's own, and nothing from an AI image or 3D generator. The badge, name (AEON) and plate are made up; no real maker's marks are used. Reference photos were only looked at and measured, and none are stored here.

The model now in the game was rebuilt to the same drawings and measurements at 850,000 triangles (`tools/cars/reworked/import_hourglass.py` brings it in), with a hood that opens. The scripts here are the first version's; running them overwrites the new one.

## Shape
- GM Advanced Design UK's Corvette concept, 2025: proportions, wheel sizes, split screen on a central spine, gullwing doors, side tunnels, dorsal fins. https://news.gm.com/home.detail.html/Pages/news/us/en/2025/apr/0407-uk-gm-advanced-design-studio.html
- More views: https://www.supercars.net/blog/breaking-new-gm-corvette-concept/ , https://www.topgear.com/car-news/usa/official-incredible-new-corvette-concept-previews-next-gen-us-supercar , https://www.cardesignnews.com/cars/gms-uk-studio-reveals-first-major-project-an-electric-corvette-concept/475569
- Porsche 919 Street concept: full-width rear light and lit upright tail edges. https://www.motor1.com/news/453871/porsche-919-street-reveal/
- Hover-mode DeLorean models: only how the wheels fold flat.

## Trash reactor
A downdraft wood-gas generator, the kind that ran cars in the 1940s: hopper, ring of air nozzles, narrow throat, then gas cooling. https://www.fao.org/4/T0512E/T0512e0c.htm , https://en.wikipedia.org/wiki/Wood_gas_generator

## Nuclear core
- NASA's KRUSTY space reactor: heat pipes, reflector, Stirling engines. https://ntrs.nasa.gov/api/citations/20180005435/downloads/20180005435.pdf
- Heat-pipe microreactor with turning control drums. https://virtualtestbed.inl.gov/microreactors/gHPMR/gHPMR_reactor_description.html

## Rebuild
`pip install bpy numpy scipy`, then `python build_time_car.py --out DIR`. Copy the `time-car.carpack` and `time-car.json` it makes over `aeon.carpack` and `aeon.json` in `assets/cars/aeon/`. Check with `python check_pack.py DIR` and `python packview.py DIR sweep`.
In the `.blend` it writes, frames 1 to 97 play the hover change-over and frames 110 to 150 open the doors and lid.

## Time panel (version 2)
- Three photos of the film car's dash, sent by the game's owner: the three stepped date boxes with red tape labels, the keypad with its lamps, the T-shaped handle and the meter panel by the passenger. Only looked at and measured; everything is redrawn.
- How a date is typed and what the rows mean: https://backtothefuture.fandom.com/wiki/Time_circuits and https://github.com/realA10001986/Time-Circuits-Display
- Digit size (14.2 mm displays): https://learn.adafruit.com/delorean-time-circuit
- Why there are clear and AM/PM keys, which the film prop lacks: https://scifiinterfaces.com/tag/keypad/
The dates in the pictures are samples. The game draws its own.
