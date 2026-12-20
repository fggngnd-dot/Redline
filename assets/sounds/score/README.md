# Redline's score

The adaptive score (audio milestones A4, A5, A7 and A8). Every cue is an original piece
written by Claude as notes (the `.mid` file in each cue's folder; open it in
LMMS, FL Studio or any DAW) and played by **real recordings of real
instruments**: nothing is synthesised.

| Library | What it plays | Licence |
|---|---|---|
| [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) (Versilian Studios) | cello, viola and violin sections (sustained, tremolo, spiccato, pizzicato), solo violin, solo contrabass, concert harp, French horn, trombone, tuba, trumpet, timpani, marimba | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| [VCSL, Versilian Community Sample Library](https://github.com/sgossner/VCSL) (Versilian Studios) | Steinway B grand piano, Yamaha TX81Z FM piano (a real 1987 synth, recorded), vibraphone, tubular bells, gong, tenor saxophone, ocean drum, small shaker, bass drum, toms, snare, hi-hat, crash and suspended cymbals | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

The room the players sit in is the game's own recorded hall (`reverb/hall`, see
`assets/sounds/CREDITS.md`).

Players are tuned the way a session engineer would: `tools/music/instruments.py`
measures how far each string, brass and wind recording sits from its named
note and plays it back corrected (the solo contrabass pizzicato A runs 38 cents
sharp), and leaves out files that are named for the wrong note. Pianos (stretch
tuned on purpose), bells and mallets are played as recorded.

## Cues

`cue.txt` in each folder says how loud each stem is at each intensity (0 calm,
1 tension, 2 action, 3 chase, 4 heat). The game's director
(`game/src/music/MusicDirector.h`) picks the cue by mood and hands over between
them on a bar line with an equal-power cross-fade.

- `heat/` (chases on foot, gunfights) D minor, 126 BPM, 16 bars. Stems: drone,
  tremolo, pulse, piano, hats, ostinato, drums, violins, snare, brass.
  Stingers: star_up, evaded, wasted.
- `lake_effect/` (exploring by day) F major, 72 BPM, 16 bars. Stems: piano,
  harp, strings, tune (solo violin), horn; motion (marimba, cello pizzicato,
  shaker) comes in at intensity 1, when driving.
- `sodium_lights/` (exploring at night) A minor, 84 BPM, 16 bars. Stems: bass
  (walking contrabass pizzicato), vibes, epiano (TX81Z), sax, then kit
  (side-stick and swung hats) and strings when driving.
- `squall/` (exploring in a storm) C minor, 66 BPM, 16 bars. Stems: low
  (contrabass, cello tremolo), swell (violin tremolo), piano low octaves, bells,
  horn, thunder (timpani rolls, gong, cymbal swells), wind (ocean drum), then
  pulse (timpani, cello spiccato) when driving.

## Changing the music

    python3 tools/music/fetch_samples.py ~/redline-instruments   # once, ~5 GB
    python3 tools/music/heat.py ~/redline-instruments --preview heat.mp3
    python3 tools/music/score_cues/squall.py ~/redline-instruments --preview squall.mp3

Edit the notes in `tools/music/heat.py` or `tools/music/score_cues/*.py` (or change the MIDI in a DAW and carry
the changes back), render, and commit the new `.flac` stems. The game only
reads `cue.txt` and the `.flac` files.
