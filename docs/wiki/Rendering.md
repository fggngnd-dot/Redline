# Rendering

Two renderers sit behind one interface (`redline::Renderer`, `engine/include/redline/Renderer.h`):

| | Direct3D 12 (main) | OpenGL 3.3 (fallback) |
| --- | --- | --- |
| Where | Windows | Windows (`--opengl`), Linux, macOS, CI shots |
| Code | `engine/src/d3d12/` (HLSL in `D3D12Shaders.inl`) | `engine/src/gl/` (GLSL in `GLShaders.inl`, own GL loader in `GL.h`) |
| Shaders | Shader Model 6 via DXC, baked at build time into `bin\cache\d3d12-shaders` | Program binaries cached |
| Extras | DLSS, AMD FSR, Frame Generation, Reflex, DXR ray-traced shading (experimental), async pipeline library | |

`Graphics.h` opens the window with the best renderer that works: Direct3D 12 where it can, else
OpenGL. `--d3d12`, `--opengl` and `--require-d3d12` force one. Both renderers draw the same world from
the same data; a feature normally lands in both.

## What it draws

- **Physically based shading**: metal and roughness, PBR texture sets (colour, normal, and an "ARM"
  map of ambient occlusion, roughness and metalness), from photo-scanned CC0 sets, mipmapped and
  BC-compressed. Up to 256 texture sets in one array (`TextureLibrary::kMaxLayers`).
- **Materials** as a number on every vertex (`Material` in `Mesh.h`): facade, window, glass, skin, hair strands, car paint with clear coat, metal, car glass, lamps,
  signs, water, terrain (height-blended grass, rock and sand, triplanar rock on slopes), leaves, rain,
  ice, eyes, gems, rock, fur, neon and more.
- **Far facades** (`Material::Facade` boxes) have their windows painted by the shader. Once single
  windows get too small, each pixel takes the openings' exact share of it (a box filter over the rows
  and floors, `pulseCover`), so far buildings keep soft stripes of windows and floors, and their
  night lights, instead of sparkling between glass and wall as the camera moves.
- **Sun and sky**: cascaded shadow maps, a moving sun, sky and haze per region, volumetric clouds and
  the northern lights, an HDR pipeline with auto exposure and a filmic tone curve with a per-weather
  colour grade (`ColorGrade`).
- **Local lights**: point and spot lights (street lamps, headlights, shop windows), the nearest few
  dozen each frame, shaded like the sun. Distant lamps become light sprites.
- **Neon** (`Neon.h`): real bent glass tubes lit by gas or phosphor, with flicker and dead letters,
  streaking on wet roads.
