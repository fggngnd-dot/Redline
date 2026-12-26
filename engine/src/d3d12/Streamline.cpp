// NVIDIA DLSS Super Resolution through NVIDIA Streamline: see Streamline.h.
//
// Streamline is loaded at run time (LoadLibrary + GetProcAddress), never
// linked: the game starts and runs the same without the DLLs, and nothing
// is loaded at all on AMD/Intel cards or Microsoft's software renderer.
#include "Streamline.h"

#include "redline/Log.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>

#if defined(REDLINE_HAS_STREAMLINE)
#include <windows.h>

#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>
#include <sl_dlss_g.h>
#include <sl_pcl.h>
#include <sl_reflex.h>
#include <sl_helpers.h>
#include <sl_security.h>
#endif

namespace redline::streamline {

namespace {
// REDLINE_DLSS_EMULATE=1 (CI, cards without DLSS): act as if DLSS were here
// so the renderer's whole DLSS path (render size, motion vectors, post
// effects at the window's size) runs; the renderer stretches the picture
// itself where DLSS would rebuild it. Streamline is never loaded.
bool g_emulate = false;

// NVIDIA's published render-size ratios per mode.
void ratioSize(int mode, uint32_t outW, uint32_t outH, uint32_t& w, uint32_t& h)
{
    static const float ratio[6] = {1.0f, 1.0f, 1.0f / 1.5f, 1.0f / 1.7241f, 0.5f, 1.0f / 3.0f};
    const float k = ratio[std::clamp(mode, 0, 5)];
    w = std::max(1u, uint32_t(std::lround(float(outW) * k)));
    h = std::max(1u, uint32_t(std::lround(float(outH) * k)));
}

bool emulateRequested()
{
    const char* e = std::getenv("REDLINE_DLSS_EMULATE");
    return e && *e && std::strcmp(e, "0") != 0;
}
} // namespace

bool emulated() { return g_emulate; }

const char* modeName(int mode)
{
    switch (mode) {
    case 1: return "DLAA";
    case 2: return "Quality";
    case 3: return "Balanced";
    case 4: return "Performance";
    case 5: return "Ultra Performance";
    default: return "Off";
    }
}

#if !defined(REDLINE_HAS_STREAMLINE)

// Built without the SDK (it couldn't be downloaded, REDLINE_DLSS was OFF, or
// this isn't Windows): DLSS is simply never available.
void start(ID3D12Device*, IDXGIAdapter1*, std::string& status)
{
    g_emulate = emulateRequested();
    status = g_emulate ? "emulated (REDLINE_DLSS_EMULATE: the renderer's DLSS path with a plain stretch, no NVIDIA code)"
                       : "not in this build (NVIDIA Streamline wasn't downloaded when it was configured)";
}
bool loaded() { return false; }
bool available() { return g_emulate; }
IDXGIFactory2* upgradeFactory(IDXGIFactory2* factory) { return factory; }
bool renderSize(int mode, uint32_t outW, uint32_t outH, uint32_t& w, uint32_t& h)
{
    if (!g_emulate || mode <= 0 || outW == 0 || outH == 0)
        return false;
    ratioSize(mode, outW, outH, w, h);
    return true;
}
bool evaluate(const FrameInputs&, std::string& error)
{
    error = "DLSS is not in this build";
    return false;
}
void shutdown() {}
bool frameGenAvailable() { return false; }
int frameGenMaxMultiplier() { return 1; }
const std::string& frameGenStatus()
{
    static const std::string s = "not in this build";
    return s;
}
bool reflexAvailable() { return false; }
HRESULT createCommandQueue(ID3D12Device* device, const D3D12_COMMAND_QUEUE_DESC& desc, ID3D12CommandQueue** queue)
{
    return device->CreateCommandQueue(&desc, IID_PPV_ARGS(queue));
}
void setFrameGenLoaded(bool) {}
bool frameGenLoaded() { return false; }
void beginFrame(int) {}
void renderStart() {}
void renderEnd() {}
void presentStart() {}
void presentEnd() {}
bool frameGeneration(const FrameGenInputs&, std::string& error)
{
    error = "Frame Generation is not in this build";
    return false;
}
void frameGenOff() {}
uint32_t framesPresented() { return 0; }
bool setConstants(const FrameInputs&, std::string&) { return false; }

#else

namespace {

// Streamline's entry points, from sl.interposer.dll.
struct Api {
    PFun_slInit* init = nullptr;
    PFun_slShutdown* shutdown = nullptr;
    PFun_slIsFeatureSupported* isFeatureSupported = nullptr;
    PFun_slSetTagForFrame* setTagForFrame = nullptr;
    PFun_slSetConstants* setConstants = nullptr;
    PFun_slEvaluateFeature* evaluateFeature = nullptr;
    PFun_slUpgradeInterface* upgradeInterface = nullptr;
    PFun_slGetFeatureFunction* getFeatureFunction = nullptr;
    PFun_slGetNewFrameToken* getNewFrameToken = nullptr;
    PFun_slSetD3DDevice* setD3DDevice = nullptr;
    PFun_slGetFeatureVersion* getFeatureVersion = nullptr;
    PFun_slFreeResources* freeResources = nullptr;
    PFun_slSetFeatureLoaded* setFeatureLoaded = nullptr;
    // Each feature's own (through slGetFeatureFunction once it is loaded).
    PFun_slDLSSGetOptimalSettings* getOptimalSettings = nullptr;
    PFun_slDLSSSetOptions* setOptions = nullptr;
    PFun_slDLSSGGetState* fgGetState = nullptr;
    PFun_slDLSSGSetOptions* fgSetOptions = nullptr;
    PFun_slReflexSleep* reflexSleep = nullptr;
    PFun_slReflexSetOptions* reflexSetOptions = nullptr;
    PFun_slPCLSetMarker* pclSetMarker = nullptr;
};

struct State {
    HMODULE module = nullptr;
    Api api;
    bool loaded = false;    // slInit succeeded (slShutdown owed)
    bool available = false; // DLSS runs on this device
    uint32_t frame = 0;     // our own frame count, for slGetNewFrameToken
    sl::FrameToken* token = nullptr; // this frame's
    bool frameBegun = false;         // beginFrame() ran and renderStart() hasn't yet
    bool constantsSet = false;       // setConstants() ran for this token
    std::string lastError;  // logged once each
    bool warnedVram = false; // eWarnOutOfVRAM logged once
    // Frame Generation + Reflex.
    bool fgSupported = false, fgLoaded = false, reflex = false, pcl = false;
    int fgMax = 1;            // most frames per rendered frame (2 = 2x)
    std::string fgStatus = "not checked";
    int reflexMode = -1;      // last set (0 off, 1 on, 2 boost)
    int fgLastMode = -1;      // last multiplier set (1 = off) / paused
    void* proxyDevice = nullptr; // Streamline's proxy of the device (kept for the game's life)
    // Cached optimal render size for the last (mode, output size) asked for.
    int cachedMode = -1;
    uint32_t cachedOutW = 0, cachedOutH = 0, cachedW = 0, cachedH = 0;
};
State g;

// A fixed id for Redline (Streamline asks for an NVIDIA application id or an
// engine type + project id; we are a custom engine).
constexpr const char* kProjectId = "6f3b2a8e-41c7-4d95-b0e2-7a9c5d13e864";

std::wstring exeFolder()
{
    wchar_t path[MAX_PATH * 2]{};
    const DWORD n = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
    std::wstring s(path, n);
    const size_t slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring(L".") : s.substr(0, slash);
}

void logFromStreamline(sl::LogType type, const char* msg)
{
    if (!msg)
        return;
    std::string m(msg);
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r'))
        m.pop_back();
    if (type == sl::LogType::eError)
        log::error("Streamline: " + m);
    else if (type == sl::LogType::eWarn)
        log::warn("Streamline: " + m);
}

template <typename T>
bool proc(T*& out, const char* name)
{
    out = reinterpret_cast<T*>(reinterpret_cast<void*>(GetProcAddress(g.module, name)));
    return out != nullptr;
}

std::string resultText(sl::Result r)
{
    switch (r) {
    case sl::Result::eErrorDriverOutOfDate: return "the NVIDIA driver is too old for DLSS: update it";
    case sl::Result::eErrorOSOutOfDate: return "Windows is too old for DLSS: update Windows";
    case sl::Result::eErrorOSDisabledHWS: return "hardware-accelerated GPU scheduling is off in Windows' graphics settings";
    case sl::Result::eErrorNoSupportedAdapterFound:
    case sl::Result::eErrorAdapterNotSupported: return "this graphics card doesn't support DLSS (needs a GeForce RTX)";
    default: return sl::getResultAsStr(r);
    }
}

void copyMatrix(sl::float4x4& out, const glm::mat4& m)
{
    // Streamline's matrices are row-major for row vectors (v * M): that is
    // the transpose of glm's column-vector matrix, which stored column by
    // column is exactly the same 16 floats.
    for (int r = 0; r < 4; ++r)
        out.row[r] = sl::float4(m[r][0], m[r][1], m[r][2], m[r][3]);
}

sl::DLSSMode slMode(int mode)
{
    switch (mode) {
    case 1: return sl::DLSSMode::eDLAA;
    case 2: return sl::DLSSMode::eMaxQuality;
    case 3: return sl::DLSSMode::eBalanced;
    case 4: return sl::DLSSMode::eMaxPerformance;
    case 5: return sl::DLSSMode::eUltraPerformance;
    default: return sl::DLSSMode::eOff;
    }
}

void unload()
{
    if (g.loaded && g.api.shutdown)
        g.api.shutdown();
    g.loaded = false;
    g.available = false;
    g.fgSupported = false;
    g.fgLoaded = false;
    g.reflex = false;
    g.pcl = false;
    // The DLL stays mapped until the game quits: proxies it made may still be
    // released after this, and unloading under them would crash.
}

} // namespace

void start(ID3D12Device* device, IDXGIAdapter1* adapter, std::string& status)
{
    if (g.loaded) {
        status = "already started";
        return;
    }
    if (emulateRequested()) {
        g_emulate = true;
        status = "emulated (REDLINE_DLSS_EMULATE: the renderer's DLSS path with a plain stretch, no NVIDIA code)";
        return;
    }
    const char* off = std::getenv("REDLINE_NO_DLSS");
    if (off && *off && std::strcmp(off, "0") != 0) {
        status = "turned off (REDLINE_NO_DLSS)";
        return;
    }
    DXGI_ADAPTER_DESC1 desc{};
    if (!adapter || FAILED(adapter->GetDesc1(&desc))) {
        status = "no graphics card information";
        return;
    }
    if (desc.VendorId != 0x10DE || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
        status = "needs an NVIDIA GeForce RTX graphics card";
        return;
    }
    const std::wstring folder = exeFolder();
    const std::wstring interposer = folder + L"\\sl.interposer.dll";
    if (GetFileAttributesW(interposer.c_str()) == INVALID_FILE_ATTRIBUTES) {
        status = "sl.interposer.dll is missing next to the game (rebuild to copy it)";
        return;
    }
    // Only ever load NVIDIA's own signed DLL (Streamline then checks the
    // signatures of its plugins itself).
    if (!sl::security::verifyEmbeddedSignature(interposer.c_str())) {
        status = "sl.interposer.dll failed NVIDIA's signature check: not loaded";
        log::error("DLSS: " + status);
        return;
    }
    g.module = LoadLibraryExW(interposer.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g.module) {
        status = "couldn't load sl.interposer.dll (error " + std::to_string(GetLastError()) + ")";
        return;
    }
    Api& a = g.api;
    if (!proc(a.init, "slInit") || !proc(a.shutdown, "slShutdown") ||
        !proc(a.isFeatureSupported, "slIsFeatureSupported") || !proc(a.setTagForFrame, "slSetTagForFrame") ||
        !proc(a.setConstants, "slSetConstants") || !proc(a.evaluateFeature, "slEvaluateFeature") ||
        !proc(a.upgradeInterface, "slUpgradeInterface") || !proc(a.getFeatureFunction, "slGetFeatureFunction") ||
        !proc(a.getNewFrameToken, "slGetNewFrameToken") || !proc(a.setD3DDevice, "slSetD3DDevice") ||
        !proc(a.getFeatureVersion, "slGetFeatureVersion") || !proc(a.freeResources, "slFreeResources") ||
        !proc(a.setFeatureLoaded, "slSetFeatureLoaded")) {
        status = "sl.interposer.dll is missing functions (wrong version?)";
        return;
    }

    static const std::wstring pluginFolder = folder;
    static const wchar_t* pluginPaths[] = {pluginFolder.c_str()};
    static const std::wstring logFolder = folder + L"\\logs";
    CreateDirectoryW(logFolder.c_str(), nullptr);
    static const sl::Feature features[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};

    sl::Preferences pref{};
    pref.showConsole = false;
    pref.logLevel = sl::LogLevel::eDefault;
    pref.pathsToPlugins = pluginPaths;
    pref.numPathsToPlugins = 1;
    pref.pathToLogsAndData = logFolder.c_str(); // bin\logs\sl.log
    pref.logMessageCallback = &logFromStreamline;
    // Manual hooking: Streamline only sees what we hand it (the device, the
    // swap chain's factory); every other call goes straight to Direct3D.
    // Over-the-air updates: the NVIDIA driver may bring a newer DLSS model.
    // Frame-based tagging: we tag with slSetTagForFrame (per frame token), which
    // Streamline refuses with eErrorInvalidIntegration unless this flag is set
    // (vvslov's RTX 5060 Ti fell back to TAA the first time DLSS tagged its images).
    pref.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking |
                 sl::PreferenceFlags::eAllowOTA | sl::PreferenceFlags::eLoadDownloadedPlugins |
                 sl::PreferenceFlags::eUseFrameBasedResourceTagging;
    pref.featuresToLoad = features;
    pref.numFeaturesToLoad = uint32_t(std::size(features));
    pref.engine = sl::EngineType::eCustom;
    pref.engineVersion = "Redline";
    pref.projectId = kProjectId;
    pref.renderAPI = sl::RenderAPI::eD3D12;

    sl::Result r = a.init(pref, sl::kSDKVersion);
    if (r != sl::Result::eOk) {
        status = "Streamline didn't start: " + resultText(r);
        return;
    }
    g.loaded = true;
    r = a.setD3DDevice(device);
    if (r != sl::Result::eOk) {
        status = "Streamline didn't take the device: " + resultText(r);
        unload();
        return;
    }
    sl::AdapterInfo info{};
    info.deviceLUID = reinterpret_cast<uint8_t*>(&desc.AdapterLuid);
    info.deviceLUIDSizeInBytes = sizeof(LUID);
    r = a.isFeatureSupported(sl::kFeatureDLSS, info);
    if (r != sl::Result::eOk) {
        status = resultText(r);
        unload();
        return;
    }
    void* fn = nullptr;
    if (a.getFeatureFunction(sl::kFeatureDLSS, "slDLSSGetOptimalSettings", fn) == sl::Result::eOk)
        a.getOptimalSettings = reinterpret_cast<PFun_slDLSSGetOptimalSettings*>(fn);
    fn = nullptr;
    if (a.getFeatureFunction(sl::kFeatureDLSS, "slDLSSSetOptions", fn) == sl::Result::eOk)
        a.setOptions = reinterpret_cast<PFun_slDLSSSetOptions*>(fn);
    if (!a.getOptimalSettings || !a.setOptions) {
        status = "the DLSS plugin is missing functions";
        unload();
        return;
    }
    g.available = true;

    // Reflex + PC latency markers (any GeForce), then Frame Generation (RTX 40/50).
    auto feature = [&](sl::Feature f, const char* name, auto*& out) {
        void* p = nullptr;
        if (a.getFeatureFunction(f, name, p) == sl::Result::eOk && p)
            out = reinterpret_cast<std::remove_reference_t<decltype(out)>>(p);
        return out != nullptr;
    };
    g.pcl = a.isFeatureSupported(sl::kFeaturePCL, info) == sl::Result::eOk &&
            feature(sl::kFeaturePCL, "slPCLSetMarker", a.pclSetMarker);
    g.reflex = g.pcl && a.isFeatureSupported(sl::kFeatureReflex, info) == sl::Result::eOk &&
               feature(sl::kFeatureReflex, "slReflexSleep", a.reflexSleep) &&
               feature(sl::kFeatureReflex, "slReflexSetOptions", a.reflexSetOptions);
    r = a.isFeatureSupported(sl::kFeatureDLSS_G, info);
    if (r != sl::Result::eOk) {
        g.fgStatus = resultText(r);
    } else if (!g.reflex) {
        g.fgStatus = "needs NVIDIA Reflex, which isn't available";
    } else if (!feature(sl::kFeatureDLSS_G, "slDLSSGGetState", a.fgGetState) ||
               !feature(sl::kFeatureDLSS_G, "slDLSSGSetOptions", a.fgSetOptions)) {
        g.fgStatus = "the Frame Generation plugin is missing functions";
    } else {
        sl::DLSSGState st{};
        g.fgMax = 2;
        if (a.fgGetState(sl::ViewportHandle(0), st, nullptr) == sl::Result::eOk && st.numFramesToGenerateMax >= 1)
            g.fgMax = int(std::min<uint32_t>(st.numFramesToGenerateMax, 5u)) + 1;
        g.fgSupported = true;
        g.fgStatus = "ready (up to " + std::to_string(g.fgMax) + "x)";
    }
    // Loaded only while the player has it on (the renderer reloads it and
    // remakes the swap chain): loaded, the game draws into Streamline's own
    // buffers and pays a copy every frame even with it off.
    a.setFeatureLoaded(sl::kFeatureDLSS_G, false);
    g.fgLoaded = false;

    sl::FeatureVersion v{};
    status = "ready";
    if (a.getFeatureVersion(sl::kFeatureDLSS, v) == sl::Result::eOk)
        status = "ready (Streamline " + v.versionSL.toStr() + ", DLSS " + v.versionNGX.toStr() + ")";
}

bool loaded() { return g.loaded; }
bool available() { return g.available || g_emulate; }

IDXGIFactory2* upgradeFactory(IDXGIFactory2* factory)
{
    if (!g.loaded || !factory)
        return factory;
    void* p = factory;
    // On success p is the proxy, which has taken over the reference passed in.
    if (g.api.upgradeInterface(&p) != sl::Result::eOk || !p) {
        log::warn("DLSS: couldn't upgrade the DXGI factory; DLSS off");
        unload();
        return factory;
    }
    return static_cast<IDXGIFactory2*>(p);
}

bool renderSize(int mode, uint32_t outW, uint32_t outH, uint32_t& w, uint32_t& h)
{
    if (g_emulate && mode > 0 && outW > 0 && outH > 0) {
        ratioSize(mode, outW, outH, w, h);
        return true;
    }
    if (!g.available || mode <= 0 || outW == 0 || outH == 0)
        return false;
    if (mode == g.cachedMode && outW == g.cachedOutW && outH == g.cachedOutH) {
        w = g.cachedW;
        h = g.cachedH;
        return w > 0 && h > 0;
    }
    sl::DLSSOptions o{};
    o.mode = slMode(mode);
    o.outputWidth = outW;
    o.outputHeight = outH;
    sl::DLSSOptimalSettings s{};
    if (g.api.getOptimalSettings(o, s) != sl::Result::eOk || s.optimalRenderWidth == 0 || s.optimalRenderHeight == 0)
        ratioSize(mode, outW, outH, s.optimalRenderWidth, s.optimalRenderHeight); // NVIDIA's published ratios
    g.cachedMode = mode;
    g.cachedOutW = outW;
    g.cachedOutH = outH;
    g.cachedW = std::min(s.optimalRenderWidth, outW);
    g.cachedH = std::min(s.optimalRenderHeight, outH);
    w = g.cachedW;
    h = g.cachedH;
    return true;
}

namespace {
bool failed(const std::string& what, sl::Result r, std::string& error)
{
    const std::string e = what + ": " + resultText(r);
    if (e != g.lastError) {
        log::error("Streamline: " + e);
        g.lastError = e;
    }
    error = e;
    return false;
}

void marker(sl::PCLMarker m)
{
    if (g.pcl && g.token)
        g.api.pclSetMarker(m, *g.token);
}

// A new frame token (our own frame count, so markers, constants and tags of
// one frame all match the frame that is presented).
bool newToken()
{
    sl::FrameToken* token = nullptr;
    const uint32_t index = g.frame++;
    if (g.api.getNewFrameToken(token, &index) != sl::Result::eOk || !token)
        return false;
    g.token = token;
    g.constantsSet = false;
    return true;
}
} // namespace

void beginFrame(int reflexMode)
{
    if (!g.loaded || !newToken())
        return;
    g.frameBegun = true;
    if (g.reflex) {
        // Frame Generation needs Reflex on; otherwise the player's choice.
        const int mode = g.fgLoaded ? std::max(reflexMode, 1) : std::clamp(reflexMode, 0, 2);
        if (mode != g.reflexMode) {
            sl::ReflexOptions o{};
            o.mode = mode == 2 ? sl::ReflexMode::eLowLatencyWithBoost : mode == 1 ? sl::ReflexMode::eLowLatency : sl::ReflexMode::eOff;
            o.frameLimitUs = 0;
            if (g.api.reflexSetOptions(o) == sl::Result::eOk)
                g.reflexMode = mode;
        }
        // Waits (on the CPU) until the best moment to start this frame: input
        // is read as late as possible without the GPU waiting.
        g.api.reflexSleep(*g.token);
    }
    marker(sl::PCLMarker::eSimulationStart);
}

void renderStart()
{
    if (!g.loaded)
        return;
    if (!g.frameBegun) { // nobody called beginFrame() this frame (tools, tests)
        if (!newToken())
            return;
        marker(sl::PCLMarker::eSimulationStart);
    }
    g.frameBegun = false;
    marker(sl::PCLMarker::eSimulationEnd);
    marker(sl::PCLMarker::eRenderSubmitStart);
}

void renderEnd() { marker(sl::PCLMarker::eRenderSubmitEnd); }
void presentStart() { marker(sl::PCLMarker::ePresentStart); }
void presentEnd() { marker(sl::PCLMarker::ePresentEnd); }

bool setConstants(const FrameInputs& in, std::string& error)
{
    if (!g.available && !g.fgLoaded)
        return false;
    if (!g.token && !newToken())
        return failed("no frame token", sl::Result::eErrorInvalidParameter, error);
    sl::Constants c{};
    copyMatrix(c.cameraViewToClip, in.viewToClip);
    copyMatrix(c.clipToCameraView, glm::inverse(in.viewToClip));
    copyMatrix(c.clipToLensClip, glm::mat4(1.0f));
    copyMatrix(c.clipToPrevClip, in.clipToPrevClip);
    copyMatrix(c.prevClipToClip, glm::inverse(in.clipToPrevClip));
    c.jitterOffset = sl::float2(in.jitterPixels.x, in.jitterPixels.y);
    c.mvecScale = sl::float2(1.0f, 1.0f); // already UV units, pointing at last frame
    c.cameraPinholeOffset = sl::float2(0.0f, 0.0f);
    c.cameraPos = sl::float3(in.cameraPos.x, in.cameraPos.y, in.cameraPos.z);
    c.cameraUp = sl::float3(in.cameraUp.x, in.cameraUp.y, in.cameraUp.z);
    c.cameraRight = sl::float3(in.cameraRight.x, in.cameraRight.y, in.cameraRight.z);
    c.cameraFwd = sl::float3(in.cameraForward.x, in.cameraForward.y, in.cameraForward.z);
    c.cameraNear = in.nearPlane;
    c.cameraFar = in.farPlane;
    c.cameraFOV = in.fovY;
    c.cameraAspectRatio = in.aspect;
    c.depthInverted = sl::Boolean::eTrue;
    c.cameraMotionIncluded = sl::Boolean::eTrue;
    c.motionVectors3D = sl::Boolean::eFalse;
    c.reset = in.reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    c.orthographicProjection = sl::Boolean::eFalse;
    c.motionVectorsDilated = sl::Boolean::eFalse;
    c.motionVectorsJittered = sl::Boolean::eFalse;
    const sl::Result r = g.api.setConstants(c, *g.token, sl::ViewportHandle(0));
    if (r != sl::Result::eOk)
        return failed("camera constants", r, error);
    g.constantsSet = true;
    return true;
}

bool evaluate(const FrameInputs& in, std::string& error)
{
    if (!g.available)
        return false;
    if (!g.constantsSet && !setConstants(in, error))
        return false;
    const Api& a = g.api;
    const sl::ViewportHandle viewport(0);

    sl::DLSSOptions o{};
    o.mode = slMode(in.mode);
    o.outputWidth = in.output.width;
    o.outputHeight = in.output.height;
    o.colorBuffersHDR = sl::Boolean::eTrue;
    o.useAutoExposure = in.exposure.resource ? sl::Boolean::eFalse : sl::Boolean::eTrue;
    // Presets left at default: NVIDIA's current recommended model per mode
    // (transformer K/M/L as of 310.x), updated by the driver over the air.
    // REDLINE_DLSS_PRESET=J, K, L or M picks one for every mode, to compare on a
    // real card (L: sharper and steadier than K, but slower).
    if (const char* p = std::getenv("REDLINE_DLSS_PRESET"); p && *p) {
        const char c = char(*p & ~0x20);
        if (c >= 'J' && c <= 'M') {
            const auto preset = sl::DLSSPreset(uint32_t(sl::DLSSPreset::ePresetJ) + uint32_t(c - 'J'));
            o.dlaaPreset = o.qualityPreset = o.balancedPreset = o.performancePreset = o.ultraPerformancePreset =
                o.ultraQualityPreset = preset;
        }
    }
    sl::Result r = a.setOptions(viewport, o);
    if (r != sl::Result::eOk)
        return failed("DLSS options", r, error);

    sl::Resource color(sl::ResourceType::eTex2d, in.color.resource, uint32_t(in.color.state));
    sl::Resource depth(sl::ResourceType::eTex2d, in.depth.resource, uint32_t(in.depth.state));
    sl::Resource motion(sl::ResourceType::eTex2d, in.motion.resource, uint32_t(in.motion.state));
    sl::Resource output(sl::ResourceType::eTex2d, in.output.resource, uint32_t(in.output.state));
    sl::Resource exposure(sl::ResourceType::eTex2d, in.exposure.resource, uint32_t(in.exposure.state));
    const sl::Extent renderExtent{0, 0, in.color.width, in.color.height};
    const sl::Extent outExtent{0, 0, in.output.width, in.output.height};
    const sl::Extent oneByOne{0, 0, 1, 1};
    sl::ResourceTag tags[5] = {
        sl::ResourceTag(&color, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eOnlyValidNow, &renderExtent),
        sl::ResourceTag(&output, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eOnlyValidNow, &outExtent),
        sl::ResourceTag(&depth, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent),
        sl::ResourceTag(&motion, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent),
        sl::ResourceTag(&exposure, sl::kBufferTypeExposure, sl::ResourceLifecycle::eOnlyValidNow, &oneByOne),
    };
    const uint32_t tagCount = in.exposure.resource ? 5u : 4u;
    auto* cmd = reinterpret_cast<sl::CommandBuffer*>(in.commandList);
    r = a.setTagForFrame(*g.token, viewport, tags, tagCount, cmd);
    if (r != sl::Result::eOk)
        return failed("tagging DLSS's images", r, error);

    const sl::BaseStructure* inputs[] = {&viewport};
    r = a.evaluateFeature(sl::kFeatureDLSS, *g.token, inputs, 1, cmd);
    if (r == sl::Result::eWarnOutOfVRAM) {
        // Only a warning: DLSS ran and wrote its picture. Streamline adds it after
        // a successful evaluate whenever DXGI's budget for this process reads
        // used up (it can dip while the window is in the background). Falling back
        // to TAA here threw DLSS away for the session on vvslov's RTX 5060 Ti.
        if (!g.warnedVram) {
            log::warn("DLSS: Streamline says the video memory budget is used up (DLSS still ran)");
            g.warnedVram = true;
        }
        r = sl::Result::eOk;
    }
    if (r != sl::Result::eOk)
        return failed("DLSS evaluate", r, error);
    g.lastError.clear();
    return true;
}

bool frameGenAvailable() { return g.fgSupported; }
int frameGenMaxMultiplier() { return g.fgSupported ? g.fgMax : 1; }
const std::string& frameGenStatus() { return g.fgStatus; }
bool reflexAvailable() { return g.reflex; }
bool frameGenLoaded() { return g.fgLoaded; }

HRESULT createCommandQueue(ID3D12Device* device, const D3D12_COMMAND_QUEUE_DESC& desc, ID3D12CommandQueue** queue)
{
    if (g.loaded && !g.proxyDevice) {
        // The proxy takes over the reference it is given; kept for the game's life.
        device->AddRef();
        void* p = device;
        if (g.api.upgradeInterface(&p) == sl::Result::eOk && p && p != device)
            g.proxyDevice = p;
        else
            device->Release();
    }
    if (g.proxyDevice)
        return static_cast<ID3D12Device*>(g.proxyDevice)->CreateCommandQueue(&desc, IID_PPV_ARGS(queue));
    return device->CreateCommandQueue(&desc, IID_PPV_ARGS(queue));
}

void setFrameGenLoaded(bool loaded)
{
    if (!g.fgSupported || loaded == g.fgLoaded)
        return;
    if (g.api.setFeatureLoaded(sl::kFeatureDLSS_G, loaded) == sl::Result::eOk) {
        g.fgLoaded = loaded;
        g.fgLastMode = -1;
        log::info(loaded ? "DLSS Frame Generation loaded" : "DLSS Frame Generation unloaded");
    }
}

void frameGenOff()
{
    if (!g.fgLoaded || g.fgLastMode == 1)
        return;
    sl::DLSSGOptions o{};
    o.mode = sl::DLSSGMode::eOff;
    o.flags = sl::DLSSGFlags::eRetainResourcesWhenOff;
    g.api.fgSetOptions(sl::ViewportHandle(0), o);
    g.fgLastMode = 1;
}

bool frameGeneration(const FrameGenInputs& in, std::string& error)
{
    if (!g.fgLoaded || !g.token)
        return false;
    const Api& a = g.api;
    const sl::ViewportHandle viewport(0);
    const int multiplier = in.paused ? 1 : std::clamp(in.multiplier, 1, g.fgMax);
    sl::DLSSGOptions o{};
    o.mode = multiplier > 1 ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
    o.numFramesToGenerate = uint32_t(std::max(multiplier - 1, 1));
    // Off in menus and pauses keeps its memory, so turning it back on doesn't stutter.
    o.flags = sl::DLSSGFlags::eRetainResourcesWhenOff;
    o.numBackBuffers = in.backBufferCount;
    o.mvecDepthWidth = in.depth.width;
    o.mvecDepthHeight = in.depth.height;
    o.colorWidth = in.hudless.width;
    o.colorHeight = in.hudless.height;
    o.colorBufferFormat = uint32_t(in.backBufferFormat);
    o.hudLessBufferFormat = uint32_t(in.backBufferFormat);
    // The HUD and the world are interpolated apart and put back together:
    // no smeared text or minimap while things move behind them.
    o.enableUserInterfaceRecomposition = sl::Boolean::eTrue;
    sl::Result r = a.fgSetOptions(viewport, o);
    if (r != sl::Result::eOk)
        return failed("Frame Generation options", r, error);
    g.fgLastMode = multiplier;

    sl::Resource depth(sl::ResourceType::eTex2d, in.depth.resource, uint32_t(in.depth.state));
    sl::Resource motion(sl::ResourceType::eTex2d, in.motion.resource, uint32_t(in.motion.state));
    sl::Resource hudless(sl::ResourceType::eTex2d, in.hudless.resource, uint32_t(in.hudless.state));
    sl::Resource uiAlpha(sl::ResourceType::eTex2d, in.uiAlpha.resource, uint32_t(in.uiAlpha.state));
    const sl::Extent renderExtent{0, 0, in.depth.width, in.depth.height};
    const sl::Extent outExtent{0, 0, in.hudless.width, in.hudless.height};
    // Valid until Present: the renderer leaves all four alone until then.
    sl::ResourceTag tags[4] = {
        sl::ResourceTag(&depth, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent),
        sl::ResourceTag(&motion, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent),
        sl::ResourceTag(&hudless, sl::kBufferTypeHUDLessColor, sl::ResourceLifecycle::eValidUntilPresent, &outExtent),
        sl::ResourceTag(&uiAlpha, sl::kBufferTypeUIAlpha, sl::ResourceLifecycle::eValidUntilPresent, &outExtent),
    };
    r = a.setTagForFrame(*g.token, viewport, tags, 4, reinterpret_cast<sl::CommandBuffer*>(in.commandList));
    if (r != sl::Result::eOk)
        return failed("tagging Frame Generation's images", r, error);
    return true;
}

uint32_t framesPresented()
{
    if (!g.fgLoaded)
        return 0;
    sl::DLSSGState st{};
    if (g.api.fgGetState(sl::ViewportHandle(0), st, nullptr) != sl::Result::eOk)
        return 0;
    return st.numFramesActuallyPresented;
}

void shutdown()
{
    if (g.loaded && g.available && g.api.freeResources)
        g.api.freeResources(sl::kFeatureDLSS, sl::ViewportHandle(0));
    unload();
}

#endif

} // namespace redline::streamline
