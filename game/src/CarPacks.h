#pragma once
// Light copies read on demand. Most of the catalogue's meshes are read at start, but a supercar's light pack
// (~14 MB in memory and ~11 MB on the GPU each, two dozen of them) is read only once a car of that model is about
// to appear, on a worker so the first one doesn't hitch, and let go a minute after the last one has gone.
// CarModelData::lazyPack marks such a model; its meshes stay empty until it is resident.
//
// The heavy trucks can use the same loader: mark their models lazyPack (buildCarModel) and they come and go
// the same way.

#include <vector>

namespace sandbox {

struct CarModelData;

namespace carpacks {

// The models this loader fills in (Simulation's own list, which outlives every request).
void attach(std::vector<CarModelData>* models);
// Stop filling them in (only if they are the ones attached).
void detach(const std::vector<CarModelData>* models);
// Is the model's light copy in memory? (Always true for a model that isn't lazy.)
bool ready(int model);
// Ask for it: read on a worker, taken in at the next update(). Any thread.
void request(int model);
// Read it now on this thread (a car is about to stand there: a dev spawn, a car show, a save).
void loadNow(int model);
// Take in what the worker read, and let go of the models no car has used for a while. inUse[m]: a car of
// model m is in the world now (physics or traffic ghost). Main thread, once a step.
void update(const std::vector<bool>& inUse, float seconds);
// Let go of it at the next update() if no car of it is about then, instead of a minute later (a room of them
// left behind: the showroom on the way out). Main thread.
void letGoSoon(int model);
// How many models are resident now, and how much their meshes take (for the memory log).
int residentCount();
size_t residentBytes();
// Wait for every read under way (tests, screenshots).
void finishLoads();
// On: update() waits for every read asked for, so a model is ready the step after it was asked for, however
// fast the machine. A deterministic game (Simulation::deterministic: the checks) has to have this, or which
// supercar turns up where depends on the worker's timing, and the same run plays differently on CI.
void waitForReads(bool on);

} // namespace carpacks
} // namespace sandbox
