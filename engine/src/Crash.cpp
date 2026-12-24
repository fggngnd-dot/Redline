#include <redline/Crash.h>
#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// After windows.h:
#include <dbghelp.h>
#include <psapi.h>
#else
#include <execinfo.h>
#include <fcntl.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace redline::crash {
namespace {

std::string g_folder;
bool g_dialog = false;
std::atomic<bool> g_crashing{false};
std::mutex g_notesLock;
std::map<std::string, std::string>& notes()
{
    static auto* n = new std::map<std::string, std::string>; // lives to the very end
    return *n;
}

std::string stamp(bool forFileName)
{
    const std::time_t now = std::time(nullptr);
    char buf[40] = "";
    if (const std::tm* tm = std::localtime(&now))
        std::strftime(buf, sizeof buf, forFileName ? "%Y%m%d-%H%M%S" : "%Y-%m-%d %H:%M:%S", tm);
    return buf;
}

std::string notesText()
{
    std::unique_lock<std::mutex> g(g_notesLock, std::try_to_lock);
    if (!g.owns_lock())
        return "  (busy)\n";
    std::string out;
    for (const auto& [k, v] : notes())
        out += "  " + k + ": " + v + "\n";
    return out.empty() ? "  (none)\n" : out;
}

std::string buildText()
{
    std::string b = "Built " __DATE__ " " __TIME__;
#if defined(_MSC_VER)
    b += ", MSVC " + std::to_string(_MSC_VER);
#elif defined(__clang__)
    b += ", Clang " __clang_version__;
#elif defined(__GNUC__)
    b += ", GCC " __VERSION__;
#endif
#if defined(NDEBUG)
    b += ", release";
#else
    b += ", debug";
#endif
    return b;
}

bool writeText(const fs::path& path, const std::string& text)
{
    std::FILE* f = std::fopen(path.string().c_str(), "wb");
    if (!f)
        return false;
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    return true;
}

// Keeps the newest `keep` files starting with `prefix` (crash dumps add up).
void prune(const std::string& prefix, const std::string& ext, size_t keep)
{
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(g_folder, ec)) {
        const std::string n = e.path().filename().string();
        if (n.rfind(prefix, 0) == 0 && e.path().extension() == ext)
            files.push_back(e.path());
    }
    if (files.size() <= keep)
        return;
    std::sort(files.begin(), files.end()); // names carry the date: oldest first
    for (size_t i = 0; i + keep < files.size(); ++i)
        fs::remove(files[i], ec);
}

std::string composeReport(const std::string& what, const std::string& detail, const std::string& stack,
                          const std::string& system)
{
    std::string r;
    r += "Redline crash report\n";
    r += "====================\n";
    r += "When:  " + stamp(false) + "\n";
    r += "What:  " + what + "\n";
    r += "Build: " + buildText() + "\n";
    if (!log::filePath().empty())
        r += "Log:   " + log::filePath() + "\n";
    if (!detail.empty())
        r += "\n" + detail;
    if (!stack.empty())
        r += "\nCall stack (innermost first):\n" + stack;
    r += "\nNotes:\n" + notesText();
    if (!system.empty())
        r += "\nSystem:\n" + system;
    r += "\nLast log lines:\n" + log::recent(200);
    return r;
}

// Writes crash-<time>.txt and crash.txt; returns the first's path.
std::string saveReport(const std::string& text, const std::string& name)
{
    std::error_code ec;
    fs::create_directories(g_folder, ec);
    const fs::path file = fs::path(g_folder) / (name + ".txt");
    if (!writeText(file, text))
        return {};
    writeText(fs::path(g_folder) / "crash.txt", text);
    prune("crash-", ".txt", 20);
    return file.string();
}

#ifdef _WIN32
// ---------------------------------------------------------------- Windows ---

