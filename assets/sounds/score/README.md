# Redline's score

The adaptive score (audio milestones A4, A5, A7 to A10). Every cue is an original piece
written by Claude as notes (the `.mid` file in each cue's folder; open it in
LMMS, FL Studio or any DAW) and played by **real recordings of real
instruments**, including real hardware synths and drum machines: nothing is
synthesised in software.

| Library | What it plays | Licence |
|---|---|---|
| [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE) (Versilian Studios) | cello, viola and violin sections (sustained, tremolo, spiccato, pizzicato), solo violin, solo contrabass, concert harp, French horn, trombone, tuba, trumpet, timpani, marimba | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| [VCSL, Versilian Community Sample Library](https://github.com/sgossner/VCSL) (Versilian Studios) | Steinway B grand piano, Yamaha TX81Z FM piano (a real 1987 synth, recorded), vibraphone, tubular bells, gong, tenor saxophone, ocean drum, small shaker, bass drum, toms, snare, hi-hat, crash and suspended cymbals | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| [Freesound](https://freesound.org): Modular Samples ([modularsamples](https://freesound.org/people/modularsamples/)) | Roland Juno-6 (saw bass, rich pluck), Roland Jupiter-4 (PWM strings, lead), each multisampled from the hardware | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Freesound: [o-toener](https://freesound.org/people/o-toener/) and [laffik](https://freesound.org/people/laffik/) | Behringer RD-6 drum machine | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Freesound: [Snapper4298](https://freesound.org/people/Snapper4298/) | a Roland TR-808 bass drum ("boom", sound 157245) | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

The hardware recordings are fetched by `tools/music/fetch_band.py` (with a
Freesound API key) and played through `tools/music/sfz.py` with the programs in
`tools/music/programs/`, shared with the radio stations' songs. Every played
synth note is measured and corrected the same way (some multisampled keys sit a
semitone off; an 808 boom sits flat as its pitch falls).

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

- `low_profile/` (stealth) E minor, 92 BPM, 16 bars. Stems: pizz, answer
  (violas), bass, clock (claves, woodblock), marimba; tremolo when someone grows
  suspicious; drums (tuned log drums, frame drum) and spiccato when nearly seen.
  Stingers: in, spotted, star_up, evaded, wasted.
- `knuckles/` (fist fights) F# minor, 112 BPM, 16 bars. Stems: drone, riff
  (cello spiccato), frame, drums (big bass drum, cajon, toms), metal (anvil,
  brake drum), brass, violins. Stingers: in, star_up, evaded, wasted.
- `wheelman/` (car chases) G minor, 132 BPM, 16 bars. Stems: strings
  (Jupiter-4), arp (Juno-6 pluck), hats and drums (RD-6), bass (Juno-6 saw),
  808, spiccato (cello and violin sections), lead (Jupiter-4), brass.
  Stingers: in, star_up, evaded, wasted.
- `stings/` (story moments) no stems: the stingers mission_start,
  mission_passed, mission_failed and reveal, one motif (D A F G), played over any
  cue or on their own.

## Changing the music

    python3 tools/music/fetch_samples.py ~/redline-instruments   # once, ~5 GB
    python3 tools/music/heat.py ~/redline-instruments --preview heat.mp3
    python3 tools/music/score_cues/squall.py ~/redline-instruments --preview squall.mp3
    python3 tools/music/fetch_band.py ~/radio-instruments    # the hardware (Freesound key)
    python3 tools/music/score_cues/wheelman.py ~/redline-instruments --band ~/radio-instruments

Edit the notes in `tools/music/heat.py` or `tools/music/score_cues/*.py` (or change the MIDI in a DAW and carry
the changes back), render, and commit the new `.flac` stems. The game only
reads `cue.txt` and the `.flac` files.
