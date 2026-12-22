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
