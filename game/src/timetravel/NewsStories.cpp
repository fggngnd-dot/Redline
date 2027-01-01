// What the Courier prints. Real events are marked (R) and their sources are in
// docs/springfield/SOURCES.md; the rest is small news of our own, with no real
// person named in it. Marks in the text: {years} since the deed, {when} it was
// done, {feet} and {inches} of the tree, {place} the building, {year}, {people}
// in town.

#include "timetravel/Newspaper.h"

#include "Random.h"
#include "springfield/Calendar.h"
#include "springfield/Square.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>

namespace sandbox::timetravel {

namespace {

constexpr int kEver = 21001231;

// What has to be so for a story to run.
enum class If : uint8_t {
    Always,
    Saved,    // he turned the sign off, `days` ago
    Sparking, // the sign still throws sparks (1955, nobody has been at it)
    Burnt,    // nobody did, and it has burnt (`days` since the fire)
    Tree,     // a tree of his is growing (`days` since it was planted)
    NoTree,
    Wrecked,  // `front` came down (`days` ago)
    Standing, // `front` is still there
    Saucer,   // people saw the car fly (tt.did.saucer)
};

struct Story {
    const char* topic;
    int from, to; // printed between these days, both included
    If when;
    int minDays, maxDays;
    float weight;
    const char *headline, *deck, *body;
    const char *photo = "", *caption = "";
    Front front = Front::None;
};

constexpr int kDecades = 80000; // days: longer than the car's range

const Story kStories[] = {
    // --- The boot shop ----------------------------------------------------------------------------------
    {"shop", 19550101, 19551202, If::Saved, 1, 10, 6.0f, "STRANGER SHUTS OFF SPARKING SIGN",
     "Boot shop owner finds his neon dark, and the box behind it scorched",
     "The neon boot over the Tread-Over Boot Shop on the public square is dark this week, and the man who owns it is glad. Somebody pulled the "
     "switch on {when}. When an electrician opened the box he found the insulation burnt away and the wood behind it charred black. "
     "\"Another month and she would have gone up,\" he said. No one saw who did it. The owner has a pair of boots waiting for them, any size, "
     "and says the sign will be lit again as soon as it is safe to light.",
     "boots1955", "The boot on the square's east side, before the switch was pulled."},
    {"shop", 19551204, 19551214, If::Burnt, 1, 11, 9.5f, "FIRE GUTS BOOT SHOP ON THE SQUARE",
     "Short in neon sign blamed for Saturday night blaze; walls stand, stock is lost",
     "Fire that began in a neon sign burned out the Tread-Over Boot Shop on the public square Saturday night. Firemen had water on it within "
     "minutes, and kept it from the shops on either side, but the stairs drew like a chimney and all three floors were lost. No one was hurt. "
     "People who work on the square say the big neon boot had been spitting sparks for most of the year. The owner stood across the street "
     "until two in the morning. He does not think he will open again.",
     "boots_fire", "The Tread-Over, boarded up on the morning after."},
    {"shop", 19551204, 19551214, If::Saved, 1, 400, 5.0f, "SQUARE'S NEON PASSES INSPECTION",
     "City men look at every sign after boot shop's close call",
     "Every neon sign on the public square has now been looked over by the city, and all but two are safe. The inspection was asked for by the "
     "merchants after the Tread-Over Boot Shop found how near its own sign had come to burning the building down. The boot itself was "
     "rewired last month and is lit again. Saturday night's crowds, out for Christmas shopping, stopped under it to look.",
     "boots1955", "The Tread-Over's boot, rewired and lit."},
    {"shop", 19551215, 19561231, If::Burnt, 12, 420, 5.0f, "NO TAKERS YET FOR BURNT-OUT SHOP",
     "Boards stay up on the east side of the square",
     "The boards are still up at the old Tread-Over Boot Shop, and merchants on either side would like to see them down. The walls are sound, "
     "the owners say, but the floors must come out, and nobody has signed a lease. The scorched neon boot still hangs over the pavement. "
     "Children cross the street to look at it.",
     "boots_fire", "Plywood and soot: the shop as it stands."},
    {"shop", 19560101, 19691231, If::Saved, 57, 6000, 5.0f, "BOOT SHOP ADDS A CHILDREN'S FLOOR",
     "Tread-Over takes the second story for school shoes",
     "The Tread-Over Boot Shop will open its second floor to children's shoes this month, with a machine to measure both feet at once and a "
     "wooden horse to sit on while it does. It is the shop's largest change since a passer-by shut off a burning sign in 1955 and saved the "
     "building. The owner still asks every stranger if it was him.",
     "boots1955", "The boot on the square, a landmark for shoppers."},
    {"shop", 19570101, 19691231, If::Burnt, 390, 6000, 3.0f, "NEW TENANT FOR OLD BOOT SHOP",
     "Third since the fire to try its luck on the east side",
     "Another new name goes up this week over the narrow shop on the east side of the square where the Tread-Over burned in 1955. It will be "
     "the third to try there. The building was sound, a real estate man said, but the square's trade has not been what it was, and people "
     "still give directions by a boot that is not there."},
    {"shop", 19700101, 19991231, If::Saved, 57, 20000, 6.0f, "PLAZA OR NO PLAZA, BOOT STAYS LIT",
     "Tread-Over holds on as shoppers head south to the malls",
     "Store after store has left the square for the south side, but the neon boot over number eleven still comes on at dusk. The Tread-Over is "
     "now the oldest shop on Park Central. The third generation to run it has been offered good money for the sign and has turned it down "
     "each time. A framed scrap of burnt wire hangs by the till. It came out of the sign box in 1955, the week somebody nobody ever "
     "found reached up and switched it off.",
     "boots_now", "Still lit: the Tread-Over's boot on Park Central East."},
    {"shop", 19700101, 19991231, If::Burnt, 390, 20000, 4.0f, "WHO REMEMBERS THE BIG NEON BOOT?",
     "Reader's snapshot brings a stack of mail",
     "A snapshot sent in by a reader last month, showing a neon boot on the east side of the square, has brought more mail than any picture "
     "this year. It hung over the Tread-Over Boot Shop, which burned in December of 1955. One woman bought her wedding shoes there. A retired "
     "fireman wrote that he could have stopped it with one hand, if he had walked by an hour sooner and pulled the switch.",
     "boots1955", "The snapshot: the square's east side in 1955."},
    {"shop", 20000101, 20991231, If::Saved, 57, 80000, 7.5f, "SAVED IN 1955, STILL LIT TONIGHT",
     "Neon boot on the square has outlived every store around it",
     "At dusk tonight, as on every night for {years} years, somebody at the Tread-Over Boot Shop will reach for a switch by the door and the big "
     "neon boot will flicker on over Park Central East. It nearly ended in 1955. A short in the sign had been throwing sparks for months "
     "when a stranger walked up on {when} and shut it off. The electrician who opened the box said the building had weeks to live. The "
     "shop has looked for that stranger ever since. The offer of a free pair of boots, any size, still stands.",
     "boots_now", "The Tread-Over's boot on Park Central East. The glass was last blown in 1955."},
    {"shop", 20000101, 20991231, If::Burnt, 390, 80000, 5.5f, "LAST PHOTO OF NEON BOOT SELLS",
     "Snapshot is one of few to show shop that burned in 1955",
     "A color snapshot of the Tread-Over Boot Shop's neon boot sold at auction here for $410, more than anyone expected for a picture of a "
     "shop almost nobody remembers. The Tread-Over burned on December 3, 1955, when a short in the sign set fire to the wall behind it. "
     "The building has had eleven tenants since. \"All it needed was one person to turn it off,\" the buyer said. The boot itself went for scrap.",
     "boots1955", "The picture that sold: the square's east side, 1955."},
    // --- The tree ---------------------------------------------------------------------------------------
    {"tree", 19480101, 19700101, If::Tree, 1, 12, 5.0f, "SOMEBODY PLANTS A TREE DOWNTOWN",
     "Red oak seedling appears overnight; city says it will leave it be",
     "A red oak seedling no taller than a boot has been put in the ground by someone who did not leave a name. The state's nursery at Licking "
     "sent a crate of them to town for the asking, and they had sat on the square for want of takers. The park board was asked "
     "whether it would be pulled up. \"I'd as soon let it try,\" the man said. He gives it one summer.",
     "oak_sapling", "One foot high: the new oak."},
    {"tree", 19480101, 19891231, If::Tree, 500, 9000, 4.0f, "DOWNTOWN OAK PASSES {feet} FEET",
     "The tree nobody admits to planting is doing nicely",
     "The red oak somebody planted downtown on {when} was measured this week and stands {feet} feet high. The men who measured it say it is growing as fast as "
     "any in the county, drought or no drought. Birds have found it. So have the people who wait for the bus. Nobody has ever said who put it there."},
    {"tree", 19700101, 19991231, If::Tree, 9001, 20000, 5.0f, "SQUARE WORKS ROUND THE BIG OAK",
     "At {feet} feet, downtown's red oak gets its own line on the plans",
     "Every plan for downtown for twenty years has had a circle drawn on it, with the word \"stays\" written inside. The circle is a red "
     "oak, now {feet} feet high, that an unknown hand planted on {when}. Workmen digging a drain nearby this week went eleven feet out of "
     "their way. \"My father ate his lunch under that,\" the foreman said."},
    {"tree", 20000101, 20991231, If::Tree, 9001, 80000, 7.0f, "THE OAK NOBODY ADMITS TO PLANTING",
     "At {feet} feet it is the tallest thing downtown that grew there",
     "It is {feet} feet tall and {inches} inches around, and nobody has ever said who planted it. The red oak was a foot-high seedling "
     "on {when}, when it turned up downtown between one day and the next. {years} years on, foresters who climbed it this week found it sound to the "
     "crown. It has been proposed to on, about and under. A plaque was suggested once, but the council could not decide what to put on it.",
     "oak_now", "Downtown's red oak, planted {when}."},
    {"tree", 20000101, 20991231, If::Tree, 0, 9000, 4.5f, "YOUNG OAK TAKES HOLD DOWNTOWN",
     "Mystery planting is {feet} feet high and climbing",
     "A red oak that somebody planted downtown on {when} has come through another year and now stands {feet} feet high. Nobody asked for a "
     "permit and nobody is asking for one now. If it is left alone, foresters say, the people who will sit in its shade have not been born."},
    {"tree", 19700101, 20991231, If::NoTree, 0, kDecades, 4.5f, "SQUARE WANTS SHADE, SURVEY FINDS",
     "Brick, benches and nowhere to sit out of the sun",
     "Asked what the square needs most, people who use it did not say parking. They said a tree. A proper one. The plaza has a few small "
     "ones in it, but nothing to sit under. \"A big oak would do it,\" one man said, \"only you'd have had to plant it seventy years ago.\" "
     "The parks office agreed that that was the trouble with trees.",
     "square_now", "Park Central Square at noon. Bring a hat."},
    // --- What came down: buildings with a story of their own, then any other ----------------------------
    {"wreck", 19150901, kEver, If::Wrecked, 1, 14, 10.0f, "HEER'S IS DOWN!", "Seven floors and tower fall on the public square; cause a riddle",
     "Heer's is gone. The store that Springfield has set its watch by since 1915 came down on the public square on {when}, seven floors and "
     "the white tower with it, and this morning there is a hill of cream-colored tile where the show windows were. People came from all "
     "over town to look and stood without talking. Police want to hear from anybody who saw a stranger with an odd low car. "
     "Nobody can say what brought it down. \"Things like that don't happen here,\" an officer said.",
     "heers1955", "Heer's as it stood until this week.", Front::Heers},
    {"wreck", 19150901, 19991231, If::Wrecked, 15, 30000, 7.0f, "LOT WHERE HEER'S STOOD TO STAY A LOT",
     "Talk of a new store on the corner comes to nothing again",
     "The corner where Heer's stood until {when} will go on being a parking lot. Another plan to build on it was dropped this week. "
     "The money is in the south of the city, the bankers say, and a gap on the square frightens off the shop next door, and then the one next to "
     "that. It holds sixty cars. On Saturdays it used to hold half the county.",
     "heers1955", "What was there: Heer's, 1915.", Front::Heers},
    {"wreck", 20000101, 20991231, If::Wrecked, 15, 80000, 8.5f, "THE CORNER THAT NEVER CAME BACK",
     "{years} years after Heer's fell, its place on the square is still a parking lot",
     "There are sixty spaces in the lot at the corner of the square, and older drivers still say they are \"parking at Heer's.\" The seven-story "
     "department store came down on {when}. No one was ever charged, no cause was ever proved, and nothing was ever built. "
     "In other towns such stores were turned into apartments when downtowns came back. Here there was nothing to turn. A photograph of the white "
     "tower hangs in the pay booth.",
     "lot_now", "The Heer's lot this week.", Front::Heers},
    {"wreck", 19150901, kEver, If::Wrecked, 1, 14, 10.0f, "LANDERS BUILDING FALLS", "Ten stories, the city's tallest corner, a heap by morning",
     "The Landers Building, ten floors of offices and once the pride of the town, fell on {when}. Dentists, lawyers and a court reporter are "
     "looking for their files in the street. The north side of the square is roped off, and glass has been swept up three blocks away. "
     "Engineers who have begun to pick through the brick will say only that a building of that kind does not fall by itself.",
     "landers", "The Landers Building, as it was.", Front::Landers},
    {"wreck", 19150901, kEver, If::Wrecked, 15, 80000, 7.5f, "FEE GOES UP AT THE LANDERS LOT",
     "Drivers grumble; nobody proposes a building",
     "It will cost more to leave a car on the north side of the square, where the Landers Building stood until {when}. Ten floors of dentists "
     "and lawyers have been a parking lot for as long as many drivers remember. The owners say it earns more flat than it "
     "ever did standing up.",
     "landers", "Ten stories once stood where the lot is.", Front::Landers},
    {"wreck", 19160101, kEver, If::Wrecked, 1, 14, 9.5f, "THE ELECTRIC GOES DARK FOR GOOD", "Theater wrecked on {when}; Saturday's picture will not be shown",
     "The Electric Theater is a pile of plaster, seats and broken tube glass. The house on the north side of the square came down on {when}. "
     "The man who runs the projector had gone out for a sandwich. Refunds for Saturday's picture are being "
     "given from a card table on the sidewalk. One letter of the sign was still glowing when the current was cut.",
     "electric", "The Electric on a better night.", Front::Electric},
    {"wreck", 19160101, kEver, If::Wrecked, 15, 80000, 7.0f, "NO MARQUEE, NO MOVIES, NO SQUARE",
     "Old-timers trace downtown's quiet nights to the loss of the Electric",
     "Ask why nobody is on the square after dark and someone will point at a parking lot. The Electric Theater stood there until {when}. "
     "It had red, blue and green neon and a cashier who knew your name. \"You came for the picture and stayed for a soda,\" one "
     "reader writes. \"Nobody ever stayed for a parking lot.\"",
     "electric", "The Electric Theater, before it was lost.", Front::Electric},
    {"wreck", 19140101, kEver, If::Wrecked, 1, 14, 9.0f, "SQUARE LOSES A LANDMARK", "Crowd watches the dust settle over {place}",
     "People ran into the square on {when} at a noise some took for thunder, and saw the dust going up where {place} had been. "
     "It is a total loss. Firemen dug all night and are satisfied that nobody was inside. The city will fence what is left "
     "and cart it away. The owners have asked what the ground would bring as a parking lot.",
     "square1955", "The square before the loss.", Front::Modern},
    {"wreck", 19140101, kEver, If::Wrecked, 15, 80000, 6.5f, "A GAP IN THE SQUARE'S TEETH",
     "Where {place} stood, cars",
     "The square has had a gap in it since {when}, when {place} came down. It was going to be a park, then a bank, then a "
     "bigger bank. It is a parking lot. The man who minds it says people mostly ask him what used to be there. He says he tells them, and "
     "they look at the asphalt for a while.",
     "square1955", "The square when it was whole.", Front::Modern},
    // Heer's, if it is still there. (R)
    {"heers", 19150901, 19150914, If::Standing, 0, kDecades, 9.0f, "21,000 AT HEER'S OPENING DAY", "New store on the square is seven floors high, with a tower to be seen for miles",
     "Twenty-one thousand people went through the doors of the new Heer's on its first day. The seven-story store on the northwest corner of "
     "the public square is faced in cream tile, and the white tower on its roof can be made out from miles off. Some came to buy. "
     "More came to ride the elevators, then went down by the stairs and rode them again. It replaces the buildings lost in the great fire of June 1913.",
     "heers1955", "The new store, with its tower.", Front::Heers},
    {"heers", 19150915, 19491231, If::Standing, 0, kDecades, 4.0f, "MEET ME AT HEER'S, SAYS EVERYBODY",
     "Clerks count 340 people waiting under one awning on a Saturday",
     "If you have lost somebody in Springfield, look in front of Heer's. A clerk with a pencil counted 340 people waiting there for somebody "
     "else on Saturday afternoon. Eleven were waiting for people who were waiting on the other side of the building.",
     "", "", Front::Heers},
    {"heers", 19510101, 19561231, If::Standing, 0, kDecades, 4.5f, "HEER'S ESCALATORS STILL DRAW A CROWD",
     "Country cousins ride up, and up, and up",
     "The moving stairs that Heer's put in with its new addition are still the best free ride in the Ozarks. The store's floor men say whole "
     "families come in from the hills to try them, and that it is the grandmothers who go round twice. The air conditioning has its own friends, "
     "most of them asleep in the shoe department.",
     "heers1955", "Heer's, on the square since 1915.", Front::Heers},
    {"heers", 19570101, 19941231, If::Standing, 0, kDecades, 4.0f, "HEER'S HOLDS THE CORNER", "Store says it is staying on the square",
     "Heer's is not going anywhere, its managers said again this week. The store has been asked the question each time another one leaves "
     "the public square for the south side. There is still a line for the Christmas windows, and there are still people who will not buy a "
     "coat anywhere else.",
     "heers1955", "The store on the northwest corner.", Front::Heers},
    {"heers", 19950101, 20131231, If::Standing, 0, kDecades, 5.5f, "HEER'S WAITS FOR SOMEBODY TO CARE", "Seven empty floors, a sound roof and no shortage of ideas",
     "The Heer's building has been empty since the store closed in 1995, and there has been a plan for it nearly every year since. The steel "
     "is good. So are the cream tiles, under the dirt. People who shopped there bring their grandchildren to look through the glass at the "
     "place where the escalator was.",
     "heers_now", "Heer's from the square.", Front::Heers},
    {"heers", 20140101, 20991231, If::Standing, 0, kDecades, 6.0f, "LIGHTS ON AGAIN ABOVE THE SQUARE", "Heer's is full, with a list of people waiting for a window",
     "Every one of the 80 apartments in the old Heer's building is taken, and there is a waiting list for the ones that face the square. The "
     "department store opened in 1915, closed in 1995 and stood empty for most of twenty years. That it was still there to save is the "
     "part people forget. From the fifth floor you can see how many of the parking lots downtown used to be something.",
     "heers_now", "Heer's: a store for 80 years, now home to its neighbors.", Front::Heers},
    // --- The flying car ---------------------------------------------------------------------------------
    {"saucer", 19470101, 19700101, If::Saucer, 1, 9, 9.0f, "FLYING AUTOMOBILE, SAY WITNESSES", "Low silver machine passed over the street without touching it",
     "More than a dozen people, none of whom had been drinking, say that on {when} an automobile flew over a downtown street. They agree that it was low, "
     "silver and very quiet, and that there was a man in it. They do not agree on much else. A call to the airport brought "
     "a long silence and then a request for the spelling. \"It had a license plate,\" one woman said. \"I never heard of a "
     "saucer with a license plate.\"",
     "saucer", "Where it was seen. The camera was a second late."},
    {"saucer", 20000101, 20991231, If::Saucer, 9000, 80000, 4.5f, "OZARKS SAUCER STILL HAS ITS FANS", "Springfield sighting is in all the books",
     "Of all the odd things seen in American skies after the war, few had more witnesses than the one over Springfield on {when}. It flew "
     "between the buildings, it had a driver, and by several accounts it had a license plate. A club that meets to argue about it is now older "
     "than most of its members. They have ruled out weather balloons.",
     "saucer", "The street where it was seen."},
    // --- What else was in the paper: real days first (R) ------------------------------------------------
    {"dated", 19130610, 19130630, If::Always, 0, 0, 9.0f, "FIRE TAKES HEART OF THE SQUARE", "Heer's among the losses in the worst blaze in the city's memory",
     "Fire has burned out a good part of the public square, the Heer's store with it. Hose lines were laid from every hydrant that would "
     "reach. Merchants carried goods into the middle of the square and sat on them all night. Heer's says it will build again, and build higher."},
    {"dated", 19260501, 19260510, If::Always, 0, 0, 9.0f, "CHICAGO ROAD TO BE NUMBER 66", "Highway men meeting at Colonial Hotel settle on it and wire Washington",
     "The new federal road from Chicago to Los Angeles, which will come through the middle of Springfield, is to be Number 66 if the men who "
     "met at the Colonial Hotel on Friday have their way. They had wanted 60 and could not get it. Looking down the list for something "
     "nobody had taken, they settled on the sixes and sent a telegram to Washington. One of them thought it had a ring to it."},
    {"dated", 19370802, 19370810, If::Always, 0, 0, 9.0f, "LAST STREETCAR GOES TO THE BARN", "Buses take over every line in the city",
     "The streetcars have stopped running in Springfield. The last of them went to the barn at the start of August, and buses now cover every "
     "line. Some passengers rode to the end with no place to go. The tracks will stay where they are for now, and bicycle riders are asked to "
     "watch their front wheels."},
    {"dated", 19411109, 19411120, If::Always, 0, 0, 9.0f, "ARMY HOSPITAL IS DEDICATED", "O'Reilly General opens on city's east side with room for a thousand beds",
     "O'Reilly General Hospital was dedicated on Saturday. The Army has put up 91 buildings on 160 acres where there was grass "
     "a year ago, and there is room in them for a thousand beds. Townspeople have been asked for magazines, card tables and pianos. "
     "Everybody hopes that most of the beds will stay empty."},
    {"dated", 19420101, 19451231, If::Always, 0, 0, 5.0f, "HOSPITAL TRAIN IN AGAIN", "Hundreds more for O'Reilly; volunteers asked for Sunday",
     "Another hospital train came in before daylight, and the ambulances were going back and forth to O'Reilly General until noon. The hospital "
     "has grown far past the thousand beds it opened with. Families with a spare chair at Sunday dinner are asked to give their names at the "
     "main gate. Boys who have been away a long time say the thing they miss is a kitchen."},
    {"dated", 19460930, 19461010, If::Always, 0, 0, 8.0f, "ARMY CLOSES O'REILLY HOSPITAL", "More than 100,000 were treated there in five years",
     "O'Reilly General Hospital closed on Monday. In not quite five years more than 100,000 patients passed through its wards. A good "
     "many Springfield girls married one. The 160 acres and 258 buildings go to other hands, and the city would like to know whose."},
    {"dated", 19530419, 19530426, If::Always, 0, 0, 9.0f, "ICE STORM DARKENS THE CITY", "Hundreds of trees and miles of wire down in April freeze",
     "Ice brought down hundreds of trees and left much of Springfield without lights on Saturday. Linemen are working round the clock. "
     "Keep children away from every fallen wire, whether it is sparking or not: police say to treat them all as live. Families without heat "
     "have been taken in by neighbors with coal stoves."},
    {"dated", 19530716, 19530722, If::Always, 0, 0, 8.0f, "COUNTY ON THE DROUGHT LIST", "Greene named a disaster area; farmers line up for relief feed",
     "Greene County was put on the list of drought disaster areas on Wednesday. Ponds that have never been dry are dry. Farmers are hauling "
     "water, selling cattle or doing both, and hope for cheap government feed within days."},
    {"dated", 19530731, 19530812, If::Always, 0, 0, 7.0f, "NEW THREE-STORY STORE FOR SQUARE", "Five-and-ten chain will build beside the shirt shop on the west side",
     "One of the big five-and-ten chains will put up a new three-story store on the public square, it was announced on Thursday. It will "
     "stand on the west side, across College Street from Heer's. There will be a lunch counter."},
    {"dated", 19540715, 19540831, If::Always, 0, 0, 7.5f, "114 AND NOT A CLOUD", "State's seedling men haul water by night to keep young trees alive",
     "It is hot enough that nobody asks if it is hot enough. The state forest nursery at Licking had 114 degrees, and men there are pumping "
     "water through the night to save next year's seedlings. In town, the coolest seat to be had is a movie, and it does not seem to matter which."},
    {"dated", 19541201, 19550131, If::Always, 0, 0, 5.0f, "CHURCH COLLEGE TO TAKE O'REILLY LAND", "Old Army hospital wards will be classrooms",
     "The empty wards of O'Reilly General Hospital are to be a college. The Assemblies of God has bought most of the property. "
     "There is a good deal of sweeping to be done first. Some of the men who come to do it say they have been there before, on their backs."},
    {"dated", 20260430, 20260531, If::Always, 0, 0, 8.0f, "ROUTE 66 TURNS 100 WHERE IT BEGAN", "Birthplace Plaza opens steps from where the telegram was sent",
     "The road is a hundred years old, and Springfield has given it a plaza. It was dedicated steps from the site of the Colonial Hotel, "
     "where the telegram that proposed the number 66 was sent on April 30, 1926. There is a mosaic map to walk on, a mural, a ghostly outline of the lost "
     "hotel and a time capsule."},
    // --- And small news ----------------------------------------------------------------------------------
    {"a", 19000101, 19141231, If::Always, 0, 0, 3.0f, "HORSE AND MOTOR CAR DISAGREE", "Buggy, wagon and one new machine tangle on Boonville",
     "A horse belonging to a produce man took one look at an automobile on Boonville Street and left for home, with the wagon. The driver of the "
     "machine offered to pay for the eggs. The horse was found in its own stall with the door shut, and it is not known who shut it."},
    {"b", 19000101, 19191231, If::Always, 0, 0, 2.8f, "CITY OF {people} WANTS PAVED STREETS", "Mud is ankle deep on half the town's crossings",
     "With {people} people in it, Springfield ought to have more paving than it has, a meeting was told last night. One speaker had lost a "
     "shoe on the way there and held up the other. A committee was named. It will look at the mud."},
    {"c", 19000101, 19291231, If::Always, 0, 0, 2.6f, "FRISCO SHOPS TAKING ON MEN", "Boilermakers and car repairers wanted at once",
     "The railroad's shops on the north side are hiring again. Boilermakers, car repairers and laborers are wanted, and the line at the gate was "
     "long before the whistle blew. Boarding houses on Commercial Street report every bed taken, some of them twice a day."},
    {"d", 19000101, 19141231, If::Always, 0, 0, 2.7f, "TELEPHONES NOW RING FROM HILLS", "Party line of eleven farms hears its first secret and spreads it",
     "Eleven farms on the road to Ozark share a telephone wire that was strung along the fences last month. Each house has its own ring. So "
     "far everybody has answered every one of them. A man who called his brother about a horse had four offers for it before he hung up."},
    {"e", 19000101, 19141231, If::Always, 0, 0, 2.5f, "STREETCAR WAITS FOR A HAT", "Conductor holds up Boonville line while owner gives chase",
     "The Boonville car stood still for four minutes on Friday while a passenger's hat was run down. It had gone out of the window and as "
     "far as the livery stable. The conductor said it was a good hat. Nobody aboard complained but one, who had none."},
    {"d", 19460101, 19591231, If::Always, 0, 0, 2.7f, "RATTLESNAKE RIDES INTO TOWN", "Hay truck brings a passenger all the way to the stockyards",
     "A timber rattlesnake four feet long came into Springfield under a load of hay and got down at the stockyards. Trading stopped. An "
     "auctioneer with a cane moved it into a barrel without missing a bid. It has been driven back to the hills, in the front seat, by a man who says "
     "that it did not care for the radio."},
    {"f", 19460101, 19591231, If::Always, 0, 0, 2.5f, "BUS RIDER RETURNS BOOK, 1911", "Library works out the fine and decides not to mention it",
     "A man who found a library book in his late mother's trunk brought it back to the public library by bus. It was due in March of 1911. The librarian "
     "did the sum on a card, looked at it and put it away. The book was a guide to better habits. It has been lent out again."},
    {"d", 19150101, 19291231, If::Always, 0, 0, 3.0f, "POLICE COUNT CARS, LOSE COUNT", "Square needs a rule about which way to go round it",
     "An officer set to count the automobiles on the public square on Saturday gave up at six hundred, some of which he believes he counted twice. "
     "Drivers go round it in both directions and a few go through the middle. It has been proposed that everybody go the same way."},
    {"a", 19150101, 19291231, If::Always, 0, 0, 2.5f, "AERIAL IS UP, NEIGHBORS LISTEN", "Boy hears music out of the air from three states away",
     "A boy on Walnut Street has strung sixty feet of wire from the chimney to the barn, and on a clear night he can hear a dance band in "
     "another state. His mother says he may keep it if he also cleans the barn. Eleven neighbors came to listen on Tuesday, one at a time, through one earpiece."},
    {"a", 19300101, 19411231, If::Always, 0, 0, 3.0f, "NEON COMES TO THE SQUARE", "Merchants say the light brings people in; one says it brings moths",
     "There are now nineteen neon signs on or near the public square, and more on order. They can be seen from the edge of town. The glass is "
     "bent by hand over a flame. One merchant has asked for blue, because the store next to him has red."},
    {"b", 19300101, 19411231, If::Always, 0, 0, 3.0f, "WORK FOR 200 ON PARK WALLS", "Native stone will be cut and laid by men off the relief rolls",
     "Two hundred men will go to work on walls, steps and shelters in the city's parks, using stone out of our own hills. They were lined up before "
     "light. The foreman said he had never had so many turn up early, and that he put a barber, a fiddler and two bank clerks on the same wall."},
    {"c", 19300101, 19591231, If::Always, 0, 0, 2.6f, "66 BRINGS THE WORLD TO TOWN", "Plates from 31 states seen in one afternoon",
     "A filling station man on Highway 66 wrote down the license plates that stopped at his pumps on Sunday and got to thirty-one states "
     "before supper. Californians ask how far it is. People going to California ask the same thing and look less happy with the answer."},
    {"b", 19420101, 19451231, If::Always, 0, 0, 3.2f, "SCRAP DRIVE CLEARS OUT BARNS", "Plows, bedsteads and one cannon given up",
     "Schoolchildren pulling wagons have brought in forty tons of scrap. It includes plows, bedsteads, a church bell with a crack in it and a "
     "small cannon that nobody will explain. Kitchen fat may be left with any butcher."},
    {"a", 19420101, 19451231, If::Always, 0, 0, 3.0f, "GAS BOOKS: SHARE A RIDE", "Four to a car, says the board, or explain yourself",
     "Drivers seen alone in their cars are being asked to share. A gasoline book goes a good deal farther with four people behind it. Walkers "
     "on the square on Saturday said that they had met more of their neighbors this year than in the ten years before."},
    {"a", 19460101, 19591231, If::Always, 0, 0, 3.2f, "CITY OF {people} IS SHORT OF ROOFS", "New streets go in on the south side faster than they can be named",
     "Springfield has {people} people at the last count and not enough houses to put them in. Builders on the south side are finishing one "
     "a day. Mail is being held for streets that the post office has never heard of. A family of five that has been living in a trailer behind a "
     "cafe moved into a new cottage on Tuesday and slept, the mother said, in every room."},
    {"b", 19480101, 19591231, If::NoTree, 0, kDecades, 4.4f, "FREE TREES GO BEGGING", "State's seedlings sit in a crate by an empty bed on the square",
     "A crate of red oak seedlings from the state nursery at Licking is sitting on the southwest corner of the public square, free to anyone "
     "with a pocket and a place to dig. There were few takers last week. The bed beside it, which was meant for a tree, has nothing in it. "
     "\"People want shade,\" the man in charge said. \"They don't want to wait for it.\"",
     "square1955", "The square. The bed is on the southwest corner."},
    {"b", 19480101, 19691231, If::Tree, 1, kDecades, 3.0f, "SEEDLINGS ALL SPOKEN FOR", "One on the ground is worth a crate on the square, forester says",
     "The state nursery's free red oaks have found homes at last. It took one to be planted for the rest to go, says the man who minds the "
     "crate. He has had to send to Licking for more. \"People will do anything,\" he said, \"once somebody has done it first.\""},
    {"d", 19530301, 19591231, If::Always, 0, 0, 3.0f, "TELEVISION KEEPS TOWN HOME NIGHTS", "Cafes notice; so do the neighbors of those with sets",
     "Cafe owners say that they can tell what is on television by who is not at the counter. There are aerials on every block. Households with a "
     "set report that they have more friends than they thought. One man has begun charging a covered dish."},
    {"shop", 19550101, 19551202, If::Sparking, 0, kDecades, 3.4f, "SPARKS FROM SIGN STARTLE SHOPPERS", "Boot shop's neon has been spitting since winter",
     "People walking past the Tread-Over Boot Shop on the east side of the square are advised to keep an eye up. Its big neon boot has been "
     "throwing sparks on and off since January. The owner says that a man is coming to look at it. There is a switch beside the door, he adds, "
     "but he likes to keep the sign on for the Saturday trade."},
    {"a", 19600101, 19791231, If::Always, 0, 0, 3.0f, "{people} AND STILL COMING", "Census finds a bigger Springfield, most of it to the south",
     "The count is {people}. Most of the newcomers live south of the old town, where a hayfield can be a shopping center between one summer "
     "and the next. Teachers report classes in the gymnasium. A farmer who sold up was asked what he would do now. He said he would go "
     "downtown, where it was quiet."},
    {"b", 19600101, 19691231, If::Always, 0, 0, 3.0f, "INTERSTATE CARRIES CARS PAST TOWN", "Motel men on old 66 count empty rooms",
     "The new highway is fast, wide and four miles from anybody's front door. Motel keepers on the old road say the cars used to stop because "
     "they had to and now they do not have to. One has put up a taller sign. Another has put his up for sale."},
    {"c", 19700101, 19791231, If::Always, 0, 0, 3.4f, "SQUARE TRIES LIFE WITHOUT CARS", "Fountain and brick where the traffic went round",
     "The public square is a plaza now, with brick, a fountain and steps to sit on. It is handsome. Whether anybody will come and sit on "
     "it is the question merchants were asking this week, from their doorways.",
     "square_now", "The new plaza at the center of town."},
    {"d", 19700101, 19991231, If::Always, 0, 0, 2.6f, "EVERYBODY IS AT THE MALL", "Traffic light on South Glenstone now has its own traffic",
     "It took eleven minutes to go six blocks on the south side on Saturday, and nobody seemed to mind. They were all going to the same place. "
     "Teenagers interviewed by the fountain said that they had been there since it opened, meaning that morning."},
    {"a", 19800101, 19991231, If::Always, 0, 0, 3.0f, "CITY PASSES {people}", "State's third largest, and it would like you to know that",
     "Springfield has {people} people at the last census, which makes it the third largest city in Missouri. A visitor from the second largest "
     "said that it seemed a nice town. This was felt to be unnecessary."},
    {"b", 19800101, 19991231, If::Always, 0, 0, 2.8f, "HOME COMPUTER BAFFLES CLASS OF 30", "Adults go to night school to learn what their children know",
     "Thirty people came to the first night of a class on the home computer. By nine o'clock most could turn it on. A ten-year-old who had come "
     "with her grandfather went from desk to desk and did the rest."},
    {"a", 20000101, 20351231, If::Always, 0, 0, 3.0f, "DOWNTOWN AFTER DARK, ON PURPOSE", "Lofts, coffee and music where the shutters used to be",
     "There were people on Park Central on a weeknight, and they had come on purpose. The upper floors that stood empty for thirty years have "
     "curtains in them. The city has {people} people at the last count, and more of them than at any time since the 1960s sleep within "
     "earshot of the square."},
    {"b", 20000101, 20351231, If::Always, 0, 0, 2.8f, "OLD NEON FINDS NEW FRIENDS", "Volunteers bend glass again to relight Route 66 signs",
     "Signs from the old highway that had been dark for forty years are being lit again by people who were not born when they went out. The work "
     "is still done with a flame and a breath. \"You can't rush it,\" one bender said. He has a waiting list."},
    {"c", 20000101, 20351231, If::Always, 0, 0, 2.6f, "PARKING STUDY ENTERS THIRD YEAR", "Consultants find that there is parking; drivers find that there is not",
     "A study of parking downtown will need one more year, the council was told. It has established that there are enough spaces and that nobody "
     "can find one. Two members arrived late. They had been looking for somewhere to park."},
    {"d", 20000101, 20351231, If::Always, 0, 0, 2.4f, "WHO STILL READS A PAPER PAPER?", "You do, evidently, and we are grateful",
     "The Courier is asked each year how long it will go on printing on paper. The answer is until somebody else can be folded, sat on, wrapped "
     "round a glass and found under a floorboard in seventy years' time by a person who then reads every word."},
    {"a", 20360101, 20991231, If::Always, 0, 0, 3.0f, "FIRST OF SPRING, BY THE BEES", "Rooftop hives beat the calendar by nine days",
     "The bees on the roofs of Park Central came out on their own say-so this week, nine days ahead of the almanac. The hives share the roof with "
     "the garden and the panels. The honey tastes of linden and, some say, very slightly of electricity."},
    {"b", 20360101, 20991231, If::Always, 0, 0, 2.8f, "LAST GAS PUMP GOES TO MUSEUM", "Children ask what it was for, and are not satisfied",
     "The last working gasoline pump in the county was unbolted and taken to the history museum. A class of eight-year-olds was allowed to hold "
     "the nozzle. They asked where the smell went. Nobody had a good answer."},
    {"c", 20360101, 20991231, If::Always, 0, 0, 2.6f, "NIGHT SKY IS BACK, SAYS CLUB", "Milky Way seen from the square for first time in a century",
     "With the street lights turned down after midnight, members of the astronomy club carried a telescope to the square and found that they did "
     "not need it. About forty people lay on the bricks and looked up. The neon stayed on. There had been a vote."},
    {"d", 20360101, 20991231, If::Always, 0, 0, 2.4f, "PRINTED ON REQUEST, FOR YOU", "One copy of this page exists",
     "This paper was printed because somebody took one. The Courier has been read on glass for years, but the press in the basement is kept oiled, "
     "and it will still do a single copy for anyone who asks. Yours is number one of one. Please recycle, or keep it for a very long time."},
};

struct Brief {
    int from, to; // years
    const char* text;
};
const Brief kBriefs[] = {
    {1900, 1945, "A mule was found in the Methodist churchyard on Sunday. It had come for the grass."},
    {1900, 1959, "Persimmon seeds cut open at the feed store show spoons. That means shovels, and snow."},
    {1900, 1929, "The band will play on the square on Saturday, if the tuba has been found."},
    {1900, 1969, "Found: one glove, lady's, tan. Lost: one glove, lady's, tan. The owners should meet."},
    {1900, 1935, "Whoever borrowed the ladder from behind the bank may return it. No questions, one lecture."},
    {1920, 1979, "Quilts are wanted for the church bazaar, finished or nearly."},
    {1930, 1979, "A fishing party back from the White River reports excellent weather."},
    {1946, 1989, "The high school band needs a sousaphone player. No experience needed, only shoulders."},
    {1946, 1979, "The same Buick has now been ticketed on Walnut Street eleven days running. It has no engine."},
    {1960, 1999, "Fog on the James River bottoms this morning. Deer were driving about as well as anyone."},
    {1980, 2035, "The downtown clock is right again. Several people were late as a result."},
    {1980, 2035, "Free to a good home: one piano. It is on the third floor, which is the catch."},
    {1990, 2035, "A red-tailed hawk is nesting downtown. Pigeons have been unavailable for comment."},
    {2000, 2099, "Cashew chicken was voted the city's official smell by a show of hands."},
    {2000, 2035, "The food truck that parks on the square has been asked what its hours are. It said yes."},
    {2036, 2099, "The library has a paper map, and will lend it to anyone who can fold it again."},
    {2036, 2099, "A delivery drone has been adopted by crows on Walnut Street. It seems content."},
    {2036, 2099, "It rained on Tuesday, in the old way, without being asked."},
};

struct AdStory {
    int from, to;
    Front needs;      // only while that shop is there (None: always)
    bool saved;       // only if the boot shop was saved
    const char* name;
    const char* lines[4];
};

const AdStory kAdverts[] = {
    {19000101, 19541231, Front::WalkOver, false, "TREAD-OVER", {"BOOT SHOP", "Public Square, East Side", "Fitted by hand. Mended while you wait.", ""}},
    {19550101, 19551203, Front::WalkOver, false, "TREAD-OVER", {"BOOT SHOP", "Men's calfskin oxfords", "$9.98 to $17.98", "Look for the big neon boot"}},
    {19551204, 19691231, Front::WalkOver, true, "TREAD-OVER", {"BOOT SHOP", "Men's calfskin oxfords from $9.98", "Public Square, East Side", "The boot is STILL lit"}},
    {19700101, 20991231, Front::WalkOver, true, "TREAD-OVER", {"BOOT SHOP", "On the square for over a century", "Free pair to whoever pulled the switch", "Lit every night since 1955"}},
    {19150901, 19501231, Front::Heers, false, "HEER'S", {"Seven floors on the Square", "Everything from hats to harness", "Ride the elevators", ""}},
    {19510101, 19641231, Front::Heers, false, "HEER'S", {"COOL! Air conditioned throughout", "Ride the new escalators", "Open Monday nights until 8:30", ""}},
    {19650101, 19941231, Front::Heers, false, "HEER'S", {"Still on the Square", "Free parking with purchase", "", ""}},
    {20140101, 20991231, Front::Heers, false, "HEER'S LOFTS", {"Live where your grandmother shopped", "Waiting list open", "", ""}},
    {19160101, 19641231, Front::Electric, false, "THE ELECTRIC", {"THEATER, on the Square", "Two features and a cartoon", "Cooled by refrigeration", ""}},
    {19000101, 19191231, Front::None, false, "COAL & ICE", {"One wagon, two seasons", "Leave your card in the window", "", ""}},
    {19200101, 19411231, Front::None, false, "MOTOR COURT", {"On Highway 66, east edge of town", "Private bath. Locked garage.", "$2 a night", ""}},
    {19420101, 19451231, Front::None, false, "BUY BONDS", {"This space given by a merchant", "who has nothing left to sell", "", ""}},
    {19460101, 19591231, Front::None, false, "COFFEE", {"95c a pound", "at better grocers this week", "", ""}},
    {19530101, 19591231, Front::None, false, "TELEVISION", {"21-inch console, walnut", "Aerial put up free", "Pay by the week", ""}},
    {19600101, 19791231, Front::None, false, "COLOR TV", {"See it in the window", "Trade in your old set", "", ""}},
    {19700101, 19991231, Front::None, false, "WATERBEDS", {"Everything must go", "Before it leaks", "", ""}},
    {19800101, 19991231, Front::None, false, "TAPES", {"Rent two, keep them the weekend", "Be kind: rewind", "", ""}},
    {20000101, 20351231, Front::None, false, "NEON BENT", {"Repairs to old glass", "Route 66 signs a specialty", "Allow six weeks", ""}},
    {20000101, 20351231, Front::None, false, "PARKING", {"Monthly rates downtown", "Ask about the good spaces", "", ""}},
    {20360101, 20991231, Front::None, false, "REPAIRS", {"We mend what you were told to replace", "Bring it in", "", ""}},
};

int population(int year)
{
    // The census (docs/springfield/SOURCES.md): the last one before the year.
    static const std::array<std::pair<int, int>, 13> census{{{1900, 23267}, {1910, 35201}, {1920, 39631}, {1930, 57527}, {1940, 61238}, {1950, 66731},
                                                            {1960, 95865}, {1970, 120096}, {1980, 133116}, {1990, 140494}, {2000, 151580}, {2010, 159498},
                                                            {2020, 169176}}};
    int people = census[0].second;
    for (const auto& [y, n] : census)
        if (y <= year)
            people = n;
    return people;
}

std::string thousands(int n)
{
    std::string s = std::to_string(n);
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return s;
}

std::string longDate(int day)
{
    static const char* const months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    const Date d = springfield::fromStamp(day);
    return std::string(months[size_t(std::clamp(d.month, 1, 12) - 1)]) + " " + std::to_string(d.day) + ", " + std::to_string(d.year);
}

std::string upper(std::string s)
{
    for (char& c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

struct Facts {
    Date today;
    int deed = 0; // the day of what the story is about
    Front front = Front::None;
};

std::string fill(const char* text, const Facts& f, bool caps)
{
    std::string out;
    const float years = f.deed ? std::max(yearsBetween(f.deed, f.today), 0.0f) : 0.0f;
    for (const char* p = text; *p; ++p) {
        if (*p != '{') {
            out += *p;
            continue;
        }
        const std::string rest = p;
        const size_t end = rest.find('}');
        const std::string mark = rest.substr(1, end == std::string::npos ? std::string::npos : end - 1);
        std::string value;
        if (mark == "years")
            value = std::to_string(int(years));
        else if (mark == "when")
            value = longDate(f.deed);
        else if (mark == "feet")
            value = std::to_string(int(treeHeight(years) * 3.2808f));
        else if (mark == "inches")
            value = std::to_string(int(trunkRadius(years) * 6.2832f * 39.37f));
        else if (mark == "place")
            value = springfield::frontTitle(f.front);
        else if (mark == "people")
            value = thousands(population(f.today.year));
        else if (mark == "year")
            value = std::to_string(f.today.year);
        else
            value = "{" + mark + "}"; // (newsProblems finds these)
        out += caps ? upper(value) : value;
        if (end == std::string::npos)
            break;
        p += end;
    }
    return out;
}

uint64_t textHash(uint64_t h, const std::string& s)
{
    for (char c : s)
        h = (h ^ uint64_t(static_cast<unsigned char>(c))) * 0x100000001B3ull;
    return (h ^ 0xFFu) * 0x100000001B3ull;
}

bool hasOwnStory(Front f) { return f == Front::Heers || f == Front::Landers || f == Front::Electric; }

} // namespace

FrontPage frontPage(const Date& printed, const TownRecord& done, const FlagLookup& flags)
{
    FrontPage page;
    page.date = printed;
    const int today = springfield::stamp(printed);
    const bool bootShopDown = done.wrecked(Front::WalkOver) != 0 && done.wrecked(Front::WalkOver) < today;
    const bool saved = done.shopSaved() != 0 && done.shopSaved() < today && !bootShopDown;
    const bool shopGoneFirst = done.wrecked(Front::WalkOver) != 0 && done.wrecked(Front::WalkOver) <= kShopFire;
    const bool burnt = !(done.shopSaved() != 0 && done.shopSaved() < today) && !shopGoneFirst && !bootShopDown && today > kShopFire;
    const PlantedTree* tree = done.oldestTree(today);
    const int saucer = flags ? flags("tt.did.saucer") : 0;
    // The newest ruin is the news, but the biggest building the loss: one of each at most.
    Front newest = Front::None, biggest = Front::None;
    for (int i = 1; i <= int(Front::Modern); ++i) {
        const int day = done.wrecked(Front(i));
        if (day == 0 || day >= today)
            continue;
        if (newest == Front::None || day > done.wrecked(newest))
            newest = Front(i);
        if (biggest == Front::None || hasOwnStory(Front(i)))
            if (!hasOwnStory(biggest) || Front(i) == Front::Heers)
                biggest = Front(i);
    }
    // (kept in the building's own order, so the same losses give the same page)
    std::vector<Front> down;
    if (biggest != Front::None)
        down.push_back(biggest);
    if (newest != Front::None && newest != biggest)
        down.push_back(newest);

    auto consider = [&](const Story& s, int deed, Front front) {
        if (today < s.from || today > s.to)
            return;
        if (deed != 0) {
            const int days = springfield::daysBetween(springfield::fromStamp(deed), printed);
            if (days < s.minDays || days > s.maxDays)
                return;
        }
        const Facts f{printed, deed, front};
        Article a;
        a.topic = s.when == If::Wrecked ? std::string("wreck.") + springfield::frontId(front) : s.topic;
        a.headline = upper(fill(s.headline, f, true));
        a.deck = fill(s.deck, f, false);
        a.body = fill(s.body, f, false);
        a.photo = s.photo;
        a.caption = fill(s.caption, f, false);
        // Ties and small news fall another way each day, but the same way for the same day.
        uint64_t key = 0xCBF29CE484222325ull;
        key = textHash(key, s.headline);
        a.weight = s.weight + 0.9f * float(hashOf(uint64_t(today), key) % 1000u) / 1000.0f * (s.weight < 5.0f ? 1.0f : 0.1f);
        page.articles.push_back(std::move(a));
    };
    for (const Story& s : kStories)
        switch (s.when) {
        case If::Always: consider(s, 0, Front::None); break;
        case If::Saved:
            if (saved)
                consider(s, done.shopSaved(), Front::WalkOver);
            break;
        case If::Sparking:
            if (!saved && !bootShopDown)
                consider(s, 0, Front::WalkOver);
            break;
        case If::Burnt:
            if (burnt)
                consider(s, kShopFire, Front::WalkOver);
            break;
        case If::Tree:
            if (tree)
                consider(s, tree->day, Front::None);
            break;
        case If::NoTree:
            if (!tree)
                consider(s, 0, Front::None);
            break;
        case If::Wrecked:
            for (Front f : down)
                if (s.front == f || (s.front == Front::Modern && !hasOwnStory(f)))
                    consider(s, done.wrecked(f), f);
            break;
        case If::Standing:
            if (done.wrecked(s.front) == 0 || done.wrecked(s.front) >= today)
                consider(s, 0, s.front);
            break;
        case If::Saucer:
            if (saucer != 0 && saucer < today)
                consider(s, saucer, Front::None);
            break;
        }
    // The town's calendar.
    const springfield::FlagLookup look = flags ? flags : FlagLookup([](const std::string&) { return 0; });
    for (const springfield::TownEvent& e : springfield::events())
        if (const springfield::Edition* ed = springfield::editionFor(e, printed, look)) {
            Article a;
            a.topic = std::string("event.") + e.id;
            a.headline = ed->headline;
            a.deck = ed->deck;
            a.body = ed->body;
            a.weight = float(e.weight);
            page.articles.push_back(std::move(a));
        }

    std::stable_sort(page.articles.begin(), page.articles.end(), [](const Article& a, const Article& b) { return a.weight > b.weight; });
    // Five stories, one a topic, and no photo twice.
    std::set<std::string> topics, photos;
    std::vector<Article> kept;
    for (Article& a : page.articles) {
        if (kept.size() >= 5 || !topics.insert(a.topic).second)
            continue;
        if (!a.photo.empty() && !photos.insert(a.photo).second)
            a.photo.clear(), a.caption.clear();
        kept.push_back(std::move(a));
    }
    page.articles = std::move(kept);
    // The lead always has a picture: the square that year, if it brought none.
    if (!page.articles.empty() && page.articles[0].photo.empty()) {
        const int y = printed.year;
        const char* view = y < 1914 ? "square1905" : y < 1930 ? "square1915" : y < 1950 ? "square1935" : y < 1970 ? "square1955" : "square_now";
        for (Article& a : page.articles) // (from the story that had it, if one did)
            if (a.photo == view)
                a.photo.clear(), a.caption.clear();
        page.articles[0].photo = view;
        page.articles[0].caption = y < 1970 ? "The public square, looking northwest." : "Park Central Square, looking northwest.";
    }

    std::vector<std::pair<float, Advert>> ads;
    for (const AdStory& ad : kAdverts) {
        if (today < ad.from || today > ad.to)
            continue;
        if (ad.needs != Front::None && done.wrecked(ad.needs) != 0 && done.wrecked(ad.needs) < today)
            continue;
        if (ad.saved && !saved)
            continue;
        Advert a;
        a.name = ad.name;
        for (const char* l : ad.lines)
            if (l && *l)
                a.lines.push_back(l);
        const float shop = ad.needs == Front::WalkOver ? 2.0f : ad.needs != Front::None ? 1.0f : 0.0f;
        ads.push_back({shop + float(hashOf(uint64_t(today), textHash(1, ad.name)) % 100u) * 0.012f, std::move(a)});
    }
    std::stable_sort(ads.begin(), ads.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < ads.size() && i < 3; ++i)
        page.adverts.push_back(std::move(ads[i].second));

    const int y = printed.year;
    std::vector<std::pair<uint64_t, std::string>> briefs;
    for (const Brief& b : kBriefs)
        if (y >= b.from && y <= b.to)
            briefs.push_back({hashOf(uint64_t(today), textHash(3, b.text)), b.text});
    std::sort(briefs.begin(), briefs.end());
    for (auto& b : briefs)
        page.briefs.push_back(std::move(b.second));
    page.price = y < 1920 ? "TWO CENTS" : y < 1945 ? "THREE CENTS" : y < 1965 ? "FIVE CENTS" : y < 1975 ? "10 CENTS" : y < 1990 ? "25 CENTS"
                 : y < 2005 ? "50 CENTS" : y < 2020 ? "$1.50" : y < 2040 ? "$3.00" : "FREE TO ASK";
    page.edition = "VOL. " + std::to_string(y - 1899) + ", NO. " + std::to_string(int(printed.dayOfYear()) + 1);
    static const char* const skies[4][3] = {{"COLD, CLEAR", "SLEET LIKELY", "SNOW SOUTH"}, {"SHOWERS", "FAIR, WINDY", "STORMS LATE"},
                                            {"HOT", "HOT AGAIN", "FAIR, HUMID"}, {"FAIR, COOL", "FOG EARLY", "FROST TONIGHT"}};
    page.weather = skies[size_t(printed.month % 12 / 3)][size_t(hashOf(uint64_t(today), 0x5C1) % 3u)];

    uint64_t h = textHash(0xCBF29CE484222325ull, page.price + page.edition + page.weather + std::to_string(today));
    for (const Article& a : page.articles)
        h = textHash(textHash(textHash(textHash(h, a.headline), a.deck), a.body), a.photo + a.caption);
    for (const Advert& a : page.adverts) {
        h = textHash(h, a.name);
        for (const std::string& l : a.lines)
            h = textHash(h, l);
    }
    page.mark = h;
    return page;
}

std::vector<std::string> newsProblems()
{
    std::vector<std::string> bad;
    const Facts f{Date{2026, 12, 21, 8, 0}, 19551105, Front::Holland};
    for (const Story& s : kStories) {
        const std::string head = fill(s.headline, f, true), deck = fill(s.deck, f, false), body = fill(s.body, f, false) + fill(s.caption, f, false);
        const std::string name = std::string(s.headline) + ": ";
        if (head.size() > 42)
            bad.push_back(name + "headline of " + std::to_string(head.size()));
        if (deck.size() > 96)
            bad.push_back(name + "deck of " + std::to_string(deck.size()));
        if ((head + deck + body).find('{') != std::string::npos)
            bad.push_back(name + "a mark left in it");
        for (char c : head + deck + body)
            if (static_cast<unsigned char>(c) > 126)
                bad.push_back(name + "a letter the type hasn't got");
        if (std::count(body.begin(), body.end(), ' ') < 30)
            bad.push_back(name + "too short");
        if (s.from > s.to)
            bad.push_back(name + "dates the wrong way round");
    }
    return bad;
}

} // namespace sandbox::timetravel
