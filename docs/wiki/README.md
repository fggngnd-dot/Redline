# The wiki's source

These files are Redline's [GitHub wiki](https://github.com/fggngnd-dot/redline/wiki).
Edit them here, in a pull request, like any other file: when the change reaches
`main`, the **Wiki** workflow (`.github/workflows/wiki.yml`) runs
`tools/wiki/build_wiki.py`, which copies these pages into the wiki, adds the
pages it generates from the code (flags, checks, source map, open and merged
pull requests) and pushes the result. It also runs every six hours so the
work-in-progress page stays current. Edits made on the wiki website are
overwritten by the next run, so make them here.

- One file per page. The file name is the page name with dashes for spaces
  (`Getting-Started.md` is the page "Getting Started"). `Home.md` is the front
  page, `_Sidebar.md` the menu on every page, `_Footer.md` the line under it.
- Link to another page with `[[Page title|Page-Name]]`. The build fails if a
  link points at a page that doesn't exist.
- Link into the repo with a relative path from this folder, such as
  `[the map code](../../game/src/map/)`; the build turns it into a GitHub link.
- Pictures follow the README's rules (`docs/README-SHOTS.md`): only frames the
  game draws, from `docs/screenshots/`, written as an image link to a relative
  path such as `../screenshots/latest/<shot>.jpg`. `tools/readme/check_images.py`
  checks these pages too.
- Describe what is on `main`. Work still in a pull request belongs on the
  generated "Work in progress" page, which lists every open pull request.
- When your change alters something a page describes (a key, a system, a
  rule), update the page in the same pull request.

Build it locally: `python3 tools/wiki/build_wiki.py /tmp/redline-wiki --offline`.

## Catalogues

The wiki is public, so it also shows what the private asset repositories hold,
as pictures and facts only: never a model file, a download link, a pack or file
name, a hash, a token, or the real cars a model was sized from.

- **Vehicles** (Vehicle Catalogue and one Catalogue-* page per group of classes) come from the game's
  own vehicle list: `RedlineVehicleList` (`tests/VehicleList.cpp`) writes every vehicle the showroom
  holds, a small workflow of its own (`.github/workflows/vehicle-list.yml`: one Linux runner, builds only
  that program) runs it on every push to `main` (so does the Linux CI job), uploads it as the `vehicle-list` artifact
  and starts the Wiki workflow, which reads the newest one. So a vehicle is on the wiki as soon as it
  is in the game. Pictures and extra facts (what works, engine) come from the private vehicle
  repository's roster (`CATALOG.md`, each model's `.json`, its thumbnail), read with the workflow's
  `VEHICLES_TOKEN` (the `REDLINE_PACKS_TOKEN` secret); for models with no roster thumbnail, from the
  render in vvslov's hand-over (matched by the hand-over README's name and file key, made smaller); or
  from a README shot whose caption names the vehicle. Each class heading also shows that row of the
  dev showroom (hidden README shots `showroom-<row>` in `tools/readme/shots/41-showroom-rows.txt`).
  The list also holds every aircraft (`aircraftCatalogue()`, a row per kind, on the Aircraft page) and the
  excavator Teo can work. "Coming next" (its own page) lists every vehicle in vvslov's hand-overs
  (each hand-over README's table, with its render) the game doesn't have, minus the ones vvslov dropped
  (`HANDOFF_DROPPED`). Finished roster models the game doesn't have yet are listed there too, matched by the game's
  model id (slug), never by name; `ROSTER_SLUGS` in `build_wiki.py` covers the few the game builds
  under another id. A vehicle whose
  facts would name a real make or model is left off, with a warning in the run. Without the game's
  list the pages use the last list the Wiki workflow read (kept in the Actions cache, since
  main's CI runs are often cancelled before they upload one), and only without that the roster alone.
- **Furniture** (Furniture Catalogue, Furniture-Seating, Furniture-Bedroom) is
  built from `tools/wiki/furniture.json` and the small renders in
  `docs/screenshots/furniture/`. Add a hand-over with
  `python3 tools/wiki/import_furniture.py seating|bedroom FOLDER`, which also
  declares the pictures in `docs/screenshots/PROVENANCE.txt`.

To see the vehicle pages locally, run `RedlineVehicleList vehicles.json` from a build's `bin`, then
build with `VEHICLE_LIST=vehicles.json` (and `VEHICLES_TOKEN` set to a token that can read the vehicle
repository, for the pictures).
