#pragma once
// Crash reports. When the game crashes, a report is written to bin/crashes
// (next to the game):
//   crash-<date>-<time>.txt   what happened, where (the call stack, with
//                             function names and lines when the PDB is
//                             there), the graphics card, Windows version,
//                             memory, the notes below and the last 200 log
//                             lines
//   crash-<date>-<time>.dmp   Windows only: a minidump for Visual Studio
//                             (File > Open > the .dmp, then "Debug with
//                             Native Only" with the matching PDBs)
//   crash.txt                 a copy of the newest report
// Graphics card failures (Direct3D 12 "device removed") add a gpu-crash file
// with DRED's breadcrumbs: which GPU work was running when it died.
// Nothing is sent anywhere: the files stay on this PC.
#include <string>

namespace redline::crash {

// Installs the handlers (unhandled exceptions / signals, std::terminate,
// abort, the C runtime's invalid-parameter and pure-call errors).
// `folder` is where reports go. `dialog`: show a message box saying where the
// report is (off on CI and with REDLINE_NO_CRASH_DIALOG=1).
void install(const std::string& folder, bool dialog);

// Windows: a crash writes its minidump from a second copy of the game started
// with --crash-dump-helper <pid> <thread> <exception pointers> <file> (a
// process can deadlock dumping itself). Call this first thing in main: in that
// copy it writes the dump and returns the exit code (0 written, 2 only a lean
// one, 1 failed); otherwise, and everywhere but Windows, -1.
int runDumpHelper(int argc, char** argv);
const std::string& folder();

// A line for every report (graphics card, renderer, settings, where the
// player is...). Same key again replaces it. Cheap; call it as often as needed.
void note(const std::string& key, const std::string& value);

// A fatal error the game caught itself (an exception reaching main): writes
// the same report, without a dump. Returns the report's path ("" if none).
std::string reportError(const std::string& what);

// Writes an extra report file next to the crash reports (e.g. the GPU's
// DRED breadcrumbs), named <prefix>-<date>-<time>.txt. Returns its path.
std::string writeFile(const std::string& prefix, const std::string& body);

// The newest report from an earlier run that hasn't been mentioned yet
// ("" if none); marks it as mentioned.
std::string unseenReport();

// Crash on purpose, to check reports work: "segv" (bad memory read),
// "abort", "throw" (an exception nobody catches), "divide" (integer / 0),
// "stack" (stack overflow).
[[noreturn]] void test(const std::string& kind);

} // namespace redline::crash
