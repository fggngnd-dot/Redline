# The room reacts

The people in the Fathom Club notice how you are doing. Win and they crowd in, cheer and put their own
chips down beside yours. Lose and they drift off. The pit boss comes over, whisky arrives free, and a
lucky table gets a new dealer. The barman takes bets on how far the ship will lean before the next
bell. Ashore, a soaked suit keeps you off the launch.

| Files | What |
|---|---|
| `src/ship/Regard.h` | What the room makes of you, -1 to 1, and your streak |
| `src/ship/Floor.h` | Where people can stand and walk: a grid, paths, places to watch each table from |
| `src/ship/Company.h` | Everybody in the hall: who walks where, the staff, the bar, the prompts |
| `src/ship/Gestures.h` | Cheering, clapping, hands on hips and the rest |
| `src/ship/WaveBook.h` | The barman's book |
| `src/Attire.h` | How wet you are, the hired jacket, and what drink does to your aim |
| `src/tokyo/Outfitters.h` | The bathhouse in Tsukiji and the pawnshop in Shimbashi |
| `src/tokyo/Lost.h` | What people dropped in the storm: find it, pawn it, or hand it in |
| `tests/RoomChecks.cpp` | `LoadedDeckRoomChecks`: no window, no graphics card |

## Keys

| Key | Where | What |
|---|---|---|
| Q, held | Seated | Look round the room with the mouse. Clicks don't count meanwhile |
| T | Seated, with the waitress beside you | Take the whisky |
| B | At the bar | Open the barman's book |
| G | At the bar | Stand your neighbour a drink, $3. They tell you something useful |
| E | At either shop | Bathe, or hire the jacket |

## Rules

- **Nothing here changes a table's odds.** `Regard` only decides how people behave.
- A bet counts by its size against the table's limit. A quarter of the limit is a bet worth watching.
- Talk fades with a time constant of 240 s while you play and 110 s after you stop, so the next table has heard.
- Eight people at most want to watch a table, four a machine, besides the regulars. They leave 1.3 m at your elbow.
  Nobody within 0.85 m of your eye is drawn while you're seated.
- The pit boss comes at heat over 55, or on a run of three with the room warm. While he watches, heat doesn't cool.
- Whisky takes 14 off your heat and adds 0.22 to how drunk you are. She stops at 0.55. If the crowd is in
  her way, whoever is nearest you steps aside.
- A run of four can bring a new dealer, at most every four minutes. Only the face changes.
- Out at the pool table nobody in the hall can see you. Nobody stops within 1.1 m of the deck door.

### The barman's book

A bell every half hour of the night (150 s). He takes bets for the first half, then counts to the bell on a
clinometer whose red drag hands stay at the furthest lean. He prices three marks from 160 simulated ships in
the sea he expects. Betting blind loses about 15, 18 and 3 % at the short, middle and long marks (3,300 bells).
He doesn't know about the pumps: moving ballast wins the bet, but when she leans with no wave to
account for it he smells it. He has $2,500 to lose in a night.

### Dress

- About 75 s in the open in a full downpour soaks you, and past half wet the launch refuses you.
- The bathhouse: $2, twenty minutes of the night, shuts at midnight. You come out dry.
- The pawnshop: a dinner jacket for $15. It travels in oiled paper, so rain no longer matters.
- The pawnshop also lends on what you find. Fourteen things lie beside the avenue lamps of
  Ginza, Shimbashi and Tsukiji, in new places every night, more as it blows harder. The
  compass shows one from 90 m. You can carry three. All fourteen come to $166: a way
  back when the tables have cleaned you out, not a living.
- The camera, the watch and the briefcase have a name in them. The pawnbroker won't take
  those; a police box will, and there's a reward. Under the
  [Pawnbroker Business Law of 1950](https://jahis.law.nagoya-u.ac.jp/lawdb/l/325a0158en) he
  had to take your name and report anything suspicious. The sums are ours.
- Pictures and tests: `--lost 0` to `13` stands you over one, `--carry 2,9` starts you with
  some in hand, `--police` starts you near a police box. `LoadedDeckLostChecks` checks the rules.

## Pictures

With `--shot`: `--buzz -1..1`, `--win N`, `--look x,y` (Q held), `--book`, `--wet 0..1`, `--shop 0` or `1`.

## What is true and what is made up

- Liners did expect dinner jackets on most nights: [Smithsonian](https://www.smithsonianmag.com/arts-culture/dress-codes-and-etiquette-part-3-the-death-of-the-dinner-jacket-on-open-water-151037925/),
  [Caronia](https://caronia2.info/cruzcues.php).
- Clinometers with drag hands exist: [Toplicht](https://toplicht.imgbolt.de/media/b1/d9/68/1731661535/3721-001.pdf).
- Changing the dealer to turn a player's luck is a superstition. We found no record of it as house practice
  at the time: [casino.org](https://www.casino.org/news/vegas-myths-re-busted-gambling-streaks-can-be-harnessed/),
  [Las Vegas Advisor](https://www.lasvegasadvisor.com/question/pit-boss-superstitions/). It's in because the ship is superstitious.
- We found no 1960s source for free drinks to winners, and the bathhouse price is an estimate.
- There is no recording of a disappointed crowd, so losses are quiet.
