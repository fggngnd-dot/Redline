#pragma once

// How much RAM the game itself holds, now and at its highest so far (Windows:
// the working set, Linux: resident set size). 0 where the system doesn't say.
// For the exit report and CI: a scene's peak shows what a feature costs.

namespace redline {

struct ProcessMemory {
    double ramMB = 0.0;      // in RAM now
    double peakRamMB = 0.0;  // the most it has held at once
    double committedMB = 0.0; // Windows: private memory it has asked for (RAM + page file); Linux: virtual data size
};

ProcessMemory processMemory();

} // namespace redline
