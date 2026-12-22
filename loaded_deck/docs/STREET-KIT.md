# Street kit

`assets/models/tokyo_street.gltf` holds 45 pieces of Tokyo street furniture, September
1964. Everything is modelled and painted by code: no downloads and no AI-generated assets.
All brands and shops on it are invented.

## Using it

Load it once with `redline::loadGltfParts`. Every node comes back by name.

- **Axes**: metres, front toward +Z, origin on the floor at the piece's middle, unless the
  table says otherwise. Utility poles go 0.25 m below the floor so they can stand on a slope; tram poles and lamps end at it.
- **Lit parts are nodes of their own** (`lamp_ginza.glow`, `traffic_signal.red`), placed in
  the same space: draw them at the same transform as the piece. The loader gives a whole
  call one `Material` and ignores glTF emission, so set the material on these yourself:
  `.glow` and `.red` lamps `Emissive`, `.glass` `Glass`, signal lenses `Emissive` when lit.
- `lantern_*.glow` is printed paper (texture layer `street_print`): `Sign` suits it.
  `yatai.glow` mixes a plain lamp with a printed lantern and sign.
- **`<piece>.far`** is the low-detail body. It has no lit parts: keep drawing the near
  version's `.glow`, `.glass` and lens nodes with it.
- It uses three texture layers of the library's 256: `tokyo_street/street_wood`,
  `street_metal` and `street_print`. Plain parts have layer -1 and carry their colour.
- Wires between poles are not in the kit: hang them from the heights in the table.

## Pieces

Triangles are for the whole piece with its lit parts; far is the `.far` body alone.
Size is width x height x depth.

| Node | Triangles | Far | Size (m) | Other nodes | Notes |
|---|---|---|---|---|---|
| `pole_wood` | 2,840 | 1,120 | 1.50 x 8.32 x 0.38 |  | Creosoted pole, two crossarms and a telephone bracket. Conductors at y 7.62 and 6.75, telephone cable at 5.35 |
| `pole_wood_transformer` | 5,380 | 2,344 | 2.50 x 8.32 x 1.01 |  | Two poles 1.6 m apart with a deck and two transformers |
| `pole_concrete` | 3,354 | 1,524 | 1.80 x 9.28 x 0.41 |  | Crossarms at y 8.65, 8.05 and 7.10, telephone bracket at 5.6 |
| `pole_concrete_transformer` | 5,798 | 2,558 | 1.80 x 9.28 x 0.74 |  | The same, with transformers |
| `tram_pole` | 1,520 | 542 | 0.40 x 7.80 x 0.88 |  | Span-wire pole. Span wire eye at y 6.40; the strain insulators end near y 6.36, z 0.68 |
| `tram_pole_arm` | 1,868 | 726 | 0.40 x 7.80 x 3.62 |  | Bracket-arm pole. Holds the trolley wires at y 5.70, z 1.75 and z 3.10 |
| `tram_hanger` | 530 | 358 | 0.22 x 0.21 x 1.24 |  | Origin on the trolley wire, which runs along x. The span wire crosses 0.18 m above it, along z |
| `lamp_ginza` | 2,534 | 686 | 1.66 x 5.55 x 0.37 | `.glow` | Twin mercury lamps for the main avenues |
| `lamp_suzuran` | 2,336 | 424 | 1.25 x 4.32 x 1.12 | `.glow` | Lily-of-the-valley lamp for shopping streets |
| `lamp_pole_arm` | 676 | 196 | 0.41 x 0.43 x 0.95 | `.glow` | Enamel shade on a utility pole. Origin where the bracket meets the pole; reaches toward +z |
| `traffic_signal` | 1,982 | 522 | 3.29 x 5.97 x 0.60 | `.green` `.amber` `.red` | Faces +z from the driver's left kerb; the arm reaches +x. Green, amber, red from the left |
| `police_box` | 3,108 | 958 | 3.84 x 3.08 x 3.48 | `.glass` `.glow` `.red` | Hashutsujo with tiled walls, a desk inside and a red lamp |
| `red_phone` | 1,490 | 424 | 0.31 x 0.32 x 0.21 |  | Counter telephone; origin under its feet |
| `red_phone_stand` | 2,004 | 618 | 0.50 x 1.35 x 0.36 |  | The same on its table, with a sign |
| `phone_box` | 2,646 | 822 | 1.05 x 2.44 x 1.05 | `.glass` `.glow` | Cream steel box, red roof, blue telephone |
| `yatai` | 7,693 | 2,948 | 2.71 x 2.14 x 2.00 | `.glow` | Noodle cart with stools; serves toward +z |
| `lantern_red` | 786 | 134 | 0.34 x 0.63 x 0.34 | `.glow` | Origin at its hook; hangs down 0.63 m |
| `lantern_white` | 786 | 134 | 0.42 x 0.69 x 0.42 | `.glow` | Origin at its hook; hangs down 0.69 m |
| `lantern_string` | 5,634 | 1,070 | 4.00 x 0.78 x 0.21 | `.glow` | Seven lanterns on a 4 m wire along x. Origin at the wire's middle, level with its ends |
| `noren_indigo` | 980 | 124 | 1.93 x 0.65 x 0.12 |  | Origin at the middle of its pole |
| `noren_red` | 980 | 124 | 1.93 x 0.65 x 0.13 |  | The same |
| `noren_white` | 980 | 124 | 2.08 x 0.63 x 0.13 |  | The same |
| `awning_striped` | 1,056 | 220 | 2.71 x 1.03 x 1.32 |  | Origin on the wall, middle of the top rail. 2.7 m wide, 1.3 m out |
| `awning_canvas` | 728 | 200 | 2.71 x 1.03 x 1.32 |  | The same, plain |
| `beer_crate` | 2,128 | 880 | 0.47 x 0.30 x 0.33 |  | Full of bottles |
| `beer_crate_empty` | 616 | 232 | 0.47 x 0.26 x 0.33 |  |  |
| `beer_crate_stack` | 6,104 | 2,456 | 1.01 x 1.10 x 0.41 |  | Four high, one beside |
| `dustbin_poly` | 816 | 399 | 0.50 x 0.57 x 0.45 |  | Household pail |
| `dustbin_street` | 526 | 190 | 0.90 x 0.89 x 0.68 |  | Old concrete refuse box with a wooden lid |
| `litter_basket` | 1,452 | 572 | 0.40 x 0.63 x 0.40 |  |  |
| `works_barrier` | 962 | 310 | 1.80 x 1.29 x 0.57 | `.glow` | With a red oil lantern |
| `works_sign` | 672 | 296 | 0.82 x 1.57 x 0.55 | `.glow` | With a red oil lantern |
| `works_board` | 278 | 74 | 1.10 x 1.63 x 0.34 |  | Notice from the invented builder |
| `scaffold_log` | 2,708 | 244 | 2.00 x 1.84 x 1.34 |  | Repeats every 1.8 m along x and 1.8 m up |
| `scaffold_steel` | 1,216 | 688 | 1.97 x 1.77 x 1.05 |  | Repeats every 1.829 m along x and 1.70 m up |
| `scaffold_screen` | 608 | 104 | 1.88 x 1.78 x 0.08 |  | Reed screen for one 1.8 m bay |
| `tram_island` | 460 | 120 | 4.00 x 0.21 x 1.50 |  | Refuge, 0.20 m high. Repeats every 4 m along x |
| `tram_island_end` | 640 | 284 | 2.10 x 2.12 x 1.50 | `.glow` | Joins a refuge at its x = -1; the nose faces +x |
| `tram_island_rail` | 512 | 204 | 2.10 x 0.89 x 0.11 |  | Put it at the refuge's middle at ground level: it stands on the 0.20 m top, at z +0.63 |
| `tram_stop_sign` | 514 | 174 | 0.62 x 3.03 x 0.55 | `.glow` |  |
| `advert_column` | 2,264 | 643 | 1.56 x 3.86 x 1.56 | `.glow` | Poster column, lamps under its crown |
| `post_box` | 1,024 | 467 | 0.50 x 1.39 x 0.50 |  | Round iron pillar box |
| `bicycle` | 3,974 | 1,748 | 0.57 x 1.02 x 1.89 | `.glow` | Black roadster, nose toward +z |
| `bicycle_green` | 3,974 | 1,748 | 0.57 x 1.02 x 1.89 | `.glow` | The same in green |
| `bicycle_delivery` | 6,186 | 2,672 | 0.57 x 1.06 x 1.89 | `.glow` | With a full beer crate behind |

