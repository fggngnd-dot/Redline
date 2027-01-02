# Controls

Keyboard and mouse, or an Xbox-style gamepad (menus, rebinding and play all work with one; rumble on
blasts and crashes). Every action below can be rebound in **Settings → Controls** (two keys and a pad
button each, hold or toggle per action, clash warnings, a left-handed layout). Settings live in
`%APPDATA%\Redline\settings.ini`.

## Default bindings

The table is generated from [`game/src/ui/Controls.cpp`](../../game/src/ui/Controls.cpp), so it always
matches the game.

<!-- generated:bindings -->

## Keys that aren't rebindable

| Key | Where | What it does |
| --- | --- | --- |
| **Left click** in the window | Any time | Grab the mouse so moving it looks around |
| **Esc** (Start) | Any time | Pause menu: resume, save, load, settings, controls, accessibility, quit |
| **~** (the key under Esc; Back + Start on a pad) | Any time | Dev menu (see below) |
| **M** | On foot or driving | The full map (pauses). Drag or W A S D to move, wheel or Q / E to zoom, right-click or Enter for a waypoint, Backspace clears it |
| **V** / **C** / **X** / **Tab** | Full map open | V tilts the map into 3D (right-drag turns it), C recentres on Teo, X drops or lifts a marker, Tab cycles MAP, BRIEF and PROGRESS |
| **Arrows, Enter, Backspace** (D-pad, A, B) | Phone out | Move, open, back. Backspace on the home screen puts the phone away |
| **I** | On foot | Body panel: habits, pocket, build, looks |
| **K** | On foot | The nearest person collapses (an ambulance comes): a test key |
| **Left Alt** (rebindable: *Boost*) | In a car, with the dev menu's VEHICLES > *Boost for cars* on | Boost: tap for a burst, hold to keep it going (testing) |
| **U** | In a car | Tap: the next radio station. Hold: the vehicle menu, with every station on its Radio page |
| **O** | Any time | Subtitles on or off (police radio, the call log, what the police know) |
| **N** | On foot, the time travel game | Take out the newspaper, or put it away (Left and Right turn to the day's own). See [[Changing the Past|Changing-the-Past]] |
| **W/S, A/D, Q/E, Shift/Ctrl, G, X/Z, P, B, R, Space** | At an aircraft's controls | Pitch, roll, rudder, thrust, gear, flaps, parking brake, speed brake, reverse, brakes. See [[Vehicles]] |
| **Shift/Ctrl, W/S/A/D, Q/E, G** | At a helicopter's controls (the Lacewing and the Helicopters-01 set) | Collective up and down (held), cyclic, pedals, wheels. See [[Vehicles]] |
| **W/S, A/D or Q/E, Shift/Ctrl, R** | At a blimp's controls (the Cumulus) | Elevator wheel, rudders, throttles, reverse pitch (held, throttles closed). See [[Vehicles]] |
| **Ctrl / Space** | At a submarine's controls | Dive (floods the tanks) / rise (blows them near the top); let go and she holds her depth. See [[Water and Wildlife|Water-and-Wildlife]] |
| **Y** | Aboard an aircraft | At the controls: hand them to the crew's pilot. In the cabin, in the air: ask the pilot to fly you round Kaskaw. See [[Vehicles]] |
| **F** | At a small aircraft's door (the Zephyrine, the Whinchat, the Goldcrest, the Lacewing and every other helicopter, the Cumulus) | Climb aboard into the pilot's seat; in the air F moves between the controls and the cabin, stopped on the ground it climbs out. See [[Vehicles]] |
| **Y** | In an RV or coach you can walk about in | At the wheel: a driver takes over and drives on round town while you get up into the back. Inside while they drive: stop, or drive on. **F** at the wheel takes it back. See [[Vehicles]] |
| **F** | By a towed trailer's coupler, the rig standing | Unhitch it: it stands on its jack (back the pickup onto it to hitch it again). F at a Pop-Top's front, unhitched: set it up for camp, or pack it down for the road. See [[Vehicles]] |
| **F**, **Left / Right** | Inside an RV, a coach or the Duchess | F at the door, a seat, a bed, a locker or the wheel: open, sit, lie down, open it, drive (F again gets up). F at a double-decker's stairs: up or down them. Sitting on a bench or a row of seats, Left / Right shifts you over. See [[Vehicles]] |
| **I/K, Q/E, T/G**, with **Shift** for three more | At a working machine's controls (excavator, dozer, loader, crane...) | Its levers: lift, swing, reach, then tilt, second swing, second reach. The machine's own list shows on screen for 10 s after you get in. See [[Vehicles]] |
| **1** / **2** / **3** | Mission choice | Pick an answer before the bar runs out (D-pad on a pad) |

## Function keys (testing)

| Key | What it does |
| --- | --- |
| **F1** | Wireframe on or off |
| **F2** | Shadows on or off |
| **F3** | Generate a brand-new random world |
| **F4** | Freeze streaming (fly up to see what is loaded) |
| **F5** | Jump to the next town or landmark. **Shift+F5**: the start of the next expressway or highway |
| **F6** | Wet streets on or off |
| **F7** | Next time of day: noon, golden hour, dusk, night |
| **F8** | Reflections on or off |
| **F9** | Anti-aliasing on or off |
| **F10** | Traffic and pedestrians on or off |
| **F11** | Quicksave (rebindable). **Shift+F11** twice: load the quicksave. See [[Saving and Progress|Saving-and-Progress]] |

F12 does nothing in the game on purpose: Windows turns it into a debugger break.

## First person

Press **V** (rebindable: *Camera: first person / behind him*) to see from Teo's own eyes on foot, and V again to
go back behind him. **Settings → Gameplay → Camera** has the same choice (*Camera view*) and its own
*First-person field of view* (72 by default). Started with `--first-person` for testing.

- It holds on foot, swimming (your eyes at the waterline) and on ladders. Knocked down, getting up or hiding, the
  camera eases out behind him and comes back to his eyes once he's on his feet; the death and arrest camera is
  the same one as behind him.
- The view sits between his eyes and his body turns with it: he walks, strafes and backs up facing where you look.
- His head, hair and anything worn on it (masks, headphones, night vision) are left out of that view only, so
  looking down you see his chest and arms, and his shadow on the ground is the whole of him, head and all.
- Aiming a pistol, SMG, rifle, shotgun or launcher brings its sights up to his eye: you look straight down them,
  both hands on the gun, and the shot goes where the sights point (the aim is taken from his eye, not his chest).
  The kick pushes the gun back and up into the view.
  Each fist closes round its grip: the shooting hand's index along the frame, the support hand round it on a
  pistol or under the handguard on a long gun.
- A scope, binoculars and seats with their own eye view (tandem cockpits, jump seats) keep their views.
- In a car, on a bike or at a boat's helm, first person is the view from his eyes in the seat: the wheel, his
  hands on it and the dash with its live speedometer and rev counter. The mouse turns his head (up to 135 degrees
  either way); leave it alone while moving and the look eases back ahead. Aircraft keep their own seat views.
  Getting in or out by the door, the view stays at his eyes and turns with him: climbing out he looks at the
  opening first, then out at the street as he stands up, and on his feet the view carries on from there. He ducks
  under the door's top as he goes (low cars too), so his head no longer slides through the roof rail.
  His fists close round the rim of that car's own wheel, and round a bike's or a quad's grips (on a bicycle the
  middle of each rubber grip, or the brake hoods on drop bars). At a boat's helm they close round the wheel's rim;
  on a tiller boat he turns at the waist to hold the tiller's twist grip.