const char* exceptionName(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "EXCEPTION_ACCESS_VIOLATION (bad memory access)";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_INVALID_OPERATION: return "EXCEPTION_FLT_INVALID_OPERATION";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR: return "EXCEPTION_IN_PAGE_ERROR (a file the game was reading went away?)";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_PRIV_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_STACK_OVERFLOW: return "EXCEPTION_STACK_OVERFLOW";
    case EXCEPTION_BREAKPOINT: return "EXCEPTION_BREAKPOINT";
    case 0xE06D7363: return "C++ exception nobody caught";
    case 0xC0000409: return "STATUS_STACK_BUFFER_OVERRUN (fast fail / security check)";
    case 0xE0000100: return "abort() / std::terminate";
    case 0xE0000101: return "C runtime: invalid parameter";
    case 0xE0000102: return "C runtime: pure virtual function call";
    default: return "unknown exception";
    }
}

std::string moduleOf(DWORD64 address, DWORD64* offset)
{
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &m) ||
        !m) {
        *offset = address;
        return "?";
    }
    char path[MAX_PATH] = "";
    GetModuleFileNameA(m, path, MAX_PATH);
    *offset = address - reinterpret_cast<DWORD64>(m);
    const char* slash = std::strrchr(path, '\\');
    return slash ? slash + 1 : path;
}

std::string walkStack(HANDLE thread, const CONTEXT& start)
{
    HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
    char exe[MAX_PATH] = "";
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (char* slash = std::strrchr(exe, '\\'))
        *slash = 0;
    const bool symbols = SymInitialize(process, exe, TRUE) == TRUE;
    CONTEXT ctx = start;
    STACKFRAME64 frame{};
#if defined(_M_X64) || defined(__x86_64__)
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = ctx.Rip;
    frame.AddrFrame.Offset = ctx.Rbp;
    frame.AddrStack.Offset = ctx.Rsp;
#elif defined(_M_ARM64) || defined(__aarch64__)
    const DWORD machine = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrPC.Offset = ctx.Pc;
    frame.AddrFrame.Offset = ctx.Fp;
    frame.AddrStack.Offset = ctx.Sp;
#else
    const DWORD machine = IMAGE_FILE_MACHINE_I386;
    frame.AddrPC.Offset = ctx.Eip;
    frame.AddrFrame.Offset = ctx.Ebp;
    frame.AddrStack.Offset = ctx.Esp;
#endif
    frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
    std::string out;
    for (int depth = 0; depth < 64; ++depth) {
        if (!StackWalk64(machine, process, thread, &frame, &ctx, nullptr, SymFunctionTableAccess64, SymGetModuleBase64,
                         nullptr) ||
            frame.AddrPC.Offset == 0)
            break;
        const DWORD64 pc = frame.AddrPC.Offset;
        DWORD64 offset = 0;
        const std::string module = moduleOf(pc, &offset);
        char line[1024];
        std::snprintf(line, sizeof line, "  %2d  %s+0x%llx", depth, module.c_str(), static_cast<unsigned long long>(offset));
        out += line;
        if (symbols) {
            alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512] = {};
            auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = 511;
            DWORD64 disp = 0;
            if (SymFromAddr(process, pc, &disp, sym)) {
                std::snprintf(line, sizeof line, "  %s+0x%llx", sym->Name, static_cast<unsigned long long>(disp));
                out += line;
            }
            IMAGEHLP_LINE64 src{};
            src.SizeOfStruct = sizeof(src);
            DWORD lineDisp = 0;
            if (SymGetLineFromAddr64(process, pc, &lineDisp, &src)) {
                std::snprintf(line, sizeof line, "  (%s:%lu)", src.FileName, static_cast<unsigned long>(src.LineNumber));
                out += line;
            }
        }
        out += "\n";
    }
    if (symbols)
        SymCleanup(process);
    if (!symbols)
        out += "  (no symbols: function names need the .pdb files next to the game)\n";
    return out;
}

