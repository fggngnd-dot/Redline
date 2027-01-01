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
- The mailboxes stay green until 1960: the town changes only in the years it
  is rebuilt for.
- The benches, baskets and ash cans are typical of the time, not of the town.
- Dumpsters, news boxes, bike racks, wheeled carts and security cameras are
  left out until the years they became ordinary, which are our estimates.

## The cars (1941 to 1979)

Seven made-up cars (and three in service dress), drawn to the published size, weight and engine of a common
real one. No maker's name, badge, script or panel is copied. The builder and
every measurement: `tools/cars/period/`. Which one you see is chance, weighted by
what was sold and how old it would be (`periodCarModel`).

| In the game | Drawn to the size of | From |
| --- | --- | --- |
| Garland Crestway (sedan, coupe, estate) | 1955 Chevrolet full-size: 195.6 in (wagon 197.1) x 72.5 x 60.4, 115 in wheelbase, 235 six or 265 V8, its colours | [fact sheet](https://over-drive-magazine.com/2023/05/23/1955-chevrolet-full-size-cars-fact-sheet) |
| Halden Custom | 1949 Ford: 196.8 x 72.8 x 63.1 in, 114 in wheelbase, 239 V8, gear ratios | [specifications](https://ophelia.sdsu.edu:8443/henryford_org/03-25-2015/exhibits/showroom/1949/specs.html) |
| Regent Sovereign | 1954 Cadillac Series 62 sedan: 216.4 x 79.8 x 62.1 in, 129 in wheelbase, 331 V8 | [fact sheet](https://over-drive-magazine.com/2023/07/12/1954-cadillac-fact-sheet) |
| Garland Fleetway | 1948 Chevrolet Fleetline: 197.8 in, 116 in wheelbase, 3,155 lb, 216 six | [conceptcarz](https://www.conceptcarz.com/s1621/chevrolet-fleetline.aspx) |
| Garland Hauler | 1955 Chevrolet 3100 pickup: 4,717 mm, 2,896 mm wheelbase, tracks | [carsales](https://www.carsales.com.au/research/chevrolet/3100/1955/no-badge/), [HowStuffWorks](https://auto.howstuffworks.com/1955-1957-chevrolet-trucks5.htm) |

Known:

- Missouri's plate in 1955 was still the 1949 one, white on maroon, renewed with
  a sticker ([list of plates](https://en.wikipedia.org/wiki/Vehicle_registration_plates_of_Missouri)).
  Yellow on black came with the 1956 plates.
- A [photo of Route 66 at Glenstone and St. Louis](https://www.curbsideclassic.com/blog/vintage-snapshots-and-photography/vintage-snapshots-springfield-missouri-then-and-now)
  from about 1956 shows what Springfield drove: mostly Chevrolets and Fords one to
  seven years old.
- The 1955 car's [design story](https://oldcarsweekly.com/features/the-1955-chevrolet-design-story-part-iii):
  the eggcrate grille, the wraparound windscreen and the dip in the window line
  (straight on wagons).

Guessed:

- The pickup's width and height, the 1948 sedan's width and height, and the
  weights of all but the 1948 sedan: no page we could read gave them.
- How fast cars wore out: half of a year's cars gone in 12 years.
- The grip of 1950s cross-ply tyres, as four fifths of a modern one's.
- The same maroon plate stays on the cars after 1955.
- The police and the ambulance crews drive the year's cars too (`serviceCarModel`):
  a black and white Fleetway up to 1954, a Crestway from 1955 with the size of engine
  (292 cu in, 188 hp), 3.73 axle and plain black tyres of [Ford's 1955 police
  package](https://1955-ford.com/1955-ford-police-and-emergency.html), and a white
  Crestway estate as the ambulance. The one red light on the roof that turns, with
  two lamps inside, is the [Beacon Ray of the time](https://elightbars.org/forums/threads/federal-signal-beacon-ray-history-models.96500);
  police lights were [all red](https://www.oocities.org/motorcity/1489/lights.html) then.
- **Guessed:** what Springfield's own police cars looked like. No photo of one from
  the 1950s turned up, so the white doors and roof, the lettering and the fender
  siren are what was common in the country. The siren's sound is a real fire
  engine's, the nearest recording here to a wound-up mechanical one.
- Still today's in 1955: fire engines, tow trucks and the city's work trucks.
- Before 1941 the streets have no cars yet: that period is still to come.
  From 1980 they are the crime game's modern cars, with about one old one in a
  hundred.

## The newspaper, the oak and what you change

The Queen City Courier is ours (the town's real papers had
[other names](https://thelibrary.org/post/springfield-newspapers-timeline)). Its
stories are in `game/src/timetravel/NewsStories.cpp`; the ones marked (R) there
report something that happened, in our words:

| Story | From |
| --- | --- |
| Heer's: the fire of June 1913, seven floors opened in September 1915 to 21,000 visitors, the 1951 addition with escalators and air conditioning, closed 1995, 80 apartments since 2014 | [Heer's Department Store](https://en.wikipedia.org/wiki/Heer%27s_Department_Store) |
| The number 66, proposed by telegram from the Colonial Hotel on April 30, 1926; the plaza opened there on its hundredth birthday | [Springfield's history of Route 66](https://springfieldmo.org/history-of-route-66), [KY3](https://www.ky3.com/2026/04/30/route-66-springfield-dedicates-birthplace-plaza-marking-route-66s-100th-anniversary/) |
| The last streetcars, August 2, 1937 | [Missouri Life](https://missourilife.com/?p=118270) |
| O'Reilly General Hospital: dedicated November 8, 1941, 91 buildings growing to 258, over 100,000 patients, closed September 30, 1946, sold for a college in December 1954 | [O'Reilly General Hospital](https://en.wikipedia.org/wiki/O%27Reilly_General_Hospital) |
| April 1953's ice storm, July's drought listing, the three-story chain store announced for the square | [Springfield Diary 1953](https://thelibrary.org/blogs/article.cfm?aid=3606) |
| Free seedlings from the state nursery at Licking, and its 114 degrees in 1954 | [Making Missouri Green](https://mdc.mo.gov/magazines/missouri-conservationist/1997-11/making-missouri-green) |
| How many people live here, each census | [Springfield, Missouri](https://en.wikipedia.org/wiki/Springfield,_Missouri) |
| What shoes and coffee cost in 1955 | [Historic Prices, 1955](https://www.mclib.info/Research/Morris-County-Library-Reference-Guides/Historic-Prices/Historic-Prices-1950s/Historic-Prices-1955) |

- The oak you plant grows as a northern red oak in the open does: about 20 m high
  and 60 cm through after seventy years
  ([Silvics of North America](https://research.fs.usda.gov/silvics/northern-red-oak)).
- The type is Old Standard, PT Serif and UnifrakturCook (SIL Open Font License).
  The photographs are the game's own renders, printed through a halftone screen.

Made up: every other story, all quotations, the paper's prices, the Tread-Over
Boot Shop's fire of December 3, 1955, the crate of seedlings on the square, and
of course anything you knock down.

## People, phones and money (by year)

What people carry, say and pay in each year: `game/src/timetravel/Era.*`, and the
bills in your pocket in `Purse.*`.

Known:

- Prices follow the [consumer price index](https://www.minneapolisfed.org/about-us/monetary-policy/inflation-calculator/consumer-price-index-1913-)
  (annual averages; 2026 is an estimate). A 1955 dollar bought what about $12.40 does now.
- The papers began saying "flying saucer" around
  [June 26 1947](https://en.wikipedia.org/wiki/1947_flying_disc_craze). A Gallup
  poll that August found about nine in ten Americans had heard of them.
- The [Kelly, Kentucky "little men"](https://en.wikipedia.org/wiki/Kelly%E2%80%93Hopkinsville_encounter)
  were in the papers from August 22 1955.
- Car makers showed "dream cars" at [travelling shows](https://en.wikipedia.org/wiki/General_Motors_Motorama)
  from 1949 to 1961, so in 1955 that is what a parked time car looks like.
- The first 911 call in the United States was in 1968.
- [About 62% of American adults had a mobile phone by late 2002, and 35% a smartphone by May 2011](https://www.pewresearch.org/internet/fact-sheet/mobile/).

Guessed:

- When phones became ordinary in the street here: calls from 1996, texting from
  2003, filming from 2008. No survey we found covers Springfield, or asks that.
- 911 reached Springfield on the national date, 1968. It was probably later.
- Joggers from 1967, bottled water from 1990, the ice cream truck from 1956, TV
  live trucks from 1975, a moving map in the car from 2002.
- A paper dollar is taken from the year it says on. Designs also changed over
  the years, and that isn't modelled.
- How busy the square was: full sidewalks by day until 1970, when shopping
  had moved to the malls.
- How many people run, faint, point or stare. Every number is ours.
- Whole dollars only: nothing costs less than one, so small things in 1955 are
  still dearer than they were.

## The clothes (before 1966)

27 garments, 14 for men and 13 for women, each its own mesh cut in code to
published sizes (`tools/characters/period/`). The cloth is painted by the same
code over CC0 photographs of fabric (Poly Haven). Who wears what depends on age,
work and the weather (`game/src/timetravel/PeriodClothes.*`).

| Garment | Made to | From |
| --- | --- | --- |
| Suit jacket | three buttons, notched lapels, a rounded hem 31 in from the collar | [a Bond Clothes jacket of the 1950s](https://www.vintagevixen.com/products/large-mens-suit-jacket-1950s-60s-gray-wool-tweed-blazer-professor-style-50s-sport-coat-handsome-striped-wool-3-button-chest-44) |
| Suits, trousers, ties, hats | grey first, then black, brown and navy; hem about 9.5 in wide, two pleats, turn-ups; ties 3.5 in; a fedora, straw in summer | [What men wore in the 1950s](https://gentlemansgazette.com/what-men-wore-1950s), [1950s suits](https://www.gentlemansgazette.com/1950s-mens-fashion-suits/) |
| Shirtwaist dress | 43 in from collar to hem, 12 panels in the skirt | [Anne Fogarty shirtdress, 1954, University of New Hampshire](https://scholars.unh.edu/exhibit/irma-g-bowen-historic-clothing-collection/shirtdress-anne-fogarty-pale-green-faille-1954/) |
| Dress prints, belts, cardigans, white gloves, short curls | the shirtwaist was the everyday dress | [VintageDancer, women](https://vintagedancer.com/1950s/1950s-fashion-women-get-look/) |
| Saddle shoes and bobby socks, jeans turned up 2 to 4 in, short gloves | | [Cincinnati Museum Center's guide](https://www.cincymuseum.org/wp-content/uploads/2025/04/1950s-Day-Dressing-Guide.pdf) |
| Plaid and sports shirts | | [VintageDancer, men's casual](https://vintagedancer.com/1950s/mens-1950s-clothing-history-casual/) |

Guessed:

- How many people wore each thing. The pages say what was usual, not how usual.
- The cut of the overalls, and the hem height of the separate skirts.
- The full skirts are narrower than the measured dress (492 cm round the hem), so
  that people can pass each other and sit down without cloth going through things.
- The same clothes are worn in every year before 1966. The 1900s to 1930s need
  their own, which are still to come. So do soldiers and firefighters, who keep
  their modern uniforms.

### Old Shy Town's clothes (1926 and 1871)

| What | From |
| --- | --- |
| Chicago's police uniformed from 1858; a mounted squad only from 1906 (so no horses in 1871); patrol wagons from 1881 | [Encyclopedia of Chicago: Police](https://encyclopedia.chicagohistory.org/pages/983.html) |
| Big-city police of the 1860s-70s: long navy coats, often surplus Civil War cut, under a stovepipe hat or a custodian-style helmet; by the early 1900s military-style tunics and peaked caps | [Police uniforms in the United States](https://en.wikipedia.org/wiki/Police_uniforms_of_the_United_States) |
| Chicago patrolmen of 1922-24 at traffic posts and field meets: tunic buttoned to the throat, peaked cap | [WTTW, Chicago police then and now](https://www.wttw.com/timemachine/then-and-now/police) |

Guessed or changed: the six-pointed star on the chest and cap is Chicago's own badge shape, worn by Shy Town's
police in both years. The 1926 tunic's cut (mid-thigh, five buttons, four flapped pockets) and the 1871 frock coat
(double-breasted to the knee, two rows of six) are drawn from photographs of the time, not from a written pattern.
Women of 1926 wear the low-waisted day dress with its skirt just below the knee and the felt cloche; women of 1871 a
fitted bodice and a full skirt to the instep, drawn back over the first (1870-76) bustle.

## The shops and their signs (to 1984)

48 shops, each on the street only in its years (`game/src/springfield/ShopSigns.cpp`).
Local names are real shops, long closed. National chains are parodies.

| What | From |
| --- | --- |
| South Campbell in 1946, shop by shop: Osborn's Cafe, the Trail Cafe, the Pioneer Tavern, Arch's Tavern, Alexander's Tap Room, Peterson's, Burgin Fruit, Yencer, Wheeler, Powell's Harness, Rubenstein's, Schwab's, Ziman's, Sass, Squibb, Ike Martin, Blue's, Turner's, Hunter's and more | [the 1946 city directory, Springfield-Greene County Library](https://thelibrary.org/blogs/article.cfm?aid=3800) |
| Commercial Street with dates: Bridger, Crank, Killingsworth's, Milton's, the Mademoiselle Shop, Ed V. Williams, Gammon, Davis, McCurdy, Harris, Conkling, Taylor's, Jones, Lee's, the Citizens Bank | [survey of the 200 block east](https://static1.squarespace.com/static/574889efcf80a1dfc9f00d7b/t/5751eeed40261dca79a1aa27/1464987373972/CStreet_200East.pdf) |
| Keet & Rountree to 1934, Peer Hardware from 1945, Rogers & Baldwin to 1956, Ozark Camera in 1952 | [South, McDaniel and Patton historic district](https://mostateparks.com/sites/mostateparks/files/South-McDaniel-Patton%20Com%20HD.pdf) |
| The Busy Bee and Turner's | [Campbell Avenue historic district](https://mostateparks.com/sites/mostateparks/files/Campbell%20Ave%20HD.pdf) |
| Neon from 1923, at its height in the 1940s, plastic taking over after the war | [National Park Service, Preservation Brief 25](https://www.nps.gov/orgs/1739/upload/preservation-brief-25-signs.pdf) |
| Two-faced metal boxes at right angles to the wall, outlined in tube; red and mercury blue the usual colours | [Los Angeles, Commercial Signs 1906 to 1980](https://planning.lacity.gov/odocument/03d09336-aa3e-416c-96b4-4368938aa9e9/CommercialSigns_1906-1980_0.pdf) |

Guessed:

- Which building each shop is in, and that one shop can be on more than one street.
- The years a shop opened or closed, where a source has it in business in one year only.
- What each sign said, its colours and size. No source describes a particular one.
  "Quick Lunch" is an ordinary name of the time, not a shop we found.
- Signs go on at 5 PM and off at 10:30, cafes and taverns at 1 AM.
- Before 1970 nearly every downtown building has shops at the pavement, one every 8 m.

## The radio

| What | From |
| --- | --- |
| 560 AM on the air from Christmas Day 1933, with live country and string bands through the 1950s, records from 1959 | [KWTO](https://en.wikipedia.org/wiki/KWTO_(AM)) |
| 1230 AM until 1941 and 1260 after, an NBC station | [KGBX, now KSGF](https://en.wikipedia.org/wiki/KSGF_(AM)) |
| Why there is no real 1955 recording: US records first published from 1947 to 1956 are protected for 110 years | US Music Modernization Act, 2018 |
| The recordings, band by band | [SPRINGFIELD-CREDITS.md](../../assets/sounds/stations/SPRINGFIELD-CREDITS.md) |

Guessed or changed: the station names and what each one plays are made up. 1260 AM's start is set to 1932. The
start years of 1340 (1947) and 1400 (1942) are from memory, not from a source we read. The bands are later ones
playing in the style, not recordings from 1955. The switch from AM to FM happens in one year, 1975, and really took
longer. Every car has a radio from 1932, though few did at first.
