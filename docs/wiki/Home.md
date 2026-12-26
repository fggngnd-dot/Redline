# Redline

![Shy Town at night from over the lake](../screenshots/latest/hero.jpg)

**Redline** is two things in one repository:

- **The Redline engine**: an in-house game engine written from scratch in C++20. A Direct3D 12
  renderer (with an OpenGL fallback), Jolt physics, a world that streams in around you, real recorded
  sound, skeletal animation and ragdolls. It is a reusable library with no game code in it.
- **Redline, the game**: an original open-world crime game built on that engine. You play **Teo
  Marisol** on the island state of **Kaskaw**, in and around **Shy Town**, a big lakeside city of our
  own, inspired by Chicago but never a copy of it.

The goal is a triple-A open world that looks somewhere between GTA V and GTA VI, at true-to-life
scale, with deep simulation (police who only know what witnesses tell them, buildings that come down,
weather and seasons, a living city) running smoothly on an RTX 5060 with 8 GB.

Everything here is built one milestone at a time, and every milestone is something you can run and
look at. The [README](https://github.com/fggngnd-dot/redline#readme) shows how the game looks today,
redrawn every day from `main`.

## Start here

| I want to... | Go to |
| --- | --- |
| Build it and play it on Windows | [[Getting Started|Getting-Started]], then [[Controls]] |
| Jump straight to a feature (a crash, a storm, a chase) | [[Getting Started|Getting-Started]] (the `tools/windows` shortcuts) and [[Command-Line Flags|Command-Line-Flags]] |
| Understand how the engine works | [[Engine Overview|Engine-Overview]] |
| Find the code for a feature | [[Game Systems|Game-Systems]] and the [[Source Map|Source-Map]] |
| Know what's being built right now | [[Work in Progress|Work-in-Progress]] and [[Recent Changes|Recent-Changes]] |
| Add something | [[Contributing]], [[Assets and Sourcing|Assets-and-Sourcing]], [[Testing and CI|Testing-and-CI]] |

## The game in a few lines

![Kaskaw from above on the full map](../screenshots/latest/map-island.jpg)

- **The world**: Kaskaw is a whole state on its own island, 20 km across, split into counties with
  their own towns: Shy Town and its Loop on Lake Kaskaw, the Kessick River, the El, suburbs and
  farmland, the Ironback Mountains in the west, a coast of bluffs, sea cliffs and keys, and a
  nuclear plant at Kaskaw Point. See [[The World|The-World]].
- **A city that runs without you**: traffic that obeys the lights, pedestrians with routines and
  memories, police, ambulances and fire engines that drive from real stations, garbage trucks, street
  sweepers, tow trucks, power grids that fail. See
  [[People and the Living City|People-and-the-Living-City]].
- **Crime with consequences**: the police only know what callers saw, a description fades, dogs follow
  your scent, detectives work cases after the fact. See
  [[Police, Crime and Combat|Police-Crime-and-Combat]].
- **Physics everywhere**: soft-body car crashes, buildings and bridges that fall, real boat hulls on a
  real sea, active ragdolls, dice that are actually thrown. See [[Vehicles]], [[Destruction]],
  [[Water and Wildlife|Water-and-Wildlife]].
- **Seasons and weather**: thunderstorms and supercells with hail, snow that piles up and gets plowed, lake ice,
  spring mud, summer heat, holidays. See [[Weather and Seasons|Weather-and-Seasons]].
- **Teo's life**: his phone, his body (food, sleep, habits, injuries), his looks, his equipment, his
  saves. See [[Teo's Life|Teos-Life]].
- **Things to do**: a branching story, side jobs, gig apps, bounty hunting, street dice, pool, darts,
  karts, golf, chess hustlers. See [[Story, Jobs and Activities|Story-Jobs-and-Activities]].

## New since 23 December

All merged into `main`:

- **Vehicles**: the new line of cars, 40 more cars (20 true-to-life and a 20-car luxury pack), vvslov's
  corrected true-to-life models and Falke 6R, the city and service trucks, 19 motorbikes, a trike, quads
  and a side-by-side, and a dev **vehicle showroom**
  where every vehicle stands in one hall. Every one is in the [[Vehicle Catalogue|Vehicle-Catalogue]],
  which the game's own vehicle list now keeps current. See also [[Vehicles]] and [[Vehicle Families|Vehicle-Families]].
- **Teo's new body**: Teo plays in his sculpted body by default. See
  [[Animation and Characters|Animation-and-Characters]].
- **Saving**: save slots, autosave and quicksave, stats and the 100% checklist, save pictures. See
  [[Saving and Progress|Saving-and-Progress]].
- **Pause map**: a PROGRESS page with the 100% checklist and Teo's stats, and night windows. See
  [[The World|The-World]] and [[Saving and Progress|Saving-and-Progress]].
- **Clouds you can fly through**: thunderheads, a low cloud deck, rounded undersides and natural sizes,
  the world going dull inside a cloud. See [[Weather and Seasons|Weather-and-Seasons]].
- **Sentinel Tower**: the walk up to floor 40 and fixes from the Christmas Eve playtest. See
  [[Sentinel Tower|Sentinel-Tower]].
- **Seats that fit**: every seat's height is measured off its model, so people sit with real legs, at
  home and at the bar. See [[The World|The-World]].

**Coming next** (still in pull requests, not in the game yet): the first aircraft, sharper close
shadows, clear nights, more cloud work and Teo at the wheel. The full list is on
[[Work in Progress|Work-in-Progress]].

## House rules (short version)

- **Original, not a copy.** Inspired by GTA; our own city, names, characters and story.
- **Plain names**, with puns and parodies only for food, snacks, pharmacies, ads, cities, towns and
  places (and the radio stations). See [[Contributing]].
- **Ethically sourced assets.** Everything is made by hand (Blender, code, procedural tools) or comes
  from properly licensed real sources (CC0 or commercial-OK). No AI-generated art, sound or voices
  except as a named last resort. See [[Assets and Sourcing|Assets-and-Sourcing]].
- **Runs from a fresh clone** in Visual Studio on Windows, every time. CI checks it on every pull
  request. See [[Testing and CI|Testing-and-CI]].
