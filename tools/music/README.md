# tools/music: Redline's songs and score

Everything here is free and runs from Python 3.11+. Nothing is synthesised in software: every note is
played back from a recording of a real instrument, a real hardware synth or a real drum machine.

```
pip install numpy scipy mido soundfile pyloudnorm
# plus ffmpeg on the PATH (Windows: winget install Gyan.FFmpeg)
```

On Windows, `band.bat` runs `redline_band.py` with the same arguments, e.g. `tools\music\band.bat render-all`.

## Radio station songs

1. **Get the instruments** (about 20 GB, once):
   `python tools/music/fetch_band.py %USERPROFILE%\radio-instruments`
   This clones the CC0 SFZ libraries (Karoryfer, Splendid Grand Piano, VSCO-2-CE, VCSL). With a Freesound
   API key in the `FREESOUND_API_KEY` environment variable it also downloads the multisampled hardware
   synths (Juno-6, Jupiter-4, JX-3P, JX-8P, SH-2, Minitaur, Mono/Poly, Chroma Polaris) and drum machines
   (Behringer RD-6, Korg Mini Pops 45, a TR-808 kick). Only CC0 sounds are taken. Set
   `REDLINE_INSTRUMENTS` to the folder if it is not `~/radio-instruments`.
2. **Make the programs**: `python tools/music/programs.py` writes `programs/*.sfz` (key maps for the
   libraries that ship without SFZ files, octave checked by ear-like pitch tracking).
3. **Write or change a song**: each song is a short Python script in `songs/<station>/<id>.py` using
   `compose.py` (chords, sections, grooves, bass lines, comping, melodies, humanising). Running it writes
   `<id>.mid` (open it in LMMS, FL Studio or any DAW) and `<id>.toml` (which instrument plays each track
   and the mix: gain, pan, EQ, amp, compressor, room).
   If you edit the `.mid` by hand, do not run the `.py` again, or it overwrites your edit.
4. **Render**: `python tools/music/redline_band.py render tools/music/songs/blueline/night_shift.toml`
   or `render-all [--station blueline] [--jobs 2] [--missing]`. Each song becomes
   `assets/sounds/stations/<station>/<id>.mp3` and its line in that station's `station.txt` (title,
   artist, length, where the intro ends for the DJ, where the outro starts). `preview SONG.toml` writes a
   quick listen beside the song. A job can need several GB of memory, so keep `--jobs` low on a 16 GB machine.
5. **Credits**: `python tools/music/credits.py` rewrites `assets/sounds/stations/CREDITS.md`.

## Licensed recordings

`licensed.py` adds real songs by real artists from the Free Music Archive (through the Hugging Face
dataset `benjamin-paine/free-music-archive-full`). It takes only licences that allow commercial use and
changes without share-alike: CC BY 1.0 to 4.0, CC0 and the Public Domain Mark. `scan` reads every
track's licence, and `fetch` downloads the picks listed at the top of the file. Each pick is levelled to
its station's loudness and gets its station line, which credits the artist, licence and FMA page;
`credits` then lists them in CREDITS.md. To change a station's picks, edit `PICKS` and run `fetch`.

## Springfield's stations (the time travel game)

`springfield.py` fetches the recordings for Springfield's radio and writes its stations, each with the years it is
on the air (`town=springfield | from= | to=`). Change the lists at the top and run `fetch` (or `stations` if no
recording changed).

## DJs, station IDs, ads, talk and news

No voice is generated (project rule: ethically sourced assets). The scripts in `scripts/` (one per
station, plus `ads.txt` for the shared ad breaks) are read by real people. `python
tools/music/radio_voices.py sheet` writes a recording sheet per script into `recording/`: the cast,
then every line with its line ID and a box that ticks once its take exists. Save each take as
`takes/<script>/<LINE ID>.wav` (raw takes stay out of git) and name the readers in
`takes/<script>/performers.txt`, then run `python tools/music/radio_voices.py build <script>`.
A spot is built only once all its lines are recorded: a station ID (with a chord sting on a real
recorded instrument), a DJ link tagged `general`, `time:<morning|day|evening|night>`,
`weather:<rain|snow|storm|fog>` or `intro:<song id>` (said over that song's intro), an ad over a
stretch of one of our songs, a talk-show segment (callers go through a phone-line filter) or a KNEWS
lead or place. Until then the station just plays music. `status` counts the recorded lines.

MIDI markers the renderer understands: `intro_end`, `outro_start`, `fade`, `end`.

## Score (reactive music)

`instruments.py`, `score.py`, `fetch_samples.py` and the cue scripts (`heat.py`, `score_cues/`) build the
stems for the in-game score; see `assets/sounds/score/README.md`. They share `sfz.py` and `programs/`.
