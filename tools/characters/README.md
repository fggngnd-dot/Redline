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
| `<garment>.garment` | A garment mesh from `build_wardrobe.py` (see below) |
| `wardrobe_*_*.jpg` | The garment atlases: albedo, normal, ARM |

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

## Wardrobe (real garments)

`build_wardrobe.py` dresses a pack in real garment meshes (run after
`build_character.py`; about 4 minutes):

```
python3 tools/characters/build_wardrobe.py --spec tools/characters/teo.json \
    --mpfb /tmp/mpfb2/src/mpfb/data --textures out/build/<preset>/bin/assets/textures \
    --weights out/build/<preset>/bin/assets/human/default_weights.mhw --out assets/characters/teo
```

Quick look: `--size 1024 --ao-samples 4 --no-sim`; `--render "eye;target..."`
renders the textured outfit, `--preview` the untextured shapes.

1. Panels cut from the shaped body by fields (hems, necklines, the jacket's
   open front, sleeve and leg lengths); the panel's edge vertices slide onto
   the field's zero line, so hems are clean curves. Each panel keeps the
   body's UV layout, is subdivided and lifted off the skin by its ease (a
   blouson above a rib hem band, straight-leg jeans loosening to the ankle),
   with big folds (elbow and cuff rings, blouson gathers, ankle stacking,
   knee and crotch creases).
2. Draped with Blender cloth over the body and the garments under it,
   pinned at the waistband / shoulders.
3. Collars (a rib stand collar, a tee neckband), rib bands, thickness
   (Solidify) with linings and rims.
4. Trainers are modelled around each foot (lofted rings, toe box, collar
   opening, cupsole), not cut from it.
5. Painted in numpy over the CC0 Poly Haven fabric photos from baked
   attribute maps (position, normal, distance to the hem, arc length along
   it...): twin-needle hems, rib knit, a zip, slash pockets and an orange
   lining for the bomber, denim fades, whiskers, honeycombs, topstitching,
   pockets, fly, belt loops for the jeans, perforations, laces, a suede
   stripe and a tread for the trainers. Two 2048 atlases (top, bottom);
   normals and AO baked by Cycles.
6. `<garment>.garment`: vertices (bind pose) with the body triangle each
   rides on (the game blends its bone weights) and how loose it is, triangles
   with the garments covering them, and the body faces the garment hides.

In the game, `CharacterLook::outfit` lists the garments worn (the player's
default: jeans, tee, bomber, trainers). Covered skin and covered garment
triangles are not drawn, so nothing pokes through. Loose cloth (the
jacket's fronts and back hem, the tee's hem, the jeans' ankles) swings,
settles, sags and blows in the weather's wind (`ClothSim.h`).

In the game, `CharacterLook::pack` names the pack (`"teo"` for the player);
`--runtime-body` turns it off to compare with the body made at startup.
`RedlineCharacterChecks` checks a pack loads and lands on the right layers.

Only CC0 MakeHuman/MPFB data is used. The MPFB plugin code (GPL) is only read
for its data files, never shipped.

## Face (expression units)

    python3 tools/characters/build_face.py --spec tools/characters/teo.json \
        --mpfb /tmp/mpfb2/src/mpfb/data --out assets/characters/teo

No Blender needed (a few seconds). Writes `<name>.expr`: MakeHuman's 34
FACS-like expression units (CC0; eyelids, brows, lip corners, jaw, nostrils,
neck), blended from the African/Asian/Caucasian variants by the spec's
ethnicity mix so they fit the character's face. The game blends them every
frame in `game/src/FaceSim.*`: blinks every 2-6 s, breathing (heavier after a
sprint), a grimace when hit, a scowl with fists up or a gun out, wide eyes
when wanted, eyes shut when knocked out, a jaw that moves when talking.
`--face pain|anger|fear|effort|talk|out` holds a mood for screenshots.

## Skin and eyes (shading)

Skin (`Material::Skin`) uses a cheap stand-in for pre-integrated subsurface
scattering: each colour wraps past the shadow line by how far it travels in
skin (red furthest), red and green see a smoother normal than blue (fine bumps
blur in red light), a warm band sits at the shadow line, two specular lobes
(the oily film and the skin's own roughness) and creases that stay warm
(coloured ambient occlusion). Eyes (`Material::Eye`) carry their position on
the eyeball in uv (built in HumanBody.cpp); the shader paints the pupil, a
fibrous iris (`CharacterLook::iris`) with a lighter ring round the pupil and
a dark limbal ring, a white that goes pink toward the corners, the lids'
shadow, and a wet cornea that mirrors the sky. Both renderers match
(GLShaders.inl, D3D12Shaders.inl).

## Hair groom (hair cards and brows)

    python3 tools/characters/build_groom.py --spec tools/characters/teo.json \
        --mpfb /tmp/mpfb2/src/mpfb/data \
        --weights out/build/unix-release/bin/assets/human/default_weights.mhw \
        --out assets/characters/teo [--preview /tmp/groom.png]

No Blender needed (numpy, scipy, Pillow; a few seconds). `--preview` renders a
check image with Cycles if bpy is installed. The cut comes from the spec's
optional `"groom"` block (lengths in metres: top, front, crown, side_top,
side_low, nape; lift, messy; cards, brow_cards, flyaways). Teo's default is a
textured crop: 6-7 cm on top pushed forward, a taper fade down the sides and
back.

It grows clumps from the scalp (inside a real hairline: temples, sideburns,
tapered nape, the ears left clear), strand cards that follow their clump with
tips drawn together, in layers (a dense dark base that hides the scalp, a mid
layer, clumped top pieces, a few flyaways), plus brows hair by hair, each
riding on a skin vertex the brow's expression units move. The atlas
(`hair_albedo/normal/arm.jpg`, 2048 px, eight cells drawn strand by strand)
is grey and tinted by the character's hair colour in the game; ARM red is
coverage, which the shader dithers for soft strand edges. In the game the
groom replaces the runtime hair (`CharacterLook::groom`, off for a new cut),
the scalp is painted only where its hairs grow, and the cards follow the
same hair guides as before (wind, rain, motion: HairSim).
