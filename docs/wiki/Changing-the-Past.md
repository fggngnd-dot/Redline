# Changing the past

In the time travel game (`RedlineTimeTravel`), what you do in one year is there in every later one.
The game keeps a record of each deed and the day you did it. A town or a newspaper on a given date only
knows the deeds of the days before it, so going back to before you planted a tree finds no tree.

| What you do | Where | What later years show |
| --- | --- | --- |
| Shut off the boot shop's sparking neon sign before December 3, 1955 | Hold **T** at its door, east side of the square | The shop never burns: its boot is rewired and still lit in 2026. Leave it alone and the place is boarded up, then let to somebody else |
| Plant a red oak seedling | Hold **T** at the crate of free seedlings by the bed on the square's southwest corner, then again at the bed or on any open ground | It grows at a real red oak's pace: about 1 m after a year, 6 m at ten, 20 m at seventy |
| Knock down one of the square's named buildings | Any way you like, down to about half | A pay parking lot, with a booth, a sign and the year's cars |

## The newspaper

Press **N** on foot for the paper you left home with, **Left** and **Right** to turn between it and the
day's own, and **N** or **Esc** to put it away. The one from home rewrites itself as you change things.
Racks on the square sell the paper of the day.

Every date from 1900 to 2099 has a front page. It is set in type by the game, in the style of its
decade, from about 80 stories: some are Springfield's real history, the rest is about the record above.
Its photographs are pictures the game took of its own town. Sources are in
[SOURCES.md](../springfield/SOURCES.md).

## For testing

- `--did shop:19551105,tree:19551105,wreck.heers:19551105` starts with those deeds done.
- `--paper` opens the newspaper at the start.
- `RedlinePastChecks` does all three deeds headless and looks for them in 2026. Give it a folder and it
  writes sample front pages there.

The code is `TownRecord`, `TownDeeds`, `Newspaper` and `NewsStories` in
[game/src/timetravel](../../game/src/timetravel/).
