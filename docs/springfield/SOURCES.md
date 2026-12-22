# Where Springfield comes from

The time travel game's city is Springfield, Missouri. This is what each part of
it is drawn from. Nothing here is a photo or a scan we don't own: the maps are
public domain United States government data, and everything else is written
history that the code follows.

## The map

| What | Source |
| --- | --- |
| Streets and their names | US Census Bureau, TIGER/Line 2024, roads of Greene County: <https://www2.census.gov/geo/tiger/TIGER2024/ROADS/tl_2024_29077_roads.zip> |
| Heights | US Geological Survey, 3D Elevation Program, 1/3 arc-second: <https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/13/TIFF/current/n38w094/USGS_13_n38w094.tif> |

Both are public domain. `tools/springfield/bake_map.py` turns them into the
table the game reads. The game's streets run on a square grid of a sixteenth of
a mile (100.6 m), so real streets are moved to the nearest line.

## The houses

`game/src/springfield/Houses.cpp` builds seven kinds, chosen by a street's
distance from the square and the year. Surfaces are painted in code
(`HouseSurfaces.cpp`).

| What | Source |
| --- | --- |
| T-plans, foursquares and bungalows, their porches and lots | Mid-Town Historic District nomination: <https://mostateparks.com/sites/mostateparks/files/Mid-Town%20HD.pdf> |
| "Giraffe rock" cottages: sandstone slabs, raised joints, brick corners | Ozark Rock Masonry Report: <https://mostateparks.com/sites/mostateparks/files/Ozark%20Rock%20Masonry%20Report.pdf> |
| When the town grew, and where | Historic and Architectural Resources of Springfield, Missouri: <https://mostateparks.com/sites/mostateparks/files/Historic%20and%20Architectural%20Resources%20of%20Springfield%2C%20MO.pdf> |

Which lot has which house is invented. No real address or resident is shown.
