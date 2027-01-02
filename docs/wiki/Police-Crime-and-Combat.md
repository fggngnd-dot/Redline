# Police, crime and combat

![The 1st District police station](../screenshots/latest/police-station.jpg)

## The police only know what they're told

`game/src/services/`. Nobody knows what Teo did until somebody calls it in.

- **Witness calls.** People who see a crime (or only hear shots) call 911. Someone close sees much more
  than someone across the street; someone who only heard shots knows nothing. Each caller gives a
  **description** (sex, build, hair, clothes, weapon, the car's make, colour, damage and partial
  plate, which way you went) and every detail fades on its own clock. Change clothes or cars and
  officers may walk right past you (`Wanted.h`).
- **Real stations, finite units** (`Stations.h`, `Services.h`). Every police car, ambulance and fire
  engine leaves its own station and drives the whole way through traffic, by the quickest route. A
  district station has a few cars; units tied up at one call can't answer the next, so help comes from
  further away.
- **Heat** ramps up: small crimes add up to stars, a shooting is 3 at once, shooting at officers 4 or 5,
  with more cars each star. Stars fade only once the police lose you.
- **Police dogs** (`K9.h`) follow the footsteps you actually walked; scent fades with time, rain and
  wind and breaks where you got into a car or the water. **Air One** (`AirSupport.h`), the one police
  helicopter, spools up, flies out and goes home for fuel. **Pursuit tactics** (`PursuitTactics.h`):
  PIT manoeuvres, spike strips and roadblocks. At the top of the scale the National Guard comes out.
- **Traffic law** (`TrafficLaw.h`), modelled on Illinois: speeding, red lights, a phone in your hand.
  Pull over for the dash-cam stop and take the ticket, or floor it.
- **The radio** (`DispatchRadio.h`, `RadioScript.h`) says it like a real dispatcher: the crime, the
  corner, every detail the witnesses gave, units responding, pursuits, shots fired, in custody. Real
  radio key-ups, static and squelch; the words show as subtitles until real voice takes are recorded.
- **The 911 room** at the 1st District station can be taken off the air, and **payphone decoy calls**
  pull cars away from where you really are.
- **Detectives** (`investigation/`) work crimes after the fact: statements, evidence, crime-scene tape,
  case files that can be pinned on Teo later.
- **No icons over heads.** Awareness shows as a glow round the edge of the screen toward whoever it
  is, strongest for those behind you: police nearby flash red and blue, anyone suspicious of you or on
  the phone to 911 glows yellow, and an arrow points to whoever just hurt you (red for gunfire, yellow
  for fists, bats and bites). See `game/src/hud/Hud.h`.

### The police in old Shy Town

In the crime game's past (the hidden time car) the police answer by year (`services/Services.h`):
before 1881 there were no patrol wagons, so a call brings two patrolmen running in on foot from about
85 m away (`ServiceUnit::onFoot`), and there are no roadblocks or traffic stops. Dogs and the helicopter
come from 1960, radar speed traps from 1955 and spike strips from 1990. Checked in
`tests/TimeTravelChecks.cpp` (the beat police check).

## Combat

- **Weapons** (`combat/`): pistols, SMGs, rifles, shotguns, melee, thrown explosives, built in code at
  real size; aim with the right mouse, fire with the left, a weapon wheel on **Tab**. Bullets do what
  they do to the street, props, cars (holes, glass, tyres, fuel tanks) and people. The rocket
  launcher's back-blast comes out of the back of the tube as soft grey smoke that hangs for a few
  seconds, and the rocket leaves a soft smoke trail; smoke and sparks right at the camera fade out
  so they never fill the screen. The rocket goes off against whatever it
  hits, however close: fired point-blank at a wall, the blast catches Teo too. Bullets and rockets also stop at
  far traffic that has no physics body yet (cars past about 105 m are only drawn): the car they hit
  becomes a real one, so the blast wrecks it instead of the rocket flying through. Reloading it, Teo brings the tube down across his waist, draws the next
  rocket from the pouch at the small of his back, lines it up and slides it into the muzzle.
- **Hand-to-hand** (`fight/`): martial-art styles with combos, kicks, knees, elbows, throws, clinches
  and the ground game; blows measured against real impact data decide what they do to the head, the
  liver, the legs and balance. Brawlers grab guns, disarm, and dropped guns can go off. An eye
  swollen shut (or full of blood) shades that side of the screen with a soft fade until it heals,
  about half a game day; the hospital treats it at once.
- **Wounds** (`damage/`): where a person is hurt and how badly, bleeding, limping, crawling, bleeding
  out; ambulances can save them. **Gore** (`gore/`) is adjustable: off, reduced or full.
- **Stealth** (`stealth/`): everyone with eyes has a detection meter that fills while they can see
  you doing something worth noticing; sneak, hide, take down from behind, avoid cameras, cut the power
  to a district.
- **Wasted** holds on the aftermath, then the hospital (wounds stitched, face iced) and a bill.

Checks: `RedlineServicesChecks`, `RedlinePursuitChecks`, `RedlineTrafficStopChecks`,
`RedlineFightChecks`, `RedlineGoreChecks`, `RedlineStealthChecks`, `RedlineInvestigationChecks`.
