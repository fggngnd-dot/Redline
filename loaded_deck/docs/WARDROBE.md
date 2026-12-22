# The 1964 wardrobe (deck64)

Twenty garments cut, draped and painted in Blender by our own scripts, in the same
format as Redline's `teo` wardrobe. They are fitted to the MakeHuman bodies the
game already uses, and move with them in every pose.

| Garment | Bit | Kind | Dye | What it is |
|---|---|---|---|---|
| `shirt` | 0 | tee | yes | White dress shirt, turn-down collar, cuffs |
| `tie` | 1 | tie | yes | Narrow tie, 5.5 cm at its widest |
| `bowtie` | 2 | tie | yes | Bow tie |
| `trousers` | 3 | jeans | yes | Suit trousers, pressed crease |
| `waistcoat` | 4 | bomber | yes | Croupier's waistcoat |
| `jacket` | 5 | bomber | yes | Two-button suit jacket, 6.4 cm lapels |
| `barman` | 6 | bomber | yes | Barman's white jacket |
| `student` | 7 | bomber | **no** | High-collared black school uniform, five brass buttons |
| `raincoat` | 8 | jeans | yes | Men's belted raincoat |
| `workshirt` | 9 | tee | yes | Labourer's shirt |
| `worktrousers` | 10 | jeans | yes | Wide work trousers, gathered at the calf |
| `shoes` | 11 | trainers | yes | Black leather lace-ups |
| `tabi` | 12 | trainers | yes | Split-toed work boots |
| `fedora` | 13 | hat | yes | Felt hat, narrow brim |
| `cap` | 14 | hat | **no** | Peaked police cap, invented badge |
| `blouse` | 15 | tee | yes | Office lady's blouse |
| `skirt` | 16 | jeans | yes | Pleated skirt to the knee |
| `dress` | 17 | jeans | yes | Sheath dress to the knee |
| `raincoat_w` | 18 | jeans | yes | Women's belted raincoat |
| `pumps` | 19 | trainers | yes | Low pumps |

The two marked "no" are painted in their real colours, because a dye multiplies the
whole garment and would tint the brass. Leave their `outfitTint` at white. The dye
is sRGB, and the cloth underneath is a light neutral, so give the colour you want to see.

## Using it in the game

The loader only knows packs in `assets/characters/`, by a fixed list of names, and
insists that every pack has skin. This pack has clothes only, and the build copies it
to `assets/deck/characters/deck64`. So it needs one small change to Redline's loader,
kept here as a patch and **not applied** on this branch:

```
git apply loaded_deck/tools/characters/wardrobe-loader.patch
```

It adds `sandbox::addCharacterPack(name, folder)`, lets a pack be a wardrobe only, and
changes nothing for Redline itself. Then in `People.cpp`:

```cpp
void People::registerTextures(redline::TextureLibrary& lib)
{
    sandbox::addCharacterPack("deck64", "deck/characters/deck64"); // before the textures are registered
    sandbox::registerHumanTextures(lib);
}
```

and in `lookOf`: `c.wardrobe = "deck64"; c.outfit = {...}; c.outfitTint = {...};`
(one tint per garment, in the same order). Set `coatLength` to 0 for everyone, or the
old painted coat is drawn as well. `tools/characters/deck64_outfits.txt` has twelve
complete outfits with dyes that have been checked in every pose. Suggested:

| Dress | Outfit |
|---|---|
| SuitGrey, SuitNavy, SuitBrown, SuitOld, Salaryman | shirt, tie, trousers, jacket, shoes |
| DinnerJacket | shirt, bowtie, trousers, jacket (ivory), shoes |
| Croupier | shirt, bowtie, trousers, waistcoat, shoes |
| CroupierLady | blouse, skirt (black), pumps |
| Barman | shirt, bowtie, trousers, barman, shoes |
| Guard, Officer | shirt, tie, trousers, jacket, shoes; the Officer adds cap |
| SalarymanCoat, OldMan | shirt, tie, trousers, jacket, raincoat, shoes, fedora |
| Labourer | workshirt, worktrousers, tabi |
| Student | trousers (near black), student, shoes |
| LadyWine, LadyTeal, LadyIvory | dress, pumps |
| OfficeLady | blouse, skirt, pumps |
| LadyCoat | dress, raincoat_w, pumps |

