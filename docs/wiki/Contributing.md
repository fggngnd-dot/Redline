# Contributing

Redline is built milestone by milestone, many at once, each in its own branch and pull request. Every
milestone is something you can run and look at.

## The flow

1. **Branch** from `main`.
2. **Build the milestone** with its headless check (see [[Testing and CI|Testing-and-CI]]) and,
   where it fits, a command-line flag that stages it for screenshots (see
   [[Command-Line Flags|Command-Line-Flags]]) and a dev-menu entry.
3. **Show it.** If people can see the change (a place, a model, an effect, weather, a menu), add or
   update its shot in `tools/readme/shots/*.txt` in the same pull request: one line,
   `name | caption | RedlineSandbox arguments | options`. The README shots job draws it every day from
   `main`. If it is the best-looking thing in the game, make it the `hero`. Guide:
   [docs/README-SHOTS.md](../README-SHOTS.md).
4. **Update the wiki** in `docs/wiki/` when you change something a page describes (a key, a system, a
   rule). The reference pages (flags, key bindings, checks, source map, open work) update themselves.
5. **Open the pull request.** Say what it adds, what the checks cover, and, in its own section, **what
   is untested on Windows** (real GPU, real speed, sound by ear, gamepads) so it can be tried on the
   real PC later. Name any AI-generated asset used as a last resort.
6. **Merge when CI is green.** Both the Windows and Linux jobs, the README pictures check and the perf
   check. Never skip or loosen a test to get there.

## Standing rules

- **Original, not a copy.** Inspired by GTA; our own island, city, characters, names and story. Shy
  Town is inspired by Chicago but never an exact copy.
- **Naming.** Puns and parodies only for food, snacks, drinks, pharmacies, ads and commercials, cities,
  towns and places, and the radio stations. Everything else (cars, guns, banks, gas stations, gear,
  apps, TV channels, landmarks, people) gets a plain, made-up name. No real brands, no puns on real
  people's names.
- **Ethically sourced assets**, real sounds only, no AI-generated art or voices except as a named last
  resort. See [[Assets and Sourcing|Assets-and-Sourcing]].
- **Only our own renders** in the README, `docs/` and this wiki.
- **True-to-life scale and detail.** Nothing blocky; every little detail matters. Real physics on
  anything that moves in real life (clothes, jewellery, flags, hair).
- **Natural terrain.** No carved cut-outs in the land for towns or roads.
- **A fresh clone must build and run** in Visual Studio on Windows with nothing extra installed.
  Anything a build needs is downloaded or committed; anything made by an external tool (Blender, the
  bake tools) has its output committed.
- **Keep the engine game-free.** `engine/` must not include anything from `game/`.

## Code style

- C++20, the formatting of the surrounding code, `#pragma once`, namespaces `redline` (engine) and
  `sandbox` (game).
- Every header opens with a comment in plain English: what the thing is, how it works and why, and
  the real-world source of its numbers. Those comments are what the [[Source Map|Source-Map]] quotes.
- Rules apart from drawing: simulation classes have no rendering in them so a check can run them.
- Metres, seconds, kilograms, Y up. Comments say the unit when it isn't obvious.
- Flags go through `parseOptions` in `game/src/main.cpp` with a `// --flag ARGS  what it does` comment
  next to the option; that comment becomes the description on [[Command-Line Flags|Command-Line-Flags]].
- New rebindable actions go in `game/src/ui/Controls.cpp`; they appear on [[Controls]] by themselves.

## Where to ask

Plans, research docs and the running list of ideas live with the project outside the repository. When
a change needs a decision that only the project owner can make (accounts, money, licences, repository
settings), ask before doing it.
