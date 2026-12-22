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
- **Traffic** (`Traffic.cpp`) keeps to its lanes, obeys signals, pulls over for sirens and edges through
  red lights to let them pass.

## Springfield's calendar

In the time travel game some real dates have something on that the day before doesn't
(`game/src/springfield/Calendar.*` has the dates, `DatedEvents.*` puts them in the streets). The map and the
compass mark them.

- **The cobra scare**, 15 August to 25 October 1953: eleven cobras, each on its own day and street east of the
  square. Neighbors, police and a loudspeaker car playing to the snakes. Deal with one yourself, or watch how it
  ends. One you kill stays dead when you come back to that day.
- **Live television**, Saturdays from 2 July 1955 to 24 September 1960, 5 November 1955 among them: the truck at the
  theater on South Jefferson from the morning, the line from five, doors at half past, on the air from 6:30 to 8.
  Walk on stage and the whole country sees you.

What is real and what is guessed: `docs/springfield/SOURCES.md`. Checks: `RedlineSpringfieldEventsChecks`.

## Residents with lives

- **Everyone has a home** (`life/Census.h`): every block holds homes by the kind of district it is,
  and the people of Kaskaw are worked out from the world plan, the same on every run.
- **Routines** (`life/Routine.h`): when each resident gets up, where they work, when they eat, what
  they do after work and on days off. Who is out on a street right now comes from their days.
- **A calendar** (`life/Calendar.h`) of games, festivals and events that draw crowds outdoors.
- **Memory** (`memory/`): people Teo has actually met remember him, and word gets round to the people
  they live and work with, adding up to his standing in each district.

## City services

`game/src/city/`: garbage trucks on weekly routes from 5 AM (the crew hops off and wheels the carts),
street sweepers on their days with parking aides writing tickets and tow trucks taking cars to the
impound (yours too: pay to get it back), snow plows and salt spreaders in winter, pothole crews, line
trucks with booms on the power lines, open hydrants in a heat wave.

No floating icons or caution symbols over people: awareness is a glow at the screen edge (see
[[Police, Crime and Combat|Police-Crime-and-Combat]]).

Checks: `RedlineTrafficChecks`, `RedlineAmbientChecks`, `RedlineLifeChecks`, `RedlineMemoryChecks`,
`RedlineCityServicesChecks`.
