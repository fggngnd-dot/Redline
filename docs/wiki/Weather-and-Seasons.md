# Weather and seasons

![Downtown under a thunderstorm](../screenshots/latest/storm-downtown.jpg)

## Weather

`game/src/weather/WeatherSystem.h`, `game/src/Weather.cpp`.

- **Two layers, like a forecast**: each day has a kind of weather for the whole island (fair,
  overcast, showers, a rainy front, thunderstorms, a squall line, fog, lake-effect snow in the cold
  months, a tropical storm in late summer), and **storms are places**: a thunderstorm is a few
  kilometres across, grows, drifts with the wind and moves off.
- **Storm skies** close into one low, dark blue-grey dome. Green appears only under a strong supercell,
  the sky before a tornado, and nowhere else. Rain hides the distance by how hard it falls, comes in
  sheets the wind sweeps past, and bounces up as splash mist; cars throw spray on wet roads: a mist
  off each tyre that grows with speed and with how hard it is raining, left trailing behind the car.
- **Wind** by region (stronger in the mountains, on the lake shore and higher up) moves trees, grass,
  hair, clothes, flags and litter.
- **Sound** from real recordings: rain by surface, on the car roof and at the window, storm wind,
  thunder arriving late by the distance.
- Regional sky and haze, volumetric clouds and the northern lights.
- **Clear nights are clean**: on a dry, clear night the haze thins and lamp halos stay small and close
  to the lamp, so the street's blacks stay black. Rain, wet streets, snow, low cloud and fog bring back
  the thick, glowing air (`applyCloudFog` in `Weather.cpp`, `Environment::lampHaloStrength`/`lampHaloReach`).
- **Clouds you can fly through** (`weather/CloudSky.h`, `engine/src/Clouds.cpp`): fair-weather heaps of
  different heights with their own bases, decks, storm towers and cirrus, all real volumes.
  Every heap is a whole puff, rounded and lumpy underneath like on top (no flat ruler-line bases),
  and fair-weather fields mix three sizes the way real skies do (many small puffs for each mid heap,
  a few big ones; each grows about as tall as it is wide). Big heaps break into several towers, and
  their cauliflower lumps are lit and shaded over the whole face; fair-weather cloud stays bright and
  lets light through, storms stay charcoal. Some
  sunsets lay heavy low banks round the island. Inside a cloud, its outer part opens into clear
  rooms between dark and bright walls, and its heart is a white-out. Water beads on the lens (or
  windscreen) and streaks back at speed, the air buffets you, and the world below goes dull under
  the rush of air. Night clouds take the moon's light by its phase and height.
- Thunderstorms are thunderheads: a tower about as wide as it is tall (9-13 km across), built of
  stacked heaps leaning downwind, with an overshooting dome over its core; an anvil that grows out
  of its top at ~10-11.5 km, streams downwind and thins to fibrous ice at the rim; a broad, flat,
  dark base level with the cumulus round it, scud under it, and rain shafts from the base to the
  ground (a dark wall in the heavy core). A low deck can wrap the city with only the tallest
  towers standing out of it (snow brings one; `--low-deck A` forces it).
- Anything seen through cloud loses its sharp image: a little comes straight through, the rest
  arrives spread out, so street lamps under a deck turn into soft glows and vanish under thick cloud.
- Cloud screenshot flags: `--clouds C`, `--cirrus A`, `--cloud-banks A` (evening banks), `--low-deck A` (a low deck round the towers),
  `--into-cloud` (camera into the nearest cloud's edge), `--cloud-flight 0|1|2` (on a straight flight
  through a big cloud: entering, deep inside, breaking out), `--lens-water A [S]` (water on the lens).

## Seasons

The season clock (`weather/Seasons.h`) runs three ways (Settings → Gameplay → Seasons): the **real
date** (it is winter in Shy Town when it is winter where you are; the default), **fast** (a season in a
few in-game days), or a **fixed** month. A game day is 48 real minutes. The sun and moon follow Shy
Town's real latitude (`weather/SunPath.h`), so November evenings are dark by five.

- **Winter**: snow that falls, lies on the ground and on parked cars, gets packed into tyre ruts and
  plowed into kerb banks; tracks in the snow (never indoors or under a roof: `Simulation::coveredAt`
  asks the towers' and places' rooms, `indoorsAt`, then casts a ray up; rain and snow drops are not
  drawn inside a lit room either); road grip from slush and ice; harbours, the river and the
  lake's edges freezing over cell by cell; visible breath and steaming exhausts; Teo feeling the cold
  through a real heat balance of the body.
- **Spring**: the river's ice breaking up and jamming at its mouth, mud season in the country,
  blossom on the street trees.
- **Summer**: heat waves, mirage shimmer on the roads, opened hydrants.
- **Autumn**: turning leaves and early dark.
- **Holidays** (`weather/Holidays.h`) on a real calendar: Christmas lights, the river dyed green for the
  St. Patrick's parade, fireworks over the lake on the Fourth, Halloween, flags as real cloth.

![A blizzard downtown](../screenshots/latest/winter-blizzard.jpg)

Checks: `RedlineWeatherChecks`, `RedlineWinterChecks`, `RedlineIceChecks`, `RedlineColdChecks`.
Dev menu → WORLD has *Thunderstorm on me*, *Supercell on me* and the weather kinds.
