# Assets and sourcing

Every texture, model, sound, animation, effect and image in Redline is **made by hand** (Blender,
code, procedural tools) or **comes from a real, properly licensed source** (CC0, or a licence that
allows commercial use: recordings, photos, scans). AI-generated assets are a **last resort only**,
used when nothing else can do the job, and every use is named in the pull request. Code, tooling and
engine work may use AI as normal.

## Where things come from

| Kind | Source | How it gets into the game |
| --- | --- | --- |
| Surface textures | Photo-scanned CC0 sets (Poly Haven, ambientCG) | Listed with URLs and hashes in `assets/assets.txt`, downloaded at configure time by `cmake/Assets.cmake`; `tools/make_asset_list.py` regenerates the list and `assets/CREDITS.md` |
| Fire and smoke effects | Real fire simulations (Blender's Mantaflow gas + fire solver) baked into flipbooks, and noise in the shaders | `tools/fire/` → `assets/textures/fire/` |
| Furniture and props | CC0 models (Poly Haven) and our own Blender kits | glTF via `Model.h`; Blender scripts in `tools/blender/` |
| Hand-built furniture | Our own Blender Python work, no outside models | Private: listed in `assets/furniture.txt`, fetched by `cmake/FurniturePacks.cmake` with your own GitHub sign-in, loaded when you come near (`game/src/furniture/`); rules in `docs/FURNITURE.md` |
| Buildings, cars, weapons, boats, animals | Built in code at true size, or in Blender (headless `bpy`) | Code in `game/src/`; Blender outputs committed under `assets/` so a fresh clone builds without Blender |
| People | MakeHuman / MPFB (CC0) bases, our own shapes, faces, groom and wardrobe | `tools/characters/` → `assets/characters/` |
| Motion | CMU Graphics Lab Motion Capture Database | `tools/mocap/` → `assets/motion/*.rmc` |
| Sounds | Real recordings, CC0 or commercial-OK (Freesound and others), our own | Cut by `tools/sounds/` into `assets/sounds/**/*.flac`, credited in `assets/sounds/CREDITS.md` |
| Music | Real instrument samples and recordings of real hardware (drum machines and synths count) | `tools/music/` |
| Voices | Real voice takes only (lines have voice slots and recording scripts in `assets/voice/` and `docs/voice/`); subtitles until a take exists | |
| Fonts | Oswald for every sign (picked in one place, `game/src/SignFont.h`); other Google Fonts (OFL) for packets, banknotes and menus, including Atkinson Hyperlegible for accessibility | Downloaded at configure time |
| Screenshots in `docs/` and this wiki | Only frames the game draws | The README shots job; `tools/readme/check_images.py` checks every picture |

## Rules

- **No synthesised sound.** Every sound is a real recording. No text-to-speech or AI voices, police
  dispatcher included; the only exception is the optional accessibility narration (Windows' built-in
  voice, off by default).
- **No AI-generated images, textures, models or effects** except as a named last resort.
- **Never** a frame of reference footage, another game, or a photo we don't own in the repository, the
  README or this wiki. Reference footage and images are studied, not shipped.
- **Credit everything.** A new texture, model or sound gets its line in `assets/CREDITS.md` or
  `assets/sounds/CREDITS.md` in the same pull request.
- **Licences we can't redistribute stay out.** NVIDIA Streamline is downloaded at build time and never
  committed. Clips from services whose licence forbids redistribution stay out of this public
  repository.
- **No secrets in the repository.** API keys (Freesound and others) stay on the machine they were made
  for.
- **Reference boards.** Every visual piece starts from a board of real photos and game shots, studied
  before modelling; vvslov's own references are the final word.

## Blender

Blender is used freely, always headless (`pip install bpy`, scripts in `tools/`), and its outputs are
committed so nobody needs Blender to build the game. Each script says at the top how to rerun it.
The one exception to `pip install bpy`: its Mantaflow (fluid, smoke and fire) doesn't bake, so the
fire flipbooks use a full Blender install (`tools/fire/README.md`).