- **Reflections**: a scene probe (a cube map of the street round the camera) plus screen-space
  reflections on Direct3D 12 for flat gloss (wet streets with puddles, water, polished floors, shop windows).
  Car paint, bare metal and car glass take the probe only: the screen-space march found the street and the
  car itself in blocky patches that slid over a curved body. The probe is read as blurred as the surface curves
  from pixel to pixel (a hull, a normal map's ripples), so polished metal shows a smooth sky, not blotches.
  Car glass is read the same way, never sharper than mip 1.5 and softened by five looks, so a bright
  patterned shop front doesn't come back as a hard checker over parked cars' windows.
  One face of the probe is redrawn a frame; after a cut or a teleport all six are redrawn, two a frame,
  with sky light standing in until they're in.
- **Ambient occlusion**: screen-space, or ray-traced on DXR cards (experimental). Its reach grows with
  distance and shrinks to crease size within a few metres of the camera, so a car's cabin from the driver's
  seat is shaded in its gaps and seams, not covered in soft dark speckle.
- **Post**: temporal anti-aliasing (or DLSS), motion blur, bloom, depth of field for cutscenes, lens
  effects, film grain, colour-blind filters, and full-screen effects the body system drives (blur,
  double vision, tint: `ScreenEffects`).
- **Skinned meshes** on the GPU (people, animals), with crowd LODs.
- **The 2D overlay** (`Overlay.h`): HUD, menus, map and phone are drawn as shapes and text into an
  `OverlayCanvas` in pixels, then composited last.
- **Blackouts** (`BlackoutArea`): districts whose power is out lose their street, window and sign
  lights.

## Getting it fast

- **Instancing** of repeated meshes, **packed vertices** (40 bytes on the GPU), **LOD cross-fades**
  (dithered) between detail levels.
- **Culling**: frustum, CPU occlusion against big occluders, and **virtual-geometry clusters**
  (`Clusters.h`): big static meshes cut into small pieces with bounds and normal cones, culled per
  piece on the CPU or, by default, on the GPU in two passes.
- **Shader and pipeline caches** (`DiskCache.h`, `ShaderBake.h`): every Direct3D 12 shader is compiled
  at build time, and the driver's pipeline library is saved, so launches don't stutter compiling.
- **AMD FSR** (FidelityFX Super Resolution, 3.1 or newer, whichever AMD's loader picks for the card)
  is the temporal upscaler where DLSS isn't running: GTX 10 cards (the GTX 1050 minimum), AMD and Intel cards, or an
  RTX card with DLSS off. It rebuilds the resolution scale's picture (Settings > Graphics > Resolution
  scale: 77%, 67%, 50%) from DLSS's own inputs (HDR colour, reversed infinite depth, motion vectors,
  exposure, jitter) and the passes after it run at the window's size as after DLSS, with the same
  contrast-adaptive sharpening. `cmake/Fsr.cmake` fetches AMD's signed DLLs and five MIT headers from one
  pinned commit of the FidelityFX SDK, each checked by SHA-256; nothing of it is committed. The DLLs are
  under AMD's binary licence, copied beside them to `bin/licenses/amd-fidelityfx/license.md`.
  `-DREDLINE_FSR=OFF` skips it, `REDLINE_NO_FSR=1` never loads it, `REDLINE_FSR_AUTO_EXPOSURE=1` lets FSR
  measure exposure itself, `REDLINE_FSR_SOFTWARE=1` allows it on WARP (the CI frame `night-wet-fsr`).
  Without it the resolution scale is temporal AA plus the sharpening upscaler, as before.
- **Variable rate shading** (Direct3D 12, VRS Tier 2: RTX 20 and newer, RX 6000 and newer, Arc; Settings >
  Graphics > Variable rate shading, on by default; `--no-vrs` for one run): before the scene pass a compute
  shader (`VrsRateCS`) looks at every 16-pixel tile of LAST frame's picture and motion and picks 1x1, 2x1, 1x2
  or 2x2 for it: halved across (down) where neighbouring pixels never differ by more than a threshold in
  brightness squeezed by the tile's own average, 2x2 where the picture moved 24 px or more. The solid world
  takes the image's rate; people (GPU and CPU skinned), crumpled cars, leaf and hair cards, eyes and mouths,
  glass, smoke and everything after the scene pass stay 1x1. GTX 10 cards and WARP draw exactly as before
  (`REDLINE_VRS=1` forces it on WARP, `=0` off). Tuning: `REDLINE_VRS_THRESHOLD` (0.035; higher = coarser)
  and `REDLINE_VRS_FAST_PX` (24). The log says `Variable rate shading on: ...` or why it is off.
