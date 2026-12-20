# Notes for anyone working in this repo

## README pictures stay current

The front page shows how the game looks **now**. When your change adds or
changes something people can see (a place, a model, an effect, weather, a
menu), add or update a shot for it in `tools/readme/shots/*.txt` in the same
pull request: one line, `name | caption | RedlineSandbox arguments | options`.
The README shots job draws it every day from `main`. If your feature is the
best-looking thing in the game, make it the `hero` (`00-hero.txt`). Full guide:
[docs/README-SHOTS.md](docs/README-SHOTS.md).

Only the game's own renders (or renders of our own Blender/procedural work)
go on the README or in `docs/`. Never a frame of the GTA reference footage or
any other game, a photo we don't own, or an AI-generated image.
`tools/readme/check_images.py` enforces this on every pull request.