std::string systemText()
{
    std::string s;
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
        if (auto fn = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")))) {
            OSVERSIONINFOW v{};
            v.dwOSVersionInfoSize = sizeof v;
            if (fn(&v) == 0)
                s += "  Windows " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + " build " +
                     std::to_string(v.dwBuildNumber) + (v.dwBuildNumber >= 22000 ? " (Windows 11)" : "") + "\n";
        }
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    s += "  " + std::to_string(si.dwNumberOfProcessors) + " CPU threads\n";
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m)) {
        char line[160];
        std::snprintf(line, sizeof line, "  RAM: %.1f GB, %.1f GB free (%lu%% in use)\n", double(m.ullTotalPhys) / 1073741824.0,
                      double(m.ullAvailPhys) / 1073741824.0, static_cast<unsigned long>(m.dwMemoryLoad));
        s += line;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) {
        char line[160];
        std::snprintf(line, sizeof line, "  The game: %.0f MB in RAM (peak %.0f MB), %.0f MB committed\n",
                      double(pmc.WorkingSetSize) / 1048576.0, double(pmc.PeakWorkingSetSize) / 1048576.0,
                      double(pmc.PagefileUsage) / 1048576.0);
        s += line;
    }
    return s;
}

struct CrashJob {
    std::string reason;
    EXCEPTION_POINTERS* ep = nullptr;
    DWORD threadId = 0;
    HANDLE thread = nullptr;
    std::string report;
};

// Runs on its own thread: the crashed one may have no stack left.
DWORD WINAPI writeCrash(void* param)
{
    CrashJob& job = *static_cast<CrashJob*>(param);
    const std::string name = "crash-" + stamp(true);
    std::error_code ec;
    fs::create_directories(g_folder, ec);

    // The minidump: threads, stacks, modules and the memory they point at.
    std::string dumpLine;
    const fs::path dumpPath = fs::path(g_folder) / (name + ".dmp");
    // First from a helper process (this exe started again with --crash-dump-helper):
    // Microsoft's advice, because MiniDumpWriteDump from inside the crashed process
    // suspends its other threads and can deadlock on a lock one of them holds (a CI
    // run hung 20 minutes in it). In here only if the helper can't.
    bool helped = false;
    {
        wchar_t exe[MAX_PATH] = {};
        if (GetModuleFileNameW(nullptr, exe, MAX_PATH) > 0) {
            wchar_t args[96];
            std::swprintf(args, 96, L" --crash-dump-helper %lu %lu %llx ", static_cast<unsigned long>(GetCurrentProcessId()),
                          static_cast<unsigned long>(job.threadId),
                          static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(job.ep)));
            std::wstring cmd = L"\"" + std::wstring(exe) + L"\"" + args + L"\"" + dumpPath.wstring() + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof si;
            PROCESS_INFORMATION pi{};
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            if (CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                               nullptr, &si, &pi)) {
                DWORD code = 1;
                if (WaitForSingleObject(pi.hProcess, 120000) == WAIT_OBJECT_0)
                    GetExitCodeProcess(pi.hProcess, &code);
                else
                    TerminateProcess(pi.hProcess, 1);
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                std::error_code sizeError;
                if ((code == 0 || code == 2) && fs::file_size(dumpPath, sizeError) > 0 && !sizeError) {
                    helped = true;
                    dumpLine = "Dump:  " + dumpPath.string() +
                               (code == 2 ? " (lean: the full dump failed in the helper)" : "") + "\n";
                }
            }
        }
    }
    HANDLE file = helped ? INVALID_HANDLE_VALUE
                         : CreateFileW(dumpPath.wstring().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (helped)
        prune("crash-", ".dmp", 5);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = job.threadId;
        mei.ExceptionPointers = job.ep;
        mei.ClientPointers = FALSE;
        const auto type = MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithDataSegs |
                                        MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules |
                                        MiniDumpWithHandleData | MiniDumpWithProcessThreadData);
        BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type, job.ep ? &mei : nullptr,
                                    nullptr, nullptr);
        std::string note;
        if (!ok) {
            // The rich dump can fail while other threads (the GPU driver's, WARP's shader
            // workers) are changing the memory it follows (ERROR_PARTIAL_COPY): fall back to
            // a lean one (threads, stacks, modules) rather than none.
            char why[96];
            std::snprintf(why, sizeof why, " (lean: the full dump failed, error %lu)", static_cast<unsigned long>(GetLastError()));
            note = why;
            SetFilePointer(file, 0, nullptr, FILE_BEGIN);
            SetEndOfFile(file);
            ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                                   MINIDUMP_TYPE(MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules),
                                   job.ep ? &mei : nullptr, nullptr, nullptr);
            if (!ok) {
                std::snprintf(why, sizeof why, " (error %lu)", static_cast<unsigned long>(GetLastError()));
                note = why;
            }
        }
        CloseHandle(file);
        dumpLine = ok ? "Dump:  " + dumpPath.string() + note + "\n" : "Dump:  could not be written" + note + "\n";
        if (!ok)
            fs::remove(dumpPath, ec);
        prune("crash-", ".dmp", 5);
    }

    std::string detail = dumpLine;
    std::string stack;
    if (job.ep && job.ep->ExceptionRecord) {
        const EXCEPTION_RECORD& rec = *job.ep->ExceptionRecord;
        DWORD64 offset = 0;
        const std::string module = moduleOf(reinterpret_cast<DWORD64>(rec.ExceptionAddress), &offset);
        char line[512];
        std::snprintf(line, sizeof line, "Exception: 0x%08lX %s\nAt: %s+0x%llx (thread %lu)\n",
                      static_cast<unsigned long>(rec.ExceptionCode), exceptionName(rec.ExceptionCode), module.c_str(),
                      static_cast<unsigned long long>(offset), static_cast<unsigned long>(job.threadId));
        detail += line;
        if (rec.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec.NumberParameters >= 2) {
            const ULONG_PTR kind = rec.ExceptionInformation[0];
            std::snprintf(line, sizeof line, "It tried to %s address 0x%llx%s\n",
                          kind == 0 ? "read" : kind == 1 ? "write" : "run code at",
                          static_cast<unsigned long long>(rec.ExceptionInformation[1]),
                          rec.ExceptionInformation[1] < 0x10000 ? " (a null pointer)" : "");
            detail += line;
        }
        if (job.ep->ContextRecord)
            stack = walkStack(job.thread, *job.ep->ContextRecord);
    }
    job.report = composeReport(job.reason, detail, stack, systemText());
    const std::string path = saveReport(job.report, name);
    log::error("Redline crashed: report saved to " + path);
    if (g_dialog) {
        const std::string msg = "Redline crashed. A crash report was saved to:\n\n" + path +
                                "\n\nPlease send this file (and the .dmp next to it) along with what you were doing.";
        MessageBoxA(nullptr, msg.c_str(), "Redline crashed", MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
    }
    return 0;
}

