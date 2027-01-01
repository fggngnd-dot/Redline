# Animation and characters

## Skeleton and clips (engine)

| Header | What it does |
| --- | --- |
| `anim/Skeleton.h` | **Skeleton v2**: the 14 physics bones of `physics/Humanoid.h` plus 38 detail bones that only animation and drawing use (fingers, twist helpers, face), 52 in all, laid out like the Mixamo and MakeHuman game skeletons |
| `anim/MotionClip.h` | Motion-captured movement (`.rmc` clips in `assets/motion/`), retargeted offline from the CMU Graphics Lab Motion Capture Database by `tools/mocap/` |
| `anim/PoseBlend.h` | Putting poses together: layers with bone masks (arms texting over a walk), additive poses, inertialization (smooth hand-overs without crossfade mush) and two-bone IK (hands on a wheel, feet on the ground) |
| `Skinning.h` | Skinned meshes whose vertices follow several bones by weight; skinned on the GPU in play, with an animation LOD for crowds |

## Motion in the game

- **Locomotion** from real mocap walk and run cycles, cut at the heel strike, with speed and stride
  measured so feet don't slide. A foot that comes down stays where it landed until the stride lifts it
  (`Player::lockFeet`: the leg bends to reach it), so setting off, stopping and turning don't skate;
  `RedlineMovementChecks` measures foot slide, pops and hip jerk through every move
  (`REDLINE_NO_FOOT_LOCK=1`: without the locks).
- **Street life**: benches, phones, coffee, smoking, arguments, buskers, workers, dogs, from 89 clips
  (`game/src/motion/`, `Ambient.cpp`).
- **Active ragdolls** (`motion/ActiveRagdoll`): a shoved, shot or hit body becomes physics with muscles
  that still try to stay up, brace and protect the head, then gets up (`motion/GetUp`).
- **Hands, climbing aboard, emotes**: grips, getting into boats and vehicles, the emote wheel.
- **Fighting poses** (`fight/FightPose`), **gun poses** (`combat/WeaponPose`: arm IK on the weapon),
  **stealth poses**, **wound poses**, **dice and gear poses**, each built on the same layers and IK.
- **Hair** (`HairSim`): guide bones on springs that swing, catch the wind, soak in the rain and get
  messy. **Strand hair** (`HairStrands`): up close, the player's hair is ~40,000 real strands grown
  through the groom (guides traced from the scalp, clumped children, uneven ends), drawn as
  camera-facing ribbons a few hairs wide and lit with Marschner's three lobes (glint, light through,
  coloured second highlight); lashes and brows are strands too and blink and frown with the face.
  `--hair-strands N` sets how many (0 = the groom alone). At load a sculpted scalp is settled and groomed
  (`OwnBody.cpp`: a hairline that thins over 5-12 mm, ends of uneven length, strands gathered into
  locks that share a shade, a few strays; `REDLINE_HAIR_GROOM=0` off), and as it swings its ends slide
  over the head rather than standing up off it (`RedlineCharacterChecks` measures both). Teo's own hair (`groom.py`) is a longer top swept to his left over short sides, with a broken fringe, and gathers in small and finger-wide locks of uneven length, each its own shade; `hairview.py` draws it alone in a minute, and `regrow_scalp.py` grows it again inside his finished pack (no sculpt files or Blender needed). **Clothes** (`ClothSim`) move with the body and the wind.
- **The shoulder camera** (`game/src/ThirdPersonCamera.*`) pulls in when something is behind Teo: walls
  and props, cars and wrecks, and the kerbside dressing that has no collision so cars can mount the kerb
  (parking meters, newspaper boxes, mailboxes, bike racks: `streetDressingSweep` in `StreetProps.h`).
- **The cinematic camera** (`game/src/camera/`): lenses, a camera operator's springs, cuts that keep
  the 180-degree line, action beats that cut to a building coming down, camera shake by distance.

## Characters

