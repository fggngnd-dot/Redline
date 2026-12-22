# The dice den and the card room

Two rooms ashore with a game on the floor of each. Both games are the ones in
`HOUSE-GAMES.md`; this is where you play them.

| Files | What |
|---|---|
| `src/rooms/Rooms.h` | Both rooms: their doors, walking about inside, sitting down |
| `src/rooms/Room.h` | What a room has to provide; yen, wooden markers, rush mats, a lamp that swings |
| `src/rooms/DiceDen.cpp` | The vault under the railway, and cho-han |
| `src/rooms/CardRoom.cpp` | The room over the lender's shop, and oicho-kabu |
| `src/rooms/Kneel.h` | People sitting on the floor, reaching for things |
| `assets/sounds/den/` | Recordings, CC0; see `CREDITS.md` there |

## Putting them in

`rooms-wiring.patch`, next to this file, is everything outside `src/rooms/` that isn't committed:

    git apply --3way loaded_deck/docs/rooms-wiring.patch

Delete the patch once it's in. What it does:

- `main.cpp`: loads `tokyo_kit.gltf`, asks for the doors in the street, runs and draws the room
  you're in, and skips drawing the city meanwhile, since neither room has a window you can see out of.
  "The arches" goes on the map. A new night starts both rooms afresh.
- `Soundscape`: what you hear indoors. Without it the street's rain plays in the vault.

`People` is already changed on the branch: six outfits, the `Mat...` ones, for people sitting on mats without shoes.
They go last in the list because `lookOf` counts on it (`d >= Dress::MatShirt`).

A room is drawn 300 m above its own door, inside a closed box. The streamed city stays loaded round the
door, and nothing outside shows.

## The den

- The door is in a railway pier near the timetable's `den`. It opens at nine and shuts at three; before
  that nobody answers. E knocks.
- Point at the left half of the screen for cho (even), the right half for han (odd). Click bets the marker you hold,
  right click takes it back, Space says you're ready. You can't get up while money is down.
- The most you may bet on a throw is 100,000 yen, 300,000 after midnight.
- Trains cross every 38 to 95 seconds. They shake the lamp and the dust, and now and then turn a die over under the cup.
- The thrower strips to the waist, so nobody can say he hides dice.

## The card room

- Up the lender's stairs, by F at his door (E still pays him).
- Click a card to back it, right click takes it back, Space deals. 1 draws, 2 stands. The rules
  settle forced hands by themselves.
- If you lose more than you hold, the rest goes on what you owe.

## Money

Both rooms play in yen, at the 360 to the dollar of 1964. Yen that don't make a whole dollar stay with the
rooms (`Purse::loose`).

## Invented here

- The markers. Lengthwise for even and crosswise for odd is ours, so a mat reads at a glance.
- The regulars, the bet limits, and the lender's men having a game upstairs.

## Pictures and tests

- `--room den,16` or `--room cards,9`: sat down, that many seconds into a game.
- `--room den --aboard x,z,yaw,pitch`: standing there, in the room's own frame.
- `--den`: outside its door.

Played by script:

    --den --hour 21.5 --play "W=1.6;E;wait=1.5;W=2.1;E;wait=9;click=0.3,0.5;Space;wait=14;E"
    --lender --hour 21.5 --play "W=2.0;F;wait=1.5;turn=-60;W=0.55;E;wait=3;click=0.44,0.6;Space;wait=8;2"

These, the way out of both rooms, knocking before nine, trying to get up with money down and betting more
than you hold have all been run on the merged game. Losing more than you hold, the 27:00 closing, a new night begun from
inside a room and a real mouse have not. Nobody has listened to the sound yet: the runs are silent.

## Cost

Graphics card time on the RTX 5060 Ti at 2560x1440, three runs each: den 6.7 to 7.5 ms, card room 5.3 to 9.7 ms,
street outside the den's door 8.9 to 9.2 ms, of which the door and its lookout are about 0.3 ms. Another
program was using the card during most of the runs.