[[noreturn]] void handleCrash(const char* reason, EXCEPTION_POINTERS* ep)
{
    if (!g_crashing.exchange(true)) {
        CrashJob job;
        job.reason = reason;
        job.ep = ep;
        job.threadId = GetCurrentThreadId();
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &job.thread, 0, FALSE,
                        DUPLICATE_SAME_ACCESS);
        if (HANDLE t = CreateThread(nullptr, 1 << 20, writeCrash, &job, 0, nullptr)) {
            WaitForSingleObject(t, INFINITE);
            CloseHandle(t);
        }
        if (job.thread)
            CloseHandle(job.thread);
    } else {
        Sleep(INFINITE); // another thread is writing the report; it ends the process
    }
    const DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 3;
    TerminateProcess(GetCurrentProcess(), code);
    std::abort(); // not reached
}

LONG WINAPI onUnhandled(EXCEPTION_POINTERS* ep)
{
    handleCrash("The game crashed (unhandled exception)", ep);
}

// For crashes that aren't exceptions: a record that looks like one, with the
// stack where we are now.
[[noreturn]] void crashHere(const char* reason, DWORD code)
{
    CONTEXT ctx{};
    RtlCaptureContext(&ctx);
    EXCEPTION_RECORD rec{};
    rec.ExceptionCode = code;
#if defined(_M_X64) || defined(__x86_64__)
    rec.ExceptionAddress = reinterpret_cast<void*>(ctx.Rip);
#endif
    EXCEPTION_POINTERS ep{&rec, &ctx};
    handleCrash(reason, &ep);
}

void onAbortSignal(int) { crashHere("abort() was called", 0xE0000100); }

#if defined(_MSC_VER)
void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t)
{
    crashHere("The C runtime was given an invalid parameter", 0xE0000101);
}
void onPureCall() { crashHere("A pure virtual function was called (an object used after it was destroyed?)", 0xE0000102); }
#endif

