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
  sheets the wind sweeps past, and bounces up as splash mist; cars throw spray on wet roads.
- **Wind** by region (stronger in the mountains, on the lake shore and higher up) moves trees, grass,
  hair, clothes, flags and litter.
- **Sound** from real recordings: rain by surface, on the car roof and at the window, storm wind,
  thunder arriving late by the distance.
- Regional sky and haze, volumetric clouds and the northern lights.
- **Clear nights are clean**: on a dry, clear night the haze thins and lamp halos stay small and close
  to the lamp, so the street's blacks stay black. Rain, wet streets, snow, low cloud and fog bring back
  the thick, glowing air (`applyCloudFog` in `Weather.cpp`, `Environment::lampHaloStrength`/`lampHaloReach`).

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
