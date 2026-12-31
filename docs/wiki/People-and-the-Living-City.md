# People and the living city

![Shy Town's people: bodies, faces and clothes](../screenshots/latest/people-lineup.jpg)

Shy Town runs whether Teo is there or not: away from him the city works on the clock, near him it is
acted out by real people, trucks and cars.

## On the street

- **Pedestrians** (`Pedestrians.cpp`) walk, cross at the lights, sit on benches, phone, smoke, drink
  coffee, argue, busk, walk dogs and work, with a mix that changes by district and hour from a
  population table you can edit while playing (`assets/population/population.txt`): suits downtown at
  8 AM, a few stragglers at 3 AM.
- **They react** (`ShockingEvents.cpp`): a crash, a fight, a siren, a car on the sidewalk, a body. Each
  person picks a reaction by the kind of person they are: a glance, stopping to watch, filming it,
  calling 911, backing away, running. Greet someone with **H**; antagonize them with **Shift+H**.
  Somewhere that has become a disaster (bodies, the hurt and burning wrecks all around), or for someone
  already scared, nobody stops to film or remark: they get away or stand well back, and what they say
  is frightened. Nobody nearby repeats the words they've just heard (not within 90 s).
  (`REDLINE_OLD_CROWD_TALK=1`: the old way.)
- **How many** (`PedestrianSystem::maxPeople`, 120 at the busiest): walkers and street scenes share
  one ceiling set by how busy the block is, so a fight that scatters a scene doesn't refill the street
  past it. Of the people lying hurt, the nearest 20 stay (`maxBodies`); the furthest are cleared away.
- **The right things for the year** (the time travel game, `timetravel/Era.cpp`): in the past nobody
  phones, texts, films or jogs in the street. A witness runs to a phone booth, or calls from indoors a
  little later. Prices, fines and hospital bills follow the consumer price index, and shops, vendors
  and TV crews that didn't exist yet aren't there.
- **The time car stops the street**: parked, it draws people over. When it appears, hovers or flies,
  people stare, point and shout, drivers stop, and before 1970 some run and a few faint (they come
  round). In 1955 they call it a flying saucer; today they film it. The day a crowd first takes it for
  a saucer is remembered (the story flag `tt.did.saucer`).
- **Traffic** (`Traffic.cpp`) keeps to its lanes, obeys signals, pulls over for sirens and edges through
  red lights to let them pass.

## Residents with lives

- **Everyone has a home** (`life/Census.h`): every block holds homes by the kind of district it is,
  and the people of Kaskaw are worked out from the world plan, the same on every run.
- **Routines** (`life/Routine.h`): when each resident gets up, where they work, when they eat, what
  they do after work and on days off. Who is out on a street right now comes from their days.
- **A calendar** (`life/Calendar.h`) of games, festivals and events that draw crowds outdoors.
- **Memory** (`memory/`): people Teo has actually met remember him, and word gets round to the people
  they live and work with, adding up to his standing in each district.
- **Family, friends and revenge** (`memory/Ties.h`, `memory/Revenge.h`): everyone has a household,
  relatives elsewhere, friends, workmates and neighbours. Hurt or kill someone and they hear about it.
  Some shun Teo, shops refuse to serve him, and the angriest come after him on foot. Street memorials
  with candles and flowers go up where people died, and family hold a vigil the evening after.
- **Lives that move on** (`life/Changes.h`): the dead stay dead and are buried at the nearest church
  5 to 8 days later, with family and friends outside. The frightened leave town. Over the weeks people
  move house, change jobs, retire and have babies.
- **Their own feuds** (`memory/Feuds.h`): about 1 in 10 residents is at odds with someone they know.
  Neighbours fall out over noise, parking spots and dogs, exes and old friends over money, families
  over family, workmates over work. When two of them meet in the street, one walks over and they have
  it out (subtitled), and a bad feud comes to fists. They don't clash twice in a day, feuds cool over
  days, and after a fight or two some let it go. Dev menu (**~**, WORLD): *Feuds round here*,
  *Start an argument here*, *Start a feud fight here*.

## City services

`game/src/city/`: garbage trucks on weekly routes from 5 AM (the crew hops off and wheels the carts),
street sweepers on their days with parking aides writing tickets and tow trucks taking cars to the
impound (yours too: pay to get it back), snow plows and salt spreaders in winter, pothole crews, line
trucks with booms on the power lines, open hydrants in a heat wave, and city buses
(`city/CityBuses.cpp`) from 5 AM to 1 AM: at each stop the bus kneels, opens both doors, flips its ramp out at
about one stop in six, then closes up, rises and pulls away. A bus that can't reach a stop in four minutes skips it.
Fire departments send their aerial ladder truck as the second company to a building fire (not a house).

No floating icons or caution symbols over people: awareness is a glow at the screen edge (see
[[Police, Crime and Combat|Police-Crime-and-Combat]]).

Checks: `RedlineTrafficChecks`, `RedlineAmbientChecks`, `RedlineLifeChecks`, `RedlineMemoryChecks`,
`RedlineRevengeChecks`, `RedlineLifeChangesChecks`, `RedlineFeudChecks`, `RedlineCityServicesChecks`, `RedlineEraChecks`.
