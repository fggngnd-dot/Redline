#include "Fsr.h"

#include <redline/Log.h>

#if defined(REDLINE_HAS_FSR)
#include <windows.h>
#ifndef _WINDOWS
#define _WINDOWS 1 // (ffx_api_loader.h's GetProcAddress path)
#endif
#include <api/include/dx12/ffx_api_dx12.h>
#include <api/include/ffx_api.h>
#include <api/include/ffx_api_loader.h>
#include <upscalers/include/ffx_upscale.h>
#endif

#include <cmath>
#include <cstdlib>

namespace redline::fsr {

#if !defined(REDLINE_HAS_FSR)

bool start(ID3D12Device*, std::string& status)
{
    status = "not in this build (AMD FidelityFX wasn't downloaded at configure time)";
    return false;
}
bool available() { return false; }
bool evaluate(const streamline::FrameInputs&, uint32_t, uint32_t, float, float, std::string& error)
{
    error = "not in this build";
    return false;
}
const std::string& versionName()
{
    static const std::string none;
    return none;
}
void shutdown() {}

#else

namespace {
struct State {
    HMODULE module = nullptr;
    ffxFunctions fn{};
    ID3D12Device* device = nullptr;
    ffxContext context = nullptr;
    uint32_t renderW = 0, renderH = 0, outW = 0, outH = 0;
    bool tried = false, ok = false;
    std::string version;
};
State& state()
{
    static State s;
    return s;
}

void onMessage(uint32_t type, const wchar_t* message)
{
    std::string text;
    for (const wchar_t* c = message; c && *c; ++c)
        text += *c < 128 ? char(*c) : '?';
    if (type == FFX_API_MESSAGE_TYPE_ERROR)
        log::error("FSR: " + text);
    else
        log::warn("FSR: " + text);
}

void destroyContext()
{
    State& s = state();
    if (s.context)
        s.fn.DestroyContext(&s.context, nullptr);
    s.context = nullptr;
    s.renderW = s.renderH = s.outW = s.outH = 0;
}

FfxApiResource resource(const streamline::Image& image, uint32_t state)
{
    FfxApiResource r = ffxApiGetResourceDX12(image.resource, state);
    if (image.resource) { // the part in use (the texture may be bigger after a resize)
        r.description.width = image.width;
        r.description.height = image.height;
    }
    return r;
}

// AMD's DLLs run inside our process: if one faults (an access violation on a driver or
// adapter it doesn't expect, as on Windows' software adapter in CI), that becomes an FSR
// failure, and the game carries on with temporal AA instead of crashing. (MSVC's structured
// exceptions; these helpers hold no C++ objects, so __try is allowed in them.)
constexpr ffxReturnCode_t kCrashed = 0x7fffff01u;
#if defined(_MSC_VER)
ffxReturnCode_t guardedCreate(PfnFfxCreateContext fn, ffxContext* context, ffxCreateContextDescHeader* desc)
{
    __try {
        return fn(context, desc, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kCrashed;
    }
}
ffxReturnCode_t guardedDispatch(PfnFfxDispatch fn, ffxContext* context, ffxDispatchDescHeader* desc)
{
    __try {
        return fn(context, desc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kCrashed;
    }
}
ffxReturnCode_t guardedQuery(PfnFfxQuery fn, ffxContext* context, ffxQueryDescHeader* desc)
{
    __try {
        return fn(context, desc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kCrashed;
    }
}
#else
ffxReturnCode_t guardedCreate(PfnFfxCreateContext fn, ffxContext* context, ffxCreateContextDescHeader* desc) { return fn(context, desc, nullptr); }
ffxReturnCode_t guardedDispatch(PfnFfxDispatch fn, ffxContext* context, ffxDispatchDescHeader* desc) { return fn(context, desc); }
ffxReturnCode_t guardedQuery(PfnFfxQuery fn, ffxContext* context, ffxQueryDescHeader* desc) { return fn(context, desc); }
#endif
std::string codeText(ffxReturnCode_t rc) { return rc == kCrashed ? std::string("it crashed inside AMD's DLL") : std::to_string(rc); }

uint32_t ffxState(D3D12_RESOURCE_STATES st)
{
    if (st & D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
        return FFX_API_RESOURCE_STATE_UNORDERED_ACCESS;
    if (st & D3D12_RESOURCE_STATE_DEPTH_WRITE)
        return FFX_API_RESOURCE_STATE_DEPTH_ATTACHMENT;
    if (st & (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE))
        return FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
    if (st & D3D12_RESOURCE_STATE_COPY_SOURCE)
        return FFX_API_RESOURCE_STATE_COPY_SRC;
    return FFX_API_RESOURCE_STATE_COMMON;
}
} // namespace

bool start(ID3D12Device* device, std::string& status)
{
    State& s = state();
    if (s.tried) {
        status = s.ok ? "ready" : "not available";
        return s.ok;
    }
    s.tried = true;
    if (std::getenv("REDLINE_NO_FSR")) {
        status = "off (REDLINE_NO_FSR)";
        return false;
    }
    s.module = LoadLibraryW(L"amd_fidelityfx_loader_dx12.dll");
    if (!s.module) {
        status = "amd_fidelityfx_loader_dx12.dll not found next to the game";
        return false;
    }
    ffxLoadFunctions(&s.fn, s.module);
    if (!s.fn.CreateContext || !s.fn.DestroyContext || !s.fn.Dispatch || !s.fn.Query) {
        status = "amd_fidelityfx_loader_dx12.dll is missing functions";
        FreeLibrary(s.module);
        s.module = nullptr;
        return false;
    }
    s.device = device;
    s.ok = true;
    status = "ready";
    return true;
}

bool available() { return state().ok; }

const std::string& versionName() { return state().version; }

bool evaluate(const streamline::FrameInputs& in, uint32_t outputWidth, uint32_t outputHeight, float frameMs, float sharpness,
              std::string& error)
{
    State& s = state();
    if (!s.ok) {
        error = "not started";
        return false;
    }
    const uint32_t rw = in.color.width, rh = in.color.height;
    if (!s.context || rw > s.renderW || rh > s.renderH || outputWidth != s.outW || outputHeight != s.outH) {
        destroyContext();
        ffxCreateBackendDX12Desc backend{};
        backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
        backend.device = s.device;
        ffxCreateContextDescUpscale desc{};
        desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
        desc.header.pNext = &backend.header;
        // Our scene colour is linear HDR, depth is reversed with an infinite far plane.
        desc.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_DEPTH_INVERTED | FFX_UPSCALE_ENABLE_DEPTH_INFINITE |
                     FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
        if (!in.exposure.resource || std::getenv("REDLINE_FSR_AUTO_EXPOSURE"))
            desc.flags |= FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
        desc.maxRenderSize = {outputWidth, outputHeight}; // (dynamic: any render size up to the window's)
        desc.maxUpscaleSize = {outputWidth, outputHeight};
        desc.fpMessage = onMessage;
        log::info("FSR: making its context (" + std::to_string(outputWidth) + "x" + std::to_string(outputHeight) + ")");
        const ffxReturnCode_t rc = guardedCreate(s.fn.CreateContext, &s.context, &desc.header);
        if (rc != FFX_API_RETURN_OK) {
            s.context = nullptr;
            error = "ffxCreateContext failed (" + codeText(rc) + ")";
            if (rc == kCrashed)
                s.ok = false; // (never again this session)
            return false;
        }
        s.renderW = outputWidth;
        s.renderH = outputHeight;
        s.outW = outputWidth;
        s.outH = outputHeight;
        // Which FSR the loader chose.
        ffxQueryGetProviderVersion pv{};
        pv.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
        if (guardedQuery(s.fn.Query, &s.context, &pv.header) == FFX_API_RETURN_OK && pv.versionName)
            s.version = std::string("FSR ") + pv.versionName;
        else
            s.version = "FSR";
        log::info("Upscaler: " + s.version + " (" + std::to_string(outputWidth) + "x" + std::to_string(outputHeight) + ")");
    }
    ffxDispatchDescUpscale d{};
    d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
    d.commandList = in.commandList;
    d.color = resource(in.color, ffxState(in.color.state));
    d.depth = resource(in.depth, ffxState(in.depth.state));
    d.motionVectors = resource(in.motion, ffxState(in.motion.state));
    if (in.exposure.resource && !std::getenv("REDLINE_FSR_AUTO_EXPOSURE"))
        d.exposure = resource(in.exposure, ffxState(in.exposure.state));
    d.output = resource(in.output, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    // The same shift as DLSS gets (Streamline.h: render pixels, x right, y down).
    d.jitterOffset = {in.jitterPixels.x, in.jitterPixels.y};
    d.motionVectorScale = {float(rw), float(rh)}; // ours are in UV units, pointing at last frame
    d.renderSize = {rw, rh};
    d.upscaleSize = {outputWidth, outputHeight};
    d.enableSharpening = sharpness > 0.0f;
    d.sharpness = sharpness;
    d.frameTimeDelta = frameMs;
    d.preExposure = 1.0f;
    d.reset = in.reset;
    d.cameraNear = in.nearPlane;
    d.cameraFar = in.farPlane;
    d.cameraFovAngleVertical = in.fovY;
    d.viewSpaceToMetersFactor = 1.0f; // (our world is in metres)
    const ffxReturnCode_t rc = guardedDispatch(s.fn.Dispatch, &s.context, &d.header);
    if (rc != FFX_API_RETURN_OK) {
        error = "ffxDispatch failed (" + codeText(rc) + ")";
        if (rc == kCrashed)
            s.ok = false;
        return false;
    }
    return true;
}

void shutdown()
{
    State& s = state();
    destroyContext();
    if (s.module)
        FreeLibrary(s.module);
    s.module = nullptr;
    s.ok = false;
}

#endif

} // namespace redline::fsr