#else
// ------------------------------------------------------------ Linux / Unix ---

const char* signalName(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV (bad memory access)";
    case SIGBUS: return "SIGBUS (bad memory alignment / mapping)";
    case SIGFPE: return "SIGFPE (arithmetic error, e.g. integer divide by zero)";
    case SIGILL: return "SIGILL (illegal instruction)";
    case SIGABRT: return "SIGABRT (abort() / std::terminate)";
    default: return "signal";
    }
}

std::string systemText()
{
    std::string s;
    utsname u{};
    if (uname(&u) == 0)
        s += std::string("  ") + u.sysname + " " + u.release + " " + u.machine + "\n";
    s += "  " + std::to_string(std::thread::hardware_concurrency()) + " CPU threads\n";
    return s;
}

std::string backtraceText(int skip)
{
    void* frames[64];
    const int n = backtrace(frames, 64);
    std::string out;
    if (char** names = backtrace_symbols(frames, n)) {
        for (int i = skip; i < n; ++i) {
            char line[16];
            std::snprintf(line, sizeof line, "  %2d  ", i - skip);
            out += line;
            out += names[i];
            out += "\n";
        }
        std::free(names);
    }
    return out;
}

void onSignal(int sig, siginfo_t* info, void*)
{
    if (!g_crashing.exchange(true)) {
        char detail[256];
        std::snprintf(detail, sizeof detail, "Signal: %d %s\nAddress: %p%s\n", sig, signalName(sig), info ? info->si_addr : nullptr,
                      info && reinterpret_cast<uintptr_t>(info->si_addr) < 0x10000 && sig == SIGSEGV ? " (a null pointer)" : "");
        // Not strictly signal-safe (it allocates): good enough for a game's crash
        // report; the default action below still ends the process either way.
        const std::string report = composeReport("The game crashed (" + std::string(signalName(sig)) + ")", detail,
                                                 backtraceText(1) +
                                                     "  (names: addr2line -f -C -e RedlineSandbox <the +0x... offsets>)\n",
                                                 systemText());
        const std::string path = saveReport(report, "crash-" + stamp(true));
        const std::string msg = "[redline] ERROR: Redline crashed: report saved to " + path + "\n";
        (void)!::write(2, msg.data(), msg.size());
    }
    std::signal(sig, SIG_DFL); // SA_RESETHAND did this too; then crash for real (core dump, exit code)
    std::raise(sig);
}
#endif

void onTerminate()
{
    std::string why = "std::terminate was called";
    if (std::exception_ptr e = std::current_exception()) {
        try {
            std::rethrow_exception(e);
        } catch (const std::exception& x) {
            why = std::string("An exception nobody caught: ") + x.what();
        } catch (...) {
            why = "An exception nobody caught (not a std::exception)";
        }
    }
    log::error(why);
#ifdef _WIN32
    crashHere("std::terminate (see the last log lines)", 0xE0000100);
#else
    std::abort(); // the SIGABRT handler writes the report
#endif
}

} // namespace

#ifdef _WIN32
int runDumpHelper(int argc, char** argv)
{
    if (argc < 6 || std::strcmp(argv[1], "--crash-dump-helper") != 0)
        return -1;
    // Silent and on its own: no crash handlers here (a crash in the helper can't start
    // another), and no Windows error dialog if it does crash. It opens no window (no
    // console: CREATE_NO_WINDOW), loads nothing of the game, and ends as soon as the
    // dump is written or can't be (the parent kills it after 2 minutes anyway).
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    const DWORD pid = static_cast<DWORD>(std::strtoul(argv[2], nullptr, 10));
    const DWORD tid = static_cast<DWORD>(std::strtoul(argv[3], nullptr, 10));
    const auto ep = static_cast<uintptr_t>(std::strtoull(argv[4], nullptr, 16));
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE, FALSE, pid);
    if (!process)
        return 1;
    HANDLE file = CreateFileW(fs::path(argv[5]).wstring().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        CloseHandle(process);
        return 1;
    }
    MINIDUMP_EXCEPTION_INFORMATION mei{};
    mei.ThreadId = tid;
    mei.ExceptionPointers = reinterpret_cast<PEXCEPTION_POINTERS>(ep); // an address in the crashed process
    mei.ClientPointers = TRUE;
    const auto full = MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithDataSegs | MiniDumpWithThreadInfo |
                                    MiniDumpWithUnloadedModules | MiniDumpWithHandleData | MiniDumpWithProcessThreadData);
    int result = 0;
    if (!MiniDumpWriteDump(process, pid, file, full, ep ? &mei : nullptr, nullptr, nullptr)) {
        // Its other threads still run and can change what the full dump follows (ERROR_PARTIAL_COPY).
        SetFilePointer(file, 0, nullptr, FILE_BEGIN);
        SetEndOfFile(file);
        result = MiniDumpWriteDump(process, pid, file, MINIDUMP_TYPE(MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules),
                                   ep ? &mei : nullptr, nullptr, nullptr)
                     ? 2
                     : 1;
    }
    CloseHandle(file);
    CloseHandle(process);
    return result;
}
#else
int runDumpHelper(int, char**) { return -1; }
#endif

