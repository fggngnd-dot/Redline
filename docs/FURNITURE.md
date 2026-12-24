# Furniture: what a piece must look like

The hand-built furniture in `assets/furniture/<group>/<piece>/`, sold in the home shop. The code is `game/src/furniture/`
and `game/src/places/PlaceSystem.cpp`. Everything here works in the game unless it says **not yet**.

## The rules that break a model if you miss them

1. **Export `.gltf` + `.bin` + separate image files. Not `.glb`.** The loader only opens images by file
   path. Textures packed inside a `.glb` are dropped without a warning.
2. **Images: PNG or JPG only**, square, power of two. Lower-case file names, no spaces.
3. **Metres, true size. Y up. Front faces +Z.** In Blender: front faces -Y, Z up, export with "+Y Up".
   Apply scale and rotation before export.
4. **Origin at the centre of the footprint, on the floor** (lowest point at y = 0). The new
   furniture loader does not re-centre a piece, because its moving parts and collision boxes use the same origin.
5. **Give everything thickness.** Back faces are never drawn; the glTF "double sided" switch is ignored.
   Single-sheet cloth, leaves or paper vanish from behind. Face normals must point outward.
   Check each separate surface: the first Chesterfield had its tufting inside out, and looked right in Blender until
   backface culling was on.
6. **Triangles only, with normals, one UV map (the first).** Turn on "apply modifiers".
   No Draco compression.

7. **Every image named in the `.gltf` must be in the zip.** Export with the baked materials, not the Blender working
   ones. The first glass coffee table pointed at `../../tex/scratch.png` and came out plain white.
8. **Don't start a piece's own name with `glass_`, `glow_` or `cushion`.** Those words mark parts.

**Ignored by the loader (so bake it in or do without):** vertex colours (except AO, below), second UV map, tangents, separate
occlusion texture, emission, transparency, clearcoat, sheen, transmission, texture transform nodes, skins,
shape keys, animations, lights, cameras.

## Textures

| Map | glTF slot | What goes in it |
| --- | --- | --- |
| Colour | Base Color | sRGB. No baked light or shadow; put occlusion in ARM instead |
| Normal | Normal | OpenGL style (green = up), non-colour |
| ARM | Metallic-Roughness | one image: **R = ambient occlusion, G = roughness, B = metal**, non-colour |

- Name them `<piece>_color.png`, `<piece>_normal.png`, `<piece>_arm.png`.
- glTF's own AO slot is not read. AO must be in the red channel of the ARM image.
- **Fact: every material with textures costs the same, about 10.7 MB of video memory at High**, because every
  map is resized to one common size (2048 at High, 1024 or 512 below). A 4K map is shrunk and a 256 map is
  blown up, so deliver **2048 x 2048** and keep 4K masters only in your source folder.
- **Furniture textures load on demand into 48 reserved places** (checked). Only what is near the player holds one, so
  the limit is on what is in view at once, not on the number of designs. Make as many designs as you like.
- **Target: 1 material of its own per piece, 2 at most, plus shared ones.** A furnished room should use 20 or
  fewer different materials in total. Put small items (cutlery, books, vases) together on one shared sheet.
- Tiling textures work: UVs may run past 0..1. Real-size weave matters, so scale UVs to true thread size.
- A material with **no** images costs nothing. It keeps its flat base colour, but it always gets the engine's
  default roughness, so use it only for small hidden parts.
- Colour is stored as BC1: smooth, saturated gradients can band. A little fine grain hides it.

## Many designs from few textures

**1. Do two files that point at the same images count once or twice?**
Once: my loader matches by **image path**. Contents are never compared, so
**a copy of the image in another folder still counts again**. To share:
- Put the set once in `furniture/_shared/<set>/<set>_color.png`, `_normal.png`, `_arm.png` (for example `oak_natural`).
- Point every `.gltf` at it with a relative path: `../../_shared/oak_natural/oak_natural_color.png`. Blender may copy the
  images next to the export, so check the `uri` lines and correct them if needed.
- Keep roughness factor, metallic factor and normal strength the same in every file (normally all 1). They are stored
  with the texture, so different values make a second set.

