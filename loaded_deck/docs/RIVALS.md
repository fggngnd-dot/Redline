# The rivals and the Captain's table

Five regulars play the ship's tables all night with their own money. At ten they go
through the door by the bar to the Captain's cabin, where there is five-card stud until four.
The rules of the stud are in `HOUSE-GAMES.md`.

| Files | What |
|---|---|
| `src/Habits.h` | Who they are, what they know, how they bet, and their money. No drawing |
| `src/ship/Rivals.h` | Walking about, playing the real tables, drinks, the loan, going to the cabin |
| `src/ship/Figures.h` | Their six bodies (the Captain's too): moving faces, hats, hands that reach |
| `src/ship/Cabin.h` | The cabin, its door and its swinging lamp |
| `src/ship/StudTable.cpp` | The Captain's table |
| `tests/RivalChecks.cpp` | `LoadedDeckRivalChecks`: the money and the habits |
| `docs/rivals-wiring.patch` | The changes to `main.cpp`, `Aboard.*` and `Company.*` that switch it all on |

## Who they are

| | Game | Starts with | How they play |
|---|---|---|---|
| Shintaro Kuze, shipping heir | Roulette | $8,000 | Black and his grandfather's three ships (8, 17, 26), and more each time he loses, up to four times |
| Amos Teller, retired card sharp | Blackjack | $3,500 | Basic play and a count of the cards |
| Reiko Asagiri, film star | Craps | $5,000 | The line, the field on a whim, and the eight when she's winning |
| Walt Dubiak, Navy cook on leave | Craps | $1,200 | The pass line and odds behind it, the best bet in the room |
| Edith Vane, widow with a system | Roulette | $2,500 | The Labouchère, from her book |

They lay real bets on the real tables: the wheel and the dice you play are the ones that pay them.
Anyone who runs out goes home on the launch, except the sharp, whom the house keeps in chips.

Each has a secret, and each secret is worth something at cards. T stands them a whisky ($3): the first glass
gets you who they are, the second a word about somebody else, the third the secret. They need a while between glasses.
Y borrows $500 from the heir, and pays him back $600.

## The Captain's table

- Open from ten at night until four. You need $1,000 to be let in.
- 2 buys $1,000 in chips, whenever you're not in a hand.
- 1 folds, 2 checks or calls, 3 bets or raises, the wheel sets how much, 4 goes all in. E leaves.
- Right click a face to lean in. You're told what you can see in the face and the hands, and if you know that person's
  secret, what it means. Some of them show what they hold, one shows the opposite, one does it on purpose, and one shows nothing.
- The ante is $25 and the least bet $50. Both double at one in the morning.
- At four the Captain gives his chronometer to whoever is furthest ahead. If it's you, the purser pays $2,500 for it. You must have
  played eight hands.

## Things worth knowing

- `renderer.sceneProbe` is off inside the cabin. The cube of reflections is small and gets no lamp light, so in a little dark room
  the bare bulb came out of it as gold patches sliding over the walls and clothes.
- The faces use the 34 expression units of the `teo` pack. Only the face's own triangles are rebuilt each frame, and
  only within 7 m; past 12 m the light body is drawn.

## Invented here

Everybody, their ships, films and families; the cabin; the chronometer as a prize; and all the stakes.

## Pictures and tests

- `--sit 35 --hour 22.5`: at the Captain's table.
- `--aboard -8.2,-19.2,0,0 --hour 22.2`: outside its door. In a script, `go=captain`.

Played by script:

    --aboard -8.2,-19.2,0,0 --hour 22.2 --cash 4000 --play "wait=0.5;E;wait=1.5;W=0.6;E;wait=2;2;wait=30;2;wait=12;rclick=0.42,0.34;wait=2"
    --aboard 0.4,1.2,0,-10 --hour 20.5 --cash 4000 --play "wait=14;T;wait=2;Y"
