# The vehicles

Nine vehicles for Tokyo, September 1964, in one kit:
`assets/models/tokyo_vehicles.gltf`. Every shape, sign and surface is made by the
scripts in `tools/blender/` (`tv_*.py`); the only outside files are the openly
licensed typefaces in `tools/blender/fonts/`. All makers, firms, crests and boat
names are invented. Destinations are real places. Number plates use the kana that
is never issued.

    blender -b -P loaded_deck/tools/blender/make_tokyo_vehicles.py --            build everything
    blender -b -P loaded_deck/tools/blender/make_tokyo_vehicles.py -- tram       one, then gather the kit
    blender -b -P loaded_deck/tools/blender/preview_tokyo_vehicles.py -- out.png "tram@0,0,40"

Metres, +Y up, nose to +Z, so **+X is the vehicle's left** and the driver sits at -X
(right-hand drive). The origin is on the ground under the middle. The one exception
is `harbour_launch`: its origin is on the **waterline** amidships.

| Vehicle | Length x width x height, m (with mirrors, masts) | Triangles, one scheme drawn | Nodes besides `_body` |
|---|---|---|---|
| `taxi_small` | 3.98 x 1.58 x 1.57 | 22,432 | `_body_b`, `_body_c`, `_steering`, `_glow`, `_wheel_fl`, `_wheel_fr`, `_wheel_rl`, `_wheel_rr`, `_glass`, `_lamps` |
| `sedan_large` | 4.58 x 1.75 x 1.55 | 23,643 | `_body_b`, `_body_c`, `_steering`, `_wheel_fl`, `_wheel_fr`, `_wheel_rl`, `_wheel_rr`, `_glass`, `_lamps` |
| `kei_van` | 2.98 x 1.52 x 1.52 | 19,972 | `_body_b`, `_steering`, `_wheel_fl`, `_wheel_fr`, `_wheel_rl`, `_wheel_rr`, `_glass`, `_lamps` |
| `three_wheel_truck` | 5.03 x 1.99 x 1.93 | 20,797 | `_body_b`, `_steering`, `_load`, `_wheel_f`, `_wheel_rl`, `_wheel_rr`, `_glass`, `_lamps` |
| `flatbed_truck` | 7.44 x 2.53 x 2.27 | 24,235 | `_body_b`, `_steering`, `_wheel_fl`, `_wheel_fr`, `_wheel_rl`, `_wheel_rr`, `_glass`, `_lamps` |
| `city_bus` | 10.37 x 2.82 x 3.04 | 24,518 | `_body_b`, `_glow`, `_steering`, `_wheel_fl`, `_wheel_fr`, `_wheel_rl`, `_wheel_rr`, `_glass`, `_lamps` |
| `tram` | 12.52 x 2.42 x 5.18 | 24,127 | `_glow`, `_bow`, `_bogie_f`, `_bogie_r`, `_wheel_f1`, `_wheel_f2`, `_wheel_r1`, `_wheel_r2`, `_glass`, `_lamps` |
| `scooter` | 2.02 x 0.72 x 1.23 | 9,591 | `_body_b`, `_steering`, `_wheel_f`, `_wheel_r`, `_lamps` |
| `harbour_launch` | 13.64 x 3.34 x 4.05 | 19,630 | `_body_b`, `_steering`, `_glow`, `_screw`, `_rudder`, `_glass`, `_lamps` |

## Nodes

| Node | What it is | Draw it as |
|---|---|---|
| `_body` | Shell, cabin, chassis | Plain, textured |
| `_body_b`, `_body_c` | The same mesh in another paint scheme. Draw **instead of** `_body` | Plain, textured |
| `_wheel_fl/fr/rl/rr` | Wheels, origin of rotation in `pivots` | Plain, textured |
| `_wheel_f`, `_wheel_r` | Single wheels: the three-wheeler's front, the scooter's two | Plain, textured |
| `_wheel_f1/f2/r1/r2` | The tram's four axles, wheels both sides | Plain, textured |
| `_steering` | Steering wheel. On the scooter: bars, fork and front mudguard. Turn about `steering_axis` | Plain, textured |
| `_glass` | Windows, both faces supplied | Glass, see-through |
| `_lamps` | Lamp lenses. `uv.x`: 0 head, 1 tail, 3 indicator, plus 0.25 on the vehicle's right | Lamp |
| `_glow` | Cab sign, vacant flag, blinds, cabin lamps, the launch's running lights | Sign: the texture is the light |
| `three_wheel_truck_load` | Fish boxes. Leave out for an empty truck | Plain, textured |
| `tram_bogie_f/r` | Bogie frames. Turn about Y at the pivot on curves, and carry their two axles with them | Plain, textured |
| `tram_bow` | Bow collector. Hinges about X at its pivot; built at 38 degrees, trailing | Plain, textured |
| `harbour_launch_screw`, `_rudder` | Turn about Z and about Y at their pivots | Plain, textured |

The engine's loader bakes node positions into the vertices, so wheels must be moved to
the origin with the pivots in `tokyo_vehicles.json` before they are spun. That file also
gives, per vehicle, the size, node list, lamp positions and directions, hip points of the
seats and the steering axis.

Each vehicle has one 2048 texture set (`_color`, `_normal`, `_arm` = occlusion, roughness,
metalness) and one more colour sheet per extra scheme. All are the same size, so they fit
one texture array.

The tram is the same from both ends: doors at the front and centre of each side, a
driver's stand at each end. Only the lamps differ (white at +Z, red at -Z). Its gauge is
1372 mm, its origin is at rail-top height (the flanges hang 26 mm below it) and the collector touches a wire about 5.1 m above the rail.

## Where the sizes come from

From published figures:

- **taxi_small**: a 1.2 litre saloon of 1963, 3995 x 1490 x 1440 mm, wheelbase 2380
  ([Nissan heritage](https://www.nissan-global.com/EN/HERITAGE/datsun_bluebird_1200_dx_navy.html)).
- **sedan_large**: 4610 x 1695 x 1460 mm, wheelbase 2690
  ([Toyota, 75 years](https://www.toyota-global.com/company/history_of_toyota/75years/vehicle_lineage/car/id60004734A/index.html)).
- **kei_van**: 2990 x 1300 x 1520 mm, wheelbase 1670, rear-hinged doors
  ([Subaru Sambar](https://ja.wikipedia.org/wiki/スバル・サンバー)).
- **three_wheel_truck**: 5.12 m long with a 3.13 m bed, about 1.8 m wide
  ([Mazda T-series](https://www.asahi-net.or.jp/~IP3T-NKSN/Pages/B-classic/T-series/02Variation-a.htm)).
- **flatbed_truck**: 4.3 m wheelbase, flush wings, one-piece screen, flat roof, four headlamps
  ([Isuzu TX](https://ja.wikipedia.org/wiki/いすゞ・TX)).
- **city_bus**, **tram** livery (cream with a red band) and the conductor behind the centre door
  ([Toei](https://www.kotsu.metro.tokyo.jp/project-toei/column/single/170220_085916.html)).
- **Plates**: [Vehicle registration plates of Japan](https://en.wikipedia.org/wiki/Vehicle_registration_plates_of_Japan).

**Our own estimates**, because no figure we trust was found: the lorry's overall length,
width and height, everything about the size of the bus, tram, scooter and launch, and
the heights and tracks of the three-wheeler.