**2. Is Base Color Factor multiplied onto the texture?**
Fact: yes, for each material in each file, and it costs no extra texture. One neutral fabric can serve any number of
colours. It can only darken (values are capped at 1), so make the neutral cloth **light and nearly grey**, with its weave
contrast in it. Colour variants of one model are listed in `<piece>.parts.txt`, so you export it once:
```
# variant NAME  material=r,g,b (linear, 0..1)   or   material=shared set name
variant moss     fabric=0.16,0.20,0.09
variant walnut   wood=walnut
```
Finishes that need their own baked textures are separate files beside the first: `<piece>_<finish>.gltf` with their own
images. The shop shows them as finishes of one piece. Their moving parts come from the one `<piece>.parts.txt`, so all finishes
need the same part names and the same shape. Keep a zip under 11 MB if you can; `<piece>_finishes.zip` may hold the rest.

**3. Can AO come from vertex colour?**
Yes: my loader reads the **red channel of the first colour
attribute (COLOR_0)** as AO and multiplies it into the surface colour. In room light this looks the same as AO on cloth
and wood. Bare metal highlights are darkened a little too.
- Store linear values, 1 = open, 0 = fully shaded. Leave it out, or all white, if the ARM image already holds the AO.
- Use it for **materials with shared tiling textures**. Keep a piece's own baked ARM image for its hero material.
- It is only as fine as the mesh, so it needs vertices close to creases and contact lines. Use it for soft, wide shade
  (under cushions, inside shelves) and leave fine seam shade to the shared set's ARM image.
- Export only one colour attribute, on every LOD.

## Triangles

| Kind of piece | LOD0 (near) | LOD1 (about 4 m) | LOD2 (about 12 m) |
| --- | --- | --- | --- |
| Hero: sofa, bed, large cabinet | 25,000 to 50,000 | 25% | 5% |
| Medium: chair, table, nightstand | 10,000 to 25,000 | 25% | 5% |
| Small: lamp, vase, tableware | 1,500 to 8,000 | 25% | 5% or a simple shape |

All **targets**. For scale: the 40 furniture models now in the game total 512,000 triangles (fact), about
12,800 each. Sculpt as high as you like and bake it to the normal map. Spend triangles on the outline: piping,
rounded edges, buttons, cushion folds, turned legs. Never on flat areas or on parts nobody can see.

Name the LOD meshes `<piece>_LOD0`, `<piece>_LOD1`, `<piece>_LOD2`, all in the same file, same place, same
materials. They change at 4 m and 12 m with a
short fade. A moving part may have `_LODn` endings too, or one mesh for all distances.

## Look: how rooms are lit

- Indoor pieces are lit by a soft room light from above, so **strong, clean baked AO carries most of the depth**: under
  cushions, in seams, in tufts, behind drawer gaps. Don't overdo it round handles and hinges, where it reads as dirt.
- Metal reflects the room. **Mirror-bright chrome needs roughness below 0.12 with metal 1**: it then reflects what is on
  screen as well. Rougher metal gets a blurred room.
- **Mirrors:** name the mesh `glass_mirror...`, or give it the material name `mirror_silver`. No textures needed.
- **Glass:** its own mesh, `glass_<something>`. All of it is drawn see-through, so keep frames out of that mesh. Its base
  colour is what comes through: (0.52, 0.74, 0.92) is a blue water bottle (Direct3D 12; the OpenGL fallback only darkens).
- **Lamps and screens:** `glow_shade`, `glow_bulb`, `glow_screen`. Each becomes a light that E switches, without any line for
  it: 600 lumens at 2700 K for a shade or bulb, 250 at 7500 K for a screen. One switch works a lamp's shade and its bulbs.
  When the file names lamps with `lamp`, its other `glow_` parts (a sign, buttons, pixels) switch on with the nearest one and only
  glow. A dark base colour with a bright emissive factor looks dark when off and bright when on.
