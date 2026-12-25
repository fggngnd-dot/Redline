# Story, jobs and activities

## The story

The story is planned as a branching one in the spirit of Fallout and The Walking Dead: choices that
stick, eight endings, New Game Plus, and Roz as a companion. Built so far: the opening mission "Out"
(Teo comes out of Crook County Jail), Act 1 and Act 2 ("The Climb"). The rest of the story waits until
the game's foundation is further along.

- **Missions are data** (`assets/missions/*.mission`, read by `game/src/story/MissionScript.h`):
  objectives, routes, cast lines with voice slots, timed choices, checkpoints and flags. A writer can
  change a mission and reload it from the dev menu (STORY tab) without rebuilding.
- **Story state** (`StoryState.h`): every flag, choice, loyalty and standing, saved with the game.
- **Cutscenes** use the cinematic camera: crane shots, handheld close-ups, over-the-shoulder cuts that
  keep the 180-degree line, depth of field, letterbox bars.
- Shortcuts: `10-story-out.bat`, `12-act-one.bat`, `13-act-two.bat`, `14-act-one-finale.bat`.

## Jobs

- **Gig apps** on the phone (`game/src/gigs/`): food delivery, parcels and rides, with demand by hour,
  base pay, peak pay, surge and tips, offers that ping and run out, ratings from how smoothly you drive
  (sideways acceleration and jerk, like a real passenger feels it).
- **Bounty hunting** for a bail bondsman: skips who give up, run or fight; bring them in alive or not.
- **Repo jobs**: take back cars on defaulted loans.
- **Strangers and side jobs** from mission files with blips on the map.

## Street events

`game/src/encounters/`: things nobody planned happen near Teo. A purse snatch, a mugging, a carjacking
at a red light, someone collapsing, a breakdown, a foot chase. Help, ignore, or make it worse; money
and police reports follow.

## Games and activities

- **Street dice** (`game/src/dice/`): real street craps on the curb. The dice are actually thrown and
  read from the face that lands up (fair over 24,000 test throws); no house, the others fade your bet;
  sore losers, robbers, the police and loaded dice.
- **Bar games and more** (`game/src/activities/`): eight-ball pool with real ball physics, darts, bags
  (cornhole), shuffleboard, bar dice, park chess against hustlers, batting cages, mini golf and golf,
  karts on a raceway, skateboarding.

![In the dice game: the point's on, money's down](../screenshots/latest/dice-play.jpg)

Checks: `RedlineMissionChecks`, `RedlineGigChecks`, `RedlineEncounterChecks`, `RedlineDiceChecks`,
`RedlinePoolChecks`.
