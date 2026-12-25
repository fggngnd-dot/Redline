# The README's pictures

Every picture on the repo's front page is drawn by the game itself, fresh from
the latest `main`, by the **README shots** job
([.github/workflows/readme-shots.yml](../.github/workflows/readme-shots.yml)).
It runs every day at 10:00 UTC, on demand (Actions > README shots > Run
workflow), and whenever a shot list changes on `main`. It builds the game on
Linux, draws each shot with software OpenGL (split over six runners), and
commits the pictures and the gallery back to `main`.

## Adding a shot (do this with every change people can see)

The shots live in one list per area, in [tools/readme/shots/](../tools/readme/shots/):

| File | What goes in it |
| --- | --- |
| `00-hero.txt` | The big picture at the top of the README (exactly one) |
| `10-city.txt` | Shy Town by day: streets, towers, landmarks |
| `20-night.txt` | Night, neon, rain at night, the sky |
| `30-people.txt` | Teo, people, crowds, clothes, hair |
| `40-cars.txt` | Cars, bikes, aircraft, boats, crashes |
| `50-weather.txt` | Weather, storms, seasons, snow |
| `60-destruction.txt` | Fire, explosions, collapses, rebuilding |
| `70-country.txt` | The island outside the city: woods, mountains, towns, wildlife |
| `45-time-travel.txt` | The time travel game: its car, jumps, other years |
| `80-play.txt` | Menus, the map, the HUD, the phone, places you can go in |
| `90-sections.txt` | Pictures for the feature sections lower in the README |

Add a line to the right file (or start a new `NN-area.txt`):

```
name | caption | RedlineSandbox arguments | options
```

- **name**: lower-case letters, digits and dashes. The picture is
  `docs/screenshots/latest/NAME.jpg`.
- **caption**: one plain sentence, shown under the picture.
- **arguments**: what you'd pass to `RedlineSandbox` to set the scene. The job
  adds `--skip-menu --mute --noradio --fresh --frames N --screenshot-at N-2`.
  Useful ones: `--camera X Y Z YAW PITCH` (yaw 0 looks north, -Z; 90 east),
  `--time 0|1|2|3` (noon, golden hour, dusk, night), `--player-at X Y Z`,
  `--player-cam F DIST ANGLE HEIGHT`, `--weather NAME`, `--month M`, and the
  demo flags each feature adds. Add `--no-lens` to night shots (the software
  renderer's lens ghosts look like smears).
- **options** (optional, comma separated): `hero` (the top picture), `hidden`
  (drawn but kept out of the gallery: for a feature section further down that
  shows `docs/screenshots/latest/NAME.jpg`), `at=N` (take it at frame N instead
  of 6, for scenes that need time: crashes, collapses, driving), `time` (draw it
  with the time travel game, `RedlineTimeTravel`, instead).
- `@section Title` starts a gallery heading for the lines after it.

Try it locally first (Linux; about a minute a shot):

```
tools/readme/render_shots.sh out/build/unix-release/bin 2     # draw them all
tools/readme/render_shots.sh --list                            # what's on the lists
```

On Windows, `RedlineSandbox.exe --skip-menu --frames 8 --screenshot-at 6 shot.bmp ARGS`
draws one with Direct3D 12 to check the framing.

When a newer shot shows the same thing better, replace the old line rather
than adding another: the front page should show how the game looks **now**.

## What may never go on the page

Only Redline's own pictures: frames the game draws, or renders of our own
Blender/procedural work. **Never** a frame of vvslov's GTA reference footage
or any other game, a photo or screenshot we don't own, or an AI-generated
image. [tools/readme/check_images.py](../tools/readme/check_images.py) checks
this on every pull request and before every gallery commit:

- pictures shown on the README and in `docs/*.md` must live in `docs/screenshots/`;
- `docs/screenshots/latest/` holds only pictures the shots job drew (each
  carries a "Redline engine render" stamp) for shots on the lists;
- any other picture in `docs/screenshots/` must be declared in
  [docs/screenshots/PROVENANCE.txt](screenshots/PROVENANCE.txt) with its
  sha256 and what drew it;
- no picture may carry AI image tool metadata, and no file name may say
  it's reference material.

Older milestone pictures, kept as a record of how the game used to look, are
on [docs/HISTORY.md](HISTORY.md).
