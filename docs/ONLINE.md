# Redline Online

Redline is becoming an online crime heist city: one shared, persistent city run by dedicated
servers, with crews planning heists together. The plan (research, network design, hosting
costs, milestones N0-N12) is the "Redline Online: heist city plan" doc in the project.

## Milestone N0: the city with no window

`RedlineServer` runs the city with no window, renderer or sound, at the simulation's fixed
60 Hz. There is no networking yet (that is N1). It proves the city runs headless and prints
what one city costs the server's CPU.

    RedlineServer                  real time until Ctrl+C, a report every 10 s
    RedlineServer --seconds 120    2 minutes of real time
    RedlineServer --steps 3600     3,600 steps as fast as the CPU can go
    RedlineServer --report 5       a report every 5 s of game time
    RedlineServer --seed 42        another city seed
    RedlineServer --at X Z         the first player stands at (X, Z)
    RedlineServer --players 48     48 players: the first plus 47 bots walking loops
    RedlineServer --spread 300     bots start up to 300 m from the first player

In Visual Studio pick `RedlineServer.exe` as the startup item. Each report line gives step
times (avg, p50, p95, p99, worst) against the 16.67 ms budget of one 60 Hz tick, the traffic and
people counts, and "late ticks" (times the server fell more than 5 ticks behind).

`game/src/net/HeadlessCity.h` is the shared piece: it owns the World and the Simulation and
times every step. `RedlineServerChecks` checks that a headless city has traffic and people,
that the player stays on the ground, and that two runs with the same seed and inputs end in
the same place (what prediction and replays in N1 rely on).

## More than one player

`Simulation::addPlayer(feet, yaw)` puts another whole `Player` body in the city; `setPlayerInput`,
`otherPlayer`, `otherPlayerIds`, `removePlayer` and `playerCount` go with it. Each one walks, runs,
jumps and ragdolls on its own input, and collision loads round every one of them. Everything else
(police, traffic, people, combat, cars, the HUD) still follows `player()` only; the next N0 PRs widen
those one system at a time.

Measured in the cloud (Linux, no asset or vehicle packs): 48 players, 47 of them bots, cost about
2.3 ms a step against the 16.67 ms tick. Traffic and people only fill round the first player so far,
so this is not yet the real load test (that is N5).

## Rules for new code from now on

- Keep game state in `Simulation` (or systems it owns), not in `main.cpp`: the server has no `main.cpp`.
- Don't add new code that assumes exactly one player. N0's next PRs turn the one player into a list.
