# Recorded voice lines

Redline has **no generated voices**: no text-to-speech, no AI voices (vvslov's rule, 2026-12-20).
A line of dialogue is heard only when a real recorded take of it sits here; every other line is
shown as a subtitle, for as long as it would take to say.

## Where a take goes

    assets/sounds/voice/<speaker>/<line id>.flac

- `<speaker>` is the name the subtitle shows, in lower case, with anything but letters and digits
  turned into `_`: `teo`, `roz`, `pop`, `chuy`, `dispatch` (the police dispatcher), a reporter's name...
- `<line id>` is eight hex digits: the 32-bit FNV-1a hash of the line's exact words, trimmed and in
  lower case (`SpeechEngine::lineId` in `game/src/services/DispatchRadio.cpp`). In Python:

```python
def line_id(text):
    h = 2166136261
    for b in text.strip().lower().encode("utf-8"):
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return f"{h:08x}"
```

The game logs `[radio]`, `[phone]` and mission lines with their words, so a script for a recording
session can be made from the mission files and that log. A dispatcher line built from live details
(a plate, a street) only plays when that exact sentence was recorded; the rest stay subtitles.

Mono FLAC, any sample rate (the game converts it). Phone lines get the telephone filter and radio lines the radio
effect in the game, so record them clean. A real take plays at its own pitch.

## Where takes come from

Only real people with the right to their voice: vvslov's own recordings (see the voice play scripts),
processed per character with ordinary audio tools (pitch, formant, EQ). If a voice conversion model is
ever used on vvslov's own takes, it must be trained only on voices we have the rights to, and the PR
that adds those takes must say so (the project's last-resort rule for AI). Credit each recorded voice
in `assets/sounds/CREDITS.md`.
