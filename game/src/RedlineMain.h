#pragma once
// The whole program, for either game: the crime game (RedlineSandbox) or the
// time travel game (RedlineTimeTravel). One set of code, compiled once
// (main.cpp); each program is a few lines in programs/.
int redlineMain(int argc, char** argv, bool timeTravel);
