# Redline's score

The adaptive score (audio milestones A4 and A5). Every cue is an original piece
written by Claude as notes (the `.mid` file in each cue's folder; open it in
LMMS, FL Studio or any DAW) and played by **real recordings of real
instruments**: nothing is synthesised.

| Library | What it plays | Licence |
|---|---|---|
| [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) (Versilian Studios) | cello and violin sections, contrabass, French horn, trombone, tuba, trumpet, timpani | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| [VCSL, Versilian Community Sample Library](https://github.com/sgossner/VCSL) (Versilian Studios) | Steinway B grand piano, bass drum, toms, snare, hi-hat, crash and suspended cymbals | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

The room the players sit in is the game's own recorded hall (`reverb/hall`, see
`assets/sounds/CREDITS.md`).

## Cues

- `heat/` D minor, 126 BPM, 16 bars. Stems: drone, tremolo, pulse, piano, hats,
  ostinato, drums, violins, snare, brass. Stingers: star_up, evaded, wasted.
  `cue.txt` says how loud each stem is at each intensity (0 calm, 1 tension,
  2 action, 3 chase, 4 heat).

## Changing the music

    python3 tools/music/fetch_samples.py ~/redline-instruments   # once, ~2 GB
    python3 tools/music/heat.py ~/redline-instruments --preview heat.mp3

Edit the notes in `tools/music/heat.py` (or change the MIDI in a DAW and carry
the changes back), render, and commit the new `.flac` stems. The game only
reads `cue.txt` and the `.flac` files.
