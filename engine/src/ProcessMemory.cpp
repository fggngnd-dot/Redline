#include <redline/ProcessMemory.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <cstdio>
#include <cstring>
#endif

namespace redline {

ProcessMemory processMemory()
{
    ProcessMemory m;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof pmc)) {
        m.ramMB = double(pmc.WorkingSetSize) / 1048576.0;
        m.peakRamMB = double(pmc.PeakWorkingSetSize) / 1048576.0;
        m.committedMB = double(pmc.PrivateUsage) / 1048576.0;
    }
#else
    if (std::FILE* f = std::fopen("/proc/self/status", "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            long kb = 0;
            if (std::sscanf(line, "VmRSS: %ld kB", &kb) == 1)
                m.ramMB = double(kb) / 1024.0;
            else if (std::sscanf(line, "VmHWM: %ld kB", &kb) == 1)
                m.peakRamMB = double(kb) / 1024.0;
            else if (std::sscanf(line, "VmData: %ld kB", &kb) == 1)
                m.committedMB = double(kb) / 1024.0;
        }
        std::fclose(f);
    }
#endif
    return m;
}

} // namespace redline