- **Teo Marisol**, the one hero, plays in his sculpted body (`assets/characters/teo2`, below) by default.
  `--player-pack teo` plays the older Teo, built in Blender headless by `tools/characters/build_character.py`
  from `teo.json` on the MakeHuman / MPFB base: his own shape, face and body maps, hair groom,
  wardrobe garments with their own atlases, and tattoos. That pack stays: street people wear its clothes
  when the `street` wardrobe is missing. The outputs are committed in
  `assets/characters/teo/`, so the game never needs Blender. How to rebuild:
  [tools/characters/README.md](../../tools/characters/README.md).
- **Teo's sculpted body** (`teo2`) has his clothes as part of his own mesh, so `--outfit`, changing
  clothes and haircuts don't change him yet. Past the nearest shadow cascade his shadow comes from a
  3.5 cm copy made of his own vertices. At the play camera he is drawn as a **light body**
  (`game/src/BodyLod.cpp`): the same vertices, fewer of them (about 152k of his 371k triangles, the
  surface within 2 mm, eyes, hems and cuffs exact), with every tenth hair strand drawn ten times as
  wide (the strands are thinner than a pixel there, so each covers its share of the pixel and the
  hair looks the same), and without the brow and stubble hairs the shaders already hide that far off.
  Only it is skinned, moved and painted on the CPU. The full body comes back once his head is over
  400 pixels a metre on screen (cutscenes, close-ups, the selfie camera, first person, the play
  camera on a big screen). `REDLINE_TEO_BODY=full` or `light` pins one, for comparisons. His
  CPU work (skinning, clothes, face, eyes, rain/dirt/blood, skin detail, packing the vertices) runs
  as one job on a task thread (`game/src/CpuBody.h`) while the main thread builds the rest of the
  frame; the main thread only hands the packed vertices to the graphics card before drawing. The
  same job is meant for street people close enough to need it. It is sculpted from
  nothing in Python (`tools/characters/sculpt/`), with no base model: head, body, skin maps, hair grown
  strand by strand, and garments. When a pose bunches his jacket up, folds rise across the cloth there
  and go as he straightens (`updateFolds` in `game/src/ClothSim.cpp`). His combed hair keeps its shape in a breeze; from about 5 m/s the wind gets under it and lifts it. His teeth and tongue carry how
  much light gets into the mouth, so nothing behind him lights them through his head.
  Indoors, everyone's strand hair is lit by the ceiling lights strand by strand and eyes mirror those lights;
  in the shade, light scattered between the hairs keeps dark hair its own colour.
  His jeans carry worn creases (`creases` in `tools/characters/sculpt/wardrobe.py`): hip whiskers, honeycombs behind
  the knee and folds stacked over the shoe, raised in the cloth and faded along their ridges.
  His jacket hangs in drawn folds too (`slack`, same file); its knitted band runs smooth round him, and the moving folds leave knitted cuffs and bands alone.
- **The street people**: 40 passers-by sculpted one by one with the same scripts as Teo (`tools/characters/sculpt/`,
  `people.py` lists them, `build.sh` rebuilds one), each with their own face, build, hair and sewn clothes, sharing body,
  limb, hand and garment maps from `kit-men/` and `kit-women/`. Their packs (about 1 GB) live in the private
  Redline-Characters and are fetched when the game is configured (`cmake/CharacterPacks.cmake`); without them the older
  crowd is drawn. `assets/characters/crowd.txt` says which everyday look each one replaces (with their sex, age and how
  they dress), and each gets a skeleton of their own size from the `build` line of their `.char` (height, weight,
  shoulder width). Other `.char` lines: `walk lady` (the captured "graceful lady" walk), `lids` (how far the upper lids
  rest down), `content` (mouth corners lifted at rest), `loose_hands` (empty fingers curl a little more), `skin_lines 0`
  (no fold lines round the mouth as they talk), `clear_hem on` (jacket kept outside the shirt and jeans, trouser backs
  outside the heels: `findHem`, `findLegHems`, `keepHem` in `ClothSim.cpp`), and clear glasses lenses drawn as glass
  (`OwnBody.h`). Up close (within 16 m, the nearest 8) they are drawn as a middle copy made of their own vertices
  (`makeBodyLod`, surface within 3 mm, eyes whole), within 10 m, and as the full sculpt only once the head is over 400
  pixels a metre on screen; a light copy to 30 m, a coarser one beyond. Short of the full sculpt their strand hair keeps
  every fourth strand, drawn four times as wide (instance flag 524288), so it covers the same: altogether the street
  draws no more triangles than with the older crowd. Their faces, scalps, skin and clothes share texture sets, nine to
  a set at full texture quality (four below it; `TextureLibrary::addToAtlas`, their coordinates moved into their cell), so
  they add about 27 sets (about 290 MB at 2048 px) instead of 107; eyes and tiling weaves keep a set each
  (`REDLINE_NO_PEOPLE_ATLAS=1` turns it off, `REDLINE_PEOPLE_ATLAS_GRID=2|3|4` forces a grid). `REDLINE_STREET_ONLY=1` fills the street with nobody else, for testing.