Wear the men's garments on men and the women's on women: `blouse`, `skirt`, `dress`,
`raincoat_w` and `pumps` were draped on the women's body, everything else on the men's.

## Rebuilding

1. Apply the patch above, then build the target `WardrobeProbe` (it is not part of a
   normal build). It is a console tool: no window, no sound.
2. `WardrobeProbe bones bones.txt` writes the bodies' bones in every pose.
3. `blender -b --factory-startup -P loaded_deck/tools/characters/make_deck64.py -- human=<bin>/assets/human bones=bones.txt out=loaded_deck/assets/characters/deck64 cache=<folder>`
4. `WardrobeProbe worn deck64_outfits.txt <folder>` dresses everyone through the game's own loader.
5. `blender -b --factory-startup -P loaded_deck/tools/characters/check_deck64.py -- worn=<folder> outfits=deck64_outfits.txt pack=loaded_deck/assets/characters/deck64`
   looks at each person from ten sides in every pose and reports what clips.

Where things are, in `tools/characters`: `dk_cut` and `dk_form` cut the patterns,
`dk_drape` hangs them, `dk_trim` adds collars, lapels and buttons, `dk_dress`,
`dk_dress_more` and `dk_feet_hats` are the garments, `dk_paint` the fabrics, and
`dk_export` attaches the cloth to the body and writes the files.

The order of `ORDER` in `dk_dress.py` is the bit order above. Add new garments at the
end, and rebuild the whole pack when you do: every garment lists the ones that cover it.

## What was checked, and what is still rough

Twelve outfits were dressed by the game's own loader and looked at from ten sides in
17 poses (standing, walking, running, dealing, talking, sitting, holding an umbrella,
hands up). On average 0.02% to 0.25% of the visible picture is flagged per outfit, and
0.5% for the office lady. In close-ups, what is flagged on dresses and blouses was
the neck above the neckline, which the check cannot tell from clipping.
None of this has been seen inside Loaded Deck itself yet.

Still rough: a small pleat stays at the front of the women's raincoat underarm;
shoulders look a little full when the arms hang straight down; and in a run, up to about
0.2% of a man's picture shows trousers or skin through his jacket. The cloth has
looseness values for swinging hems, but People.cpp passes no cloth rig, so hems do not
swing yet.

## Lighter versions

Every garment has a second version named `<garment>_far` (`jacket_far`), with the same
bit, dye and textures and 12% to 26% of the triangles (`dk_lod.py`). Linings, cuff
buttons and shoelaces are left out; lapels, collars, pockets and buttons stay. They are
for people about 4 m to 12 m away, between the full body and the `simplifyBody` one.

| Whole person, triangles | full | `_far` |
|---|---|---|
| Suit | 68,091 | 36,738 |
| Suit and raincoat | 71,370 | 37,232 |
| Labourer | 60,813 | 35,438 |
| Sheath dress | 72,496 | 53,890 |
| Office lady | 87,754 | 54,908 |

Most of what is left in the `_far` column is skin and hair, which these do not touch.
Up close, a man's white shirt cuff shows below the raincoat sleeve where the full version
shows the lining. They passed the same clipping check as the full versions.
`tools/characters/people-middle.patch` adds the step to People.cpp.

## Where it comes from

Everything is made by these scripts. There are no photographs, no scans, no real brands
and nothing AI-generated. The bodies are MakeHuman's (CC0). The proportions come from
reading about the period: vintagedancer.com and gentlemansgazette.com on 1960s suits,
LACMA's 1963 suits, villagehatshop.com on brims and crowns, ivy-style.com on lapels and
ties, and Wikipedia's article on tobi trousers.
