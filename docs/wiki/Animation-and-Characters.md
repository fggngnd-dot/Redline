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
  measured so feet don't slide.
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
  `--hair-strands N` sets how many (0 = the groom alone). Teo's own hair (`groom.py`) gathers in small and finger-wide locks, each its own shade; `hairview.py` draws it alone in a minute. **Clothes** (`ClothSim`) move with the body and the wind.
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
- **Mara** (`--player-pack mara`) is the second character from the same scripts, run with `REDLINE_PERSON=mara` (`tools/characters/sculpt/build.sh mara WORKDIR` runs them all)
  (`person.py`). Her sizes come from a survey of 85 women her height and age. She stands 1.70 m with narrower
  shoulders than the reference rig: the `build` line in her `.char` file (height, weight, shoulder width) sizes the player's rig. A `walk lady` line in
  her `.char` gives her the steps and hips of the captured "graceful lady" walk (`walk_lady`), with the arms of the everyday walk
  swung evenly and about two thirds of its legs and stride, which keep her planted feet from being dragged sideways. At a jog, someone shorter than the 1.78 m
  reference rig takes quicker steps to suit their legs, so the feet do not slip forward.
  A `contact_shadow off` line leaves screen-space contact shadows off her skin within a few metres of the camera, where they drew
  ragged patches under her hair and jaw (Direct3D 12; delete the line to have them back).
  A `lids 0.16` line is how far her upper lids rest down (0 open as sculpted, 1 shut); blinks and looking down go on from there.
  A `content 0.16` line lifts the corners of her mouth a little at rest. Standing, her weight sits further over one hip than Teo's.
  A `loose_hands 0.30` line curls her empty fingers further than the plain relaxed hand (more as she jogs; at ease the thumb and the fingertips stay nearly
  straight, so her nails show), `skin_lines 0` draws no fold lines round her mouth, nose and neck as she talks and smiles (1 for everyone else), and `clear_hem on` keeps her jacket outside the shirt and jeans under it, and the backs of her trouser legs
  outside her heels, as she moves (`findHem`, `findLegHems`, `keepHem` in `ClothSim.cpp`).
  `MARA_FACE=A` to `F` picks a step in her look when she is rebuilt (`person.py`); F is the one in the game.
  She wears a ribbed top, high-waisted jeans and an open black bomber jacket, all cut to her and draped by `clothes.py`.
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