- **The emergency services, sculpted**: 11 people in 16 outfits from the same Redline-Characters packs, made with the
  same scripts: patrol officers (`officer_m1`, `officer_f1` and a sergeant, `officer_m2`), paramedics (`medic_m1`,
  `medic_f1`), firefighters in turnout gear (`fire_m1`, a lieutenant, and `fire_m2`), SWAT (`swat_m1`, `swat_m2`) and
  detectives (`detective_m1`, `detective_f1`). `assets/characters/responders.txt` says which uniform each wears
  (`pack female older look`, the look being a `ResponderLook` name such as `OfficerMale`); they only ever turn up on
  duty, never as passers-by, each on a skeleton of their own build, and the uniform's old colours stay for what a
  witness or the radio says. A line ending `winter` is that look's cold-weather outfit (the officers' jackets, knit
  caps and gloves), worn from cool weather down (`DressTier::Cool`); `_winter` and `_station` folders read the first
  outfit's face maps through `../`, so the folders stay together. SWAT crew every other car of a five-star manhunt
  ("tactical teams are rolling"); detectives wear their own clothes (without their packs: an office look from the
  crowd, as before); firefighters answer a call that turns out to be no fire in station wear (`fire_m1_station`,
  `fire_m2_station`). In the past (time travel) a sculpted responder goes back to the painted uniform the period dresses.
  Without the packs every one of these looks keeps its painted uniform.
  Each look's close-up copies on the GPU are let go once nobody has worn them near by for 20 s, so walking past all
  40 doesn't leave about 1.1 GB of full bodies in video memory (`REDLINE_CROWD_COPY_SECONDS=S` changes the wait, a
  negative one keeps them).
- **Shy Town's people** are built from MakeHuman targets (CC0) with many body shapes, faces, skin tones
  and outfits; crowds get cheaper LODs far away.
- **The past dresses for the past**: in the time travel game, people in the years before 1966 wear real
  1950s garments (`timetravel/PeriodClothes.cpp`): suits and fedoras, shirtwaist dresses, saddle shoes,
  overalls, and overcoats in winter, chosen by age, work and weather. They are cut in code by
  `tools/characters/period/`; the sources are in [SOURCES.md](../springfield/SOURCES.md). The crime
  game's old Shy Town dresses the same way, by its own years: in the 1920s nearly every man in a hat
  (fedora, cap or bowler) and no fifties girls' fashions; in 1871 no prints, overcoats and mantles
  over suits, and women's hair worn long.
- **Looks are not cosmetic only**: clothes, hair, tattoos and grime change how people and the police
  read Teo (see [[Teo's Life|Teos-Life]]).

## Rules

- Mocap only from properly licensed sources (CMU's database here; licensed clips that may not be
  redistributed are kept out of this public repository).
- No AI-generated faces, bodies or textures. Faces and skin come from MakeHuman's CC0 data and our own
  Blender work. See [[Assets and Sourcing|Assets-and-Sourcing]].
