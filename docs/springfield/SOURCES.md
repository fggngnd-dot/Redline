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

## The square

`game/src/springfield/Square.cpp` builds the square (Park Central) and the
seventeen buildings it knows by name, as each year found them.

| What | Source |
| --- | --- |
| Most buildings: storeys, walls, trim, tenants and dates | Springfield Public Square Historic District, boundary increase: <https://mostateparks.com/sites/mostateparks/files/Springfield%20Pub%20Sq%20HD%20BI.pdf> |
| Heer's: 1915 store, sign tower, 1951 addition, the orange screen of the 1960s; the Baker Block; the Landers Building | Heer's Department Store nomination: <https://mostateparks.com/sites/mostateparks/files/Heer%27s%20Dept.%20Store.pdf> |
| Traffic straight through and metered parking from 1947; Newberry's and Woolworth's beside College Street | Springfield-Greene County Library, postcard 6: <https://sgcld.thelibrary.org/lochist/postcards/public_square_6.cfm> |
| The town round it, decade by decade | Historic and architectural survey text, National Park Service: <https://npgallery.nps.gov/NRHP/GetAsset/NRHP/64500310_text> |
| Lawrence Halprin's plaza of 1970 | The Cultural Landscape Foundation: <https://www.tclf.org/landslides/park-central-square-real-story> |
| Woolworth's of 1954 on the southwest corner | Route 66 Times: <https://route66times.com/l/mo/springfield-park-central-square.htm> |

What is not from a source:

- Widths are fitted to the game's grid. The narrow shops on the east side are
  narrower than they were, and Levi-Wolfe is turned onto the south side.
- The order of the buildings follows their street numbers, clockwise. The
  records contradict each other on which corner the Electric Theater is at.
- Before 1947 the middle of the square was a streetcar loop, then a traffic
  circle ("the Pie"). The game has the crossing streets in every year.
- Neon colours, awnings and the look of the Electric's marquee are our own.
- Heer's, the Holland and the other local names are real and long closed. The
  national chains are parodies, like every brand in the game.
