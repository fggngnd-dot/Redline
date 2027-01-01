# Audio

**Every sound in Redline is a real recording.** No synthesiser, no generated tones, no AI or
text-to-speech voices (the one exception is the optional, off-by-default accessibility narration that
reads menus aloud with the voice built into Windows). Engines, guns, sirens, rain, thunder, animals,
footsteps, phone buzzes and menu clicks all come from CC0 or commercial-OK recordings, credited in
[assets/sounds/CREDITS.md](../../assets/sounds/CREDITS.md). Recordings of real instruments and real
hardware drum machines count as real.

## Engine side

| Header | What it does |
| --- | --- |
| `Audio.h` | Output through miniaudio and the mixer. Every playing sound is a *voice*; voices can follow a moving thing, loop, and crossfade |
| `SoundBank.h` | The recordings (`assets/sounds/**/*.flac`): one-shots, loops, and grain sets |
| `Acoustics.h` | How a sound reaches your ears: distance, air absorption (ISO 9613-1), Doppler, direction in the head (a Brown-Duda head model), walls that block and corners that obstruct, the city far off |
| `Reverb.h` | The space you stand in: convolution reverb from impulse responses recorded on location (a balloon pop or a clap in a real tunnel), crossfaded as you walk from a street into an alley into a garage |
| `Music.h` | The adaptive score: cues are loops of bars split into stems that play in lock-step; the game sets an intensity (calm to heat) and each stem glides to its level |
| `Speech.h` | The accessibility narration (Windows SAPI only, off by default) |

## Game side

- **Engines** are played from short grains of real engines recorded at known revs and load,
  crossfaded and retuned to the exact rpm, with each car's own idle underneath. The nearest cars in
  traffic each play their own model's sound.
  Sounds, each from one real car through idle, pulling and coasting where recordings allow: inline four
  (a Mercedes 190E on a dyno), V6 (a Honda 3.2 V6 driven hard and coasting), flat six (a Porsche), inline
  six (a Toyota straight six's idle, revs from the Honda V6 until a recording of a straight six driving is
  found), V8 (a Chrysler idle, and a hot-rod Studebaker V8 EQ'd to it for everything off idle), V10 (an
  Audi R8), V12 (an Aston Martin DB9; also used for the W16 and flat twelves), big-rig diesel (a Mack),
  electric, and steam (real steam traction engines at a rally; the Hartland Traction 8, whose horn is a chime
  whistle). `tools/sounds/build_sounds.py` reads each recording's revs by following its firing line, plays
  sweeps back as steady notes, and EQs every layer toward the engine's own idle so the tone holds from
  idle to the red line and back down. The grains play on from one another instead of starting at random,
  so they don't beat. Big engines get weight on top of the
  recording (a `body` line in `assets/sounds/engines/<name>.txt`: low boost, softened top, a little
  saturation, and how loud they stay at idle), so a V8 or a diesel rumbles instead of buzzing.
- **Aircraft** (`game/src/aircraft/AircraftAudio.cpp`, cut by `tools/sounds/build_aircraft_sounds.py`):
  outside, a real 737's turbofan whine at idle and taxi thrust and a real airliner's take-off roar,
  crossfaded and retuned by the engines' spool (the whine climbs audibly as they spool up), the whine
  from the nearest intake and the roar from behind each side's engines (loudest behind them), with the
  same roar slowed and filtered into a low rumble that carries furthest. More engines are louder (by
  sound power: a four-engined Solstice +3 dB over a twin); one aircraft's voices are held under the mix's
  soft limiter so a take-off right beside it never distorts. Doppler-shifted as it passes and heard up
  to 4 km away. A parked airliner nobody has started is quiet. Inside the cabin (from a seat, or walking
  about) real cabin recordings play by phase: a 767 taxiing, at take-off thrust and climbing, a 747-400
  in cruise, the reversers on the rollout, and an A321's touchdown when the wheels come down after a
  flight; the engines' deep rumble comes through the floor (more of it behind the wing) and the outside
  is heard muffled through the hull. `RedlineAircraftChecks` renders the mix and checks the levels. Helicopters (the Lacewing) play a real recorded helicopter's rotor and turbines from the hub, by
  the rotor's speed and the collective, quieter from inside. The Cumulus blimp plays a light aircraft's
  real flat-six idling and run up outside (by its engines' power, from the gondola's propellers) and that
  aircraft's cabin in flight inside the gondola; the Whinchat light single and the Goldcrest aerobatic two-seater play the same engine and cabin.
- **Guns** from real firearms at ranges and in fields, with the far-off tail, mechanics, brass and
  bullet impacts by surface.
- **The world**: ambience beds by place and hour, the El overhead, footsteps per surface for everyone
  near you, animals that call as far as they carry outdoors, weather (rain by surface, on the car roof,
  at the window, thunder late by distance).
- **The score** (`game/src/music/`): a music director that can pick a cue and intensity from what is
  happening (sneaking, a fight, a chase, heat). It is **switched off in play** (vvslov, 12-24 playtest):
  no background music at all, in free roam, chases or fights. Music comes only from car radios, places
  in the world that play it, and the title song.
- **Radio stations** (`game/src/radio/`): every station keeps its own clock running whether you listen or not, in
  your car, in shops and in passing traffic. Songs are in `assets/sounds/stations`, with their licences. The time
  travel game has its own dial for each year ([[The-World]]).
- **The police radio** keys up, hisses and squelches with real walkie-talkie recordings. Dispatcher and
  officer lines show as subtitles until real voice takes are recorded; the radio effect chain is ready
  for them.
- **Voices**: lines are written with a voice slot and a recording script (`assets/voice/`, `docs/voice/`)
  for real actors to record. Missing takes show as subtitles.
- **Teo's lines** have his mouth matched to the recording. Record the line, then
  `blender -b --factory-startup -P tools/voice/mouths.py -- take take.wav "The words he says." assets/voice/teo`
  writes the take and a `.mouth` file that says when each sound is made. Whenever a mission or a call has him say
  those words, the take plays and his lips follow (`game/src/VoiceFace.cpp`). Try one with `--say "The words he says."`.

## Adding a sound

1. Find a real recording with a licence that allows commercial use (CC0 preferred: Freesound,
   BBC-style libraries that allow it, your own recordings).
2. Cut and level it with a script in `tools/sounds/` (so it can be rebuilt), save FLAC under
   `assets/sounds/`, and add its credit line to `assets/sounds/CREDITS.md`.
3. Never commit an API key (the Freesound key stays on the PC it was made for).

See [[Assets and Sourcing|Assets-and-Sourcing]] for the full sourcing rules.