void install(const std::string& folder, bool dialog)
{
    g_folder = folder;
    g_dialog = dialog;
    std::set_terminate(onTerminate);
#ifdef _WIN32
    SetUnhandledExceptionFilter(onUnhandled);
    std::signal(SIGABRT, onAbortSignal);
#if defined(_MSC_VER)
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // our report instead of the CRT's dialog
    _set_invalid_parameter_handler(onInvalidParameter);
    _set_purecall_handler(onPureCall);
#endif
    // Room to run the handler after a stack overflow.
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);
#else
    static std::vector<char> altStack(256 * 1024);
    stack_t ss{};
    ss.ss_sp = altStack.data();
    ss.ss_size = altStack.size();
    sigaltstack(&ss, nullptr);
    struct sigaction sa {};
    sa.sa_sigaction = onSignal;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    for (int sig : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT})
        sigaction(sig, &sa, nullptr);
#endif
}

const std::string& folder() { return g_folder; }

void note(const std::string& key, const std::string& value)
{
    std::lock_guard<std::mutex> g(g_notesLock);
    notes()[key] = value;
}

std::string reportError(const std::string& what)
{
    if (g_folder.empty())
        return {};
    return saveReport(composeReport("A fatal error stopped the game: " + what, "", "", systemText()), "crash-" + stamp(true));
}

std::string writeFile(const std::string& prefix, const std::string& body)
{
    if (g_folder.empty())
        return {};
    std::error_code ec;
    fs::create_directories(g_folder, ec);
    const fs::path file = fs::path(g_folder) / (prefix + "-" + stamp(true) + ".txt");
    if (!writeText(file, body))
        return {};
    prune(prefix + "-", ".txt", 20);
    return file.string();
}

std::string unseenReport()
{
    std::error_code ec;
    const fs::path report = fs::path(g_folder) / "crash.txt";
    const fs::path marker = fs::path(g_folder) / ".seen";
    if (g_folder.empty() || !fs::exists(report, ec))
        return {};
    if (fs::exists(marker, ec) && fs::last_write_time(marker, ec) >= fs::last_write_time(report, ec))
        return {};
    writeText(marker, "The newest crash report has been mentioned in the log.\n");
    return report.string();
}

namespace {
// Kept out of line and opaque to the optimiser so each test really crashes.
volatile int g_zero = 0;
int* volatile g_null = nullptr;
int recurse(int depth)
{
    volatile char pad[4096];
    pad[0] = char(depth);
    if (depth > (1 << 30)) // never: the stack runs out long before
        return pad[0];
    return recurse(depth + 1) + pad[0];
}
} // namespace

void test(const std::string& kind)
{
    log::warn("Crash test: " + kind + " (on purpose, to check crash reports)");
    if (kind == "abort")
        std::abort();
    if (kind == "throw")
        throw std::runtime_error("crash test: an exception nobody catches");
    if (kind == "divide") {
        volatile int x = 1 / g_zero;
        (void)x;
    }
    if (kind == "stack")
        (void)recurse(0);
    *g_null = 42; // "segv" and anything else
    std::abort();
}

} // namespace redline::crash
