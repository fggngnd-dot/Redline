# Asset sourcing audit (2026-12-20)

vvslov's rule (2026-12-20): every asset, texture, model, sound, effect and image is made by hand-built
methods (Blender, code, procedural tools) or comes from a real, properly licensed source (CC0 or
commercial-OK recordings, photos, scans). AI generation is a last resort only, used when nothing else
can do the job, and each use is named in its PR and below. Code, tooling and engine work may use AI.
vvslov also chose to remove every AI/text-to-speech voice now.

How "made by hand-built methods" is read here: an asset that Claude wrote as code (a Blender script,
a procedural texture, the notes of a score played by real recorded instruments) counts as made with
code, like any other script in the repository. Output of a generative model (text-to-speech, image,
3D, music or sound generators) does not.

`tools/check_sourcing.py` runs in CI (Linux job) and fails a PR that adds an uncredited sound, an
uncredited downloaded asset, committed art outside the folders below, or a TTS/AI generator.

## What was checked

- `fggngnd-dot/redline` main at a720371: every file under `assets/` (653 sounds, 429 downloaded files (textures, models, fonts, bodies)
  in `assets/assets.txt`, 36 committed images (7 Blender props among them),
  4 collapse bakes), every download in `cmake/`, every tool in `tools/`, the CI workflows.
- The diffs of all 25 open PRs (grep for TTS engines and AI generators): none adds one.
- `fggngnd-dot/redline-anims`: empty (no commits yet). Mixamo clips are still to come there, from
  vvslov's own Adobe account (Mixamo's licence allows them in a commercial game; not AI).
- The project files under `redline/`: game screenshots, Blender renders, demo MP3s, and vvslov's own
  reference images (references, never shipped).

## Findings and fixes

| # | Finding | Fix |
|---|---|---|
| 1 | `cmake/Voices.cmake` downloaded Piper (neural TTS) and four voice models (~330 MB) for the police radio | Removed in PR 206 (Sunday playtest thread), with its CREDITS section, the CI cache keys and the espeak-ng CI package |
| 2 | Police dispatcher spoken by Piper, with Windows SAPI and espeak-ng as fallbacks (`services/DispatchRadio`) | All three engines removed in PR 206: her calls are always-on subtitles over the real key-up, static and squelch recordings. This PR plugs real takes in: a line plays from `assets/sounds/voice/dispatch/<line id>.flac` once vvslov records it |
| 3 | Mission, phone-call and TV-reporter lines spoken by the same TTS (`story/MissionVoice`) | TTS removed in PR 206 (subtitles only). This PR: a line plays from a real take in `assets/sounds/voice/<speaker>/<line id>.flac` (see its README), at its own pitch |
| 4 | Radio station DJs, ads and news (Kokoro/Chatterbox/Dia, radio milestone R4-R6) | Never reached main. The radio thread is removing them from its branch (vvslov pressed "Remove AI voices now") |
| 5 | Our own Blender/procedural assets (street props, grime masks, Teo, tattoos, collapse bakes) had no CREDITS rows | Added a "Made for Redline" table to `assets/CREDITS.md` naming each and the script that makes it |
| 6 | `assets/sounds/CREDITS.md` and README said the radio voices are TTS | Rewritten: no TTS or AI voices |
| 7 | TTS demo files in the project files (`redline/audio/dispatcher-*.mp3`, `redline/m9/police-radio-*.wav`) | Moved to `redline/retired-tts-demos/` with a note (history only) |

Checked and clean (no change needed):

- Sounds: every one of the 653 files has its Freesound/CC0-pack row (CC0 or CC BY, never NC); the
  measured head (MIT KEMAR, free with citation); the score's instruments (VSCO 2 CE, VCSL: CC0).
- Downloaded textures and models: all 36 Poly Haven textures and 51 Poly Haven models are CC0 and
  credited; fonts are SIL OFL; the MakeHuman body and MPFB targets are CC0; CMU mocap allows
  commercial use.
- Committed images: Teo's skin, hair and garment atlases (procedural Cycles + CC0 fabric photos), the
  tattoo atlas (drawn in code), grime masks (Blender noise), prop bakes (Blender): no photos of
  unknown origin, no AI.
- Tools: Whisper is used only to check that recorded speech is clear (a measuring tool, it makes no
  asset), which the rule allows as process.

## Kept on purpose

- Menu narration (Settings > Accessibility, off by default) reads menus aloud with the screen-reader
  voice built into Windows (`engine/src/platform/Speech.cpp`). It is an accessibility aid for blind
  and low-vision players, nothing is generated or shipped for the game, and no character speaks with
  it. **Approved by vvslov on 2026-12-20 ("keep")** as the one exception.

## Last-resort AI uses

None. A future one goes in this table (`path`, what and why, which PR), and the CI check then lets
that file through.

| File | What and why | PR |
|---|---|---|

## Still to do (not AI, licence housekeeping)

- GemProject assets: the GemProject thread already keeps Asset Store packs and the photos of real
  banknotes out; `Vault_*.wav` origin is still unchecked there before any of it is used.
- Radio licensed tracks (FMA, CC0/CC BY only): credits land with the radio PR.
