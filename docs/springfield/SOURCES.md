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

## The street furniture

`game/src/springfield/StreetDressing.*` draws what stood on the sidewalks, by
year. Every model is built in code; no photo is used.

Known:

- Parking meters stood in the square by about 1947 (a [library postcard](https://sgcld.thelibrary.org/lochist/postcards/public_square_6.cfm)).
  The head is the size of a 1950s [Park-O-Meter](https://www.thehenryford.org/collections/explore/artifact/171377), 20 1/2 x 7 1/4 x 3 3/4 in.
- Mailboxes were olive green until the red, white and blue scheme announced on
  4 July 1955, then all blue from 1970 ([USPS](https://about.usps.com/who/profile/history/pdf/mail-collection-boxes.pdf)).
  The box on a post is the Post Office's No. 2, 15 1/2 x 9 1/2 x 24 in.
- The aluminium and glass "Airlight" phone booth came out in 1954. Ours has the
  size and red panel of the [one in Prairie Grove, Arkansas](https://en.wikipedia.org/wiki/Prairie_Grove_Airlight_Outdoor_Telephone_Booth).
- Stop signs were usually black on yellow until the 1954 manual made them
  [white on red](https://mutcd.fhwa.dot.gov/kno-history.htm).
- Centre lines on city streets were white until
  [the 1971 manual](https://ghawkins.engr.tamu.edu/wp-content/uploads/sites/242/2021/08/MUTCDmarkingcolorevolution.pdf).
- Four-way signals hung alone over the middle of a junction were
  [popular in the 1950s and 1960s](https://www.signalfan.com/).

Guessed:

- We found no record of when Springfield got its first signals or meters.
  Signals start in the 1924 town, meters in the 1941 one.
- The lamps are a common "white way" design, a globe on a fluted post. A paper
  of 1947 mentions Boonville's white way lights, not what they looked like.
- About a third of 1955's stop signs are still yellow. Which ones is chance.
- The booth, dated 1954, also stands in 1953, and the mailboxes stay green
  until 1960: the town changes only in the years it is rebuilt for.
- The benches, baskets and ash cans are typical of the time, not of the town.
- Dumpsters, news boxes, bike racks, wheeled carts and security cameras are
  left out until the years they became ordinary, which are our estimates.
