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

The game ships cotton_jersey, denim_fabric and brown_leather; the bomber's
nylon twill is Poly Haven's `bi_stretch` (CC0), not in the game's textures:
download `bi_stretch_diff_2k.jpg` from https://polyhaven.com/a/bi_stretch into
a folder that also links the game's textures, and pass that folder as
`--textures`. The street wardrobe's shirts, chinos and shorts (`"fabric":
"twill"` / `"poplin"`) use Poly Haven's `stretch_poplin` the same way
(`stretch_poplin/stretch_poplin_diff.jpg`).

The street wardrobe (`street.json`, assets/characters/street) is what Shy
Town's people wear: no skin of its own (`build_character.py --shape-only`
writes its shape and a bare .char), then build_wardrobe.py as usual. Its
garments are alternatives, so each lists what it's draped `over` (none, or
the tee for the bomber) instead of over every garment before it.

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

## Clothes of the past

    python3 tools/characters/period/build_period_clothes.py \
        --assets out/build/unix-release/bin/assets

No Blender window needed (`pip install bpy numpy pillow`; under a minute). Writes
`assets/characters/fifties_men` and `fifties_women`: the time travel game's
wardrobes for the years before 1966. Each garment is cut in code
(`garments.py`) round the average of the game's people (`form.py`), so it fits
all of them, and its `.garment` file is binary (`RLG1`). `--picture out.jpg
--wear shirt,tie,trousers --view front,rear` draws an outfit on the form.
`RedlinePeriodClothesChecks` checks both wardrobes and who wears what.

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

## Skin detail: wrinkles, blood flow, thin skin (made at start-up)

Nothing to rebuild: `game/src/SkinDetail.*` makes a detail layer for every
skin layer of every pack when the game starts (a few seconds), and registers it
as the next texture layer. It follows Jimenez et al., "Practical and Realistic
Facial Wrinkles Animation" (2011) and "A Practical Appearance Model for Dynamic
Facial Color" (2010):

- **Wrinkles** (detail normal map + fold depth in its ARM red): for each of the
  34 expression units the loader measures how it squeezes each skin triangle
  (the deformation's principal directions). Where a unit squeezes hard against
  its own strongest squeeze, fold lines are traced across the squeeze direction
  at that region's spacing (brows 5-9 mm, eyes 2.6 mm, lips 1.8 mm, cheeks
  11 mm), like sculpting strokes.
- **Per frame** (`applySkinDetail`): each vertex's strain = the units' weights
  x their squeeze; folds show where skin is squeezed, stretched skin goes
  smoother and paler, squeezed and flushed skin redder (anger, effort, pain).
- **Blood** (colour red): redder-than-average paint (lips, cheeks, ears).
- **Thin skin** (colour green): a ray cast through the head; the shader lets
  light through (six-Gaussian skin profile, Jimenez 2010) at ears and nostrils.
- **Cavity** (colour blue): pits in the AO bake; both specular lobes drop in
  them, with Lagarde's specular occlusion.

The strain and flush ride in the vertex (`Mesh.h` `skindetail::`, in the
material's negative fraction; the GPU vertex's colour.w). `--no-skin-detail`
turns it off; `REDLINE_SKIN_DETAIL_DUMP=folder` writes the baked maps out.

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

## Rain, sweat, dirt, blood and tattoos (C6)

What the day leaves on a character is simulated per vertex on the skinned body
(`game/src/CharacterGrime.h`), like hair and cloth:

- **Rain** wets what faces it (head and shoulders first, the windward side in a
  wind, shins from splashes off wet ground). Skin is wet in seconds, hair in
  under a minute, cloth over a couple of minutes, water creeping through the
  weave. Under a roof (a ray up from his head) nothing falls on him. Swimming
  or wading soaks everything below the waterline and rinses dirt and blood.
- **Drying**: skin first, then hair, cloth last; faster when warm, windy or sunny.
- **Sweat**: body heat climbs with effort and hot weather; sweat beads on the
  forehead, temples, upper lip and neck and darkens the shirt under the arms,
  down the breastbone and the spine, then dries as he cools.
- **Dirt**: knocked down, whatever touches the ground picks up what it is
  (pavement dust, grass stains, sand, mud when wet); walking splashes it up the
  shoes and cuffs.
- **Blood**: each bullet wound soaks the clothes and skin around it and runs
  down in rivulets while it bleeds; fresh it is bright and glossy, then dries
  dark and matt. Water washes it off skin; clothes keep a stain. Punches
  redden the face, then bruise over a couple of minutes.

The character's own wetness rides in the fractional part of `Vertex::material`
(`withOwnWetness` in `engine/include/redline/Mesh.h`), packed into the GPU
vertex's spare `normal.w`. Both renderers use it in place of the street's
wetness: wet skin gets a thin bright film, wet cloth goes much darker with a
soft sheen, wet hair darkens and shines.

**Tattoos** (`game/src/Tattoos.h`): the nine parlour designs are drawn by
`build_tattoos.py` (our own designs, no photos) into
`assets/characters/tattoos/` (ARM red = ink coverage). Each tattoo is a patch
of the body's own skin triangles, projected flat on the chest, back, neck and
face and unrolled round arms, legs and hands (the barbed wire band wraps right
round). It follows the skinned body, sits 0.6 mm above the skin under the
clothes, and is lit as skin. Changing tattoos rebuilds only that small patch.

    python tools/characters/build_tattoos.py --preview sheet.png

Game flags for screenshots: `--grime-look wet|rain|sweat|dirt|mud|blood|beaten|all`,
`--tattoo DESIGN SPOT` (repeatable; `body::tattooDesigns()`, `body::BodySpot`),
`--outfit jeans,trainers` (what he wears from his pack).

## C7: Shy Town's people (`build_people.py`)

`python tools/characters/build_people.py --mpfb <mpfb2>/src/mpfb/data` writes
`assets/characters/people/p00..p39.target` (binary "RLT1": vertex count, then
int16 xyz offsets in 1/1000 dm for all 19158 base vertices) and `people.txt`
(one line per person: id, female, older, skin sRGB, rig, hair sRGB, build).
Each person blends MakeHuman's CC0 macro targets (sex, age, African/Asian/
Caucasian ancestry, weight, muscle, height proportions) with 10-15 face
targets mirrored with slight asymmetry; seed 7, so the same 40 every run.

In game, `pedLooks()` makes the 40 civilian looks from `people.txt` and dresses
each in Teo's garments (`CharacterLook::wardrobe = "teo"`), refitted to their
own body (each garment vertex follows the body triangle it is anchored to)
and dyed (`CharacterLook::outfitTint`). Shorts wait for the C8 wardrobes.

## Characters made in MakeHuman / MPFB (the Heroine)

vvslov's Heroine (from the GemProject, `Assets/Emotes/Heroine/Heroine.fbx`) is
a MakeHuman/MPFB character, so she comes over almost exactly:

    python3 tools/characters/import_fbx.py --fbx Heroine.fbx --out /tmp/heroine.npz \
        --mpfb $MPFB --fit-spec /tmp/heroine_targets.json   # her meshes + her body's slider weights
    python3 tools/characters/build_character.py --spec tools/characters/heroine.json --mpfb $MPFB --out assets/characters/heroine
    python3 tools/characters/build_face.py      --spec tools/characters/heroine.json --mpfb $MPFB --out assets/characters/heroine
    python3 tools/characters/build_groom.py     --spec tools/characters/heroine.json --mpfb $MPFB --weights $W \
        --out assets/characters/heroine --source /tmp/heroine.npz --source-textures <Heroine/textures>
    python3 tools/characters/build_wardrobe.py  --spec tools/characters/heroine.json --mpfb $MPFB --weights $W \
        --out assets/characters/heroine --source /tmp/heroine.npz --source-textures <Heroine/textures>

- Body: her vertices match base.obj by UV; the macro targets fitted to them
  rebuild her to under 0.01 mm (`targets` in heroine.json), so she gets our
  skin bake, eyes, expressions and rig like Teo.
- Clothes: garments of kind `import` keep their own mesh, UVs and maps
  (already fitted in MPFB); they're anchored to the body, given AO and
  written as .garment files like the built ones (`like` picks the cloth
  behaviour: jeans, tee, hoodie, trainers).
- Hair: `"groom": {"import": "<mesh>"}` uses her hair mesh as a shell (a
  `shell` line in the .hair: drawn whole at every distance), its texture
  pasted into the left of the hair atlas; the brows are still grown.
- Check every clothes/hair asset's licence first: CC0 or CC BY with a line in
  assets/CREDITS.md. In game: `--player-pack heroine`.

## The sculpted people (Teo and Mara, `sculpt/`)

`sculpt/build.sh PERSON WORKDIR [step ...]` makes one of them from the scripts
alone, from the sculpt to the files the game loads, in Blender 5.3 without a
window: `build.sh mara ~/character-work` runs every step, and
`build.sh mara ~/character-work pack` only the last one (after a change to her
hair, for example). WORKDIR holds the big in-between files. They stay out of
git, and are slow to make again, so keep it somewhere a cleanup won't reach.