- **Open weave** (a mesh chair's back): its own mesh, `weave_<something>`, drawn with gaps between the threads.
  Add `parent weave_back recline_back` if it rides on a moving part.
- Mottling and grain read stronger in the game than in Blender. The recliner's leather (cork), the diner table's red top
  (meat) and the first bouclé (stone) all needed less contrast.
- Fabric has no fuzzy edge glow on furniture yet. Use real roughness (about 0.8 to 1.0) and don't paint a fake glow.

## Parts that move

Each moving part is its own mesh, posed closed. Everything fixed is one mesh, `<piece>_LOD0`. Model the inside of
anything that opens. The loader does not hand over pivots, so list them in `<piece>.parts.txt`: metres and degrees, in
**game axes** (from Blender x, y, z to game x, z, -y). `#` starts a comment.

| Line | What it does |
| --- | --- |
| `name Glass and brass coffee table` | name in the shop |
| `price 680` | dollars |
| `hinge PART  px py pz  ax ay az  0 -110` | turns about an axis through a point, from closed to open degrees |
| `slide PART  dx dy dz  0.38` | slides that way, that many metres |
| `box  cx cy cz  hx hy hz` | solid: centre and **half** size. 2 to 8 are plenty. Leave leg room under tables |
| `seat  x y z  0` | where someone sits: on the seat's surface, and the way they face (0 = +Z) |
| `soft cushion_1 0.05` | gives that much under whoever sits there. `cushion_2` belongs to the second `seat` line |
| `lamp glow_shade  x y z  600 2700` | where a lamp's light comes from, lumens, and colour in kelvin, if the usual ones don't suit |
| `parent A B` | A rides on B (glass on its door, a chair's back on its swivel) |
| `with A B` | A works together with B, one press for both (footrest and lever with the back) |
| `behind A B` | A is a drawer behind door B: it waits until the door is open, and shuts before it |
| `either A B` | two sliding doors that take turns |
| `use PART open the vise \| close the vise` | its own words on screen, for open and for shut |
| `rock 1.05 14 8` | the whole piece rocks: runner radius, degrees back, degrees forward. The runners touch the floor at z = 0 |
| `wall 1.40` | hangs on a wall, underside that high. Its back is its smallest z |
| `ceiling` | hangs from the ceiling: its top is its highest `box` |
| `tabletop` | stands on whatever is under it (table lamps, vases) |
| `variant NAME material=r,g,b` or `material=shared_set` | a colour or finish |

**What the player can work.** E works the one part he looks at. The words come from the part's name: `door`, `drawer`, `lid`,
`flap` or `leaf`, `tap`, `spout`, `mirror`, `recline`, `footrest`. Anything else says "move it" unless it has a `use` line.

**Desk chairs.** A hinge with `swivel` in its name and an upright axis, `0 360`. It turns as the sitter looks round, turns back
before he gets up, and spins when he brushes past. Everything that should turn must be in that mesh or `parent`ed to it.

**Cinema seats.** A hinge named `seat_1` stays tipped up, folds down under whoever sits on the first `seat` line, and tips up again.

**Something to sit on with a lid.** Looking at the middle of it offers the seat; looking at the lid's front edge lifts the lid.

**Seat heights.** Put the `seat` line about 2 cm under the surface of the cushion or duvet at that spot, as it is once pressed down.

**Not yet:** wheels and castors don't spin (list them, they stay still); recliners can't be worked while sitting in them;
gas lifts; live cloth. Name draped cloth `cloth_<something>` and export the settled shape with thickness.

## Hand-over folder

```
furniture/<group>/<piece>/
  <piece>.gltf  <piece>.bin
  <piece>_color.png  <piece>_normal.png  <piece>_arm.png
  <piece>.parts.txt
  <piece>.json      name, real size (m), triangles per LOD, texture list, what it was modelled from
  <piece>_preview.png
  source/           the Python script that builds it
```

`<piece>` is lower-case with underscores and unique across all groups, for example `chesterfield_sofa`.
Everything is our own Blender Python work with no outside models. Any outside texture or HDRI must be licensed
(CC0 is easiest) and named in the JSON.

## Getting finished pieces into the game

One step, and nobody touches the models:

```
python tools/furniture/make_batch.py <catalogue folder> tools/furniture/batches/batch1.txt <output folder>
```

The list says what each piece is for: `like` (the built-in piece whose rules it follows: a bed is reached from its side, a
chair tucks under a table), `use` (what a room asks for: `bed`, `hotel_bed`, `desk_chair`; `-` = shop only), the home
conditions it suits (0 derelict to 5 luxury), what it's made of and its weight. Everything else is read from the models:
size, the middle of the footprint, the height of the flat top things stand on, the height people sit at, names, prices,
colours, texture sources. It stops and says so if a file is missing, a texture has no source or anything came from outside.

What rooms ask for, by `use`: `bed`, `hotel_bed`, `nightstand`, `hotel_nightstand`, `dresser`, `cabinet` (bedroom),
`living_cabinet`, `sofa`, `big_sofa`, `armchair`, `hotel_armchair`, `visitor_chair`, `barber_chair`, `coffee_table`,
`side_table`, `ottoman`, `bookshelf`, `sideboard`, `dining_table`, `round_table`, `cafe_table`, `diner_table`,
`dining_chair`, `cafe_chair`, `diner_chair`, `porch_chair`, `bar_stool`, `diner_stool`, `desk`, `boss_desk`, `desk_chair`,
`boss_chair`, `office_shelves`, `shelves`, `workshop_shelves`, `workshop_stool`, `workbench`. A use nobody asks for is
harmless: the piece just stays in the shop. `make_batch.py ... --stock-only` writes only the list, to try other uses.

Textures delivered as .png become fine .jpg on the way.

**The furniture is private.** This repository is public, so no model, texture or pack goes into it (`.gitignore` refuses
them). The `packs/` folder holds the same files as zips, one per batch and one per shared set; they go to the private
repository `Redline-Furniture`, in its release `packs`, and their lines go into `assets/furniture.txt` here.
`cmake/FurniturePacks.cmake` fetches and unpacks them with your own GitHub sign-in. Once per computer:

```
winget install --id GitHub.cli
gh auth login
```

then configure again. Without a sign-in that has access the game says so, builds, and uses its built-in furniture.

Out come the pieces and only the texture sets they use, the lines for `assets/CREDITS.md`, a README, and `stock-batch1.txt`. The game
reads every `assets/furniture/stock-*.txt` as it starts and every colour of every listed piece gets a `FurnitureId` of its own
(`furniture/FurnitureStock.h`), so `furnitureInfo`, `furnitureSize` and the rest know it. Rules written for one built-in
piece hold for all like it if they switch on `furnitureLike(id)`. `chooseStock` picks one for a room, `placeStock` draws it
at full detail. Never save such an id as a number: it depends on what is installed.

## Quick check before you hand over

- Re-import the `.gltf` into an empty Blender file: right size, front to -Y, sitting on the floor, textures there.
- Turn on backface culling in the viewport: no holes.
- Open the ARM image: red is AO, green is roughness, blue is metal.
- `RedlineFurnitureTryout FOLDER [piece...]` walks Teo up to each piece, works every door, drawer and lamp, sits in every
  seat, and names what can't be reached, what sticks and where he floats or sinks in.
- `RedlineSandbox --furniture-room PIECE` shows it in a plain room. `--furniture-folder PATH` reads another folder.
- `RedlineSandbox --place-room 3 --own-homes --furnish-file tools/furniture/rooms/flat.txt --visit` starts as Teo in a
  furnished home (the file's lines: `piece AREA ID[:VARIANT] X Z DEGREES`).

## What furniture costs (measured)

GPU time that furniture adds, at 1600 x 900 in the test room on this PC's RTX 5060 Ti. **Rough figures:** other programs were
using the card at the time. 60 fps leaves 16.7 ms for everything, and the city already uses more than that in places.

| In view | Added (typical frame) | Added (best tenth of frames) | Extra triangles |
| --- | --- | --- | --- |
| Chesterfield sofa | 0.50 ms | 0.31 ms | 47,000 |
| 6 walnut beds, all colours | 0.60 ms | 0.60 ms | 148,000 |
| 4 sliding wardrobes with mirrors | 0.99 ms | 0.95 ms | 106,000 |
| 4 oval mirrors | 0.10 ms | 0.12 ms | 55,000 |
| 10 different seats | 0.40 ms | 0.28 ms | 114,000 |
| 5 different tables and cabinets | 0.74 ms | 0.27 ms | 64,000 |

So the triangle targets above hold, and a furnished room should cost around 1 ms. What costs most is many separate
materials and parts, and filling the screen. Join everything that does not move.
