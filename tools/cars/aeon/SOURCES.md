# Time car: what it is based on

The car (`assets/cars/aeon/`) is drawn by the scripts in this folder with Blender. There are no downloaded models, textures or fonts beyond Blender's own, and nothing from an AI image or 3D generator. The badge, name (AEON) and plate are made up; no real maker's marks are used. Reference photos were only looked at and measured, and none are stored here.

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