- **DLSS** (Super Resolution, DLAA, Frame Generation 2x to 4x on RTX 50) and **Reflex** through
  NVIDIA Streamline, when the SDK was downloaded and the card supports it. DLSS's picture then gets
  a light contrast-adaptive sharpening (`Renderer::dlssSharpness`, 0.7), because far detail looks
  soft without it; `REDLINE_DLSS_SHARPEN=0` turns it off to compare.
  DLAA stays off by default: it draws about 2.25 times the pixels of Quality, roughly 60-70% more
  GPU time (an estimate, about 14 ms to 23 ms a frame up Sentinel Tower on an RTX 5060 Ti). It is
  there to pick in Settings > Graphics > NVIDIA DLSS, and the setting's note says what it costs.
  The jitter DLSS is told about is the picture's own shift (x right, y down): with glm's
  right-handed projection the offset added to it moves the picture left and down, so the default
  sign is `-1,1` (`REDLINE_DLSS_JITTER_SIGN` overrides it; the old `1,-1` gave a dotted, fuzzy
  picture). Smoke, flames, rain and snow write no motion of their own, so under DLSS they are drawn
  into a layer of their own at the render size and laid over DLSS's picture
  (`REDLINE_DLSS_PARTICLE_LAYER=0` keeps them in DLSS's input). Seen through glass, they then sit
  in front of its tint. The ray-marched smoke volumes are not in that layer: they go into DLSS's input
  with the scene, and the layer is dimmed by what the smoke lets through. Laid after DLSS, their
  half-size picture drew thin dark lines round every edge seen through smoke
  (`REDLINE_SMOKE_AFTER_DLSS=1` brings that order back, for comparing).
  At most 16 smoke volumes are drawn (`Renderer::pickSmokeVolumes`): the ones that look biggest, but
  one already drawn keeps its place against a newcomer that looks only a little bigger, and a newcomer
  fades in over half a second. (Re-sorted every frame, a street of burning cars drew whole segments of
  their columns popping in and out.) `REDLINE_SMOKE_PICK=plain` is the old cut, `REDLINE_SMOKE_PICK_LOG=1`
  logs how many swap each second. Nothing in that layer (or anything the lit shader draws) may be a NaN
  or past half-float range: bloom and local exposure blur one such pixel into black or white
  boxes, so the lit shader and the layer's overlay keep only finite light, and damaged cars never
  build a NaN corner or normal. The Windows CI frame `dlss-fx-poison` (`REDLINE_FX_POISON=1`: a
  flame past half-float range and a smoke puff glowing +Inf in front of Teo) fails when black
  boxes appear (`tools/ci/check_no_boxes.py`).
  Debug views: `--debug-view 2` (dev menu DEBUG > Indoors / outdoors view) paints surfaces flat red
  where they are lit as outdoors and green where a room's light takes over, with blue for the lamps
  the light grid lists there; `--debug-view 3` shows the ambient occlusion alone (Direct3D 12);
  `--debug-view 4` the meshes' own normals, `5` the normals the light uses (after flake and bump detail),
  `6` material colours (blue paint, yellow bare metal, grey plain, red lamp, cyan car glass, magenta the
  rest). The flat views get nothing laid over them afterwards (no reflection, shadow or bounce light).
  Indoors there are no sun contact shadows.
  To compare looks on a real card: `REDLINE_DLSS_PRESET=J|K|L|M` (NVIDIA's model for every mode;
  default is NVIDIA's pick, K for Quality), `REDLINE_DLSS_SHARPEN=0..1` and `REDLINE_DLSS_MIP_BIAS`
  (default log2(render / window width) - 0.5, about -1.08 at Quality).
- **Fire and smoke**: every fire (cars, fuel pools, explosions, buildings) draws its flames and its
  smoke column from Blender fire simulations baked into flipbooks (`tools/fire/README.md`). The
  smoke column is soft puffs facing the camera (draw flags 32 + 256 + 32768 with params.y < 0, its
  turn), each with its own size, speed and birth time. A puff has no outline of its own: its lumps
  and torn edges are cut from one field of rising turbulence in world space, so overlapping puffs
  merge into one column, lit on the tops that face the sun and orange underneath over the flames.
  Under a roof (`fx::setSmokeCeilings`) they roll out all round along it. A blast's fireball is the
  same puffs burnt from inside (params.z = 4 + heat): the shader cuts a temperature from the same
  field, so hot orange and yellow fold through dark soot in one ragged mass, white only at the core
  for the first few frames, and as it cools it becomes the blast's grey-brown cloud, which rises,
  spreads and drifts off for about 20 s. Burning pieces thrown by a
  blast trail thin ember streaks. When the frame's see-through effects run over the effect budget,
  `fx::effectDetail` thins smoke puffs, the optional flame cards round a fire and fireball puffs
  (far ones first) instead of the budget leaving things out at random. See-through effects multiply
  the colour target's alpha down to what still shows of the solid scene behind them, and the
  resolve's contact shadows, bounce light and (Direct3D 12) screen-space reflections only shade that
  share (so window frames, ledges and a tower's mirrored glass behind dense smoke don't show through
  it). Under DLSS the smoke's own layer leaves the ambient target alone, so the ambient occlusion
  doesn't cut dark shapes of the buildings behind it into the street. Where the sky is behind smoke, the colour target's alpha (cleared to 1) is the sky's share, and the Direct3D 12 composite lays the smoke over the sky and its clouds instead of drawing the sky alone; the sun-shaft haze behind a puff is hidden by it too. A puff's noise field can't give it cover past its round rim (it used to reach out to the straight edges of its card). `--debug-view 2` shows a smoke puff's lighting terms: red how much it faces the sun, green the lumps of its noise field, blue how much it faces up (all green indoors). Every screenshot logs what
  the see-through effects cost against the effect budget and the detail level. The heat shimmer card is drawn before the other see-through effects, since it
  shows a copy of the scene from before them. Effects closer than the near fade are measured to the
  card's box, not its bounding sphere. `--car-fires N` sets N cars burning at once.
- **Smoke volumes**: a blast's fireball, its grey-brown cloud (it hangs over the street for up to two
  minutes by the blast's size, rising slowly, drifting on the game's wind, flattening and thinning to a
  pale haze; in a pile-up older clouds go to one broad volume each) and dust skirt, the dust thrown off
  breaking buildings and outdoor fire columns are not cards: the game hands them to the renderer as
  soft balls (`Renderer::smokeVolumes`, `fx::setSmokeVolumeSink`), and a half-size pass
  (`GLSmokeShaders.inl`, `D3D12SmokeShaders.inl`, kept the same) ray-marches the 16 that look biggest (distance in their own radii, so a
  few dust puffs at the camera's feet don't push a blast's whole cloud off the list) through
  the volumetric clouds' own 3D noise, so each one's outline and inside are torn billows that roll
  upward and merge with their neighbours. They are lit by the sun through the smoke itself, by the
  sky from above and by their own heat (a fireball burns orange and yellow in its dense folds), and
  the composite lays them over the picture with nearer surfaces in front, as for the clouds (under DLSS they go on after DLSS, over the smoke and flame cards' own layer, so a card behind a cloud stays hidden in it). The
  march takes 16, 24 or 32 steps with Settings → Graphics → *Clouds*; `--no-smoke-volumes` or Dev
  menu → STRESS TESTS → *Smoke volumes* goes back to the puff cards. A card that cannot run the pass
  goes back to the cards by itself.
- **Texture filtering**: surface textures use 16x anisotropic filtering, so road paint, pavement and
  grass stay crisp at grazing angles; `REDLINE_ANISOTROPY=1..16` overrides it.

More on budgets and measuring on [[Streaming and Performance|Streaming-and-Performance]].

## Draw flags

`MeshInstance::params.w` carries bit flags that change how a mesh is drawn (horizon meshes that ignore
fog, see-through glass drawn last, soft smoke, on the city power grid, wild grass...). They are listed
next to `MeshInstance` in `Renderer.h`: check there before adding one, since several systems share
the bits.

## Adding a rendering feature

1. Put it behind the `Renderer` interface (a field, a setting or a draw flag), never behind a
   game-specific call.
2. Do it in both renderers if you can. If it is Direct3D 12 only, make the OpenGL path degrade
   gracefully.
3. Add a setting if it costs real time, and a dev-menu toggle so it can be compared live.
4. Add a README shot (`tools/readme/shots/*.txt`) and say in the pull request what was not tried on a
   real Windows GPU: CI only draws Direct3D 12 with the WARP software renderer.