## Rebuilding

```
python loaded_deck/tools/blender/paint_tokyo_street.py <fonts dir> loaded_deck/assets/models
blender -b --python-exit-code 1 -P loaded_deck/tools/blender/make_tokyo_street.py -- loaded_deck/assets/models
```

The painter needs NumPy and Pillow, and Japanese fonts from github.com/google/fonts (SIL Open
Font License; the names are at the top of the script). They are not kept in the repo.
Blender 5.2 or later. `--preview <dir>` renders every piece and a street at night;
`--only yatai,phone_box` renders just those, with their far versions. The build fails if a
piece reaches 8,000 triangles.

## What it is based on

- Red counter telephone of 1953, blue box telephone of 1955 and the cream steel box with a
  red roof of 1954: NTT West data book.
- Green and white striped boards behind signals: trafficnews.jp.
- Beer crates of about 40-43 x 28-38 x 14-17 cm: Edo-Tokyo Museum collection.
- Polyethylene pails from 1961, and street refuse boxes on their way out by 1964 as timed
  collection spread: eic.or.jp and excite.co.jp.
- Mercury lamps in Ginza from 1953, before the rebuilding of 1965-70: MLIT.
- Steel frame scaffolds made in Japan from 1953, with log scaffolds still common.
- Tram refuges 1.5 m wide for one side; poles buried a sixth of their length.
- Period photographs on Wikimedia Commons, looked at for proportions only. None is in the
  repo or in a texture.

**Estimates**: no exact drawings were found for the phone box, police box, traffic signal
and tram stop. Their sizes are judged from photographs.

## Checked

Loaded with the engine's own `loadGltfParts` and `TextureLibrary::build` on Windows (MSVC):
113 nodes, 3 layers, no flipped faces, no bad normals, no missing texture. Not yet seen in
the game itself.