- Pictures: `--first-person-look YAW PITCH` starts in first person held at that look (yaw from the way he faces),
  in a seat too.
- Behind him, where there's no room to stand the camera back (a stairwell, a wall right behind him, thrown into a
  corner by a blast) it goes to his eyes for a moment, with his head left out as in first person, instead of
  ending up inside his head and shoulders; it backs out behind him again once there's a metre of room. The walls
  are looked for from his pelvis out, so a body thrown against a wall or under a stair doesn't put the camera on
  the far side of it. `--camera-look YAW PITCH` holds the camera behind him at that look (pictures).

## Fly camera

Press **\\** (backslash; rebindable) to fly, and again to land on the ground (or roof) under the camera. It was
on V before first person; an older settings file has it moved for you.

| Key | What it does |
| --- | --- |
| W A S D | Fly |
| E or Space / Q or Ctrl | Up / down |
| Shift (hold) | 5x faster |
| Mouse wheel | Change flying speed |

To cross the map fast: \\, hold Shift, scroll the wheel up, then \\ to land.

## The dev menu

**~** opens it while playing. **Q / E** switch tabs (they wrap onto a second row when there are many), arrows or the mouse pick, **Enter** presses,
**R** resets a value, **~** or **Esc** closes.

| Tab | Useful things in it |
| --- | --- |
| **TELEPORT** | Any town, landmark or wild-country place; back to the start; fly camera here; the vehicle showroom and back |
| **VEHICLES** | Every vehicle, one list per class (Compacts, Sedans & wagons, Sports cars, Muscle, Supercars, Classics, SUVs & off-road, Pickups, Emergency, Taxis & buses, City & service, Construction & work, Military, Semi trucks, Trailers, The Collection, Special...), each with its own spawn button; put me in the last pick on the road; drive a semi with a trailer; *Boost for cars* (testing: the **Boost** key, Left Alt unless you change it under Settings > Controls > In vehicles, shoves the car you drive forward; a tap is a burst of about a second, holding it keeps it going; off each time the game starts); bicycles and scooters; boats off Navel Pier; the vehicle showroom (go there, go to one row, put every vehicle back, leave) |
| **SPAWN** | Animals, every species in a row, every weapon, infinite ammo, range dummies, a hunting licence, crates |
| **PLAYER** | God mode, infinite stamina, no injuries, no addiction or sickness, max cores, heal, HUD test pattern, test hits |
| **STORY** | Start any mission, new story, give up, autoplay a mission, reload mission files, forget story flags, autosave |
| **WORLD** | Time of day and time scale, weather (thunderstorm on me, supercell...), wet streets, traffic / people / wildlife, blackouts and substations, neon wall here, freeze streaming |
| **STRESS TESTS** | Fly-through benchmark, heavy shootout, car pile-up, body pile-up, explosion chain, night rain with every light on, occlusion and cluster culling on / off, crash test, clear world |
| **DEBUG** | Shadows, reflections, bloom, ambient occlusion, wireframe, scene probe, performance stats (draws, CPU and GPU ms per pass, clusters, occlusion) |

Other tabs come with their systems (street dice, gig jobs and more).

## The title bar

While you play, the window's title bar shows the frames per second, the county and town you're in,
what you're doing (on foot, in the air, ragdolling, or the car with its speed, gear and rpm), how many
world chunks are loaded and how much video memory they use, triangles drawn and props around.
