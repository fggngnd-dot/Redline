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

- **Vehicles** (Vehicle Catalogue and one Catalogue-* page per class) are read
  from the vehicle repository's roster (`CATALOG.md` and each model's `.json`)
  on its `main` branch, with the workflow's `VEHICLES_TOKEN` (the
  `REDLINE_PACKS_TOKEN` secret). A vehicle added there shows up within six
  hours, marked "in the game" once Redline's `main` has it (`assets/vehicles.txt`
  or `assets/cars/`) and "coming soon" before. Its thumbnail render is copied
  into the wiki's own `vehicles/` folder. The build stops, and the wiki stays
  as it was, if a page would name a real make or model. Without the token the
  pages say the catalogue wasn't built.
- **Furniture** (Furniture Catalogue, Furniture-Seating, Furniture-Bedroom) is
  built from `tools/wiki/furniture.json` and the small renders in
  `docs/screenshots/furniture/`. Add a hand-over with
  `python3 tools/wiki/import_furniture.py seating|bedroom FOLDER`, which also
  declares the pictures in `docs/screenshots/PROVENANCE.txt`.

To see the vehicle pages locally, set `VEHICLES_TOKEN` to a token that can read
the vehicle repository.
