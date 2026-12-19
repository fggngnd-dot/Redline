# Character packs (Blender, headless)

`build_character.py` builds a character offline: Teo first (`teo.json`), the
street people library later. It runs Blender as a Python module, no window:

```
pip install bpy                     # Blender 5.x as a module (needs Python 3.13)
git clone --depth 1 https://github.com/makehumancommunity/mpfb2 /tmp/mpfb2
python3 tools/characters/build_character.py --spec tools/characters/teo.json \
    --mpfb /tmp/mpfb2/src/mpfb/data --out assets/characters/teo
```

About 6 minutes on 4 CPU cores. Quick look while tuning:
`--size 512 --head-levels 3 --body-levels 1 --ao-samples 4` (about 15 s).

What comes out (`assets/characters/<name>/`, committed, so the game never
needs Blender):

| File | What it is |
| --- | --- |
| `<name>.char` | The pack: shape file, head island, face UVs, texture layers |
| `<name>.target` | Every shape target of the spec combined (MakeHuman format, base-mesh decimetres) |
| `<name>.faceuv` | The face layer's UVs per base-mesh face corner (MakeHuman's unwrapped-face layout) |
| `face_*.jpg` | Face, forehead to under the chin, ear to ear: albedo, normal (OpenGL), ARM (AO, roughness, metal) |
| `head0_*.jpg` | The rest of the head's UV island (scalp, ears, back of the neck) |
| `body_*.jpg` | The body in the base mesh's own UVs (hands, arms, neck, legs) |

How it is made (see the character research doc for the why):

1. Shape: the spec's targets (body build, ethnicity mix, height, and dozens of
   face targets) summed into one target.
2. High-poly: the head subdivided 4 times (~0.8 M faces), the body twice, then
   sculpted in numpy: forehead lines, glabella, crow's feet, under-eye creases,
   smile folds, neck rings, knuckle creases, scars.
3. Paint: a procedural Cycles skin material on the high mesh (tone, blotches,
   redness, freckles, lips, brows as hair streaks, stubble as hair dots and
   shadow, moles, scars; pores, grain and stubble as bump; oily T-zone).
4. Bake (Cycles, selected to active) onto the game mesh: albedo, normal, AO,
   roughness.

In the game, `CharacterLook::pack` names the pack (`"teo"` for the player);
`--runtime-body` turns it off to compare with the body made at startup.
`RedlineCharacterChecks` checks a pack loads and lands on the right layers.

Only CC0 MakeHuman/MPFB data is used. The MPFB plugin code (GPL) is only read
for its data files, never shipped.
