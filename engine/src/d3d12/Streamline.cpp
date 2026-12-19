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

#if defined(REDLINE_HAS_STREAMLINE)
#include <windows.h>

#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>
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
    // DLSS's own (through slGetFeatureFunction once it is loaded).
    PFun_slDLSSGetOptimalSettings* getOptimalSettings = nullptr;
    PFun_slDLSSSetOptions* setOptions = nullptr;
};

struct State {
    HMODULE module = nullptr;
    Api api;
    bool loaded = false;    // slInit succeeded (slShutdown owed)
    bool available = false; // DLSS runs on this device
    uint32_t frame = 0;     // our own frame count, for slGetNewFrameToken
    std::string lastError;  // logged once each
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
        !proc(a.getFeatureVersion, "slGetFeatureVersion") || !proc(a.freeResources, "slFreeResources")) {
        status = "sl.interposer.dll is missing functions (wrong version?)";
        return;
    }

    static const std::wstring pluginFolder = folder;
    static const wchar_t* pluginPaths[] = {pluginFolder.c_str()};
    static const std::wstring logFolder = folder + L"\\logs";
    CreateDirectoryW(logFolder.c_str(), nullptr);
    static const sl::Feature features[] = {sl::kFeatureDLSS};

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
    pref.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking |
                 sl::PreferenceFlags::eAllowOTA | sl::PreferenceFlags::eLoadDownloadedPlugins;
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
    // On success p is the proxy (with its own reference); the original keeps ours.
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

bool evaluate(const FrameInputs& in, std::string& error)
{
    auto fail = [&](const std::string& what, sl::Result r) {
        const std::string e = what + ": " + resultText(r);
        if (e != g.lastError) {
            log::error("DLSS: " + e);
            g.lastError = e;
        }
        error = e;
        return false;
    };
    if (!g.available)
        return false;
    const Api& a = g.api;
    sl::FrameToken* token = nullptr;
    const uint32_t index = g.frame++;
    sl::Result r = a.getNewFrameToken(token, &index);
    if (r != sl::Result::eOk || !token)
        return fail("no frame token", r);
    const sl::ViewportHandle viewport(0);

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
    r = a.setConstants(c, *token, viewport);
    if (r != sl::Result::eOk)
        return fail("camera constants", r);

    sl::DLSSOptions o{};
    o.mode = slMode(in.mode);
    o.outputWidth = in.output.width;
    o.outputHeight = in.output.height;
    o.colorBuffersHDR = sl::Boolean::eTrue;
    o.useAutoExposure = in.exposure.resource ? sl::Boolean::eFalse : sl::Boolean::eTrue;
    // Presets left at default: NVIDIA's current recommended model per mode
    // (transformer K/M/L as of 310.x), updated by the driver over the air.
    r = a.setOptions(viewport, o);
    if (r != sl::Result::eOk)
        return fail("options", r);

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
    r = a.setTagForFrame(*token, viewport, tags, tagCount, cmd);
    if (r != sl::Result::eOk)
        return fail("tagging the images", r);

    const sl::BaseStructure* inputs[] = {&viewport};
    r = a.evaluateFeature(sl::kFeatureDLSS, *token, inputs, 1, cmd);
    if (r != sl::Result::eOk)
        return fail("evaluate", r);
    g.lastError.clear();
    return true;
}

void shutdown()
{
    if (g.loaded && g.available && g.api.freeResources)
        g.api.freeResources(sl::kFeatureDLSS, sl::ViewportHandle(0));
    unload();
}

#endif

} // namespace redline::streamline
