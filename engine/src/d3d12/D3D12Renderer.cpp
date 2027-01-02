#include "D3D12Renderer.h"
#include "Streamline.h"
#include "redline/Parallel.h"
#include "redline/Crash.h"
#include "redline/DiskCache.h"
#include "redline/Profiler.h"
#include "redline/ShaderBake.h"
#include "redline/Frustum.h"
#include "redline/Log.h"
#include "redline/Parallel.h"
#include "redline/Window.h"

#include <d3dcompiler.h>
#ifdef REDLINE_HAS_DXC
#include "DxcCompiler.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <mutex>
#include <functional>
#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>
#include <string>
#include <thread>

#include "D3D12Shaders.inl"
#include "D3D12CloudShaders.inl"
#include "D3D12SmokeShaders.inl"

namespace redline {

namespace {

constexpr DXGI_FORMAT kBackBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr DXGI_FORMAT kHdrFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
// Normal + distance from the camera. 32-bit: in half floats the distance moves in
// 1-2 mm steps at arm's length, and ambient occlusion and contact shadows drew those
// steps as contour rings across a close-up face.
constexpr DXGI_FORMAT kSurfaceFormat = DXGI_FORMAT_R32G32B32A32_FLOAT;
constexpr DXGI_FORMAT kBloomFormat = DXGI_FORMAT_R11G11B10_FLOAT;
constexpr DXGI_FORMAT kAmbientFormat = DXGI_FORMAT_R11G11B10_FLOAT;
constexpr DXGI_FORMAT kAoFormat = DXGI_FORMAT_R8_UNORM;
constexpr DXGI_FORMAT kLdrFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr DXGI_FORMAT kLuminanceFormat = DXGI_FORMAT_R16_FLOAT;     // log2 brightness of 32x16 patches
constexpr DXGI_FORMAT kExposureFormat = DXGI_FORMAT_R32G32_FLOAT;   // 1x1: exposure, scene log2 brightness
constexpr DXGI_FORMAT kLocalLumFormat = DXGI_FORMAT_R16G16_FLOAT;   // local exposure: log2 brightness (edge-aware, plain blur)
constexpr DXGI_FORMAT kMotionFormat = DXGI_FORMAT_R16G16B16A16_FLOAT; // xy: screen motion since last frame (uv), z: inside a mouth
constexpr DXGI_FORMAT kDlssMotionFormat = DXGI_FORMAT_R16G16_FLOAT;
constexpr size_t kConstantBufferBytes = 128 * 1024;
// A second copy of the frame constants for the passes after DLSS (sizes of
// the window, not the render size), at this offset in the same buffer.
constexpr size_t kPostConstantsOffset = 64 * 1024;
constexpr size_t kMaxPendingUploadBytes = 128u * 1024u * 1024u; // then wait for the GPU to take them

// Descriptor slots.
enum RtvSlot : uint32_t {
    RTV_BACK0 = 0, RTV_SCENE = 3, RTV_SURFACE, RTV_COMPOSITE, RTV_LDR, RTV_BLOOM0, // 6 bloom levels
    RTV_AMBIENT = 13, RTV_AO, RTV_AO_BLUR, RTV_TAA0, RTV_TAA1, RTV_LUMINANCE, RTV_EXPOSURE,
    RTV_MOTION, RTV_CAMERA_FX,
    RTV_PROBE0 = 22, // + face * kProbeMips + mip
    RTV_DLSS_COLOR = 22 + 6 * Renderer::kProbeMips, RTV_DLSS_MOTION, RTV_UI_ALPHA, RTV_PARTICLES,
    RTV_LOCAL0, RTV_LOCAL1, // local exposure: 1/16 size brightness, blurred across then down
    RTV_CLOUD_LIGHT, RTV_CLOUD_DEPTH, // volumetric clouds (half size)
    RTV_CLOUD_SHADOW,                 // the cloud shadow map (clouds C2)
    RTV_SMOKE_LIGHT, RTV_SMOKE_DEPTH, // smoke volumes (half size, smoke round 8)
    RTV_COUNT
};
enum DsvSlot : uint32_t { DSV_DEPTH = 0, DSV_SHADOW0 = 1, DSV_PROBE = 5, DSV_COUNT = 8 };
enum Table : uint32_t {
    T_LIT = 0,       // slot 3: shadow cascades
    T_COMPOSITE = 1, // scene colour, depth, surface; slot 7 ambient light, 8 ambient occlusion
    T_TONEMAP = 2,   // composite, bloom
    T_FXAA = 3,      // tone-mapped image
    T_BLOOM_DOWN = 4,  // + level (6 tables)
    T_BLOOM_UP = 10,   // + level (5 tables)
    T_OVERLAY = 15,    // the HUD's image
    T_SHADOW = 16,     // slots 4-6: surface textures (leaves cut their outline into the shadows)
    T_SSAO = 17,       // depth, surface
    T_SSAO_BLUR = 18,  // raw ambient occlusion, depth
    T_TAA0 = 19,       // temporal AA writing history image 0 (+1 for image 1): composite, depth, the other image; slot 7 motion vectors
    T_LUMINANCE = 21,  // composite (auto exposure, 1)
    T_EXPOSURE = 22,   // 32x16 patch brightness (auto exposure, 2)
    T_DOF = 23,        // depth of field: composite, depth
    T_MOTION_BLUR = 24, // composite, depth, motion vectors
    T_PROBE_DOWN = 25, // + face * (kProbeMips - 1) + mip - 1: slot 9 = that face's level above (scene probe mips)
    T_DLSS_MOTION = 25 + 6 * (Renderer::kProbeMips - 1), // DLSS motion vectors: slot 1 depth, slot 2 motion
    T_DLSS_STRETCH,    // DLSS's stand-in: slot 0 the render-size composite
    T_LOCAL_LUM,       // local exposure, 1: slot 0 composite
    T_LOCAL_BLUR0,     // local exposure, 2 and 3: slot 0 = local brightness image 0 (+1: image 1)
    T_LOCAL_BLUR1,
    T_CLOUDS,          // volumetric clouds: slot 1 depth, 10 weather map, 11 placement, 12 shape, 13 detail, 14 last frame
    T_PARTICLES,       // DLSS: slot 0 the particle layer (smoke, flames, rain, snow), laid over DLSS's picture
    T_COUNT,
};

// Mirrors cbuffer FrameConstants in D3D12Shaders.inl, field for field.
struct FrameConstants {
    glm::mat4 viewProj;
    glm::mat4 invViewProj;
    glm::mat4 prevViewProj; // temporal AA
    glm::mat4 lightViewProj[5];
    glm::vec4 cascadeSplits;   // far ends of cascades 0-3
    glm::vec4 cascadeTexel;    // metres per shadow pixel, cascades 0-3
    glm::vec4 cascadeLast;     // cascade 4: far end (the shadow distance), texel; z: the blend share
    glm::vec3 cameraPos;     float time;
    glm::vec3 sunDir;        float sunIntensity;
    glm::vec3 sunColor;      float ambientIntensity;
    glm::vec3 skyZenith;     float exposure;
    glm::vec3 skyHorizon;    float fogDensity;
    glm::vec3 groundBounce;  float fogFalloff;
    glm::vec3 cameraForward; float fogEnd;
    glm::vec2 screenSize;    glm::vec2 invScreenSize;
    float shadowsEnabled, shadowTexel, wetness, nightLights;
    float nearPlane, reflections, bloomStrength, aoEnabled;
    glm::vec4 displayAdjust; // gamma, film grain, colour-blind filter, its strength
    float cloudCover, cloudDensity, aurora, probeOn;
    glm::vec4 gradeCurve;      // contrast, shoulder, b, c
    glm::vec4 gradeBalance;    // rgb white balance, w saturation
    glm::vec4 gradeShadows;    // rgb tint at black, w S-curve
    glm::vec4 gradeHighlights; // rgb tint at white, w auto exposure on
    glm::mat4 viewProjNoJitter;  // motion vectors
    glm::vec4 cameraFx;        // motion blur strength, max length (px), reprojection valid, lens effects
    glm::vec4 focus;           // depth of field: focus distance, aperture, near scale, on
    glm::vec4 bounce;          // x: bounce light strength, y: grime mask layer (-1 = off), z: grime strength
    glm::vec4 volume;          // volumetric light: sun strength, lamp strength, reach (m), haze forward scatter
    glm::vec4 wind;            // xy wind over the ground (m/s), z rain 0..1, w the grass cards' texture layer
    glm::vec4 storm;           // storm severity, towering, stratus deck, lightning flash
    glm::vec4 rainFx;          // rain rate (mm/h), cloud base (m), puddles, road water film (mm)
    glm::vec4 snow;            // winter S1: snowfall (mm/h water), ground snow (m), fresh, snow share of what falls
    glm::vec4 winter;          // winter S1: road snow, slush, black ice, snow line (m)
    glm::vec4 wetFx;           // wetness W5: porous soaked, drops on glass, evaporation (mm/h), humidity
    glm::vec4 season;          // winter S7: grass green, hoar frost, frozen puddles
    glm::vec4 summer;          // summer S10: road heat, shimmer, sweat, humidity haze
    glm::vec4 autumn;          // seasons S11: leaves on the ground, freshness, wet, falling
    glm::vec4 greenRiver;      // seasons S12: the green river, its half width
    glm::vec4 greenSeg;        // seasons S12: the dyed stretch
    glm::vec4 cityGrid;        // winter look: the street grid (origin, pitch, street width)
    glm::vec4 indoorMin[Renderer::kMaxIndoorVolumes]; // xyz: box corner (camera-relative)
    glm::vec4 indoorMax[Renderer::kMaxIndoorVolumes]; // xyz: other corner
    glm::vec4 indoorLight[Renderer::kMaxIndoorVolumes]; // rgb: the room's light
    glm::vec4 indoorInfo;                              // x: how many boxes, y: textures loaded (1/0), z: ground occluders
    glm::vec4 occluderA[Renderer::kMaxGroundOccluders]; // xyz: footprint centre (camera-relative), w: yaw
    glm::vec4 occluderB[Renderer::kMaxGroundOccluders]; // xy: half size, z: strength
    glm::vec4 lightGrid; // clustered lights: x header row, y index row, z slice scale, w 1 = any (rows in root SRV t17)
    glm::vec4 blackout[Renderer::kMaxBlackouts];        // xy: min corner, zw: max corner (world X/Z)
    glm::vec4 blackoutLevel[Renderer::kMaxBlackouts / 4];
    glm::vec4 waves[16];       // water milestone 1 (Environment::WaterWaves)
    glm::vec4 waveInfo;
    glm::vec4 waveGrid[25];
    glm::vec4 waveGridInfo;
    glm::vec4 waveLook;
    glm::vec4 wakes[120];      // water milestone 3: boats' wakes
    glm::vec4 wakeInfo;
    glm::vec4 upscale; // x: texture mip bias (DLSS samples textures as if at the window's size), y debug view, z film curve, w water on the lens (packed)
    glm::vec4 cloudMapInfo; // volumetric clouds: weather map corner, size, 1 / cloud pass width
    glm::vec4 cloudSky;     // drift, sun above the clouds, frame number
    glm::vec4 cloudMarch;   // lowest base, highest top, steps, history usable
    glm::vec4 cloudPass;    // x cloud pass ran, y weather map bound
    glm::vec4 cloudEnv;     // the camera's weather as one texel (no map)
    glm::vec4 cloudGlow;       // the city's light on the cloud base at night
    glm::vec4 cloudShadowInfo; // cloud shadow map: corner, size (0 = none), plane height
    glm::vec4 twilight;        // Environment::twilight: set-sun horizon direction, warm band strength
    glm::vec4 screenFx;        // ScreenEffects fringe, flash, backdrop (TonemapPS; the draw constants are full)
    glm::vec4 cloudStorms[4];  // Environment::cloudStorms: thunderheads (centre, radius, base + strength)
    glm::vec4 cloudAloft;      // Environment::cloudAloft (xy)
    glm::vec4 smokeInfo;       // smoke volumes: count (0 = no pass), steps, frame number, sun march
    glm::vec4 smokeA[Renderer::kMaxSmokeVolumes]; // centre, radius
    glm::vec4 smokeB[Renderer::kMaxSmokeVolumes]; // albedo, density
    glm::vec4 smokeC[Renderer::kMaxSmokeVolumes]; // heat, stretch, seed, glow
    glm::vec4 smokeD[Renderer::kMaxSmokeVolumes]; // edge
    TextureLayerParams layerParams[TextureLibrary::kMaxLayers];
    float layerMinLod[TextureLibrary::kMaxLayers]; // texture streaming: the finest mip each set may read
};
static_assert(sizeof(FrameConstants) % 16 == 0, "constant buffer layout must stay in 16-byte rows");
static_assert(sizeof(FrameConstants) <= kPostConstantsOffset && kPostConstantsOffset + sizeof(FrameConstants) <= kConstantBufferBytes);

// Mirrors cbuffer DrawConstants (root constants, b1).
struct DrawConstants {
    glm::vec3 origin;
    uint32_t index;
    glm::vec4 params;
    glm::vec4 rotationRows[3]; // the mesh's rotation, row by row (identity for the static world)
};
static_assert(sizeof(DrawConstants) == 80);
constexpr UINT kDrawConstantCount = sizeof(DrawConstants) / 4;

std::string hex(HRESULT hr)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%08X", unsigned(hr));
    return buf;
}

// ---- GPU crashes (device removed): DRED's report -------------------------

ID3D12Device* g_dredDevice = nullptr; // the renderer's device, for the report
// REDLINE_D3D12_DEBUG=1: the Direct3D debug layer's messages, printed as they come (needs Windows'
// optional "Graphics Tools"; CI installs it for the scenes that use it).
ID3D12InfoQueue* g_infoQueue = nullptr;
bool debugLayerWanted()
{
    static const bool on = [] {
        const char* v = std::getenv("REDLINE_D3D12_DEBUG");
        return v && *v && std::strcmp(v, "0") != 0;
    }();
    return on;
}
void drainDebugMessages()
{
    if (!g_infoQueue)
        return;
    static int printed = 0;
    const UINT64 n = g_infoQueue->GetNumStoredMessages();
    for (UINT64 k = 0; k < n && printed < 400; ++k) {
        SIZE_T size = 0;
        if (FAILED(g_infoQueue->GetMessage(k, nullptr, &size)) || size == 0)
            continue;
        std::vector<char> buf(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
        if (FAILED(g_infoQueue->GetMessage(k, m, &size)))
            continue;
        if (m->Severity > D3D12_MESSAGE_SEVERITY_WARNING)
            continue; // info and chatter
        const char* sev = m->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION ? "CORRUPTION"
                          : m->Severity == D3D12_MESSAGE_SEVERITY_ERROR    ? "ERROR"
                                                                           : "WARNING";
        std::printf("[d3d12 debug] %s #%d: %.*s\n", sev, int(m->ID), int(m->DescriptionByteLength), m->pDescription);
        ++printed;
    }
    g_infoQueue->ClearStoredMessages();
    std::fflush(stdout);
}

const char* breadcrumbOpName(D3D12_AUTO_BREADCRUMB_OP op)
{
    static const char* const names[] = {
        "SetMarker", "BeginEvent", "EndEvent", "DrawInstanced", "DrawIndexedInstanced", "ExecuteIndirect", "Dispatch",
        "CopyBufferRegion", "CopyTextureRegion", "CopyResource", "CopyTiles", "ResolveSubresource",
        "ClearRenderTargetView", "ClearUnorderedAccessView", "ClearDepthStencilView", "ResourceBarrier", "ExecuteBundle",
        "Present", "ResolveQueryData", "BeginSubmission", "EndSubmission", "DecodeFrame", "ProcessFrames",
        "AtomicCopyBufferUint", "AtomicCopyBufferUint64", "ResolveSubresourceRegion", "WriteBufferImmediate",
        "DecodeFrame1", "SetProtectedResourceSession", "DecodeFrame2", "ProcessFrames1",
        "BuildRaytracingAccelerationStructure", "EmitRaytracingAccelerationStructurePostbuildInfo",
        "CopyRaytracingAccelerationStructure", "DispatchRays", "InitializeMetaCommand", "ExecuteMetaCommand",
        "EstimateMotion", "ResolveMotionVectorHeap", "SetPipelineState1", "InitializeExtensionCommand",
        "ExecuteExtensionCommand", "DispatchMesh"};
    const size_t i = size_t(op);
    return i < std::size(names) ? names[i] : "(newer operation)";
}

const char* removedReasonName(HRESULT hr)
{
    switch (hr) {
    case DXGI_ERROR_DEVICE_HUNG: return "DEVICE_HUNG: the GPU took too long on something (a shader stuck in a loop, or too much work at once)";
    case DXGI_ERROR_DEVICE_REMOVED: return "DEVICE_REMOVED: the graphics card was physically removed, or its driver was updated or crashed";
    case DXGI_ERROR_DEVICE_RESET: return "DEVICE_RESET: a badly formed command (the game's fault)";
    case DXGI_ERROR_DRIVER_INTERNAL_ERROR: return "DRIVER_INTERNAL_ERROR: the graphics driver hit an error";
    case DXGI_ERROR_INVALID_CALL: return "INVALID_CALL: the game used Direct3D wrongly";
    case S_OK: return "none (the device is fine)";
    default: return "other";
    }
}

std::string wideToUtf8(const wchar_t* w);
std::string toUtf8(const wchar_t* w);

// What DRED (Device Removed Extended Data) saw: for each command list the GPU
// was running, how far it got (the "breadcrumbs"), and any GPU page fault.
std::string dredReport(ID3D12Device* device)
{
    std::string r = "Redline GPU crash report (Direct3D 12 device removed)\n";
    r += "=====================================================\n";
    const HRESULT reason = device->GetDeviceRemovedReason();
    r += "Reason: " + hex(reason) + " " + removedReasonName(reason) + "\n\n";
    ComPtr<ID3D12DeviceRemovedExtendedData> dred;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dred)))) {
        r += "DRED was not on (needs Windows 10 1903 or newer), so there are no breadcrumbs.\n";
        return r;
    }
    auto name = [](const char* a, const wchar_t* w) {
        if (a && *a)
            return std::string(a);
        if (w && *w)
            return wideToUtf8(w);
        return std::string("(unnamed)");
    };
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT crumbs{};
    if (SUCCEEDED(dred->GetAutoBreadcrumbsOutput(&crumbs))) {
        r += "GPU work in flight (\">>\" = where the GPU stopped):\n";
        int lists = 0;
        for (const D3D12_AUTO_BREADCRUMB_NODE* n = crumbs.pHeadAutoBreadcrumbNode; n && lists < 32; n = n->pNext, ++lists) {
            const UINT done = n->pLastBreadcrumbValue ? *n->pLastBreadcrumbValue : 0;
            const UINT count = n->BreadcrumbCount;
            r += "  Command list " + name(n->pCommandListDebugNameA, n->pCommandListDebugNameW) + " on queue " +
                 name(n->pCommandQueueDebugNameA, n->pCommandQueueDebugNameW) + ": " + std::to_string(done) + " of " +
                 std::to_string(count) + " operations finished" + (done >= count ? " (all done)\n" : "\n");
            if (done >= count || !n->pCommandHistory)
                continue;
            const UINT from = done > 12 ? done - 12 : 0, to = std::min(count, done + 6);
            for (UINT i = from; i < to; ++i)
                r += std::string(i == done ? "    >> " : "       ") + std::to_string(i) + " " +
                     breadcrumbOpName(n->pCommandHistory[i]) + "\n";
        }
        if (lists == 0)
            r += "  (none recorded)\n";
    } else {
        r += "No breadcrumbs (DRED auto-breadcrumbs were off).\n";
    }
    D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
    if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault)) && fault.PageFaultVA) {
        char line[96];
        std::snprintf(line, sizeof line, "\nGPU page fault at address 0x%llx\n", static_cast<unsigned long long>(fault.PageFaultVA));
        r += line;
        int k = 0;
        for (const D3D12_DRED_ALLOCATION_NODE* a = fault.pHeadExistingAllocationNode; a && k < 16; a = a->pNext, ++k)
            r += "  Still alive there: " + name(a->ObjectNameA, a->ObjectNameW) + "\n";
        k = 0;
        for (const D3D12_DRED_ALLOCATION_NODE* a = fault.pHeadRecentFreedAllocationNode; a && k < 16; a = a->pNext, ++k)
            r += "  Recently freed there (used after free?): " + name(a->ObjectNameA, a->ObjectNameW) + "\n";
    } else {
        r += "\nNo GPU page fault recorded.\n";
    }
    return r;
}

bool isDeviceLost(HRESULT hr)
{
    return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_HUNG || hr == DXGI_ERROR_DEVICE_RESET ||
           hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
}

// Writes the GPU crash report once (later failures are the same crash).
// Returns " GPU crash report: <path>." or "".
std::string reportDeviceLost()
{
    drainDebugMessages();
    static std::atomic<bool> done{false};
    if (!g_dredDevice || done.exchange(true))
        return {};
    const std::string path = crash::writeFile("gpu-crash", dredReport(g_dredDevice));
    if (path.empty())
        return {};
    log::error("The graphics card stopped: GPU crash report (DRED) saved to " + path);
    return " GPU crash report: " + path + ".";
}

void check(HRESULT hr, const char* what)
{
    if (FAILED(hr)) {
        const std::string gpu = isDeviceLost(hr) ? reportDeviceLost() : std::string();
        throw std::runtime_error(std::string(what) + " failed (" + hex(hr) + ")" + gpu);
    }
}

std::string wideToUtf8(const wchar_t* w) { return toUtf8(w); }

std::string toUtf8(const wchar_t* w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1)
        return {};
    std::string s(size_t(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

D3D12_HEAP_PROPERTIES heapProps(D3D12_HEAP_TYPE type)
{
    D3D12_HEAP_PROPERTIES p{};
    p.Type = type;
    p.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    p.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    p.CreationNodeMask = 1;
    p.VisibleNodeMask = 1;
    return p;
}

D3D12_RESOURCE_DESC bufferDesc(uint64_t bytes)
{
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = bytes;
    d.Height = 1;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = DXGI_FORMAT_UNKNOWN;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return d;
}

// Shader Model 6 through DXC when the card and the DLLs allow it (chooseShaderCompiler), else FXC / 5.0.
bool g_useDxc = false;
// The window being started: shaders compiled before it can draw keep it answering.
Window* g_starting = nullptr;
bool g_requireDxc = false; // REDLINE_REQUIRE_DXC=1: no quiet fallback (the Windows CI checks the DXC path)

ComPtr<ID3DBlob> compileUncached(const std::string& source, const char* entry, const std::string& target,
                                 const D3D_SHADER_MACRO* defines, bool dxc)
{
#ifdef REDLINE_HAS_DXC
    if (dxc)
        return dxc::compile(source, entry, target.c_str(), defines);
#else
    (void)dxc;
#endif
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
    ComPtr<ID3DBlob> code, errors;
    const HRESULT hr = D3DCompile(source.data(), source.size(), "RedlineShaders.hlsl", defines, nullptr, entry,
                                  target.c_str(), flags, 0, &code, &errors);
    if (FAILED(hr)) {
        std::string msg = std::string("Shader ") + entry + " did not compile";
        if (errors)
            msg += ":\n" + std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize());
        throw std::runtime_error(msg);
    }
    return code;
}

// Compiles through the shader cache (cache/d3d12-shaders next to the game):
// a shader already compiled with this exact source, entry point, target,
// defines, compiler and build flavour is read back instead. The build's
// shader bake (RedlineShaderBake) fills the cache, so even the first launch
// after a build reads every shader from it.
ComPtr<ID3DBlob> compileShader(const std::string& source, const char* entry, const char* target,
                               const D3D_SHADER_MACRO* defines = nullptr)
{
    if (g_starting)
        g_starting->keepAnswering();
    std::string t = target;
    bool dxc = false;
#ifdef REDLINE_HAS_DXC
    dxc = g_useDxc || t.find("_6_") != std::string::npos;
    if (g_useDxc) {
        // the shaders are written once: vs_5_0 -> vs_6_0
        if (const auto at = t.find("_5_0"); at != std::string::npos)
            t.replace(at, 4, "_6_0");
    }
#endif
    cache::Hasher h;
#ifdef REDLINE_HAS_DXC
    h.add(dxc ? dxc::version() : std::string("FXC d3dcompiler_47"));
#else
    h.add("FXC d3dcompiler_47");
#endif
#if defined(_DEBUG)
    h.add("debug");
#else
    h.add("optimised");
#endif
    h.add(t).add(entry);
    for (const D3D_SHADER_MACRO* d = defines; d && d->Name; ++d)
        h.add(d->Name).add(d->Definition ? d->Definition : "1");
    h.add(source);
    const cache::Key key = h.key();

    std::vector<uint8_t> bytes;
    if (cache::load("d3d12-shaders", key, bytes)) {
        ComPtr<ID3DBlob> blob;
        if (SUCCEEDED(D3DCreateBlob(bytes.size(), &blob))) {
            std::memcpy(blob->GetBufferPointer(), bytes.data(), bytes.size());
            return blob;
        }
    }
    ComPtr<ID3DBlob> blob = compileUncached(source, entry, t, defines, dxc);
    cache::store("d3d12-shaders", key, blob->GetBufferPointer(), blob->GetBufferSize());
    return blob;
}

// Shaders compiled side by side on several threads (DXC and FXC are both
// safe to call from many threads; DXC gets one compiler object per thread).
// add() hands back where the result will be; run() fills them all and
// rethrows the first error.
class ShaderBatch {
public:
    ComPtr<ID3DBlob>& add(const std::string& source, const char* entry, const char* target,
                          const D3D_SHADER_MACRO* defines = nullptr)
    {
        m_jobs.push_back(Job{&source, entry, target, defines, {}, {}});
        return m_jobs.back().out;
    }
    void run()
    {
        std::atomic<size_t> next{0};
        auto work = [&] {
            for (size_t i = next++; i < m_jobs.size(); i = next++) {
                Job& j = m_jobs[i];
                try {
                    j.out = compileShader(*j.source, j.entry, j.target, j.defines);
                } catch (const std::exception& e) {
                    j.error = e.what();
                }
            }
        };
        const size_t threads = std::min<size_t>({m_jobs.size(), size_t(std::max(1u, std::thread::hardware_concurrency())), 8});
        std::vector<std::thread> pool;
        for (size_t t = 1; t < threads; ++t)
            pool.emplace_back(work);
        work();
        for (std::thread& t : pool)
            t.join();
        for (const Job& j : m_jobs)
            if (!j.error.empty())
                throw std::runtime_error(j.error);
    }
    size_t size() const { return m_jobs.size(); }

private:
    struct Job {
        const std::string* source;
        const char* entry;
        const char* target;
        const D3D_SHADER_MACRO* defines;
        ComPtr<ID3DBlob> out;
        std::string error;
    };
    std::deque<Job> m_jobs; // a deque: add()'s references stay valid
};

const D3D_SHADER_MACRO kSkinnedDefines[] = {{"SKINNED", "1"}, {nullptr, nullptr}};
const D3D_SHADER_MACRO kProbeDefines[] = {{"PROBE", "1"}, {nullptr, nullptr}};

// Every shader the renderer uses, in one place, so the build's bake step and
// the renderer compile exactly the same list.
struct ShaderSources {
    std::string scene = std::string(d3d12shaders::kCommon) + d3d12shaders::kScene;
    std::string post = std::string(d3d12shaders::kCommon) + d3d12shaders::kClouds + d3d12shaders::kSmoke + d3d12shaders::kPost;
    std::string overlay = d3d12shaders::kOverlay;
    std::string rayTracing = post + d3d12shaders::kRayTracing;
    std::string cull = std::string(d3d12shaders::kCommon) + d3d12shaders::kCull;
    ShaderSources()
    {
        // REDLINE_SHADER_SALT=N (testing only): the lit shaders come out as a program the graphics driver hasn't
        // seen, so a launch is as cold as the first one after a game update (no driver caches cleared).
        if (const char* salt = std::getenv("REDLINE_SHADER_SALT"); salt && std::atoi(salt) > 0)
            scene = "#define REDLINE_SHADER_SALT " + std::to_string(std::atoi(salt)) + "\n" + scene;
    }
};

struct SceneShaders {
    ComPtr<ID3DBlob> *shadowVS, *shadowPS, *litVS, *litPS, *shadowSkinnedVS, *litSkinnedVS, *probeVS, *probePS,
        *probeSkyPS, *probeDownPS, *fullVS, *compositePS, *bloomDownPS, *bloomUpPS, *tonemapPS, *luminancePS,
        *exposurePS, *localLumPS, *localBlurPS, *dofPS, *motionBlurPS, *fxaaPS, *upscalePS, *taaPS, *ssaoPS, *ssaoBlurPS, *dlssMotionPS, *particleOverPS, *stretchPS,
        *cloudPS, *cloudShadowPS, *smokePS;
};

SceneShaders queueSceneShaders(ShaderBatch& b, const ShaderSources& src)
{
    SceneShaders s{};
    s.shadowVS = &b.add(src.scene, "ShadowVS", "vs_5_0");
    s.shadowPS = &b.add(src.scene, "ShadowPS", "ps_5_0");
    s.litVS = &b.add(src.scene, "LitVS", "vs_5_0");
    s.litPS = &b.add(src.scene, "LitPS", "ps_5_0");
    s.shadowSkinnedVS = &b.add(src.scene, "ShadowVS", "vs_5_0", kSkinnedDefines);
    s.litSkinnedVS = &b.add(src.scene, "LitVS", "vs_5_0", kSkinnedDefines);
    s.probeVS = &b.add(src.scene, "LitVS", "vs_5_0", kProbeDefines);
    s.probePS = &b.add(src.scene, "LitPS", "ps_5_0", kProbeDefines);
    s.probeSkyPS = &b.add(src.post, "ProbeSkyPS", "ps_5_0");
    s.probeDownPS = &b.add(src.post, "ProbeDownPS", "ps_5_0");
    s.fullVS = &b.add(src.post, "FullscreenVS", "vs_5_0");
    s.compositePS = &b.add(src.post, "CompositePS", "ps_5_0");
    s.bloomDownPS = &b.add(src.post, "BloomDownPS", "ps_5_0");
    s.bloomUpPS = &b.add(src.post, "BloomUpPS", "ps_5_0");
    s.tonemapPS = &b.add(src.post, "TonemapPS", "ps_5_0");
    s.luminancePS = &b.add(src.post, "LuminancePS", "ps_5_0");
    s.exposurePS = &b.add(src.post, "ExposurePS", "ps_5_0");
    s.localLumPS = &b.add(src.post, "LocalLumPS", "ps_5_0");
    s.localBlurPS = &b.add(src.post, "LocalBlurPS", "ps_5_0");
    s.dofPS = &b.add(src.post, "DofPS", "ps_5_0");
    s.motionBlurPS = &b.add(src.post, "MotionBlurPS", "ps_5_0");
    s.fxaaPS = &b.add(src.post, "FxaaPS", "ps_5_0");
    s.upscalePS = &b.add(src.post, "UpscalePS", "ps_5_0");
    s.taaPS = &b.add(src.post, "TaaPS", "ps_5_0");
    s.ssaoPS = &b.add(src.post, "SsaoPS", "ps_5_0");
    s.ssaoBlurPS = &b.add(src.post, "SsaoBlurPS", "ps_5_0");
    s.dlssMotionPS = &b.add(src.post, "DlssMotionPS", "ps_5_0");
    s.particleOverPS = &b.add(src.post, "ParticleOverPS", "ps_5_0");
    s.stretchPS = &b.add(src.post, "StretchPS", "ps_5_0");
    s.cloudPS = &b.add(src.post, "CloudPS", "ps_5_0");
    s.cloudShadowPS = &b.add(src.post, "CloudShadowPS", "ps_5_0");
    s.smokePS = &b.add(src.post, "SmokePS", "ps_5_0");
    return s;
}

// Virtual geometry G2: the GPU cluster culling compute shaders.
struct CullShaders {
    ComPtr<ID3DBlob> *early, *late, *clear, *hizFirst, *hizDown, *vrs;
};

CullShaders queueCullShaders(ShaderBatch& b, const ShaderSources& src)
{
    CullShaders c{};
    c.early = &b.add(src.cull, "CullEarlyCS", "cs_5_0");
    c.late = &b.add(src.cull, "CullLateCS", "cs_5_0");
    c.clear = &b.add(src.cull, "CullClearCS", "cs_5_0");
    c.hizFirst = &b.add(src.cull, "HizFirstCS", "cs_5_0");
    c.hizDown = &b.add(src.cull, "HizDownCS", "cs_5_0");
    c.vrs = &b.add(src.cull, "VrsRateCS", "cs_5_0"); // (variable rate shading: on the cull root signature)
    return c;
}

// The HUD and ray-traced AO shaders, compiled on their own (each has its own fallback).
void queueExtraShaders(ShaderBatch& b, const ShaderSources& src)
{
    b.add(src.overlay, "OverlayVS", "vs_5_0");
    b.add(src.overlay, "OverlayPS", "ps_5_0");
    b.add(src.overlay, "OverlayUiPS", "ps_5_0");
#ifdef REDLINE_HAS_DXC
    b.add(src.rayTracing, "FullscreenVS", "vs_6_5");
    b.add(src.rayTracing, "RtaoPS", "ps_6_5");
#endif
}

std::wstring widenAscii(const std::string& s)
{
    return std::wstring(s.begin(), s.end());
}

double msSince(std::chrono::steady_clock::time_point t)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

D3D12_SHADER_BYTECODE bytecode(const ComPtr<ID3DBlob>& b)
{
    if (!b)
        return {nullptr, 0};
    return {b->GetBufferPointer(), b->GetBufferSize()};
}

D3D12_GRAPHICS_PIPELINE_STATE_DESC defaultPipeline(ID3D12RootSignature* root)
{
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = root;
    for (D3D12_RENDER_TARGET_BLEND_DESC& rt : d.BlendState.RenderTarget) {
        rt.BlendEnable = FALSE;
        rt.LogicOpEnable = FALSE;
        rt.SrcBlend = D3D12_BLEND_ONE;
        rt.DestBlend = D3D12_BLEND_ZERO;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ZERO;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rt.LogicOp = D3D12_LOGIC_OP_NOOP;
        rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    }
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.FrontCounterClockwise = TRUE; // meshes wind counter-clockwise, like OpenGL
    d.RasterizerState.DepthClipEnable = TRUE;
    d.RasterizerState.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
    d.DepthStencilState.DepthEnable = FALSE;
    d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    d.DepthStencilState.StencilEnable = FALSE;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.SampleDesc.Count = 1;
    return d;
}

const D3D12_INPUT_ELEMENT_DESC kVertexLayout[] = {
    // Slot 0: GpuVertex (packed; the input assembler unpacks it to floats).
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, UINT(offsetof(GpuVertex, position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R16G16B16A16_SNORM, 0, UINT(offsetof(GpuVertex, normal)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, UINT(offsetof(GpuVertex, color)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"MATERIAL", 0, DXGI_FORMAT_R16_FLOAT, 0, UINT(offsetof(GpuVertex, material)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, UINT(offsetof(GpuVertex, uv)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"LAYER", 0, DXGI_FORMAT_R16_FLOAT, 0, UINT(offsetof(GpuVertex, layer)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    // Slot 1: one record per copy of the mesh (Renderer::InstanceRecord).
    {"INSTANCE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 64, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 80, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    // Slot 3: how far the vertex itself moved since last frame (Mesh::trackMotion). Nothing bound reads as zero.
    {"MOVED", 0, DXGI_FORMAT_R32G32B32_FLOAT, 3, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
};
// Skinned meshes add slot 2: which bones bend each vertex, and how much (SkinVertex).
const D3D12_INPUT_ELEMENT_DESC kSkinnedVertexLayout[] = {
    // Slot 0: GpuVertex (packed; the input assembler unpacks it to floats).
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, UINT(offsetof(GpuVertex, position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R16G16B16A16_SNORM, 0, UINT(offsetof(GpuVertex, normal)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, UINT(offsetof(GpuVertex, color)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"MATERIAL", 0, DXGI_FORMAT_R16_FLOAT, 0, UINT(offsetof(GpuVertex, material)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, UINT(offsetof(GpuVertex, uv)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"LAYER", 0, DXGI_FORMAT_R16_FLOAT, 0, UINT(offsetof(GpuVertex, layer)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"INSTANCE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 64, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    {"INSTANCE", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 80, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    // Slot 3: how far the vertex itself moved since last frame (Mesh::trackMotion). Nothing bound reads as zero.
    {"MOVED", 0, DXGI_FORMAT_R32G32B32_FLOAT, 3, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"BONES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 2, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"WEIGHTS", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 2, 4, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
};

// The camera's projection, rebuilt for Direct3D with reversed depth and no
// far plane: depth = near / distance.
glm::mat4 reversedInfiniteProjection(const glm::mat4& glProj, float nearPlane)
{
    glm::mat4 p(0.0f);
    p[0][0] = glProj[0][0];
    p[1][1] = glProj[1][1];
    p[2][0] = glProj[2][0];
    p[2][1] = glProj[2][1];
    p[2][3] = -1.0f;
    p[3][2] = nearPlane;
    return p;
}

} // namespace

// ---------------------------------------------------------------------------
// Meshes

D3D12Mesh::D3D12Mesh(D3D12Renderer& owner, ComPtr<ID3D12Resource> buffer, const D3D12_VERTEX_BUFFER_VIEW& v,
                     const D3D12_INDEX_BUFFER_VIEW& i, uint32_t count)
    : vbv(v), ibv(i), indexCount(count), m_owner(owner), m_buffer(std::move(buffer))
{
}

D3D12Mesh::~D3D12Mesh()
{
    m_owner.forgetBlas(this);
    if (dynamicVertices) {
        dynamicVertices->Unmap(0, nullptr);
        m_owner.forgetDynamic(this);
    }
    m_owner.retire(std::move(dynamicVertices));
    if (m_motion)
        m_motion->Unmap(0, nullptr);
    m_owner.retire(std::move(m_motion));
    m_owner.retire(std::move(gpuVertices));
    m_owner.retire(std::move(m_buffer));
    if (copyValue != 0) {
        m_owner.forgetStreamed(this);
        m_owner.retireGeometry(block, copyValue);
    }
}

void D3D12Mesh::moveTo(ComPtr<ID3D12Resource> to, const d3d12::GeometryBlock& toBlock, uint64_t moveValue)
{
    const D3D12_GPU_VIRTUAL_ADDRESS from = m_buffer->GetGPUVirtualAddress(), at = to->GetGPUVirtualAddress();
    auto follow = [&](D3D12_GPU_VIRTUAL_ADDRESS& a) {
        if (a != 0)
            a = at + (a - from);
    };
    follow(vbv.BufferLocation);
    follow(ibv.BufferLocation);
    if (skinView.SizeInBytes)
        follow(skinView.BufferLocation);
    follow(clusterAddress);
    m_owner.forgetBlas(this); // (built from the old buffer: built again when needed)
    m_owner.retire(std::move(m_buffer)); // frames in flight may still draw it
    m_owner.retireGeometry(block, moveValue); // and the copy queue read it until moveValue
    m_buffer = std::move(to);
    block = toBlock;
    copyValue = moveValue;
}

bool D3D12Mesh::resident() const
{
    return copyValue == 0 || m_owner.copyCompleted() >= copyValue;
}

void D3D12Mesh::updateVertices(const Vertex* vertices, size_t count)
{
    if (!dynamicMapped)
        return;
    const size_t fit = std::min<size_t>(count, size_t(dynamicSlotBytes / sizeof(GpuVertex)));
    const uint64_t offset = uint64_t(m_owner.frameSlot()) * dynamicSlotBytes;
    packVerticesParallel(vertices, fit, reinterpret_cast<GpuVertex*>(dynamicMapped + offset));
    dirtySlot = m_owner.frameSlot();
    m_owner.markDirty(this);
    if (!m_motionMapped)
        return;
    // Steps are only true from one frame to the next: after a gap, or a jump, the vertex counts as still.
    const bool known = m_motionFrame + 1 == m_owner.frameNumber();
    const size_t all = m_was.size();
    glm::vec3* step = m_motionMapped + size_t(m_owner.frameSlot()) * all;
    parallelRanges(std::min(all, count), 8192, [&](size_t begin, size_t end) {
        for (size_t v = begin; v < end; ++v) {
            const glm::vec3 d = vertices[v].position - m_was[v];
            step[v] = known && glm::dot(d, d) < 0.25f ? d : glm::vec3(0.0f);
            m_was[v] = vertices[v].position;
        }
    });
    m_motionFrame = m_owner.frameNumber();
}

void D3D12Mesh::updatePacked(const GpuVertex* vertices, size_t count)
{
    if (!dynamicMapped)
        return;
    const size_t fit = std::min<size_t>(count, size_t(dynamicSlotBytes / sizeof(GpuVertex)));
    const uint64_t offset = uint64_t(m_owner.frameSlot()) * dynamicSlotBytes;
    std::memcpy(dynamicMapped + offset, vertices, fit * sizeof(GpuVertex));
    dirtySlot = m_owner.frameSlot();
    m_owner.markDirty(this);
    if (!m_motionMapped)
        return;
    const bool known = m_motionFrame + 1 == m_owner.frameNumber();
    const size_t all = m_was.size();
    glm::vec3* step = m_motionMapped + size_t(m_owner.frameSlot()) * all;
    parallelRanges(std::min(all, count), 8192, [&](size_t begin, size_t end) {
        for (size_t v = begin; v < end; ++v) {
            const glm::vec3 d = vertices[v].position - m_was[v];
            step[v] = known && glm::dot(d, d) < 0.25f ? d : glm::vec3(0.0f);
            m_was[v] = vertices[v].position;
        }
    });
    m_motionFrame = m_owner.frameNumber();
}

void D3D12Mesh::trackMotion()
{
    if (m_motionMapped || !dynamicMapped)
        return;
    const size_t all = size_t(vertexBytes / sizeof(GpuVertex));
    m_motion = m_owner.motionBuffer(uint64_t(all) * sizeof(glm::vec3) * D3D12Renderer::kFrames);
    const D3D12_RANGE noRead{0, 0};
    check(m_motion->Map(0, &noRead, reinterpret_cast<void**>(&m_motionMapped)), "Mapping a vertex motion buffer");
    m_was.assign(all, glm::vec3(0.0f));
}

D3D12_VERTEX_BUFFER_VIEW D3D12Mesh::motionView() const
{
    D3D12_VERTEX_BUFFER_VIEW view{};
    if (m_motionMapped && m_motionFrame == m_owner.frameNumber()) {
        const uint64_t bytes = uint64_t(m_was.size()) * sizeof(glm::vec3);
        view.BufferLocation = m_motion->GetGPUVirtualAddress() + uint64_t(dirtySlot) * bytes;
        view.SizeInBytes = UINT(bytes);
        view.StrideInBytes = sizeof(glm::vec3);
    }
    return view;
}

ComPtr<ID3D12Resource> D3D12Renderer::motionBuffer(uint64_t bytes)
{
    ComPtr<ID3D12Resource> buffer;
    const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC desc = bufferDesc(bytes);
    check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                            IID_PPV_ARGS(&buffer)),
          "Creating a vertex motion buffer");
    return buffer;
}

void D3D12Renderer::markDirty(D3D12Mesh* mesh)
{
    if (std::find(m_dirtyMeshes.begin(), m_dirtyMeshes.end(), mesh) == m_dirtyMeshes.end())
        m_dirtyMeshes.push_back(mesh);
}

void D3D12Renderer::forgetDynamic(D3D12Mesh* mesh)
{
    m_dirtyMeshes.erase(std::remove(m_dirtyMeshes.begin(), m_dirtyMeshes.end(), mesh), m_dirtyMeshes.end());
}

void D3D12Renderer::retire(ComPtr<ID3D12Resource> resource)
{
    // The GPU may still be drawing with it (frames run ahead), or still have
    // to copy into it. Keep it until the next fence value has passed.
    if (resource)
        m_retired.push_back({m_lastSignaled + 1, std::move(resource)});
}

namespace {

// Where everything sits in a mesh's one buffer: vertices, then indices,
// then (skinned meshes) the bone weights, then (clustered static meshes,
// virtual geometry G2) the clusters for the GPU culling pass, each 256-byte
// aligned. The one place this layout is decided: the main-thread upload and
// the streamed one both use it.
struct MeshLayout {
    uint64_t vbBytes = 0, ibOffset = 0, ibBytes = 0, skinOffset = 0, skinBytes = 0, clusterOffset = 0, clusterBytes = 0,
             total = 0;
    uint32_t clusterCount = 0;
    bool skinned = false, gpuClusters = false;
    bool shadowCutout = true; // D3D12Mesh::shadowCutout
};

// Does any vertex belong to a leaf or hair card with an outline texture (the
// shadow pixel shader cuts those out; nothing else needs a pixel shader there)?
bool hasShadowCutout(const MeshData& data)
{
    for (const Vertex& v : data.vertices)
        if (v.material > 17.5f && v.material < 19.5f && v.layer > -0.5f)
            return true;
    return false;
}

MeshLayout meshLayout(const MeshData& data, MeshUsage usage)
{
    MeshLayout l;
    l.vbBytes = data.vertices.size() * sizeof(GpuVertex);
    l.ibOffset = (l.vbBytes + 255) & ~uint64_t(255);
    l.ibBytes = data.indices.size() * sizeof(uint32_t);
    l.skinned = !data.skin.empty() && data.skin.size() == data.vertices.size();
    l.skinOffset = (l.ibOffset + l.ibBytes + 255) & ~uint64_t(255);
    l.skinBytes = l.skinned ? data.skin.size() * sizeof(SkinVertex) : 0;
    const uint64_t meshEnd = l.skinned ? l.skinOffset + l.skinBytes : l.ibOffset + l.ibBytes;
    // Same rule as Mesh::clusters(): static, not skinned, has clusters.
    const std::vector<Cluster>& clusters = data.clusters.clusters;
    l.gpuClusters = usage == MeshUsage::Static && !l.skinned && !clusters.empty();
    l.clusterOffset = (meshEnd + 255) & ~uint64_t(255);
    l.clusterCount = l.gpuClusters ? uint32_t(clusters.size()) : 0;
    l.clusterBytes = uint64_t(l.clusterCount) * sizeof(Cluster);
    l.total = l.gpuClusters ? l.clusterOffset + l.clusterBytes : meshEnd;
    // Dynamic meshes (CPU-skinned people, crumpled cars) may be rewritten with anything: keep the cut-out shader.
    l.shadowCutout = usage == MeshUsage::Dynamic || hasShadowCutout(data);
    return l;
}

// Packs the mesh into the GPU's layout at `out` (upload memory).
void writeMesh(const MeshData& data, const MeshLayout& l, uint8_t* out)
{
    packVertices(data.vertices.data(), data.vertices.size(), reinterpret_cast<GpuVertex*>(out));
    std::memcpy(out + l.ibOffset, data.indices.data(), size_t(l.ibBytes));
    if (l.skinned)
        std::memcpy(out + l.skinOffset, data.skin.data(), size_t(l.skinBytes));
    if (l.gpuClusters)
        std::memcpy(out + l.clusterOffset, data.clusters.clusters.data(), size_t(l.clusterBytes));
}

void meshViews(const MeshLayout& l, D3D12_GPU_VIRTUAL_ADDRESS base, D3D12_VERTEX_BUFFER_VIEW& vbv,
               D3D12_INDEX_BUFFER_VIEW& ibv, D3D12_VERTEX_BUFFER_VIEW& skinView)
{
    vbv = {};
    vbv.BufferLocation = base;
    vbv.SizeInBytes = UINT(l.vbBytes);
    vbv.StrideInBytes = sizeof(GpuVertex);
    ibv = {};
    ibv.BufferLocation = base + l.ibOffset;
    ibv.SizeInBytes = UINT(l.ibBytes);
    ibv.Format = DXGI_FORMAT_R32_UINT;
    skinView = {};
    if (l.skinned) {
        skinView.BufferLocation = base + l.skinOffset;
        skinView.SizeInBytes = UINT(l.skinBytes);
        skinView.StrideInBytes = sizeof(SkinVertex);
    }
}

} // namespace

std::unique_ptr<GpuMesh> D3D12Renderer::upload(const MeshData& data, MeshUsage usage)
{
    // A still mesh made on the main thread (a car's near body, a full-detail cabin, an aircraft's pack) goes the
    // streamed meshes' way when there's room: into a geometry heap from the staging ring, copied on the copy queue.
    // The old way made two committed buffers per mesh (one in video memory, one to copy from) and, past 128 MB in a
    // frame, waited for the GPU: 12-28 on vvslov's PC, a 120-136 ms frame each time a car's full model came in
    // near the cruise drive, with the card's memory nearly full (each new buffer pushed others out to system RAM).
    // REDLINE_OLD_MESH_UPLOADS=1 goes back to the old way.
    static const bool oldUploads = [] {
        const char* e = std::getenv("REDLINE_OLD_MESH_UPLOADS");
        return e && *e && *e != '0';
    }();
    if (usage == MeshUsage::Static && !oldUploads)
        if (std::unique_ptr<PreparedUpload> prepared = prepare(data))
            if (std::unique_ptr<GpuMesh> mesh = finish(std::move(prepared)))
                return mesh;
    const MeshLayout layout = meshLayout(data, usage);
    const uint64_t vbBytes = layout.vbBytes, total = layout.total;

    // The real buffer lives in video memory. Buffers start in the COMMON
    // state and are promoted automatically for the copy and for drawing.
    ComPtr<ID3D12Resource> buffer;
    const D3D12_HEAP_PROPERTIES gpuHeap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    const D3D12_RESOURCE_DESC desc = bufferDesc(total);
    check(m_device->CreateCommittedResource(&gpuHeap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                            IID_PPV_ARGS(&buffer)),
          "Creating a mesh buffer");

    // A temporary copy in shared memory, which the GPU copies from.
    ComPtr<ID3D12Resource> staging;
    const D3D12_HEAP_PROPERTIES uploadHeap = heapProps(D3D12_HEAP_TYPE_UPLOAD);
    check(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                            nullptr, IID_PPV_ARGS(&staging)),
          "Creating a mesh upload buffer");
    uint8_t* mapped = nullptr;
    const D3D12_RANGE noRead{0, 0};
    check(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)), "Mapping a mesh upload buffer");
    writeMesh(data, layout, mapped);
    staging->Unmap(0, nullptr);

    openUploadList();
    m_uploadList->CopyBufferRegion(buffer.Get(), 0, staging.Get(), 0, total);
    m_frames[m_frameIndex].staging.push_back(std::move(staging));
    m_pendingUploadBytes += size_t(total);

    D3D12_VERTEX_BUFFER_VIEW vbv{}, skinView{};
    D3D12_INDEX_BUFFER_VIEW ibv{};
    meshViews(layout, buffer->GetGPUVirtualAddress(), vbv, ibv, skinView);
    const D3D12_GPU_VIRTUAL_ADDRESS bufferAddress = buffer->GetGPUVirtualAddress();
    auto mesh = std::make_unique<D3D12Mesh>(*this, std::move(buffer), vbv, ibv, uint32_t(data.indices.size()));
    mesh->skinView = skinView;
    mesh->shadowCutout = layout.shadowCutout;
    if (layout.gpuClusters) {
        mesh->clusterAddress = bufferAddress + layout.clusterOffset;
        mesh->clusterCount = layout.clusterCount;
    }
    if (usage == MeshUsage::Dynamic && vbBytes > 0) {
        // One copy of the vertices per frame in flight, in CPU-writable memory.
        const uint64_t slot = (vbBytes + 255) & ~uint64_t(255);
        const D3D12_RESOURCE_DESC dynDesc = bufferDesc(slot * kFrames);
        check(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &dynDesc,
                                                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                IID_PPV_ARGS(&mesh->dynamicVertices)),
              "Creating a dynamic vertex buffer");
        check(mesh->dynamicVertices->Map(0, &noRead, reinterpret_cast<void**>(&mesh->dynamicMapped)),
              "Mapping a dynamic vertex buffer");
        mesh->dynamicSlotBytes = slot;
        mesh->vertexBytes = vbBytes;
        for (uint32_t f = 0; f < kFrames; ++f)
            packVertices(data.vertices.data(), data.vertices.size(), reinterpret_cast<GpuVertex*>(mesh->dynamicMapped + f * slot));
        // Drawn from video memory: copied there from the frame's slot whenever it changes.
        const D3D12_RESOURCE_DESC vDesc = bufferDesc(vbBytes);
        check(m_device->CreateCommittedResource(&gpuHeap, D3D12_HEAP_FLAG_NONE, &vDesc,
                                                D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER, nullptr,
                                                IID_PPV_ARGS(&mesh->gpuVertices)),
              "Creating a dynamic mesh's video-memory vertices");
        mesh->vbv.BufferLocation = mesh->gpuVertices->GetGPUVirtualAddress();
        mesh->dirtySlot = m_frameIndex;
        markDirty(mesh.get());
    }
    if (m_pendingUploadBytes > kMaxPendingUploadBytes)
        flushUploads(); // e.g. while preloading a whole area at once
    return mesh;
}

// ---------------------------------------------------------------------------
// Streamed uploads: packed on the streamer's workers, copied on the copy queue

namespace {

class D3D12PreparedUpload final : public PreparedUpload {
public:
    ~D3D12PreparedUpload() override
    {
        // Thrown away before finish() (the streamer moved on, or a new world):
        // the GPU never saw these pieces.
        if (memory) {
            memory->freeStagingNow(staging);
            buffer.Reset();
            memory->freeGeometryNow(block);
        }
    }
    std::shared_ptr<d3d12::GpuMemory> memory; // null once finished
    ComPtr<ID3D12Resource> buffer;
    d3d12::GeometryBlock block;
    d3d12::StagingBlock staging;
    MeshLayout layout;
    uint32_t indexCount = 0;
};

// Copies recorded but not sent past this: send them (a preload records hundreds of MB at once).
constexpr uint64_t kMaxCopyListBytes = 192ull << 20;

} // namespace

std::unique_ptr<PreparedUpload> D3D12Renderer::prepare(const MeshData& data)
{
    if (!m_memory || !m_copyQueue || data.indices.empty() || !data.skin.empty())
        return nullptr;
    auto p = std::make_unique<D3D12PreparedUpload>();
    p->layout = meshLayout(data, MeshUsage::Static); // (streamed chunk pieces are static)
    p->indexCount = uint32_t(data.indices.size());
    if (!m_memory->allocateStaging(p->layout.total, p->staging))
        return nullptr; // (the main thread tries the old way)
    p->buffer = m_memory->createBuffer(p->layout.total, p->block);
    if (!p->buffer) {
        m_memory->freeStagingNow(p->staging);
        return nullptr;
    }
    p->memory = m_memory;
    // The slow part (~5-10 ms for a detailed chunk piece), off the main thread.
    writeMesh(data, p->layout, p->staging.mapped);
    return p;
}

std::unique_ptr<GpuMesh> D3D12Renderer::finish(std::unique_ptr<PreparedUpload> prepared)
{
    auto* p = dynamic_cast<D3D12PreparedUpload*>(prepared.get());
    if (!p || !p->memory)
        return nullptr;
    openCopyList();
    m_copyList->CopyBufferRegion(p->buffer.Get(), 0, p->staging.resource, p->staging.offset == RangeAllocator::kInvalid ? 0 : p->staging.offset,
                                 p->layout.total);
    const uint64_t value = m_copySignaled + 1; // what flushPrepared() will signal
    m_copyListBytes += p->layout.total;
    D3D12_VERTEX_BUFFER_VIEW vbv{}, skinView{};
    D3D12_INDEX_BUFFER_VIEW ibv{};
    meshViews(p->layout, p->buffer->GetGPUVirtualAddress(), vbv, ibv, skinView);
    const D3D12_GPU_VIRTUAL_ADDRESS bufferAddress = p->buffer->GetGPUVirtualAddress();
    auto mesh = std::make_unique<D3D12Mesh>(*this, std::move(p->buffer), vbv, ibv, p->indexCount);
    mesh->skinView = skinView;
    mesh->shadowCutout = p->layout.shadowCutout;
    if (p->layout.gpuClusters) { // an absolute address: G2 binds it as a root SRV
        mesh->clusterAddress = bufferAddress + p->layout.clusterOffset;
        mesh->clusterCount = p->layout.clusterCount;
    }
    mesh->block = p->block;
    mesh->copyValue = value;
    if (p->block.heap >= 0)
        m_streamed.insert(mesh.get());
    m_memory->retireStaging(std::move(p->staging), value);
    p->memory.reset(); // the mesh owns the pieces now
    if (m_copyListBytes > kMaxCopyListBytes)
        flushPrepared();
    return mesh;
}

void D3D12Renderer::createCopyQueue()
{
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    if (FAILED(m_device->CreateCommandQueue(&qd, IID_PPV_ARGS(&m_copyQueue))) ||
        FAILED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_copyFence)))) {
        m_copyQueue.Reset();
        m_copyFence.Reset();
        log::warn("No copy queue: streamed meshes are uploaded on the main thread");
        return;
    }
    m_copyQueue->SetName(L"Redline streaming copy queue");
    m_copyEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    m_copyAllocators.push_back({});
    check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COPY, IID_PPV_ARGS(&m_copyAllocators[0].allocator)),
          "Creating the copy allocator");
    check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_COPY, m_copyAllocators[0].allocator.Get(), nullptr,
                                      IID_PPV_ARGS(&m_copyList)),
          "Creating the copy list");
    m_copyList->SetName(L"Redline streamed meshes");
    m_copyList->Close();
    m_memory = std::make_shared<d3d12::GpuMemory>(m_device.Get());
}

uint64_t D3D12Renderer::copyCompleted() const
{
    return m_copyFence ? m_copyFence->GetCompletedValue() : ~uint64_t(0);
}

void D3D12Renderer::createComputeQueue()
{
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
    bool ok = SUCCEEDED(m_device->CreateCommandQueue(&qd, IID_PPV_ARGS(&m_computeQueue))) &&
              SUCCEEDED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_computeFence))) &&
              SUCCEEDED(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_gfxSyncFence)));
    for (Frame& f : m_frames)
        ok = ok && SUCCEEDED(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COMPUTE, IID_PPV_ARGS(&f.computeAllocator)));
    ok = ok && SUCCEEDED(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_COMPUTE, m_frames[0].computeAllocator.Get(),
                                                     nullptr, IID_PPV_ARGS(&m_computeList)));
    if (!ok) {
        log::warn("Async compute: no compute queue; culling stays on the graphics queue");
        m_computeQueue.Reset();
        m_computeFence.Reset();
        m_gfxSyncFence.Reset();
        m_computeList.Reset();
        for (Frame& f : m_frames)
            f.computeAllocator.Reset();
        return;
    }
    m_computeQueue->SetName(L"Redline async compute");
    m_computeList->SetName(L"Redline async compute");
    m_computeList->Close();
}

void D3D12Renderer::forgetStreamed(D3D12Mesh* mesh)
{
    m_streamed.erase(mesh);
    const auto it = m_moves.find(mesh);
    if (it == m_moves.end())
        return;
    // Gone while its move was under way: the new place is given back too (once the copy into it is done).
    retire(std::move(it->second.buffer));
    retireGeometry(it->second.block, it->second.copyValue);
    m_moves.erase(it);
}

// The geometry heaps (256 MB each) are made as the city streams in, and an empty one is given back, but a heap that
// keeps a few meshes stays: 12-28 on vvslov's PC, the showroom (off the map) held 1,536 MB of heaps for 8 MB of
// meshes left from the city, the biggest single waste on the card. So once in a while the emptiest heap past the
// first that is under a quarter full is emptied on purpose: its meshes are copied into the others on the copy
// queue (a few MB a frame, beside the streamer's uploads), each switches to its new place once its copy is done,
// and the empty heap goes like any other. Nothing is drawn differently: the same data at another address.
// REDLINE_NO_COMPACTION=1 turns it off.
void D3D12Renderer::compactGeometry()
{
    static const bool off = [] {
        const char* e = std::getenv("REDLINE_NO_COMPACTION");
        return e && *e && *e != '0';
    }();
    if (!m_memory || !m_copyQueue || off)
        return;
    // Moves whose copies are done: the meshes switch over (before this frame records anything).
    if (!m_moves.empty()) {
        const uint64_t done = copyCompleted();
        for (auto it = m_moves.begin(); it != m_moves.end();) {
            if (it->second.copyValue <= done) {
                it->first->moveTo(std::move(it->second.buffer), it->second.block, it->second.copyValue);
                ++m_movedMeshes;
                it = m_moves.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (++m_compactFrame % 15 != 0 || !m_moves.empty())
        return;
    int drain = m_memory->draining();
    if (drain < 0) {
        drain = m_memory->heapToDrain(0.25);
        if (drain < 0)
            return;
        m_memory->setDraining(drain); // no new meshes go into it meanwhile
        char msg[96];
        std::snprintf(msg, sizeof msg, "Geometry heaps: emptying heap %d to give it back", drain);
        log::info(msg);
    }
    // A few MB of its meshes a round (copied beside the streamer's uploads); only ones already on the card.
    constexpr uint64_t kBytesPerRound = 24ull << 20;
    uint64_t moved = 0;
    bool left = false;
    const uint64_t done = copyCompleted();
    for (D3D12Mesh* mesh : m_streamed) {
        if (mesh->block.heap != drain)
            continue;
        if (moved >= kBytesPerRound || mesh->copyValue > done || m_moves.count(mesh)) {
            left = true;
            continue;
        }
        GeometryMove mv;
        mv.buffer = m_memory->createBufferElsewhere(mesh->block.bytes, drain, mv.block);
        if (!mv.buffer) { // the others are full after all: stop emptying this one
            m_memory->setDraining(-1);
            return;
        }
        openCopyList();
        m_copyList->CopyBufferRegion(mv.buffer.Get(), 0, mesh->buffer(), 0, mesh->block.bytes);
        m_copyListBytes += mesh->block.bytes;
        mv.copyValue = m_copySignaled + 1; // what flushPrepared() signals
        moved += mesh->block.bytes;
        m_movedBytes += mesh->block.bytes;
        m_moves.emplace(mesh, std::move(mv));
    }
    if (moved > 0)
        flushPrepared();
    // Once nothing is left in it, it is given back when its last ranges are collected (GpuMemory::collect ends the
    // draining then). A heap that won't empty in a minute (a range held somewhere else) is left as it is.
    if (moved > 0 || left)
        m_drainIdle = 0;
    else if (++m_drainIdle > 240) {
        m_memory->setDraining(-1);
        m_drainIdle = 0;
    }
}

void D3D12Renderer::retireGeometry(const d3d12::GeometryBlock& block, uint64_t copyValue)
{
    if (m_memory)
        m_memory->retireGeometry(block, m_lastSignaled + 1, copyValue);
}

void D3D12Renderer::openCopyList()
{
    if (m_copyListOpen)
        return;
    // An allocator whose last list the copy queue has finished, or a new one.
    const uint64_t done = copyCompleted();
    size_t pick = m_copyAllocators.size();
    for (size_t k = 0; k < m_copyAllocators.size(); ++k)
        if (m_copyAllocators[k].fenceValue <= done) {
            pick = k;
            break;
        }
    if (pick == m_copyAllocators.size()) {
        m_copyAllocators.push_back({});
        check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COPY, IID_PPV_ARGS(&m_copyAllocators.back().allocator)),
              "Creating a copy allocator");
    }
    check(m_copyAllocators[pick].allocator->Reset(), "Resetting a copy allocator");
    check(m_copyList->Reset(m_copyAllocators[pick].allocator.Get(), nullptr), "Resetting the copy list");
    m_copyAllocatorOpen = pick;
    m_copyListOpen = true;
}

void D3D12Renderer::flushPrepared()
{
    if (!m_copyListOpen)
        return;
    check(m_copyList->Close(), "Closing the copy list");
    ID3D12CommandList* lists[] = {m_copyList.Get()};
    m_copyQueue->ExecuteCommandLists(1, lists);
    ++m_copySignaled;
    check(m_copyQueue->Signal(m_copyFence.Get(), m_copySignaled), "Signalling the copy fence");
    m_copyAllocators[m_copyAllocatorOpen].fenceValue = m_copySignaled;
    m_copyListOpen = false;
    m_copyListBytes = 0;
}

void D3D12Renderer::waitForCopies()
{
    if (!m_copyFence)
        return;
    flushPrepared();
    if (m_copyFence->GetCompletedValue() < m_copySignaled && m_copyEvent) {
        if (SUCCEEDED(m_copyFence->SetEventOnCompletion(m_copySignaled, m_copyEvent)))
            WaitForSingleObject(m_copyEvent, INFINITE);
    }
}

// ---------------------------------------------------------------------------
// Setup

D3D12Renderer::D3D12Renderer(Window& window)
{
    if (window.hasOpenGL() || !window.nativeHandle())
        throw std::logic_error("D3D12Renderer needs a window made with WindowSettings::openGL = false");
    m_vsync = window.vsync();
    m_window = &window;
    shadowRadius = 0.0f;
    g_starting = &window;

    createDevice();

    m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_fenceEvent)
        throw std::runtime_error("CreateEvent failed");
    check(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)), "CreateFence");
    if (!std::getenv("REDLINE_NO_COPY_QUEUE"))
        createCopyQueue();
    // Async compute and recording on worker threads pay off on a real card. On
    // WARP (Microsoft's software renderer, the CI runners) the "GPU" is the same
    // CPU cores: a second queue and extra recording threads only fight WARP's own
    // rasterizer threads (Windows CI frames ran ~2.5x slower with them on), so
    // they start off there. REDLINE_ASYNC_COMPUTE / REDLINE_PARALLEL_RECORD = 1 or 0
    // force either way; the older REDLINE_NO_ASYNC_COMPUTE / REDLINE_NO_PARALLEL_RECORD
    // still turn them off.
    auto feature = [&](const char* name, const char* offName) {
        if (const char* off = std::getenv(offName); off && *off && *off != '0')
            return false;
        if (const char* v = std::getenv(name); v && *v)
            return *v != '0';
        return !m_softwareAdapter;
    };
    if (feature("REDLINE_ASYNC_COMPUTE", "REDLINE_NO_ASYNC_COMPUTE"))
        createComputeQueue();

    for (Frame& f : m_frames) {
        check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&f.allocator)),
              "CreateCommandAllocator");
        check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&f.uploadAllocator)),
              "CreateCommandAllocator");
        for (ComPtr<ID3D12CommandAllocator>& a : f.recordAllocators)
            check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "CreateCommandAllocator");
        const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC cb = bufferDesc(kConstantBufferBytes);
        check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &cb, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                nullptr, IID_PPV_ARGS(&f.constants)),
              "Creating a constant buffer");
        const D3D12_RANGE noRead{0, 0};
        check(f.constants->Map(0, &noRead, reinterpret_cast<void**>(&f.constantsPtr)), "Mapping a constant buffer");
    }
    check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_frames[0].allocator.Get(), nullptr,
                                      IID_PPV_ARGS(&m_commandList)),
          "CreateCommandList");
    m_commandList->SetName(L"Redline frame");
    for (uint32_t k = 0; k < kRecordLists; ++k) {
        check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_frames[0].recordAllocators[k].Get(), nullptr,
                                          IID_PPV_ARGS(&m_recordLists[k])),
              "CreateCommandList");
        const std::wstring name = k == kRecordPre     ? L"Redline pre-pass"
                                  : k == kRecordProbe ? L"Redline reflection probe"
                                                      : L"Redline shadow cascade " + std::to_wstring(k - kRecordCascade0);
        m_recordLists[k]->SetName(name.c_str());
        m_recordLists[k]->Close();
    }
    m_parallelRecording = feature("REDLINE_PARALLEL_RECORD", "REDLINE_NO_PARALLEL_RECORD");
    log::info(std::string("Direct3D 12: async compute ") + (m_computeQueue ? "on" : "off") + ", command lists recorded " +
              (m_parallelRecording ? "on worker threads" : "on the main thread") + ", copy queue " + (m_copyQueue ? "on" : "off"));
    {
        // GPU timestamps for the per-pass timings (optional: skipped if anything fails).
        D3D12_QUERY_HEAP_DESC qd{};
        qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        qd.Count = kFrames * kMaxTimestamps;
        const D3D12_HEAP_PROPERTIES rb = heapProps(D3D12_HEAP_TYPE_READBACK);
        const D3D12_RESOURCE_DESC bd = bufferDesc(uint64_t(qd.Count) * sizeof(uint64_t));
        void* mapped = nullptr;
        if (SUCCEEDED(m_queue->GetTimestampFrequency(&m_timestampFrequency)) && m_timestampFrequency > 0 &&
            SUCCEEDED(m_device->CreateQueryHeap(&qd, IID_PPV_ARGS(&m_timestamps))) &&
            SUCCEEDED(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST,
                                                        nullptr, IID_PPV_ARGS(&m_timestampReadback))) &&
            SUCCEEDED(m_timestampReadback->Map(0, nullptr, &mapped))) {
            m_timestampData = static_cast<const uint64_t*>(mapped);
        } else {
            m_timestamps.Reset();
            m_timestampReadback.Reset();
            log::warn("GPU timestamps not available: no per-pass GPU timings");
        }
    }
    m_commandList->Close();
    check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_frames[0].uploadAllocator.Get(), nullptr,
                                      IID_PPV_ARGS(&m_uploadList)),
          "CreateCommandList");
    m_uploadList->SetName(L"Redline uploads");
    m_uploadList->Close();

    // Descriptor heaps: render targets, depth targets, and the shader-visible
    // heap that holds one 8-slot table per pass.
    auto makeHeap = [&](D3D12_DESCRIPTOR_HEAP_TYPE type, uint32_t count, bool shaderVisible,
                        ComPtr<ID3D12DescriptorHeap>& heap) {
        D3D12_DESCRIPTOR_HEAP_DESC d{};
        d.Type = type;
        d.NumDescriptors = count;
        d.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        check(m_device->CreateDescriptorHeap(&d, IID_PPV_ARGS(&heap)), "CreateDescriptorHeap");
        return m_device->GetDescriptorHandleIncrementSize(type);
    };
    m_rtvSize = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, RTV_COUNT, false, m_rtvHeap);
    m_dsvSize = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, DSV_COUNT, false, m_dsvHeap);
    m_srvSize = makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, T_COUNT * kTableSize, true, m_srvHeap);
    fillTablesWithNulls();

    chooseShaderCompiler();
    {
        // Texture streaming needs tiled resources tier 2 (reads of unmapped tiles defined, and the min-LOD clamp the
        // shaders use to keep off a top mip that isn't there).
        D3D12_FEATURE_DATA_D3D12_OPTIONS o{};
        const char* off = std::getenv("REDLINE_NO_TEXTURE_STREAMING");
        m_texStreamingSupported = SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &o, sizeof o)) &&
                                  o.TiledResourcesTier >= D3D12_TILED_RESOURCES_TIER_2 && !(off && off[0] == '1');
        log::info(std::string("Texture streaming: ") +
                  (m_texStreamingSupported ? "on (top mips loaded as the camera comes close)"
                                           : off && off[0] == '1' ? "off (REDLINE_NO_TEXTURE_STREAMING=1)"
                                                                  : "off (the card has no tiled resources tier 2)"));
    }
    try {
        createRootSignatureAndPipelines();
    } catch (const std::exception& e) {
        if (!g_useDxc || g_requireDxc)
            throw;
        // A shader DXC won't take (or a driver that won't make the pipelines):
        // build everything again the old way rather than not start.
        log::warn(std::string("Shader Model 6 pipelines failed, falling back to Shader Model 5.0 (FXC): ") + e.what());
        g_useDxc = false;
        createRootSignatureAndPipelines();
    }
    log::info(g_useDxc ? "Shaders: Shader Model 6.0 (" + shaderCompilerName() + ")" : std::string("Shaders: Shader Model 5.0 (FXC)"));
    savePipelineLibrary();
    {
        char line[160];
        std::snprintf(line, sizeof line, "Shaders + pipelines ready in %.0f ms (shaders %.0f ms, pipelines %.0f ms); ",
                      m_shaderMs + m_pipelineMs, m_shaderMs, m_pipelineMs);
        log::info(line + cache::summary());
    }
    createSwapChain(window);
    createShadowMaps();
    createProbe();
    createCloudTextures();

    DXGI_SWAP_CHAIN_DESC1 sd{};
    m_swapChain->GetDesc1(&sd);
    createSizeDependentTargets(sd.Width, sd.Height, sd.Width, sd.Height);

    setMeshUploader(this);
}

D3D12Renderer::~D3D12Renderer()
{
    m_topMipWorker.reset(); // (its reads finish first)
    setMeshUploader(nullptr);
    if (g_starting == m_window)
        g_starting = nullptr;
    if (g_dredDevice == m_device.Get())
        g_dredDevice = nullptr;
    if (m_queue && m_fence) {
        if (m_uploadListOpen) {
            m_uploadList->Close();
            ID3D12CommandList* lists[] = {m_uploadList.Get()};
            m_queue->ExecuteCommandLists(1, lists);
            m_uploadListOpen = false;
        }
        waitForCopies();
        signalAndWait();
    }
    if (streamline::loaded()) {
        // Streamline goes before the device; its swap chain proxy before it.
        for (Texture& b : m_backBuffers)
            b = {};
        m_swapChain.Reset();
        m_presentFactory.Reset();
        streamline::shutdown();
    }
    m_retired.clear();
    if (m_fenceEvent)
        CloseHandle(m_fenceEvent);
    if (m_copyEvent)
        CloseHandle(m_copyEvent);
}

void D3D12Renderer::createDevice()
{
    UINT factoryFlags = 0;
    // Debug builds, or REDLINE_D3D12_DEBUG=1: ask Direct3D to check every call (needs Windows' optional
    // "Graphics Tools" feature; skipped without it).
#if defined(_DEBUG)
    const bool wantDebug = true;
#else
    const bool wantDebug = debugLayerWanted();
#endif
    if (wantDebug) {
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
            debug->EnableDebugLayer();
            factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
            log::info("Direct3D 12 debug layer on");
        } else {
            log::warn("Direct3D 12 debug layer asked for but not installed (Windows optional feature Graphics Tools)");
        }
    }
    if (FAILED(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory))))
        check(CreateDXGIFactory2(0, IID_PPV_ARGS(&m_factory)), "CreateDXGIFactory2");

    // DRED (Device Removed Extended Data): if the graphics card ever stops,
    // Windows records which GPU work was running and any bad GPU memory access,
    // for bin/crashes/gpu-crash-*.txt. Costs next to nothing (Windows 10 2004+).
    // REDLINE_NO_DRED=1 turns it off.
    {
        const char* noDred = std::getenv("REDLINE_NO_DRED");
        ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dred;
        if (!(noDred && *noDred && std::strcmp(noDred, "0") != 0) && SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dred)))) {
            dred->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            dred->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        }
    }

    // Prefer the fastest graphics card (on laptops: the NVIDIA/AMD one, not
    // the one built into the CPU).
    const char* warpEnv = std::getenv("REDLINE_D3D12_WARP");
    const bool useWarp = warpEnv && *warpEnv && std::strcmp(warpEnv, "0") != 0;
    auto tryAdapter = [&](ComPtr<IDXGIAdapter1> adapter) {
        if (useWarp)
            return false; // straight to WARP below
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
            return false;
        if (FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device))))
            return false;
        m_adapter = adapter;
        m_deviceName = toUtf8(desc.Description);
        adapterName = m_deviceName;
        adapterMemoryMB = int(double(desc.DedicatedVideoMemory) / (1024.0 * 1024.0));
        char mem[64];
        std::snprintf(mem, sizeof mem, " (%.1f GB video memory)", double(desc.DedicatedVideoMemory) / (1024.0 * 1024.0 * 1024.0));
        log::info("Graphics card: " + m_deviceName + mem);
        return true;
    };
    ComPtr<IDXGIFactory6> factory6;
    if (SUCCEEDED(m_factory.As(&factory6))) {
        ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; factory6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&a)) !=
                         DXGI_ERROR_NOT_FOUND && !m_device;
             ++i)
            tryAdapter(a);
    }
    if (!m_device) {
        ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; m_factory->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND && !m_device; ++i)
            tryAdapter(a);
    }
    if (!m_device && useWarp) {
        // Microsoft's software renderer (WARP): slow, but runs anywhere, even on
        // a build server with no graphics card. Only when asked for (REDLINE_D3D12_WARP=1).
        ComPtr<IDXGIAdapter1> warp;
        if (SUCCEEDED(m_factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) &&
            SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device)))) {
            DXGI_ADAPTER_DESC1 desc{};
            warp->GetDesc1(&desc);
            m_adapter = warp;
            m_deviceName = toUtf8(desc.Description);
            m_softwareAdapter = true;
            log::info("Graphics card: " + m_deviceName + " (software, WARP)");
        }
    }
    if (!m_device)
        throw std::runtime_error("No graphics card here supports Direct3D 12");
    g_dredDevice = m_device.Get();
    if (debugLayerWanted()) {
        ComPtr<ID3D12InfoQueue> queue;
        if (SUCCEEDED(m_device.As(&queue))) {
            queue->SetMuteDebugOutput(FALSE);
            queue->SetMessageCountLimit(4096);
            g_infoQueue = queue.Detach(); // (kept for the run; read every frame and on a crash)
        }
    }
    crash::note("Graphics card", m_deviceName);
    crash::note("Renderer", "Direct3D 12");

    // DirectStorage: the texture cache straight into video memory (perf Q4).
    {
        std::string status;
        m_storage = d3d12::DirectStorage::create(m_device.Get(), status);
        if (m_storage && cache::enabled())
            m_gpuTextureFolder = cache::folder("textures-d3d12");
        log::info("DirectStorage: " + status);
        crash::note("DirectStorage", status);
    }

    // DLSS: on an NVIDIA card, load and start NVIDIA Streamline now (before
    // the swap chain, which it has to see). A no-op anywhere else.
    {
        std::string status;
        if (m_window)
            m_window->keepAnswering();
        streamline::start(m_device.Get(), m_adapter.Get(), status);
        dlssStatus = status;
        log::info("DLSS: " + status);
        crash::note("DLSS", status);
        reflexSupported = streamline::reflexAvailable();
        frameGenSupported = streamline::frameGenAvailable();
        frameGenMax = streamline::frameGenMaxMultiplier();
        frameGenStatus = streamline::frameGenStatus();
        if (streamline::loaded())
            log::info(std::string("NVIDIA Reflex: ") + (reflexSupported ? "available" : "not available") +
                      "; DLSS Frame Generation: " + frameGenStatus);
    }

    D3D12_COMMAND_QUEUE_DESC q{};
    q.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    // Through Streamline when it is loaded: Frame Generation presents from this queue.
    check(streamline::createCommandQueue(m_device.Get(), q, &m_queue), "CreateCommandQueue");
    m_queue->SetName(L"Redline main queue"); // names show in GPU crash reports and PIX

    ComPtr<IDXGIFactory5> factory5;
    if (SUCCEEDED(m_factory.As(&factory5))) {
        BOOL allow = FALSE;
        if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof allow)))
            m_tearingSupported = allow == TRUE;
    }
}

void D3D12Renderer::createSwapChain(const Window& window)
{
    HWND hwnd = static_cast<HWND>(window.nativeHandle());
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Format = kBackBufferFormat;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = kFrames;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Scaling = DXGI_SCALING_STRETCH;
    sd.Flags = m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    ComPtr<IDXGISwapChain1> sc1;
    if (!m_presentFactory) {
        check(m_factory.As(&m_presentFactory), "IDXGIFactory2");
        if (streamline::loaded()) {
            // Through Streamline's proxy factory, so it sees the swap chain (and
            // every Present): manual hooking needs that once per frame.
            // The proxy takes over our reference to the real factory.
            m_presentFactory.Attach(streamline::upgradeFactory(m_presentFactory.Detach()));
        }
    }
    ComPtr<IDXGIFactory2>& factory = m_presentFactory;
    check(factory->CreateSwapChainForHwnd(m_queue.Get(), hwnd, &sd, nullptr, nullptr, &sc1), "CreateSwapChainForHwnd");
    dlssSupported = streamline::available();
    {
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5{};
        rayTracingHardware = !m_softwareAdapter &&
                             SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &o5, sizeof o5)) &&
                             o5.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1;
    }
    check(sc1.As(&m_swapChain), "IDXGISwapChain3");
    m_factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
}

void D3D12Renderer::remakeSwapChain(bool frameGen)
{
    if (!m_window)
        return;
    flushUploads();
    signalAndWait();
    releaseSizeDependentTargets();
    m_swapChain.Reset();
    streamline::setFrameGenLoaded(frameGen);
    createSwapChain(*m_window);
    m_displayW = m_displayH = 0; // render() remakes every size-dependent target next
    m_frameGenCooldown = 2;
    log::info(frameGen ? "Swap chain remade for DLSS Frame Generation" : "Swap chain remade without Frame Generation");
}

void D3D12Renderer::beginFrame()
{
    streamline::beginFrame(reflexMode);
}

void D3D12Renderer::createRootSignatureAndPipelines()
{
    openPipelineLibrary();
    // One root signature for every pass:
    //   0: frame constants (b0)   1: 8 draw constants (b1)   2: table of 8 textures (t0-t7)
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = kTableSize;
    range.BaseShaderRegister = 0;
    range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

    D3D12_ROOT_PARAMETER params[6]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    params[0].Descriptor.ShaderRegister = 0;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[1].Constants.ShaderRegister = 1;
    params[1].Constants.Num32BitValues = kDrawConstantCount;
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[2].DescriptorTable.NumDescriptorRanges = 1;
    params[2].DescriptorTable.pDescriptorRanges = &range;
    params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    // 3: this frame's bone palette (t16, past the texture table) for GPU skinning.
    params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[3].Descriptor.ShaderRegister = 16;
    params[3].Descriptor.RegisterSpace = 0;
    params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
    // 4: this frame's clustered light grid (t17) for street lamps, headlights, signs.
    params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[4].Descriptor.ShaderRegister = 17;
    params[4].Descriptor.RegisterSpace = 0;
    params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    // 5: the ray tracing scene (t18, look step 15); only Shader Model 6.5 passes read it.
    params[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[5].Descriptor.ShaderRegister = 18;
    params[5].Descriptor.RegisterSpace = 0;
    params[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_STATIC_SAMPLER_DESC samplers[5]{};
    for (uint32_t i = 0; i < 5; ++i) {
        D3D12_STATIC_SAMPLER_DESC& s = samplers[i];
        s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        s.MaxAnisotropy = 1;
        s.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        s.MaxLOD = D3D12_FLOAT32_MAX;
        s.ShaderRegister = i;
        s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    samplers[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    samplers[1].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    samplers[2].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    samplers[2].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    samplers[2].AddressU = samplers[2].AddressV = samplers[2].AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
    samplers[2].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE; // outside the map = lit
    // Surface textures: repeat, and stay sharp at grazing angles (streets seen far ahead).
    samplers[3].Filter = D3D12_FILTER_ANISOTROPIC;
    // 16x: road markings, pavement and grass 30-150 m ahead stay crisp (on current
    // cards it costs next to nothing over 8x). REDLINE_ANISOTROPY=1..16 overrides.
    samplers[3].MaxAnisotropy = 16;
    if (const char* an = std::getenv("REDLINE_ANISOTROPY"))
        samplers[3].MaxAnisotropy = UINT(std::clamp(std::atoi(an), 1, 16));
    samplers[3].AddressU = samplers[3].AddressV = samplers[3].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    // Cloud noise (clouds C1): linear, repeating, with mips.
    samplers[4].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    samplers[4].AddressU = samplers[4].AddressV = samplers[4].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;

    D3D12_ROOT_SIGNATURE_DESC rs{};
    rs.NumParameters = 6;
    rs.pParameters = params;
    rs.NumStaticSamplers = 5;
    rs.pStaticSamplers = samplers;
    rs.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ComPtr<ID3DBlob> blob, errors;
    if (FAILED(D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors)))
        throw std::runtime_error(std::string("Root signature: ") +
                                 (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "unknown error"));
    check(m_device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature)),
          "CreateRootSignature");
    m_rootSignatureKey = cache::Hasher().add(blob->GetBufferPointer(), blob->GetBufferSize()).key();

    // Shaders: all at once, side by side, through the shader cache.
    const auto shaderStart = std::chrono::steady_clock::now();
    const ShaderSources sources;
    ShaderBatch batch;
    const SceneShaders sh = queueSceneShaders(batch, sources);
    batch.run();
    m_shaderMs = msSince(shaderStart);
    const auto& shadowVS = *sh.shadowVS;
    const auto& shadowPS = *sh.shadowPS;
    const auto& litVS = *sh.litVS;
    const auto& litPS = *sh.litPS;
    const auto& shadowSkinnedVS = *sh.shadowSkinnedVS;
    const auto& litSkinnedVS = *sh.litSkinnedVS;
    const auto& probeVS = *sh.probeVS;
    const auto& probePS = *sh.probePS;
    const auto& probeSkyPS = *sh.probeSkyPS;
    const auto& probeDownPS = *sh.probeDownPS;
    const auto& fullVS = *sh.fullVS;
    const auto& compositePS = *sh.compositePS;
    const auto& bloomDownPS = *sh.bloomDownPS;
    const auto& bloomUpPS = *sh.bloomUpPS;
    const auto& tonemapPS = *sh.tonemapPS;
    const auto& luminancePS = *sh.luminancePS;
    const auto& exposurePS = *sh.exposurePS;
    const auto& localLumPS = *sh.localLumPS;
    const auto& localBlurPS = *sh.localBlurPS;
    const auto& dofPS = *sh.dofPS;
    const auto& motionBlurPS = *sh.motionBlurPS;
    const auto& fxaaPS = *sh.fxaaPS;
    const auto& upscalePS = *sh.upscalePS;
    const auto& taaPS = *sh.taaPS;
    const auto& ssaoPS = *sh.ssaoPS;
    const auto& ssaoBlurPS = *sh.ssaoBlurPS;
    const auto& dlssMotionPS = *sh.dlssMotionPS;
    const auto& particleOverPS = *sh.particleOverPS;
    const auto& stretchPS = *sh.stretchPS;
    const auto& cloudPS = *sh.cloudPS;
    const auto& cloudShadowPS = *sh.cloudShadowPS;
    const auto& smokePS = *sh.smokePS;
    const std::string& post = sources.post;

    const auto pipelineStart = std::chrono::steady_clock::now();
    auto make = [&](const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d, ComPtr<ID3D12PipelineState>& pso, const char* name) {
        check(createPipeline(d, pso, name), name);
    };

    // Shadow maps: depth only, both sides of every triangle, pushed back a
    // little (depth bias) so surfaces don't shadow themselves. Depth clip is
    // off so tall things behind the shadow area's near side still cast.
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(shadowVS);
        d.PS = bytecode(shadowPS); // cuts out the gaps between leaves
        d.InputLayout = {kVertexLayout, UINT(std::size(kVertexLayout))};
        d.RasterizerState.DepthBias = 600;
        d.RasterizerState.SlopeScaledDepthBias = 2.0f;
        d.RasterizerState.DepthClipEnable = FALSE;
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.NumRenderTargets = 0;
        make(d, m_shadowPso, "Shadow pipeline");
        // Solid casters (no leaf or hair cards): no pixel shader. Depth-only
        // drawing keeps early depth testing and the fast depth-only path;
        // with ShadowPS (which may discard) every pixel of every caster was
        // shaded, and the big flat sides of towers fill whole cascades.
        d.PS = {};
        make(d, m_shadowOpaquePso, "Solid shadow pipeline");
        d.PS = bytecode(shadowPS);
        d.VS = bytecode(shadowSkinnedVS);
        d.InputLayout = {kSkinnedVertexLayout, UINT(std::size(kSkinnedVertexLayout))};
        make(d, m_shadowSkinnedPso, "Skinned shadow pipeline");
    }
    // Scene: reversed depth, so nearer = larger.
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(litVS);
        d.PS = bytecode(litPS);
        d.InputLayout = {kVertexLayout, UINT(std::size(kVertexLayout))};
        d.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        d.DepthStencilState.DepthEnable = TRUE;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
        d.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        d.NumRenderTargets = 4;
        d.RTVFormats[0] = kHdrFormat;
        d.RTVFormats[1] = kSurfaceFormat;
        d.RTVFormats[2] = kAmbientFormat;
        d.RTVFormats[3] = kMotionFormat;
        make(d, m_litPso, "Scene pipeline");
        {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC sd = d;
            sd.VS = bytecode(litSkinnedVS);
            sd.InputLayout = {kSkinnedVertexLayout, UINT(std::size(kSkinnedVertexLayout))};
            make(sd, m_litSkinnedPso, "Skinned scene pipeline");
        }
        {
            // Scene probe faces: the same scene, colour only.
            D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = d;
            pd.VS = bytecode(probeVS);
            pd.PS = bytecode(probePS);
            pd.NumRenderTargets = 1;
            pd.RTVFormats[1] = pd.RTVFormats[2] = pd.RTVFormats[3] = DXGI_FORMAT_UNKNOWN;
            make(pd, m_probePso, "Scene probe pipeline");
        }
        d.RasterizerState.FillMode = D3D12_FILL_MODE_WIREFRAME;
        make(d, m_litWirePso, "Wireframe pipeline");
        // See-through glass: same shaders, blended over the colour and ambient
        // targets, the surface target left alone, depth tested but not written.
        d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        d.BlendState.IndependentBlendEnable = TRUE;
        D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
        b.BlendEnable = TRUE;
        b.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        b.BlendOp = D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha = D3D12_BLEND_ZERO;
        b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; // alpha: how much of the solid scene still shows (see CompositeScene)
        b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        d.BlendState.RenderTarget[1] = d.BlendState.RenderTarget[0];
        d.BlendState.RenderTarget[1].BlendEnable = FALSE;
        d.BlendState.RenderTarget[1].RenderTargetWriteMask = 0;
        d.BlendState.RenderTarget[2] = d.BlendState.RenderTarget[1];
        d.BlendState.RenderTarget[3] = d.BlendState.RenderTarget[1];
        // The ambient target is dimmed with the colour (the lit shader writes a pane's ambient as black at its alpha).
        d.BlendState.RenderTarget[2] = d.BlendState.RenderTarget[0];
        if (FAILED(createPipeline(d, m_glassPso, "Glass pipeline")))
            m_glassPso.Reset(); // glass is then simply not drawn
        // Under DLSS, smoke, flames, rain and snow go to a layer of their own
        // (cleared to nothing): premultiplied colour, and in alpha how much they
        // cover what is behind them.
        b.SrcBlendAlpha = D3D12_BLEND_ONE;
        b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        // The ambient target is left alone here: the layer's light isn't in the scene colour, so a puff's
        // sky light written there was taken back out of the street behind it by the ambient occlusion
        // (dark shapes of the roof edges behind a puff under DLSS, PC one-puff test 12-28).
        d.BlendState.RenderTarget[2] = d.BlendState.RenderTarget[1];
        if (FAILED(createPipeline(d, m_particlePso, "Particle layer pipeline")))
            m_particlePso.Reset(); // they then stay in the scene, under DLSS
    }
    // Full-screen passes.
    auto fullscreen = [&](const ComPtr<ID3DBlob>& ps, DXGI_FORMAT format, bool additive, ComPtr<ID3D12PipelineState>& pso,
                          const char* name) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(fullVS);
        d.PS = bytecode(ps);
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = format;
        if (additive) {
            d.BlendState.RenderTarget[0].BlendEnable = TRUE;
            d.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE;
            d.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
        }
        make(d, pso, name);
    };
    fullscreen(compositePS, kHdrFormat, false, m_compositePso, "Composite pipeline");
    fullscreen(bloomDownPS, kBloomFormat, false, m_bloomDownPso, "Bloom pipeline");
    fullscreen(bloomUpPS, kBloomFormat, true, m_bloomUpPso, "Bloom pipeline");
    fullscreen(tonemapPS, kLdrFormat, false, m_tonemapPso, "Tone mapping pipeline");
    fullscreen(fxaaPS, kBackBufferFormat, false, m_fxaaPso, "FXAA pipeline");
    fullscreen(upscalePS, kBackBufferFormat, false, m_upscalePso, "Upscale pipeline");
    fullscreen(taaPS, kHdrFormat, false, m_taaPso, "Temporal AA pipeline");
    fullscreen(ssaoPS, kAoFormat, false, m_ssaoPso, "Ambient occlusion pipeline");
    fullscreen(ssaoBlurPS, kAoFormat, false, m_ssaoBlurPso, "Ambient occlusion blur pipeline");
    fullscreen(luminancePS, kLuminanceFormat, false, m_luminancePso, "Auto exposure pipeline");
    fullscreen(localLumPS, kLocalLumFormat, false, m_localLumPso, "Local exposure pipeline");
    fullscreen(localBlurPS, kLocalLumFormat, false, m_localBlurPso, "Local exposure pipeline");
    fullscreen(probeSkyPS, kHdrFormat, false, m_probeSkyPso, "Scene probe sky pipeline");
    fullscreen(probeDownPS, kHdrFormat, false, m_probeDownPso, "Scene probe mip pipeline");
    fullscreen(dofPS, kHdrFormat, false, m_dofPso, "Depth of field pipeline");
    fullscreen(motionBlurPS, kHdrFormat, false, m_motionBlurPso, "Motion blur pipeline");
    fullscreen(dlssMotionPS, kDlssMotionFormat, false, m_dlssMotionPso, "DLSS motion vectors pipeline");
    fullscreen(stretchPS, kHdrFormat, false, m_stretchPso, "Stretch pipeline");
    {
        // DLSS: the particle layer (premultiplied) laid over DLSS's picture.
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(fullVS);
        d.PS = bytecode(particleOverPS);
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = kHdrFormat;
        D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
        b.BlendEnable = TRUE;
        b.SrcBlend = D3D12_BLEND_ONE;
        b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        b.BlendOp = D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha = D3D12_BLEND_ZERO;
        b.DestBlendAlpha = D3D12_BLEND_ONE;
        b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
        make(d, m_particleOverPso, "DLSS particle layer pipeline");
    }
    {
        // Volumetric clouds: two targets (light + see-through, start / opaque distance).
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(fullVS);
        d.PS = bytecode(cloudPS);
        d.NumRenderTargets = 2;
        d.RTVFormats[0] = kHdrFormat;
        d.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT;
        m_cloudPso.Reset();
        if (!cloudPS || FAILED(createPipeline(d, m_cloudPso, "Cloud pipeline"))) {
            m_cloudPso.Reset(); // the sky keeps its old flat cloud layer
            log::warn("Clouds: no volumetric cloud pipeline on this card (the flat cloud layer instead)");
        }
        d.PS = bytecode(cloudShadowPS);
        d.NumRenderTargets = 1;
        d.RTVFormats[1] = DXGI_FORMAT_UNKNOWN;
        m_cloudShadowPso.Reset();
        if (!cloudShadowPS || FAILED(createPipeline(d, m_cloudShadowPso, "Cloud shadow pipeline"))) {
            m_cloudShadowPso.Reset(); // no cloud shadows: the sun lights everything
            log::warn("Clouds: no cloud shadow pipeline");
        }
        // Smoke volumes: the same two targets' formats (light + see-through, start / opaque distance).
        d.PS = bytecode(smokePS);
        d.NumRenderTargets = 2;
        d.RTVFormats[0] = kHdrFormat;
        d.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT;
        m_smokePso.Reset();
        if (!smokePS || FAILED(createPipeline(d, m_smokePso, "Smoke volume pipeline"))) {
            m_smokePso.Reset(); // smoke stays as puff cards
            log::warn("Smoke: no smoke volume pipeline on this card (puff cards instead)");
        }
    }
    {
        // Blended over last frame's exposure by the blend factor (set per frame: adaptation).
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(fullVS);
        d.PS = bytecode(exposurePS);
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = kExposureFormat;
        D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
        b.BlendEnable = TRUE;
        b.SrcBlend = D3D12_BLEND_BLEND_FACTOR;
        b.DestBlend = D3D12_BLEND_INV_BLEND_FACTOR;
        b.BlendOp = D3D12_BLEND_OP_ADD;
        b.SrcBlendAlpha = D3D12_BLEND_ONE;
        b.DestBlendAlpha = D3D12_BLEND_ZERO;
        b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        make(d, m_exposurePso, "Auto exposure pipeline");
    }
    createOverlayPipeline();
    createRayTracing(post);
    createGpuCulling();
    createVrs();
    m_pipelineMs = msSince(pipelineStart);
}

std::string D3D12Renderer::shaderCompilerName() const
{
#ifdef REDLINE_HAS_DXC
    if (g_useDxc)
        return dxc::version();
#endif
    return "FXC";
}

void D3D12Renderer::chooseShaderCompiler()
{
    g_useDxc = false;
    const char* require = std::getenv("REDLINE_REQUIRE_DXC");
    g_requireDxc = require && require[0] == '1';
    std::string why = "this build has no DXC (cmake option REDLINE_DXC, or its download failed)";
#ifdef REDLINE_HAS_DXC
    const char* pick = std::getenv("REDLINE_SHADER_COMPILER"); // "fxc" = stay on Shader Model 5.0
    D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_0};
    if (pick && (!std::strcmp(pick, "fxc") || !std::strcmp(pick, "FXC")))
        why = "REDLINE_SHADER_COMPILER=fxc";
    else if (FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) ||
             sm.HighestShaderModel < D3D_SHADER_MODEL_6_0)
        why = "the graphics driver reports no Shader Model 6";
    else if (dxc::load(why))
        g_useDxc = true;
#endif
    if (!g_useDxc) {
        if (g_requireDxc)
            throw std::runtime_error("REDLINE_REQUIRE_DXC: Shader Model 6 unavailable: " + why);
        log::info("Shader Model 6 off: " + why);
    }
}

void D3D12Renderer::createOverlayPipeline()
{
    try {
        const std::string src = d3d12shaders::kOverlay;
        const auto vs = compileShader(src, "OverlayVS", "vs_5_0");
        const auto ps = compileShader(src, "OverlayPS", "ps_5_0");
        static const D3D12_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, UINT(offsetof(OverlayVertex, position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, UINT(offsetof(OverlayVertex, uv)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, UINT(offsetof(OverlayVertex, color)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
        d.VS = bytecode(vs);
        d.PS = bytecode(ps);
        d.InputLayout = {layout, UINT(std::size(layout))};
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = kBackBufferFormat;
        D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[0];
        b.BlendEnable = TRUE;
        b.SrcBlend = D3D12_BLEND_ONE; // colours come premultiplied by their alpha
        b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        b.SrcBlendAlpha = D3D12_BLEND_ONE;
        b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        check(createPipeline(d, m_overlayPso, "Overlay pipeline"), "Overlay pipeline");
        // Frame Generation's variant: the same, plus the HUD's opacity into an R8 target.
        const auto uiPs = compileShader(src, "OverlayUiPS", "ps_5_0");
        d.PS = bytecode(uiPs);
        d.NumRenderTargets = 2;
        d.RTVFormats[1] = DXGI_FORMAT_R8_UNORM;
        d.BlendState.IndependentBlendEnable = TRUE;
        d.BlendState.RenderTarget[1] = b;
        if (FAILED(createPipeline(d, m_overlayUiPso, "Overlay + UI alpha pipeline")))
            m_overlayUiPso.Reset(); // Frame Generation then gets no UI alpha (the HUD may smear a little)
    } catch (const std::exception& e) {
        m_overlayPso.Reset();
        if (g_useDxc && !g_requireDxc) { // try this one pipeline the old way (FXC) before giving up the HUD
            log::warn(std::string("HUD shaders failed with DXC, trying FXC: ") + e.what());
            g_useDxc = false;
            createOverlayPipeline();
            g_useDxc = true;
            return;
        }
        if (g_requireDxc)
            throw;
        log::warn(std::string("The HUD overlay is switched off: ") + e.what());
    }
}

void D3D12Renderer::writeOverlayView()
{
    if (m_overlayTexture)
        writeSrv(T_OVERLAY, 0, m_overlayTexture.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    if (m_pictureTexture)
        writeSrv(T_OVERLAY, 1, m_pictureTexture.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
}

void D3D12Renderer::setOverlayImage(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba)
{
    if (width == 0 || height == 0 || rgba.size() < size_t(width) * size_t(height) * 4)
        return;
    uploadOverlayTexture(m_overlayTexture, width, height, rgba, "overlay image");
    writeOverlayView();
}

void D3D12Renderer::setOverlayPictures(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba)
{
    if (width == 0 || height == 0 || rgba.size() < size_t(width) * size_t(height) * 4)
        return;
    uploadOverlayTexture(m_pictureTexture, width, height, rgba, "overlay pictures");
    writeOverlayView();
}

void D3D12Renderer::uploadOverlayTexture(ComPtr<ID3D12Resource>& texture, uint32_t width, uint32_t height,
                                         const std::vector<uint8_t>& rgba, const char* what)
{
    flushUploads();
    signalAndWait(); // nothing may still be drawing with the old image
    texture.Reset();

    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = width;
    d.Height = height;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                            IID_PPV_ARGS(&texture)),
          (std::string("Creating the ") + what).c_str());

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT rows = 0;
    UINT64 rowBytes = 0, total = 0;
    m_device->GetCopyableFootprints(&d, 0, 1, 0, &fp, &rows, &rowBytes, &total);
    ComPtr<ID3D12Resource> staging;
    const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC sd = bufferDesc(total);
    check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                            IID_PPV_ARGS(&staging)),
          (std::string("Creating the upload buffer for the ") + what).c_str());
    uint8_t* mapped = nullptr;
    const D3D12_RANGE noRead{0, 0};
    check(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)), (std::string("Mapping the upload buffer for the ") + what).c_str());
    for (UINT r = 0; r < rows; ++r)
        std::memcpy(mapped + fp.Offset + size_t(r) * fp.Footprint.RowPitch, rgba.data() + size_t(r) * width * 4,
                    size_t(width) * 4);
    staging->Unmap(0, nullptr);

    openUploadList();
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = texture.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = staging.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint = fp;
    m_uploadList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = texture.Get();
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    m_uploadList->ResourceBarrier(1, &barrier);
    m_frames[m_frameIndex].staging.push_back(std::move(staging));
    flushUploads();
}

ComPtr<ID3D12Resource> D3D12Renderer::copyToReadback(ID3D12GraphicsCommandList* cl, Texture& source,
                                                     D3D12_PLACED_SUBRESOURCE_FOOTPRINT& footprint)
{
    // Leaves `source` in COPY_SOURCE: the caller moves it on.
    const D3D12_RESOURCE_DESC bd = source.resource->GetDesc();
    UINT rows = 0;
    UINT64 rowBytes = 0, total = 0;
    m_device->GetCopyableFootprints(&bd, 0, 1, 0, &footprint, &rows, &rowBytes, &total);
    const D3D12_HEAP_PROPERTIES rb = heapProps(D3D12_HEAP_TYPE_READBACK);
    const D3D12_RESOURCE_DESC sd = bufferDesc(total);
    ComPtr<ID3D12Resource> buffer;
    if (FAILED(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                 IID_PPV_ARGS(&buffer)))) {
        log::error("Could not make a read-back buffer for the frame");
        return nullptr;
    }
    transition(cl, source, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = buffer.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = footprint;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = source.resource.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    return buffer;
}

void D3D12Renderer::drawOverlay(ID3D12GraphicsCommandList* cl, Texture& target, Texture* uiAlpha)
{
    if (uiAlpha && !m_overlayUiPso)
        uiAlpha = nullptr;
    if (overlay.empty() || !m_overlayPso || !m_overlayTexture || !m_pictureTexture)
        return;
    Frame& frame = m_frames[m_frameIndex];
    const size_t bytes = overlay.size() * sizeof(OverlayVertex);
    if (bytes > frame.overlayBytes) {
        // Grow this frame's buffer (the GPU finished with this frame slot's old one before render() began).
        if (frame.overlayVertices)
            retire(std::move(frame.overlayVertices));
        const size_t capacity = std::max<size_t>(bytes * 2, 256 * 1024);
        const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC bd = bufferDesc(capacity);
        check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                nullptr, IID_PPV_ARGS(&frame.overlayVertices)),
              "Creating the overlay vertex buffer");
        const D3D12_RANGE noRead{0, 0};
        check(frame.overlayVertices->Map(0, &noRead, reinterpret_cast<void**>(&frame.overlayPtr)),
              "Mapping the overlay vertex buffer");
        frame.overlayBytes = capacity;
    }
    std::memcpy(frame.overlayPtr, overlay.data(), bytes);

    if (uiAlpha) {
        transition(cl, *uiAlpha, D3D12_RESOURCE_STATE_RENDER_TARGET);
        const D3D12_CPU_DESCRIPTOR_HANDLE rtvs[] = {target.rtv, uiAlpha->rtv};
        cl->OMSetRenderTargets(2, rtvs, FALSE, nullptr);
    } else {
        cl->OMSetRenderTargets(1, &target.rtv, FALSE, nullptr);
    }
    const D3D12_VIEWPORT vp{0.0f, 0.0f, float(target.width), float(target.height), 0.0f, 1.0f};
    const D3D12_RECT sc{0, 0, LONG(target.width), LONG(target.height)};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sc);
    cl->SetPipelineState(uiAlpha ? m_overlayUiPso.Get() : m_overlayPso.Get());
    cl->SetGraphicsRootDescriptorTable(2, tableGpu(T_OVERLAY));
    DrawConstants dc{};
    dc.params = {2.0f / float(target.width), 2.0f / float(target.height), 0.0f, 0.0f};
    cl->SetGraphicsRoot32BitConstants(1, 8, &dc, 0);
    D3D12_VERTEX_BUFFER_VIEW vbv{};
    vbv.BufferLocation = frame.overlayVertices->GetGPUVirtualAddress();
    vbv.SizeInBytes = UINT(bytes);
    vbv.StrideInBytes = sizeof(OverlayVertex);
    cl->IASetVertexBuffers(0, 1, &vbv);
    cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cl->DrawInstanced(UINT(overlay.size()), 1, 0, 0);
    ++m_stats.drawCalls;
}

D3D12_CPU_DESCRIPTOR_HANDLE D3D12Renderer::rtvHandle(uint32_t index) const
{
    D3D12_CPU_DESCRIPTOR_HANDLE h = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += size_t(index) * m_rtvSize;
    return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE D3D12Renderer::dsvHandle(uint32_t index) const
{
    D3D12_CPU_DESCRIPTOR_HANDLE h = m_dsvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += size_t(index) * m_dsvSize;
    return h;
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Renderer::tableGpu(uint32_t table) const
{
    D3D12_GPU_DESCRIPTOR_HANDLE h = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
    h.ptr += uint64_t(table) * kTableSize * m_srvSize;
    return h;
}

void D3D12Renderer::writeSrv(uint32_t table, uint32_t slot, ID3D12Resource* resource, DXGI_FORMAT format,
                             uint32_t arraySize)
{
    D3D12_SHADER_RESOURCE_VIEW_DESC d{};
    d.Format = format;
    d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    if (arraySize > 0) {
        d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        d.Texture2DArray.MipLevels = UINT(-1); // all of them
        d.Texture2DArray.ArraySize = arraySize;
    } else {
        d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        d.Texture2D.MipLevels = UINT(-1);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE h = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (size_t(table) * kTableSize + slot) * m_srvSize;
    m_device->CreateShaderResourceView(resource, &d, h);
}

void D3D12Renderer::writeSrv3d(uint32_t table, uint32_t slot, ID3D12Resource* resource, DXGI_FORMAT format)
{
    D3D12_SHADER_RESOURCE_VIEW_DESC d{};
    d.Format = format;
    d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
    d.Texture3D.MipLevels = UINT(-1);
    D3D12_CPU_DESCRIPTOR_HANDLE h = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += (size_t(table) * kTableSize + slot) * m_srvSize;
    m_device->CreateShaderResourceView(resource, &d, h);
}

void D3D12Renderer::fillTablesWithNulls()
{
    // Every slot holds a valid (empty) view, so a pass that reads fewer
    // textures than the table has is still fine.
    for (uint32_t t = 0; t < T_COUNT; ++t)
        for (uint32_t s = 0; s < kTableSize; ++s)
            if (s == 12 || s == 13) // the cloud noise volumes are 3D
                writeSrv3d(t, s, nullptr, DXGI_FORMAT_R8G8B8A8_UNORM);
            else
                writeSrv(t, s, nullptr, DXGI_FORMAT_R8G8B8A8_UNORM, ((s >= 3 && s <= 6) || s == 9) ? kCascades : 0);
}

void D3D12Renderer::createTexture(Texture& t, DXGI_FORMAT resourceFormat, uint32_t w, uint32_t h, uint32_t arraySize,
                                  bool depth, const float* clearColor, bool unorderedAccess)
{
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = w;
    d.Height = h;
    d.DepthOrArraySize = UINT16(arraySize);
    d.MipLevels = 1;
    d.Format = resourceFormat;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    d.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (unorderedAccess)
        d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS; // DLSS writes its output from a compute shader

    D3D12_CLEAR_VALUE clear{};
    if (depth) {
        clear.Format = DXGI_FORMAT_D32_FLOAT;
        clear.DepthStencil.Depth = clearColor[0];
    } else {
        clear.Format = resourceFormat;
        std::memcpy(clear.Color, clearColor, sizeof(float) * 4);
    }
    t.state = depth ? D3D12_RESOURCE_STATE_DEPTH_WRITE : D3D12_RESOURCE_STATE_RENDER_TARGET;
    const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, t.state, &clear, IID_PPV_ARGS(&t.resource)),
          "Creating a render target");
    {
        UINT64 bytes = 0; // (about what the allocation takes: rows padded as for a copy)
        m_device->GetCopyableFootprints(&d, 0, UINT(arraySize), 0, nullptr, nullptr, nullptr, &bytes);
        m_targetSizes[&t] = std::make_pair(static_cast<const ID3D12Resource*>(t.resource.Get()), uint64_t(bytes));
    }
    // On an 8 GB card under pressure, Windows should page streamed
    // geometry out before a render target (which every frame touches).
    ComPtr<ID3D12Device1> device1;
    if (SUCCEEDED(m_device.As(&device1))) {
        ID3D12Pageable* pageable = t.resource.Get();
        const D3D12_RESIDENCY_PRIORITY high = D3D12_RESIDENCY_PRIORITY_HIGH;
        device1->SetResidencyPriority(1, &pageable, &high);
    }
    t.width = w;
    t.height = h;
}

void D3D12Renderer::createShadowMaps()
{
    const float one[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    const uint32_t size = uint32_t(std::clamp(shadowMapSize, 256, 8192));
    m_shadowMap = {};
    createTexture(m_shadowMap, DXGI_FORMAT_R32_TYPELESS, size, size, kCascades, true, one);
    for (uint32_t c = 0; c < kCascades; ++c) {
        D3D12_DEPTH_STENCIL_VIEW_DESC dv{};
        dv.Format = DXGI_FORMAT_D32_FLOAT;
        dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
        dv.Texture2DArray.FirstArraySlice = c;
        dv.Texture2DArray.ArraySize = 1;
        m_device->CreateDepthStencilView(m_shadowMap.resource.Get(), &dv, dsvHandle(DSV_SHADOW0 + c));
    }
    writeSrv(T_LIT, 3, m_shadowMap.resource.Get(), DXGI_FORMAT_R32_FLOAT, kCascades);
    writeSrv(T_COMPOSITE, 3, m_shadowMap.resource.Get(), DXGI_FORMAT_R32_FLOAT, kCascades); // volumetric light
    m_allocatedShadowSize = shadowMapSize;
}

void D3D12Renderer::createProbe()
{
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = kProbeSize;
    d.Height = kProbeSize;
    d.DepthOrArraySize = 6;
    d.MipLevels = kProbeMips;
    d.Format = kHdrFormat;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = kHdrFormat;
    m_probeImage = {};
    m_probeImage.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, m_probeImage.state, &clear, IID_PPV_ARGS(&m_probeImage.resource)),
          "Creating the scene probe");
    m_probeImage.width = m_probeImage.height = kProbeSize;
    for (uint32_t f = 0; f < 6; ++f)
        for (uint32_t m = 0; m < uint32_t(kProbeMips); ++m) {
            D3D12_RENDER_TARGET_VIEW_DESC rv{};
            rv.Format = kHdrFormat;
            rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
            rv.Texture2DArray.MipSlice = m;
            rv.Texture2DArray.FirstArraySlice = f;
            rv.Texture2DArray.ArraySize = 1;
            m_device->CreateRenderTargetView(m_probeImage.resource.Get(), &rv, rtvHandle(RTV_PROBE0 + f * kProbeMips + m));
        }
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    m_probeDepth = {};
    createTexture(m_probeDepth, DXGI_FORMAT_R32_TYPELESS, kProbeSize, kProbeSize, 1, true, zero);
    m_probeDepth.rtv = dsvHandle(DSV_PROBE);
    D3D12_DEPTH_STENCIL_VIEW_DESC dv{};
    dv.Format = DXGI_FORMAT_D32_FLOAT;
    dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    m_device->CreateDepthStencilView(m_probeDepth.resource.Get(), &dv, m_probeDepth.rtv);
    writeProbeViews();
}

// The probe for the lit and composite passes (slot 9), and one face's mip per probe-down table.
// ---------------------------------------------------------------------------
// Volumetric clouds (clouds C1). The pass itself is CloudPS (D3D12CloudShaders.inl).

void D3D12Renderer::createCloudTextures()
{
    auto upload = [&](ComPtr<ID3D12Resource>& res, const clouds::NoiseVolume& v) {
        const bool volume = v.depth > 1;
        D3D12_RESOURCE_DESC d{};
        d.Dimension = volume ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = UINT64(v.size);
        d.Height = UINT(v.size);
        d.DepthOrArraySize = UINT16(v.depth);
        d.MipLevels = UINT16(v.mips);
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
        check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&res)),
              "Creating a cloud noise texture");
        const UINT subresources = UINT(v.mips); // a 3D texture has one subresource per mip
        std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(subresources);
        std::vector<UINT> rows(subresources);
        std::vector<UINT64> rowBytes(subresources);
        UINT64 total = 0;
        m_device->GetCopyableFootprints(&d, 0, subresources, 0, footprints.data(), rows.data(), rowBytes.data(), &total);

        ComPtr<ID3D12Resource> staging;
        const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC sd = bufferDesc(total);
        check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                nullptr, IID_PPV_ARGS(&staging)),
              "Creating a cloud noise upload buffer");
        uint8_t* mapped = nullptr;
        const D3D12_RANGE noRead{0, 0};
        check(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)), "Mapping a cloud noise upload buffer");
        for (int m = 0; m < v.mips; ++m) {
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& fp = footprints[size_t(m)];
            const size_t srcRow = size_t(v.mipSize(m)) * 4;
            const size_t srcSlice = srcRow * size_t(v.mipSize(m));
            const uint8_t* src = v.data.data() + v.mipOffset(m);
            for (int z = 0; z < v.mipDepth(m); ++z)
                for (UINT r = 0; r < rows[size_t(m)]; ++r)
                    std::memcpy(mapped + fp.Offset + (size_t(z) * rows[size_t(m)] + r) * fp.Footprint.RowPitch,
                                src + size_t(z) * srcSlice + size_t(r) * srcRow, srcRow);
        }
        staging->Unmap(0, nullptr);
        openUploadList();
        for (UINT sub = 0; sub < subresources; ++sub) {
            D3D12_TEXTURE_COPY_LOCATION dst{};
            dst.pResource = res.Get();
            dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.SubresourceIndex = sub;
            D3D12_TEXTURE_COPY_LOCATION src{};
            src.pResource = staging.Get();
            src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            src.PlacedFootprint = footprints[sub];
            m_uploadList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        }
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = res.Get();
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_uploadList->ResourceBarrier(1, &b);
        m_frames[m_frameIndex].staging.push_back(std::move(staging));
        flushUploads();
    };
    try {
        upload(m_cloudPlace, clouds::placementNoise());
        upload(m_cloudShape, clouds::shapeNoise());
        upload(m_cloudDetail, clouds::detailNoise());
        const float clear[4] = {1.0f, 0.0f, 0.0f, 0.0f};
        createTexture(m_cloudShadow, kHdrFormat, kCloudShadowSize, kCloudShadowSize, 1, false, clear);
        m_cloudShadow.width = m_cloudShadow.height = kCloudShadowSize;
        m_cloudShadow.rtv = rtvHandle(RTV_CLOUD_SHADOW);
        m_device->CreateRenderTargetView(m_cloudShadow.resource.Get(), nullptr, m_cloudShadow.rtv);
    } catch (const std::exception& e) {
        log::warn(std::string("Clouds: the noise textures failed, flat cloud layer instead: ") + e.what());
        m_cloudPlace.Reset();
        m_cloudShape.Reset();
        m_cloudDetail.Reset();
    }
}

void D3D12Renderer::createCloudTargets()
{
    const uint32_t w = std::max((m_width + 1) / 2, 1u), h = std::max((m_height + 1) / 2, 1u);
    const float clearLight[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float clearDepth[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    createTexture(m_cloudLight, kHdrFormat, w, h, 1, false, clearLight);
    m_cloudLight.width = w;
    m_cloudLight.height = h;
    m_cloudLight.rtv = rtvHandle(RTV_CLOUD_LIGHT);
    m_device->CreateRenderTargetView(m_cloudLight.resource.Get(), nullptr, m_cloudLight.rtv);
    createTexture(m_cloudDepth, DXGI_FORMAT_R16G16_FLOAT, w, h, 1, false, clearDepth);
    m_cloudDepth.width = w;
    m_cloudDepth.height = h;
    m_cloudDepth.rtv = rtvHandle(RTV_CLOUD_DEPTH);
    m_device->CreateRenderTargetView(m_cloudDepth.resource.Get(), nullptr, m_cloudDepth.rtv);
    createTexture(m_cloudHistory, kHdrFormat, w, h, 1, false, clearLight);
    m_cloudHistory.width = w;
    m_cloudHistory.height = h;
    m_cloudHistoryValid = false;
}

void D3D12Renderer::writeCloudViews()
{
    writeSrv(T_CLOUDS, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    if (m_cloudWeather)
        writeSrv(T_CLOUDS, 10, m_cloudWeather.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    if (m_cloudPlace)
        writeSrv(T_CLOUDS, 11, m_cloudPlace.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    if (m_cloudShape)
        writeSrv3d(T_CLOUDS, 12, m_cloudShape.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    if (m_cloudDetail)
        writeSrv3d(T_CLOUDS, 13, m_cloudDetail.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    if (m_cloudHistory.resource)
        writeSrv(T_CLOUDS, 14, m_cloudHistory.resource.Get(), kHdrFormat);
    if (m_cloudShadow.resource) // every pass may read the cloud shadows (slot 15)
        for (uint32_t t = 0; t < T_COUNT; ++t)
            writeSrv(t, 15, m_cloudShadow.resource.Get(), kHdrFormat);
    if (m_cloudLight.resource) {
        writeSrv(T_COMPOSITE, 10, m_cloudLight.resource.Get(), kHdrFormat);
        writeSrv(T_COMPOSITE, 11, m_cloudDepth.resource.Get(), DXGI_FORMAT_R16G16_FLOAT);
    }
    if (m_smokeLight.resource) { // (slot 6 is an array slot in the post source: a one-layer array view)
        writeSrv(T_COMPOSITE, 14, m_smokeLight.resource.Get(), kHdrFormat);
        writeSrv(T_COMPOSITE, 6, m_smokeDepth.resource.Get(), DXGI_FORMAT_R16G16_FLOAT, 1);
        writeSrv(T_PARTICLES, 14, m_smokeLight.resource.Get(), kHdrFormat);
        writeSrv(T_PARTICLES, 6, m_smokeDepth.resource.Get(), DXGI_FORMAT_R16G16_FLOAT, 1);
    }
}

// ---------------------------------------------------------------------------
// Smoke volumes (smoke round 8): blast clouds and fire columns marched through the
// clouds' noise at half size (SmokePS), read by the composite. See GLRenderer::drawSmoke.

void D3D12Renderer::createSmokeTargets()
{
    const uint32_t w = std::max((m_width + 1) / 2, 1u), h = std::max((m_height + 1) / 2, 1u);
    const float clearLight[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float clearDepth[4] = {60000.0f, 60000.0f, 0.0f, 0.0f};
    createTexture(m_smokeLight, kHdrFormat, w, h, 1, false, clearLight);
    m_smokeLight.width = w;
    m_smokeLight.height = h;
    m_smokeLight.rtv = rtvHandle(RTV_SMOKE_LIGHT);
    m_device->CreateRenderTargetView(m_smokeLight.resource.Get(), nullptr, m_smokeLight.rtv);
    createTexture(m_smokeDepth, DXGI_FORMAT_R16G16_FLOAT, w, h, 1, false, clearDepth);
    m_smokeDepth.width = w;
    m_smokeDepth.height = h;
    m_smokeDepth.rtv = rtvHandle(RTV_SMOKE_DEPTH);
    m_device->CreateRenderTargetView(m_smokeDepth.resource.Get(), nullptr, m_smokeDepth.rtv);
}

void D3D12Renderer::prepareSmoke(const glm::vec3& cameraPos, glm::vec4* constants)
{
    // constants: smokeInfo, then smokeA, smokeB, smokeC, smokeD (kMaxSmokeVolumes rows each).
    glm::vec4* A = constants + 1;
    glm::vec4* B = A + kMaxSmokeVolumes;
    glm::vec4* C = B + kMaxSmokeVolumes;
    glm::vec4* D = C + kMaxSmokeVolumes;
    constants[0] = glm::vec4(0.0f);
    std::vector<SmokeVolume>& vols = smokeVolumes;
    if (!m_smokePso || !m_cloudShape || !m_cloudDetail)
        volumetricSmoke = false; // the game draws its smoke as puff cards again from the next frame
    m_smokeDrawn = volumetricSmoke && m_smokePso && m_cloudShape && m_cloudDetail && m_smokeLight.resource && !vols.empty();
    if (!m_smokeDrawn) {
        vols.clear();
        return;
    }
    pickSmokeVolumes(cameraPos); // the ones that look biggest, held steady from frame to frame (Renderer.h)
    for (size_t i = 0; i < vols.size(); ++i) {
        A[i] = glm::vec4(vols[i].centre, std::max(vols[i].radius, 0.05f));
        B[i] = glm::vec4(vols[i].albedo, std::max(vols[i].density, 0.0f));
        C[i] = glm::vec4(vols[i].heat, std::max(vols[i].stretch, 0.3f), vols[i].seed, vols[i].glow);
        D[i] = glm::vec4(std::clamp(vols[i].edge, -1.0f, 1.0f), 0.0f, 0.0f, 0.0f);
    }
    static const float kSteps[4] = {16.0f, 24.0f, 32.0f, 48.0f};
    constants[0] = glm::vec4(float(vols.size()), kSteps[std::clamp(smokeQuality, 0, 3)], float(m_smokeFrame++ % 1024u), 1.0f);
    vols.clear();
}

void D3D12Renderer::drawSmoke(ID3D12GraphicsCommandList* cl)
{
    if (!m_smokeDrawn)
        return;
    transition(cl, m_smokeLight, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_smokeDepth, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtvs[2] = {m_smokeLight.rtv, m_smokeDepth.rtv};
    cl->OMSetRenderTargets(2, rtvs, FALSE, nullptr);
    const D3D12_VIEWPORT vp{0.0f, 0.0f, float(m_smokeLight.width), float(m_smokeLight.height), 0.0f, 1.0f};
    const D3D12_RECT sc{0, 0, LONG(m_smokeLight.width), LONG(m_smokeLight.height)};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sc);
    cl->SetPipelineState(m_smokePso.Get());
    cl->SetGraphicsRootDescriptorTable(2, tableGpu(T_CLOUDS)); // t1 depth, t12 / t13 the clouds' noise
    cl->DrawInstanced(3, 1, 0, 0);
    transition(cl, m_smokeLight, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_smokeDepth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void D3D12Renderer::prepareClouds(const Environment& env, const glm::vec3& cameraPos, glm::vec4* constants)
{
    m_cloudsDrawn = volumetricClouds && m_cloudPso && m_cloudShape && m_cloudLight.resource;
    for (int i = 0; i < 7; ++i)
        constants[i] = glm::vec4(0.0f);
    m_cloudShadowDrawn = false; // (turning clouds off at runtime must stop the shadow pass too)
    if (!m_cloudsDrawn)
        return;
    glm::vec3 range{0.0f};
    const clouds::CloudMap& map = frameCloudMap(env, range);
    const bool gameMap = cloudMap().valid();
    if (gameMap && m_cloudWeatherVersion != m_cloudMapVersion) {
        const uint32_t size = uint32_t(map.size);
        if (size != m_cloudWeatherSize || !m_cloudWeather) {
            // A new size: nothing in flight may still read the old texture or upload slices.
            signalAndWait();
            m_cloudWeather.Reset();
            m_cloudMapUpload.Reset();
            m_cloudMapUploadPtr = nullptr;
            D3D12_RESOURCE_DESC d{};
            d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            d.Width = size;
            d.Height = size;
            d.DepthOrArraySize = 1;
            d.MipLevels = 1;
            d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            d.SampleDesc.Count = 1;
            d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
            check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d,
                                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                                    IID_PPV_ARGS(&m_cloudWeather)),
                  "Creating the cloud weather map");
            m_cloudUploadPitch = (size * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
            const size_t slice = (size_t(m_cloudUploadPitch) * size + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) &
                                 ~size_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1);
            const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
            const D3D12_RESOURCE_DESC bd = bufferDesc(slice * kFrames);
            check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                    nullptr, IID_PPV_ARGS(&m_cloudMapUpload)),
                  "Creating the cloud weather upload buffer");
            const D3D12_RANGE noRead{0, 0};
            check(m_cloudMapUpload->Map(0, &noRead, reinterpret_cast<void**>(&m_cloudMapUploadPtr)),
                  "Mapping the cloud weather upload buffer");
            m_cloudWeatherSize = size;
            writeSrv(T_CLOUDS, 10, m_cloudWeather.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
        }
        const size_t slice = (size_t(m_cloudUploadPitch) * size + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) &
                             ~size_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1);
        uint8_t* dst = m_cloudMapUploadPtr + slice * m_frameIndex;
        for (uint32_t r = 0; r < size; ++r)
            std::memcpy(dst + size_t(r) * m_cloudUploadPitch, map.rgba.data() + size_t(r) * size * 4, size_t(size) * 4);
        m_cloudWeatherPending = true;
        m_cloudWeatherVersion = m_cloudMapVersion;
    }
    const bool cut = glm::length(cameraPos - m_cloudLastCamera) > 400.0f;
    m_cloudLastCamera = cameraPos;
    static const float kSteps[4] = {48.0f, 72.0f, 110.0f, 160.0f};
    const float cloudSun = env.cloudSun >= 0.0f ? env.cloudSun : env.sunIntensity;
    constants[0] = glm::vec4(map.origin, map.extent, 1.0f / float(m_cloudLight.width));
    constants[1] = glm::vec4(env.cloudDrift, cloudSun, float(m_cloudFrame++ % 1024u));
    constants[2] = glm::vec4(range.z, range.y, kSteps[std::clamp(cloudQuality, 0, 3)],
                             (m_cloudHistoryValid && !cut) ? 1.0f : 0.0f);
    constants[3] = glm::vec4(1.0f, (gameMap && m_cloudWeather) ? 1.0f : 0.0f, cloudQuality >= 2 ? 1.0f : 0.0f, 0.0f); // z: gap scraps (high quality)
    if (!map.rgba.empty())
        constants[4] = glm::vec4(map.rgba[0], map.rgba[1], map.rgba[2], map.rgba[3]) / 255.0f;
    // The cloud shadow map round the camera, snapped to whole texels (no crawling).
    constants[5] = glm::vec4(env.cloudCityGlow, env.cloudCirrus);
    m_cloudShadowDrawn = m_cloudShadowPso && m_cloudShadow.resource;
    if (m_cloudShadowDrawn) {
        const float texel = kCloudShadowArea / float(kCloudShadowSize);
        const glm::vec2 corner = glm::floor((glm::vec2(cameraPos.x, cameraPos.z) - kCloudShadowArea * 0.5f) / texel) * texel;
        constants[6] = glm::vec4(corner, kCloudShadowArea, range.x);
    }
}

void D3D12Renderer::drawCloudShadow(ID3D12GraphicsCommandList* cl)
{
    if (!m_cloudsDrawn || !m_cloudShadowDrawn)
        return;
    uploadCloudWeather(cl);
    transition(cl, m_cloudShadow, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cl->OMSetRenderTargets(1, &m_cloudShadow.rtv, FALSE, nullptr);
    const D3D12_VIEWPORT vp{0.0f, 0.0f, float(kCloudShadowSize), float(kCloudShadowSize), 0.0f, 1.0f};
    const D3D12_RECT sc{0, 0, LONG(kCloudShadowSize), LONG(kCloudShadowSize)};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sc);
    cl->SetPipelineState(m_cloudShadowPso.Get());
    cl->SetGraphicsRootDescriptorTable(2, tableGpu(T_CLOUDS));
    cl->DrawInstanced(3, 1, 0, 0);
    transition(cl, m_cloudShadow, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void D3D12Renderer::uploadCloudWeather(ID3D12GraphicsCommandList* cl)
{
    auto barrier = [cl](ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = r;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = from;
        b.Transition.StateAfter = to;
        cl->ResourceBarrier(1, &b);
    };
    if (m_cloudWeatherPending && m_cloudWeather) {
        // This frame's slice of the upload buffer -> the weather map (frames
        // before this one on the queue have finished reading it by then).
        const size_t slice = (size_t(m_cloudUploadPitch) * m_cloudWeatherSize + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) &
                             ~size_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1);
        barrier(m_cloudWeather.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = m_cloudWeather.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = m_cloudMapUpload.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Offset = slice * m_frameIndex;
        src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        src.PlacedFootprint.Footprint.Width = m_cloudWeatherSize;
        src.PlacedFootprint.Footprint.Height = m_cloudWeatherSize;
        src.PlacedFootprint.Footprint.Depth = 1;
        src.PlacedFootprint.Footprint.RowPitch = m_cloudUploadPitch;
        cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        barrier(m_cloudWeather.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_cloudWeatherPending = false;
    }
}

void D3D12Renderer::drawClouds(ID3D12GraphicsCommandList* cl)
{
    if (!m_cloudsDrawn)
        return;
    uploadCloudWeather(cl);
    transition(cl, m_cloudLight, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_cloudDepth, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_cloudHistory, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtvs[2] = {m_cloudLight.rtv, m_cloudDepth.rtv};
    cl->OMSetRenderTargets(2, rtvs, FALSE, nullptr);
    const D3D12_VIEWPORT vp{0.0f, 0.0f, float(m_cloudLight.width), float(m_cloudLight.height), 0.0f, 1.0f};
    const D3D12_RECT sc{0, 0, LONG(m_cloudLight.width), LONG(m_cloudLight.height)};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sc);
    cl->SetPipelineState(m_cloudPso.Get());
    cl->SetGraphicsRootDescriptorTable(2, tableGpu(T_CLOUDS));
    cl->DrawInstanced(3, 1, 0, 0);
    // Keep this frame's light for next frame's temporal blend.
    transition(cl, m_cloudLight, D3D12_RESOURCE_STATE_COPY_SOURCE);
    transition(cl, m_cloudHistory, D3D12_RESOURCE_STATE_COPY_DEST);
    cl->CopyResource(m_cloudHistory.resource.Get(), m_cloudLight.resource.Get());
    transition(cl, m_cloudLight, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_cloudDepth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_cloudHistory, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_cloudHistoryValid = true;
}

void D3D12Renderer::writeProbeViews()
{
    if (!m_probeImage.resource)
        return;
    writeSrv(T_LIT, 9, m_probeImage.resource.Get(), kHdrFormat, 6);
    writeSrv(T_COMPOSITE, 9, m_probeImage.resource.Get(), kHdrFormat, 6);
    for (uint32_t f = 0; f < 6; ++f)
        for (uint32_t m = 1; m < uint32_t(kProbeMips); ++m) {
            D3D12_SHADER_RESOURCE_VIEW_DESC v{};
            v.Format = kHdrFormat;
            v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
            v.Texture2DArray.MostDetailedMip = m - 1;
            v.Texture2DArray.MipLevels = 1;
            v.Texture2DArray.FirstArraySlice = f;
            v.Texture2DArray.ArraySize = 1;
            D3D12_CPU_DESCRIPTOR_HANDLE h = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
            h.ptr += (size_t(T_PROBE_DOWN + f * (kProbeMips - 1) + m - 1) * kTableSize + 9) * m_srvSize;
            m_device->CreateShaderResourceView(m_probeImage.resource.Get(), &v, h);
        }
}

void D3D12Renderer::createSizeDependentTargets(uint32_t width, uint32_t height, uint32_t renderWidth,
                                               uint32_t renderHeight)
{
    m_displayW = std::max(width, 1u);
    m_displayH = std::max(height, 1u);
    m_width = std::clamp(renderWidth, 1u, m_displayW);
    m_height = std::clamp(renderHeight, 1u, m_displayH);
    // With DLSS everything from the composite on is at the window's size.
    m_postW = m_postAtDisplay ? m_displayW : m_width;
    m_postH = m_postAtDisplay ? m_displayH : m_height;

    for (uint32_t i = 0; i < kFrames; ++i) {
        Texture& b = m_backBuffers[i];
        check(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&b.resource)), "Getting a swap chain buffer");
        b.state = D3D12_RESOURCE_STATE_PRESENT;
        b.width = m_displayW;
        b.height = m_displayH;
        b.rtv = rtvHandle(RTV_BACK0 + i);
        m_device->CreateRenderTargetView(b.resource.Get(), nullptr, b.rtv);
    }

    const float black[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    auto colorTarget = [&](Texture& t, DXGI_FORMAT f, uint32_t w, uint32_t h, uint32_t rtvSlot) {
        createTexture(t, f, w, h, 1, false, black);
        t.rtv = rtvHandle(rtvSlot);
        m_device->CreateRenderTargetView(t.resource.Get(), nullptr, t.rtv);
    };
    colorTarget(m_sceneColor, kHdrFormat, m_width, m_height, RTV_SCENE);
    colorTarget(m_surface, kSurfaceFormat, m_width, m_height, RTV_SURFACE);
    colorTarget(m_ambient, kAmbientFormat, m_width, m_height, RTV_AMBIENT);
    colorTarget(m_ao, kAoFormat, m_width, m_height, RTV_AO);
    colorTarget(m_aoBlur, kAoFormat, m_width, m_height, RTV_AO_BLUR);
    if (m_postAtDisplay) {
        createTexture(m_composite, kHdrFormat, m_postW, m_postH, 1, false, black, true); // DLSS's output
        m_composite.rtv = rtvHandle(RTV_COMPOSITE);
        m_device->CreateRenderTargetView(m_composite.resource.Get(), nullptr, m_composite.rtv);
        colorTarget(m_dlssColor, kHdrFormat, m_width, m_height, RTV_DLSS_COLOR);
    } else {
        colorTarget(m_composite, kHdrFormat, m_width, m_height, RTV_COMPOSITE);
    }
    colorTarget(m_ldr, kLdrFormat, m_postW, m_postH, RTV_LDR);
    // Motion vectors for DLSS and Frame Generation (render size).
    colorTarget(m_dlssMotion, kDlssMotionFormat, m_width, m_height, RTV_DLSS_MOTION);
    // DLSS: smoke, flames, rain and snow, drawn at the render size and laid over its picture.
    if (m_postAtDisplay) {
        colorTarget(m_particles, kHdrFormat, m_width, m_height, RTV_PARTICLES);
    }
    // Frame Generation: the picture before the HUD, and the HUD's opacity (window size).
    m_frameGenTargets = streamline::frameGenLoaded();
    if (m_frameGenTargets) {
        createTexture(m_hudless, kBackBufferFormat, m_displayW, m_displayH, 1, false, black);
        colorTarget(m_uiAlpha, DXGI_FORMAT_R8_UNORM, m_displayW, m_displayH, RTV_UI_ALPHA);
    }
    colorTarget(m_taaImages[0], kHdrFormat, m_width, m_height, RTV_TAA0);
    colorTarget(m_taaImages[1], kHdrFormat, m_width, m_height, RTV_TAA1);
    colorTarget(m_luminance, kLuminanceFormat, 32, 16, RTV_LUMINANCE);
    for (uint32_t i = 0; i < 2; ++i)
        colorTarget(m_localLum[i], kLocalLumFormat, std::max((m_width + 15) / 16, 1u), std::max((m_height + 15) / 16, 1u), RTV_LOCAL0 + i);
    colorTarget(m_motion, kMotionFormat, m_width, m_height, RTV_MOTION);
    colorTarget(m_cameraFx, kHdrFormat, m_postW, m_postH, RTV_CAMERA_FX);
    {
        const float one[4] = {1.0f, 0.0f, 0.0f, 0.0f};
        createTexture(m_exposure, kExposureFormat, 1, 1, 1, false, one);
        m_exposure.rtv = rtvHandle(RTV_EXPOSURE);
        m_device->CreateRenderTargetView(m_exposure.resource.Get(), nullptr, m_exposure.rtv);
        resetExposure = true;
    }

    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // reversed depth: 0 = infinitely far
    createTexture(m_depth, DXGI_FORMAT_R32_TYPELESS, m_width, m_height, 1, true, zero);
    m_depth.rtv = dsvHandle(DSV_DEPTH);
    D3D12_DEPTH_STENCIL_VIEW_DESC dv{};
    dv.Format = DXGI_FORMAT_D32_FLOAT;
    dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    m_device->CreateDepthStencilView(m_depth.resource.Get(), &dv, m_depth.rtv);
    // A copy of the depth for the see-through pass (fire from baked flipbooks
    // fades where it meets the car or the road): lit table slot 7.
    createTexture(m_depthCopy, DXGI_FORMAT_R32_TYPELESS, m_width, m_height, 1, true, zero);
    writeSrv(T_LIT, 7, m_depthCopy.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    // ...and of the colour, which the heat shimmer over a fire bends (slot 8).
    createTexture(m_sceneColorCopy, kHdrFormat, m_width, m_height, 1, false, zero);
    writeSrv(T_LIT, 8, m_sceneColorCopy.resource.Get(), kHdrFormat);

    m_bloomCount = 0;
    for (uint32_t i = 0; i < kBloomLevels; ++i) {
        const uint32_t w = m_postW >> (i + 1), h = m_postH >> (i + 1);
        if (w < 4 || h < 4)
            break;
        colorTarget(m_bloom[i], kBloomFormat, w, h, RTV_BLOOM0 + i);
        ++m_bloomCount;
    }
    createCloudTargets();
    createSmokeTargets();
    createVrsTargets();

    writeSizeDependentViews();
}

// Which textures each pass reads (the tables are wiped when the surface
// textures change, so this runs again then).
void D3D12Renderer::writeSizeDependentViews()
{
    writeSrv(T_COMPOSITE, 0, m_sceneColor.resource.Get(), kHdrFormat);
    writeSrv(T_COMPOSITE, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    writeSrv(T_COMPOSITE, 2, m_surface.resource.Get(), kSurfaceFormat);
    writeSrv(T_COMPOSITE, 7, m_ambient.resource.Get(), kAmbientFormat);
    writeSrv(T_COMPOSITE, 8, m_aoBlur.resource.Get(), kAoFormat);
    writeSrv(T_SSAO, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    writeSrv(T_SSAO, 2, m_surface.resource.Get(), kSurfaceFormat);
    writeSrv(T_SSAO_BLUR, 0, m_ao.resource.Get(), kAoFormat);
    writeSrv(T_SSAO_BLUR, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    writeSrv(T_TONEMAP, 0, m_composite.resource.Get(), kHdrFormat);
    if (m_bloomCount > 0)
        writeSrv(T_TONEMAP, 1, m_bloom[0].resource.Get(), kBloomFormat);
    writeSrv(T_TONEMAP, 2, m_exposure.resource.Get(), kExposureFormat);
    writeSrv(T_LUMINANCE, 0, m_composite.resource.Get(), kHdrFormat);
    writeSrv(T_EXPOSURE, 0, m_luminance.resource.Get(), kLuminanceFormat);
    writeSrv(T_TONEMAP, 7, m_localLum[0].resource.Get(), kLocalLumFormat); // tSrc3
    writeSrv(T_LOCAL_LUM, 0, m_composite.resource.Get(), kHdrFormat);
    writeSrv(T_LOCAL_BLUR0, 0, m_localLum[0].resource.Get(), kLocalLumFormat);
    writeSrv(T_LOCAL_BLUR1, 0, m_localLum[1].resource.Get(), kLocalLumFormat);
    writeSrv(T_DOF, 0, m_composite.resource.Get(), kHdrFormat);
    writeSrv(T_DOF, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    writeSrv(T_MOTION_BLUR, 0, m_composite.resource.Get(), kHdrFormat);
    writeSrv(T_MOTION_BLUR, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    writeSrv(T_MOTION_BLUR, 2, m_motion.resource.Get(), kMotionFormat);
    writeSrv(T_FXAA, 0, m_ldr.resource.Get(), kLdrFormat);
    writeSrv(T_DLSS_MOTION, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
    writeSrv(T_DLSS_MOTION, 2, m_motion.resource.Get(), kMotionFormat);
    if (m_postAtDisplay)
        writeSrv(T_DLSS_STRETCH, 0, m_dlssColor.resource.Get(), kHdrFormat);
    if (m_particles.resource)
        writeSrv(T_PARTICLES, 0, m_particles.resource.Get(), kHdrFormat);
    writeSrv(T_PARTICLES, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT); // (the smoke volumes laid over the layer)
    writeTaaTables();
    writeProbeViews();
    writeCloudViews();
    for (uint32_t i = 0; i < m_bloomCount; ++i) {
        if (i == 0)
            writeSrv(T_BLOOM_DOWN, 0, m_composite.resource.Get(), kHdrFormat);
        else
            writeSrv(T_BLOOM_DOWN + i, 0, m_bloom[i - 1].resource.Get(), kBloomFormat);
        if (i + 1 < m_bloomCount)
            writeSrv(T_BLOOM_UP + i, 0, m_bloom[i + 1].resource.Get(), kBloomFormat);
    }
}

void D3D12Renderer::writeTaaTables()
{
    for (uint32_t k = 0; k < 2; ++k) {
        writeSrv(T_TAA0 + k, 0, m_composite.resource.Get(), kHdrFormat);
        writeSrv(T_TAA0 + k, 1, m_depth.resource.Get(), DXGI_FORMAT_R32_FLOAT);
        writeSrv(T_TAA0 + k, 2, m_taaImages[k ^ 1].resource.Get(), kHdrFormat);
        writeSrv(T_TAA0 + k, 7, m_motion.resource.Get(), kMotionFormat);
    }
}

void D3D12Renderer::releaseSizeDependentTargets()
{
    for (Texture& b : m_backBuffers)
        b = {};
    m_sceneColor = {};
    m_surface = {};
    m_ambient = {};
    m_ao = {};
    m_aoBlur = {};
    m_composite = {};
    m_ldr = {};
    m_taaImages[0] = {};
    m_taaImages[1] = {};
    m_luminance = {};
    m_localLum[0] = {};
    m_localLum[1] = {};
    m_exposure = {};
    m_motion = {};
    m_cameraFx = {};
    m_dlssColor = {};
    m_dlssMotion = {};
    m_particles = {};
    m_hudless = {};
    m_uiAlpha = {};
    m_depth = {};
    m_depthCopy = {};
    m_sceneColorCopy = {};
    m_vrsRates.Reset();
    m_vrsImage.Reset();
    m_vrsHistory = false;
    for (Texture& b : m_bloom)
        b = {};
    m_bloomCount = 0;
    fillTablesWithNulls();
    writeOverlayView();
    writeSrv(T_LIT, 3, m_shadowMap.resource.Get(), DXGI_FORMAT_R32_FLOAT, kCascades);
    writeSrv(T_COMPOSITE, 3, m_shadowMap.resource.Get(), DXGI_FORMAT_R32_FLOAT, kCascades); // volumetric light
    writeSurfaceTextureViews();
    writeProbeViews();
}

// ---------------------------------------------------------------------------
// Surface textures

void D3D12Renderer::writeSurfaceTextureViews()
{
    const DXGI_FORMAT formats[3] = {DXGI_FORMAT_BC1_UNORM_SRGB, DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC1_UNORM};
    for (uint32_t i = 0; i < 3; ++i)
        if (m_surfaceTextures[i]) {
            writeSrv(T_LIT, 4 + i, m_surfaceTextures[i].Get(), formats[i],
                     uint32_t(m_surfaceTextures[i]->GetDesc().DepthOrArraySize));
            writeSrv(T_SHADOW, 4 + i, m_surfaceTextures[i].Get(), formats[i],
                     uint32_t(m_surfaceTextures[i]->GetDesc().DepthOrArraySize));
        }
    const uint32_t slots[3] = {10, 11, 14}; // (the cloud passes' slots, in their own table)
    for (uint32_t i = 0; i < 3; ++i) {
        ID3D12Resource* spare = m_spareTextures[i].Get();
        const uint32_t layers = spare ? uint32_t(spare->GetDesc().DepthOrArraySize) : 1u;
        writeSrv(T_LIT, slots[i], spare, formats[i], layers);
        writeSrv(T_SHADOW, slots[i], spare, formats[i], layers);
    }
}

// ---- The texture cache in the GPU's own layout (DirectStorage) -------------

namespace {

constexpr uint32_t kGpuTextureVersion = 2; // 2: each array's top mip stored apart from the rest (texture streaming)
constexpr uint32_t kCodecNone = 0, kCodecGDeflate = 1;

// cache/textures-d3d12/<id>.rdtx: this header, then the six blobs.
struct GpuTextureFile {
    char magic[4];
    uint32_t version;
    uint32_t size, mips;
    struct Part {
        uint64_t offset;  // in the file
        uint32_t stored;  // bytes in the file
        uint32_t raw;     // after decompression, in the copy layout of its subresources (one array slice)
        uint32_t codec;   // kCodecNone / kCodecGDeflate
        uint32_t reserved;
    } parts[6];           // per array (albedo BC1 sRGB, normal BC5, arm BC1): [2a] its top mip, [2a + 1] mips 1 down
};
static_assert(sizeof(GpuTextureFile) == 160, "the cache files' header");

constexpr DXGI_FORMAT kSurfaceFormats[3] = {DXGI_FORMAT_BC1_UNORM_SRGB, DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC1_UNORM};
constexpr uint32_t kSurfaceBlockBytes[3] = {8, 16, 8};

D3D12_RESOURCE_DESC surfaceDesc(uint32_t array, uint32_t size, uint32_t mips, uint32_t layers)
{
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = size;
    d.Height = size;
    d.DepthOrArraySize = UINT16(std::max(layers, 1u));
    d.MipLevels = UINT16(mips);
    d.Format = kSurfaceFormats[array];
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    return d;
}

// One array slice's mips in the copy layout (every slice is laid out the same).
struct SliceLayout {
    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints;
    std::vector<UINT> rows;
    std::vector<UINT64> rowBytes;
    uint64_t bytes = 0;
};

// `count` mips from `first` (0 = to the end), offsets from 0.
SliceLayout sliceLayout(ID3D12Device* device, uint32_t array, uint32_t size, uint32_t mips, uint32_t first = 0, uint32_t count = 0)
{
    SliceLayout l;
    if (count == 0)
        count = mips - first;
    if (count == 0)
        return l;
    const D3D12_RESOURCE_DESC d = surfaceDesc(array, size, mips, 1);
    l.footprints.resize(count);
    l.rows.resize(count);
    l.rowBytes.resize(count);
    device->GetCopyableFootprints(&d, first, count, 0, l.footprints.data(), l.rows.data(), l.rowBytes.data(), &l.bytes);
    return l;
}

// A cache file part's raw size: the top mip alone (part 0) or mips 1 down (part 1).
uint64_t partBytes(ID3D12Device* device, uint32_t array, uint32_t size, uint32_t mips, uint32_t part)
{
    return part == 0 ? sliceLayout(device, array, size, mips, 0, 1).bytes : (mips > 1 ? sliceLayout(device, array, size, mips, 1).bytes : 0);
}

// Layer `layer` of array `array` from the library's tight mip chains into the copy layout at `out`.
void packSlice(const TextureSetData& tex, uint32_t array, uint32_t layer, const SliceLayout& l, uint8_t* out, bool clear)
{
    const std::vector<uint8_t>& src = array == 0 ? tex.albedo : array == 1 ? tex.normal : tex.arm;
    const uint32_t block = kSurfaceBlockBytes[array];
    if (clear)
        std::memset(out, 0, size_t(l.bytes));
    size_t srcOffset = tex.layerBytes(block) * layer;
    for (uint32_t mip = 0; mip < tex.mipCount; ++mip) {
        const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& fp = l.footprints[mip];
        const size_t srcRow = size_t(std::max(tex.size >> mip, 4u) / 4) * block;
        for (UINT r = 0; r < l.rows[mip]; ++r)
            std::memcpy(out + fp.Offset + size_t(r) * fp.Footprint.RowPitch, src.data() + srcOffset + size_t(r) * srcRow,
                        std::min<size_t>(srcRow, size_t(l.rowBytes[mip])));
        srcOffset += TextureSetData::mipBytes(tex.size, mip, block);
    }
}

// Reads and checks a cache file's header: whole, ours, this size, the layout this device copies with.
bool readGpuTextureHeader(ID3D12Device* device, const std::string& path, GpuTextureFile& h)
{
    std::ifstream f(path, std::ios::binary);
    if (!f || !f.read(reinterpret_cast<char*>(&h), sizeof h))
        return false;
    if (std::memcmp(h.magic, "RDTX", 4) != 0 || h.version != kGpuTextureVersion || h.size < 4 || h.size > 16384 ||
        h.mips == 0 || h.mips > 16)
        return false;
    std::error_code ec;
    const uint64_t fileBytes = std::filesystem::file_size(path, ec);
    if (ec)
        return false;
    for (uint32_t k = 0; k < 6; ++k) {
        const GpuTextureFile::Part& p = h.parts[k];
        if (p.raw != partBytes(device, k / 2, h.size, h.mips, k % 2))
            return false;
        if (p.raw == 0)
            continue; // (a single-mip set has no second part)
        if ((p.codec != kCodecNone && p.codec != kCodecGDeflate) || p.stored == 0 || p.offset < sizeof h ||
            p.offset + p.stored > fileBytes || (p.codec == kCodecNone && p.stored != p.raw))
            return false;
    }
    return true;
}

bool gpuTextureNeedsCodec(const GpuTextureFile& h)
{
    for (const GpuTextureFile::Part& p : h.parts)
        if (p.raw > 0 && p.codec == kCodecGDeflate)
            return true;
    return false;
}

} // namespace

std::string D3D12Renderer::gpuTexturePath(const std::string& cacheId) const
{
    return m_gpuTextureFolder + "/" + cacheId + ".rdtx";
}

bool D3D12Renderer::hasOwnTextureCache(const std::string& cacheId) const
{
    // Without DirectStorage the cache is still kept (uncompressed), so texture streaming has a file to read
    // top mips back from; the sets are then read on the CPU.
    if (m_gpuTextureFolder.empty() || cacheId.empty() || (!m_storage && !m_texStreamingSupported))
        return false;
    GpuTextureFile h;
    return readGpuTextureHeader(m_device.Get(), gpuTexturePath(cacheId), h) && (m_storage || !gpuTextureNeedsCodec(h));
}

void D3D12Renderer::writeGpuTextureCache(const TextureSetData& tex, const std::vector<uint32_t>& layers)
{
    if (m_gpuTextureFolder.empty() || (!m_storage && !m_texStreamingSupported) || layers.empty())
        return;
    const auto start = std::chrono::steady_clock::now();
    SliceLayout layouts[3];
    for (uint32_t i = 0; i < 3; ++i)
        layouts[i] = sliceLayout(m_device.Get(), i, tex.size, tex.mipCount);
    std::atomic<uint32_t> written{0};
    std::atomic<uint64_t> rawBytes{0}, storedBytes{0};
    parallelFor(layers.size(), 1, [&](size_t begin, size_t end, size_t) {
        std::vector<uint8_t> raw, packed[6];
        for (size_t k = begin; k < end; ++k) {
            const uint32_t layer = layers[k];
            const std::string path = gpuTexturePath(tex.cacheIds[layer]);
            GpuTextureFile h{};
            std::memcpy(h.magic, "RDTX", 4);
            h.version = kGpuTextureVersion;
            h.size = tex.size;
            h.mips = tex.mipCount;
            uint64_t offset = sizeof h;
            std::vector<uint8_t> chunk;
            for (uint32_t i = 0; i < 3; ++i) {
                raw.resize(size_t(layouts[i].bytes));
                packSlice(tex, i, layer, layouts[i], raw.data(), true);
                // The whole chain's copy layout, cut in two: the top mip, then mips 1 down (each its own
                // subresources' layout: mip 1 starts at a 512-byte boundary in both).
                const uint64_t cut = tex.mipCount > 1 ? layouts[i].footprints[1].Offset : raw.size();
                for (uint32_t part = 0; part < 2; ++part) {
                    GpuTextureFile::Part& p = h.parts[i * 2 + part];
                    const uint64_t raw0 = partBytes(m_device.Get(), i, tex.size, tex.mipCount, part);
                    p.raw = uint32_t(raw0);
                    std::vector<uint8_t>& out = packed[i * 2 + part];
                    out.clear();
                    if (raw0 == 0)
                        continue;
                    chunk.assign(raw.begin() + std::ptrdiff_t(part == 0 ? 0 : cut),
                                 raw.begin() + std::ptrdiff_t((part == 0 ? 0 : cut) + raw0));
                    if (m_storage && m_storage->compress(chunk.data(), chunk.size(), out) && out.size() < chunk.size()) {
                        p.codec = kCodecGDeflate;
                    } else {
                        out = chunk;
                        p.codec = kCodecNone;
                    }
                    p.stored = uint32_t(out.size());
                    p.offset = offset;
                    offset += p.stored;
                    rawBytes += p.raw;
                    storedBytes += p.stored;
                }
            }
            std::vector<uint8_t> file(static_cast<size_t>(offset));
            std::memcpy(file.data(), &h, sizeof h);
            for (uint32_t k = 0; k < 6; ++k)
                if (!packed[k].empty())
                    std::memcpy(file.data() + h.parts[k].offset, packed[k].data(), packed[k].size());
            if (cache::writeFileAtomic(path, file.data(), file.size()))
                ++written;
        }
    });
    char msg[200];
    std::snprintf(msg, sizeof msg, "DirectStorage cache: %u texture sets saved (%.0f MB, GDeflate to %.0f MB) in %.1f s",
                  written.load(), double(rawBytes.load()) / 1048576.0, double(storedBytes.load()) / 1048576.0,
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    log::info(msg);
}

void D3D12Renderer::setTextures(const TextureSetData& tex)
{
    flushUploads();
    signalAndWait(); // nothing may still be drawing with the old textures
    stopTextureStreaming();
    for (auto& t : m_surfaceTextures)
        t.Reset();
    for (auto& t : m_spareTextures)
        t.Reset();
    m_firstSpareLayer = tex.layerCount;
    m_layerParams = tex.params;
    m_layerParams.resize(tex.layerCount + tex.spareLayers);
    m_textureBytes = 0;
    fillTablesWithNulls();
    writeOverlayView();
    writeSrv(T_LIT, 3, m_shadowMap.resource.Get(), DXGI_FORMAT_R32_FLOAT, kCascades);
    writeSrv(T_COMPOSITE, 3, m_shadowMap.resource.Get(), DXGI_FORMAT_R32_FLOAT, kCascades); // volumetric light
    if (m_width > 0) // the size-dependent tables were wiped too
        writeSizeDependentViews();
    else
        writeProbeViews();
    if (tex.empty())
        return;
    const auto start = std::chrono::steady_clock::now();
    const uint32_t mips = tex.mipCount;

    // Where each layer comes from: the library's pixels (copied through an
    // upload buffer, as always), or our own cache file (read by DirectStorage,
    // or on the CPU without it).
    std::vector<uint32_t> fromLibrary, fromStorage;
    std::vector<GpuTextureFile> headers(tex.layerCount);
    std::vector<uint8_t> streamable(tex.layerCount, 0);
    for (uint32_t layer = 0; layer < tex.layerCount; ++layer) {
        const bool elsewhere = layer < tex.loadedElsewhere.size() && tex.loadedElsewhere[layer] && layer < tex.cacheIds.size();
        (elsewhere ? fromStorage : fromLibrary).push_back(layer);
    }
    // A cached set's top mip can be read back again later: those stream (when this card can).
    for (uint32_t layer : fromStorage)
        if (readGpuTextureHeader(m_device.Get(), gpuTexturePath(tex.cacheIds[layer]), headers[layer]) &&
            headers[layer].size == tex.size && headers[layer].mips == mips && mips > 1 &&
            (m_storage || !gpuTextureNeedsCodec(headers[layer])))
            streamable[layer] = 1;

    // The arrays start in COMMON: DirectStorage writes only into that state.
    m_texStreaming = m_texStreamingSupported && tex.size >= 1024 && mips > 1 &&
                     std::find(streamable.begin(), streamable.end(), uint8_t(1)) != streamable.end() &&
                     createStreamedTextures(tex.size, mips, tex.layerCount, streamable);
    if (!m_texStreaming)
        std::fill(streamable.begin(), streamable.end(), uint8_t(0));
    SliceLayout layouts[3];
    for (uint32_t i = 0; i < 3; ++i) {
        const D3D12_RESOURCE_DESC d = surfaceDesc(i, tex.size, mips, tex.layerCount);
        if (!m_texStreaming) {
            const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
            check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                    IID_PPV_ARGS(&m_surfaceTextures[i])),
                  "Creating a texture array");
            UINT64 total = 0;
            m_device->GetCopyableFootprints(&d, 0, mips * tex.layerCount, 0, nullptr, nullptr, nullptr, &total);
            m_textureBytes += size_t(total);
        }
        if (tex.spareLayers > 0) {
            // The spare layers (textures loaded while the game runs) have arrays of their own, never streamed.
            const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
            D3D12_RESOURCE_DESC spare = d;
            spare.DepthOrArraySize = UINT16(tex.spareLayers);
            check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &spare, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                                    nullptr, IID_PPV_ARGS(&m_spareTextures[i])),
                  "Creating the spare texture layers");
            UINT64 total = 0;
            m_device->GetCopyableFootprints(&spare, 0, mips * tex.spareLayers, 0, nullptr, nullptr, nullptr, &total);
            m_textureBytes += size_t(total);
        }
        layouts[i] = sliceLayout(m_device.Get(), i, tex.size, mips);
    }
    if (m_texStreaming)
        m_textureBytes = size_t(m_residentTileBytes);

    // 1) DirectStorage: every cached layer's slices, straight from disk into
    // the arrays (GDeflate decompressed on the GPU); a streamed set's top mip
    // stays on disk until its surfaces come close. A layer whose file turns
    // out unreadable is read back on the CPU below instead.
    std::vector<uint32_t> readBack; // cached layers to unpack on the CPU (no DirectStorage, or it failed them)
    uint64_t storageRead = 0;
    uint32_t storageLayers = 0;
    if (!fromStorage.empty()) {
        std::vector<uint32_t> queued;
        for (uint32_t layer : fromStorage) {
            const GpuTextureFile& h = headers[layer];
            const std::string path = gpuTexturePath(tex.cacheIds[layer]);
            bool ok = m_storage && h.version == kGpuTextureVersion && h.size == tex.size && h.mips == mips;
            for (uint32_t i = 0; ok && i < 3; ++i)
                for (uint32_t part = streamable[layer] ? 1u : 0u; ok && part < 2; ++part) {
                    const GpuTextureFile::Part& p = h.parts[i * 2 + part];
                    if (p.raw == 0)
                        continue;
                    ok = m_storage->readSubresources(path, p.offset, p.stored, p.raw, p.codec == kCodecGDeflate,
                                                     m_surfaceTextures[i].Get(), layer * mips + (part == 0 ? 0 : 1),
                                                     part == 0 ? 1 : mips - 1);
                }
            if (ok) {
                queued.push_back(layer);
                for (uint32_t k = 0; k < 6; ++k)
                    if (k % 2 == 1 || !streamable[layer])
                        storageRead += h.parts[k].stored;
            } else {
                readBack.push_back(layer); // (if the header itself is bad this fails too, and says so)
            }
        }
        std::string why;
        if (m_storage && !queued.empty() && !m_storage->finish(why)) {
            log::warn("DirectStorage: " + why + "; reading those textures on the CPU instead");
            readBack.insert(readBack.end(), queued.begin(), queued.end());
            storageRead = 0;
        } else {
            storageLayers = uint32_t(queued.size());
        }
    }
    const double storageSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    // 2) Everything else through an upload buffer: one slot per layer, in the copy layout.
    std::vector<uint32_t> lost; // cached layers that couldn't be read at all (shown blank; files removed)
    for (uint32_t i = 0; i < 3; ++i) {
        const uint64_t slot = (layouts[i].bytes + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) &
                              ~uint64_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1);
        const size_t cpuLayers = fromLibrary.size() + readBack.size();
        ComPtr<ID3D12Resource> staging;
        if (cpuLayers > 0) {
            const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
            const D3D12_RESOURCE_DESC sd = bufferDesc(slot * cpuLayers);
            check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                    nullptr, IID_PPV_ARGS(&staging)),
                  "Creating a texture upload buffer");
            uint8_t* mapped = nullptr;
            const D3D12_RANGE noRead{0, 0};
            check(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)), "Mapping a texture upload buffer");
            for (size_t k = 0; k < fromLibrary.size(); ++k)
                packSlice(tex, i, fromLibrary[k], layouts[i], mapped + k * slot, false);
            std::vector<uint8_t> file;
            for (size_t k = 0; k < readBack.size(); ++k) {
                const uint32_t layer = readBack[k];
                const GpuTextureFile& h = headers[layer];
                uint8_t* dst = mapped + (fromLibrary.size() + k) * slot;
                bool ok = h.version == kGpuTextureVersion;
                std::ifstream f;
                if (ok)
                    f.open(gpuTexturePath(tex.cacheIds[layer]), std::ios::binary);
                ok = ok && bool(f);
                for (uint32_t part = streamable[layer] ? 1u : 0u; ok && part < 2; ++part) {
                    const GpuTextureFile::Part& p = h.parts[i * 2 + part];
                    if (p.raw == 0)
                        continue;
                    uint8_t* at = dst + (part == 0 ? 0 : layouts[i].footprints[1].Offset);
                    file.resize(p.stored);
                    ok = f.seekg(std::streamoff(p.offset)) && f.read(reinterpret_cast<char*>(file.data()), std::streamsize(p.stored));
                    if (ok)
                        ok = p.codec == kCodecNone ? (std::memcpy(at, file.data(), p.raw), true)
                                                   : (m_storage && m_storage->decompress(file.data(), file.size(), at, p.raw));
                }
                if (!ok) {
                    std::memset(dst, 0, size_t(layouts[i].bytes));
                    if (std::find(lost.begin(), lost.end(), layer) == lost.end())
                        lost.push_back(layer);
                }
            }
            staging->Unmap(0, nullptr);
        }

        openUploadList();
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = m_surfaceTextures[i].Get();
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
        b.Transition.StateAfter = cpuLayers > 0 ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_uploadList->ResourceBarrier(1, &b);
        if (cpuLayers > 0) {
            for (size_t k = 0; k < cpuLayers; ++k) {
                const uint32_t layer = k < fromLibrary.size() ? fromLibrary[k] : readBack[k - fromLibrary.size()];
                for (uint32_t mip = streamable[layer] ? 1u : 0u; mip < mips; ++mip) {
                    D3D12_TEXTURE_COPY_LOCATION dst{};
                    dst.pResource = m_surfaceTextures[i].Get();
                    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                    dst.SubresourceIndex = mip + layer * mips; // D3D12CalcSubresource
                    D3D12_TEXTURE_COPY_LOCATION src{};
                    src.pResource = staging.Get();
                    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                    src.PlacedFootprint = layouts[i].footprints[mip];
                    src.PlacedFootprint.Offset += k * slot;
                    m_uploadList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
                }
            }
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            m_uploadList->ResourceBarrier(1, &b);
            m_frames[m_frameIndex].staging.push_back(std::move(staging));
        }
        flushUploads(); // one array at a time keeps the temporary memory small
    }
    writeSurfaceTextureViews();
    for (uint32_t layer : lost) {
        std::error_code ec;
        std::filesystem::remove(gpuTexturePath(tex.cacheIds[layer]), ec);
        streamable[layer] = 0; // (shown blank this run: nothing to stream)
    }
    if (!lost.empty())
        log::warn("Texture cache: " + std::to_string(lost.size()) +
                  " texture set(s) could not be read and show blank until the next start (their files were removed and get rebuilt)");

    // Texture streaming: which sets start with their top mip off the card, and where it is in their file.
    m_topMips.assign(tex.layerCount, TopMip{});
    uint32_t streamed = 0;
    for (uint32_t layer = 0; layer < tex.layerCount; ++layer) {
        if (!m_texStreaming || !streamable[layer])
            continue;
        TopMip& t = m_topMips[layer];
        t.state = TopMip::State::Out;
        t.clamp = 1.0f;
        t.path = gpuTexturePath(tex.cacheIds[layer]);
        for (uint32_t i = 0; i < 3; ++i) {
            const GpuTextureFile::Part& p = headers[layer].parts[i * 2];
            t.part[i] = {p.offset, p.stored, p.raw, p.codec};
        }
        ++streamed;
    }

    char msg[320];
    std::snprintf(msg, sizeof msg,
                  "Textures: %u sets at %ux%u, %.0f MB of video memory; %u by DirectStorage (%.0f MB read, %.2f s), %zu from the CPU; "
                  "%u stream their top mip (%s)",
                  tex.layerCount, tex.size, tex.size, double(m_textureBytes) / (1024.0 * 1024.0), storageLayers,
                  double(storageRead) / (1024.0 * 1024.0), storageSeconds, fromLibrary.size() + readBack.size(), streamed,
                  m_texStreaming ? "loaded as the camera comes close" : m_texStreamingSupported ? "none in the cache yet" : "off");
    log::info(msg);

    // 3) Sets that came from the library and aren't in our cache yet: save
    // them for next time (once per set; a few seconds the first time).
    std::vector<uint32_t> toSave;
    for (uint32_t layer : fromLibrary)
        if (layer < tex.cacheIds.size() && !tex.cacheIds[layer].empty() && !hasOwnTextureCache(tex.cacheIds[layer]))
            toSave.push_back(layer);
    writeGpuTextureCache(tex, toSave);
}

bool D3D12Renderer::updateTextureLayer(uint32_t layer, const TextureSetData& one)
{
    if (!m_surfaceTextures[0] || one.layerCount != 1 || layer >= m_layerParams.size())
        return false;
    const bool spare = layer >= m_firstSpareLayer; // (they have arrays of their own)
    const auto& textures = spare ? m_spareTextures : m_surfaceTextures;
    if (!textures[0])
        return false;
    const D3D12_RESOURCE_DESC have = textures[0]->GetDesc();
    if (have.Width != one.size || have.MipLevels != one.mipCount)
        return false;
    const std::vector<uint8_t>* sources[3] = {&one.albedo, &one.normal, &one.arm};
    const uint32_t blockBytes[3] = {8, 16, 8};
    const UINT first = (spare ? layer - m_firstSpareLayer : layer) * one.mipCount;
    // All three maps' mips go through one upload buffer.
    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(size_t(one.mipCount) * 3);
    std::vector<UINT> rows(footprints.size());
    std::vector<UINT64> rowBytes(footprints.size());
    UINT64 total = 0;
    for (uint32_t i = 0; i < 3; ++i) {
        const D3D12_RESOURCE_DESC d = textures[i]->GetDesc();
        const size_t at = size_t(i) * one.mipCount;
        UINT64 bytes = 0;
        m_device->GetCopyableFootprints(&d, first, one.mipCount, total, &footprints[at], &rows[at], &rowBytes[at], &bytes);
        total = (total + bytes + 511) & ~UINT64(511); // each copy's start must be 512-aligned
    }
    ComPtr<ID3D12Resource> staging;
    const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC sd = bufferDesc(total);
    if (FAILED(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(&staging))))
        return false;
    uint8_t* mapped = nullptr;
    const D3D12_RANGE noRead{0, 0};
    check(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)), "Mapping a texture layer's upload buffer");
    for (uint32_t i = 0; i < 3; ++i) {
        size_t offset = 0;
        for (uint32_t mip = 0; mip < one.mipCount; ++mip) {
            const size_t s = size_t(i) * one.mipCount + mip;
            const size_t srcRow = size_t(std::max(one.size >> mip, 4u) / 4) * blockBytes[i];
            for (UINT r = 0; r < rows[s]; ++r)
                std::memcpy(mapped + footprints[s].Offset + size_t(r) * footprints[s].Footprint.RowPitch,
                            sources[i]->data() + offset + size_t(r) * srcRow, std::min<size_t>(srcRow, size_t(rowBytes[s])));
            offset += TextureSetData::mipBytes(one.size, mip, blockBytes[i]);
        }
    }
    staging->Unmap(0, nullptr);

    // On the frame's own upload list, like a mesh: earlier frames (same queue) are
    // done with the layer before the copy starts, and this frame sees it filled.
    openUploadList();
    std::vector<D3D12_RESOURCE_BARRIER> barriers(footprints.size());
    for (size_t s = 0; s < footprints.size(); ++s) {
        barriers[s].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barriers[s].Transition.pResource = textures[s / one.mipCount].Get();
        barriers[s].Transition.Subresource = first + UINT(s % one.mipCount);
        barriers[s].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barriers[s].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    }
    m_uploadList->ResourceBarrier(UINT(barriers.size()), barriers.data());
    for (size_t s = 0; s < footprints.size(); ++s) {
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = barriers[s].Transition.pResource;
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = barriers[s].Transition.Subresource;
        src.pResource = staging.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = footprints[s];
        m_uploadList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        std::swap(barriers[s].Transition.StateBefore, barriers[s].Transition.StateAfter);
    }
    m_uploadList->ResourceBarrier(UINT(barriers.size()), barriers.data());
    m_frames[m_frameIndex].staging.push_back(std::move(staging));
    m_pendingUploadBytes += size_t(total);
    m_layerParams[layer] = one.params[0];
    return true;
}


// ---------------------------------------------------------------------------
// Texture streaming: the sets' top mips on the card only while their surfaces come close

namespace {

constexpr int kTopMipSlotsPerHeap = 8;      // a pool heap holds this many sets' top mips (~64 MB at 2048 px)
constexpr float kTopMipWantBelow = 1.5f;    // a set wants its top mip when TextureUseMeter's finest mip is under this
constexpr double kTopMipKeepSeconds = 10.0; // ... and keeps it this long after it last did
constexpr double kTopMipStartWithin = 0.25; // a load starts only for a want this fresh
constexpr float kTopMipFadePerSecond = 3.0f; // the clamp moves 1 -> 0 (or back) in a third of a second
constexpr int kTopMipMaxLoads = 3;          // loads under way at once
constexpr int kTopMipMaxSlots = 96;         // at most (~770 MB at 2048 px); the card's budget lowers it
constexpr uint64_t kTileBytes = D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;

uint64_t align512(uint64_t v) { return (v + 511) & ~uint64_t(511); }

} // namespace

struct D3D12Renderer::TopMipJob {
    uint32_t layer = 0;
    ComPtr<ID3D12Resource> staging; // an upload buffer with the three top mips, in the copy layout
    uint64_t offset[3] = {};
    std::atomic<int> result{0}; // 0 under way, 1 ready, -1 failed
};

// One thread that reads top mips from the cache files (and unpacks GDeflate on the CPU), so the frame never does.
struct D3D12Renderer::TopMipWorker {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::function<void()>> work;
    bool stop = false;
    std::thread thread;
    TopMipWorker()
    {
        thread = std::thread([this] {
            for (;;) {
                std::function<void()> job;
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    wake.wait(lock, [this] { return stop || !work.empty(); });
                    if (work.empty())
                        return;
                    job = std::move(work.front());
                    work.pop_front();
                }
                job();
            }
        });
    }
    ~TopMipWorker()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stop = true;
        }
        wake.notify_all();
        thread.join(); // (finishes what was queued: each job only fills its own buffer)
    }
    void post(std::function<void()> job)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            work.push_back(std::move(job));
        }
        wake.notify_one();
    }
};

bool D3D12Renderer::createStreamedTextures(uint32_t size, uint32_t mips, uint32_t layers, const std::vector<uint8_t>& streamable)
{
    m_residentTileHeaps.clear();
    m_residentTileBytes = 0;
    m_topMipHeaps.clear();
    m_topMipHeapEmptySince.clear();
    m_freeTopMipSlots.clear();
    m_topMipSlotCap = kTopMipMaxSlots;
    std::array<ComPtr<ID3D12Resource>, 3> made;
    for (uint32_t i = 0; i < 3; ++i) {
        D3D12_RESOURCE_DESC d = surfaceDesc(i, size, mips, layers);
        d.Layout = D3D12_TEXTURE_LAYOUT_64KB_UNDEFINED_SWIZZLE;
        if (FAILED(m_device->CreateReservedResource(&d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&made[i])))) {
            log::warn("Texture streaming off: the card wouldn't make a reserved texture array");
            m_residentTileHeaps.clear();
            m_residentTileBytes = 0;
            return false;
        }
        UINT tiles = 0, subresources = mips * layers;
        D3D12_PACKED_MIP_INFO packed{};
        D3D12_TILE_SHAPE shape{};
        std::vector<D3D12_SUBRESOURCE_TILING> tiling(subresources);
        m_device->GetResourceTiling(made[i].Get(), &tiles, &packed, &shape, &subresources, 0, tiling.data());
        if (packed.NumStandardMips < 1) {
            log::warn("Texture streaming off: the top mips are too small to stream by tiles");
            m_residentTileHeaps.clear();
            m_residentTileBytes = 0;
            return false;
        }
        m_mip0Tiles[i] = tiling[0].WidthInTiles * tiling[0].HeightInTiles * tiling[0].DepthInTiles;
        // What stays on the card: every set's mips from 1 down (the packed small ones each slice has), and the
        // whole chain of a set that can't stream. All from one heap, one range a region.
        std::vector<D3D12_TILED_RESOURCE_COORDINATE> at;
        std::vector<D3D12_TILE_REGION_SIZE> region;
        std::vector<UINT> offsets, counts;
        UINT next = 0;
        auto add = [&](UINT subresource, UINT n) {
            D3D12_TILED_RESOURCE_COORDINATE c{};
            c.Subresource = subresource;
            D3D12_TILE_REGION_SIZE r{};
            r.NumTiles = n;
            r.UseBox = FALSE;
            at.push_back(c);
            region.push_back(r);
            offsets.push_back(next);
            counts.push_back(n);
            next += n;
        };
        for (uint32_t layer = 0; layer < layers; ++layer) {
            for (uint32_t mip = 0; mip < packed.NumStandardMips; ++mip) {
                if (mip == 0 && layer < streamable.size() && streamable[layer])
                    continue;
                const D3D12_SUBRESOURCE_TILING& t = tiling[layer * mips + mip];
                add(layer * mips + mip, t.WidthInTiles * t.HeightInTiles * t.DepthInTiles);
            }
            if (packed.NumPackedMips > 0)
                add(layer * mips + packed.NumStandardMips, packed.NumTilesForPackedMips);
        }
        D3D12_HEAP_DESC hd{};
        hd.SizeInBytes = uint64_t(next) * kTileBytes;
        hd.Properties = heapProps(D3D12_HEAP_TYPE_DEFAULT);
        hd.Flags = D3D12_HEAP_FLAG_DENY_BUFFERS | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES;
        ComPtr<ID3D12Heap> heap;
        if (FAILED(m_device->CreateHeap(&hd, IID_PPV_ARGS(&heap)))) {
            log::warn("Texture streaming off: no room for the texture arrays' tile heap");
            m_residentTileHeaps.clear();
            m_residentTileBytes = 0;
            return false;
        }
        m_queue->UpdateTileMappings(made[i].Get(), UINT(at.size()), at.data(), region.data(), heap.Get(), UINT(offsets.size()),
                                    nullptr, offsets.data(), counts.data(), D3D12_TILE_MAPPING_FLAG_NONE);
        m_residentTileHeaps.push_back(heap);
        m_residentTileBytes += hd.SizeInBytes;
        const SliceLayout top = sliceLayout(m_device.Get(), i, size, mips, 0, 1);
        m_mip0Footprint[i] = top.footprints[0];
        m_mip0Bytes[i] = top.bytes;
    }
    signalAndWait(); // the tiles are mapped before DirectStorage (its own queue) writes into them
    for (uint32_t i = 0; i < 3; ++i)
        m_surfaceTextures[i] = made[i];
    m_texSize = size;
    m_texMips = mips;
    if (!m_topMipWorker)
        m_topMipWorker = std::make_unique<TopMipWorker>();
    return true;
}

void D3D12Renderer::stopTextureStreaming()
{
    m_topMipWorker.reset(); // (waits for reads under way)
    m_topMipJobs.clear();
    m_topMips.clear();
    m_topMipHeaps.clear();
    m_topMipHeapEmptySince.clear();
    m_retiredTopMipHeaps.clear(); // (setTextures waited for the GPU first)
    m_residentTileHeaps.clear();
    m_freeTopMipSlots.clear();
    m_residentTileBytes = 0;
    m_texStreaming = false;
}

int D3D12Renderer::takeTopMipSlot()
{
    if (m_freeTopMipSlots.empty()) {
        int live = 0, gap = -1;
        for (size_t h = 0; h < m_topMipHeaps.size(); ++h) {
            live += m_topMipHeaps[h] != nullptr;
            if (!m_topMipHeaps[h] && gap < 0)
                gap = int(h);
        }
        if (live * kTopMipSlotsPerHeap >= m_topMipSlotCap)
            return -1;
        const UINT perSlot = m_mip0Tiles[0] + m_mip0Tiles[1] + m_mip0Tiles[2];
        D3D12_HEAP_DESC hd{};
        hd.SizeInBytes = uint64_t(perSlot) * kTileBytes * kTopMipSlotsPerHeap;
        hd.Properties = heapProps(D3D12_HEAP_TYPE_DEFAULT);
        hd.Flags = D3D12_HEAP_FLAG_DENY_BUFFERS | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES;
        ComPtr<ID3D12Heap> heap;
        if (FAILED(m_device->CreateHeap(&hd, IID_PPV_ARGS(&heap))))
            return -1;
        if (gap < 0) {
            gap = int(m_topMipHeaps.size());
            m_topMipHeaps.emplace_back();
            m_topMipHeapEmptySince.push_back(-1.0);
        }
        const int first = gap * kTopMipSlotsPerHeap;
        m_topMipHeaps[size_t(gap)] = heap;
        m_topMipHeapEmptySince[size_t(gap)] = -1.0;
        for (int s = kTopMipSlotsPerHeap - 1; s >= 0; --s)
            m_freeTopMipSlots.push_back(first + s);
        m_textureBytes += size_t(hd.SizeInBytes);
    }
    const int slot = m_freeTopMipSlots.back();
    m_freeTopMipSlots.pop_back();
    return slot;
}

bool D3D12Renderer::mapTopMip(uint32_t layer, int slot)
{
    ID3D12Heap* heap = m_topMipHeaps[size_t(slot / kTopMipSlotsPerHeap)].Get();
    UINT offset = UINT(slot % kTopMipSlotsPerHeap) * (m_mip0Tiles[0] + m_mip0Tiles[1] + m_mip0Tiles[2]);
    for (uint32_t i = 0; i < 3; ++i) {
        D3D12_TILED_RESOURCE_COORDINATE c{};
        c.Subresource = layer * m_texMips;
        D3D12_TILE_REGION_SIZE r{};
        r.NumTiles = m_mip0Tiles[i];
        UINT count = m_mip0Tiles[i];
        m_queue->UpdateTileMappings(m_surfaceTextures[i].Get(), 1, &c, &r, heap, 1, nullptr, &offset, &count,
                                    D3D12_TILE_MAPPING_FLAG_NONE);
        offset += m_mip0Tiles[i];
    }
    return true;
}

void D3D12Renderer::unmapTopMip(uint32_t layer)
{
    // (Queued behind every frame already sent, the last of which read it: the queue keeps them in order.)
    for (uint32_t i = 0; i < 3; ++i) {
        D3D12_TILED_RESOURCE_COORDINATE c{};
        c.Subresource = layer * m_texMips;
        D3D12_TILE_REGION_SIZE r{};
        r.NumTiles = m_mip0Tiles[i];
        UINT count = m_mip0Tiles[i];
        const D3D12_TILE_RANGE_FLAGS nullRange = D3D12_TILE_RANGE_FLAG_NULL;
        m_queue->UpdateTileMappings(m_surfaceTextures[i].Get(), 1, &c, &r, nullptr, 1, &nullRange, nullptr, &count,
                                    D3D12_TILE_MAPPING_FLAG_NONE);
    }
}

void D3D12Renderer::wantTextureMips(const std::vector<float>& finestMip, double headroomMB)
{
    m_wantMip = finestMip;
    m_texHeadroomMB = headroomMB;
}

double D3D12Renderer::streamedTextureMB() const
{
    if (!m_texStreaming)
        return 0.0;
    const double perSlot = double(m_mip0Tiles[0] + m_mip0Tiles[1] + m_mip0Tiles[2]) * double(kTileBytes) / (1024.0 * 1024.0);
    double heaps = 0.0;
    for (const auto& h : m_topMipHeaps)
        heaps += h != nullptr;
    return heaps * kTopMipSlotsPerHeap * perSlot;
}

double D3D12Renderer::shrinkStreamedTextures(double wantMB)
{
    if (!m_texStreaming || wantMB <= 0.0)
        return 0.0;
    const double perSlot = double(m_mip0Tiles[0] + m_mip0Tiles[1] + m_mip0Tiles[2]) * double(kTileBytes) / (1024.0 * 1024.0);
    // The sets wanted longest ago fade back to mip 1 and let go (in a third of a second); fewer slots from now on.
    std::vector<uint32_t> held;
    for (uint32_t l = 0; l < m_topMips.size(); ++l)
        if (m_topMips[l].state == TopMip::State::In)
            held.push_back(l);
    std::sort(held.begin(), held.end(), [&](uint32_t a, uint32_t b) { return m_topMips[a].wantedAt < m_topMips[b].wantedAt; });
    double freed = 0.0;
    for (uint32_t l : held) {
        if (freed >= wantMB)
            break;
        m_topMips[l].state = TopMip::State::Leaving;
        freed += perSlot;
    }
    int used = 0;
    for (const TopMip& t : m_topMips)
        used += t.slot >= 0;
    m_topMipSlotCap = std::max(kTopMipSlotsPerHeap, used - int(std::ceil(wantMB / perSlot)));
    return freed; // (the emptied pool heaps go back in updateTextureStreaming)
}

void D3D12Renderer::updateTextureStreaming()
{
    if (!m_texStreaming || m_topMips.empty())
        return;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const float dt = m_texClock > 0.0 ? float(std::min(now - m_texClock, 0.1)) : 0.0f;
    m_texClock = now;
    const size_t n = m_topMips.size();
    for (size_t l = 0; l < n && l < m_wantMip.size(); ++l)
        if (m_wantMip[l] < kTopMipWantBelow)
            m_topMips[l].wantedAt = now;

    // Reads that finished: map a slot, copy the top mips in on the upload list (before this frame's draws).
    int loading = 0;
    for (size_t k = 0; k < m_topMipJobs.size();) {
        const std::shared_ptr<TopMipJob>& job = m_topMipJobs[k];
        const int r = job->result.load();
        if (r == 0) {
            ++loading;
            ++k;
            continue;
        }
        TopMip& t = m_topMips[job->layer];
        const int slot = r > 0 ? takeTopMipSlot() : -1;
        if (r < 0) {
            t.state = TopMip::State::Failed; // (keeps mip 1: sharp enough, and never asked for again)
            log::warn("Texture streaming: could not read a top mip back from " + t.path);
        } else if (slot < 0) {
            t.state = TopMip::State::Out; // the card filled up meanwhile
        } else {
            mapTopMip(job->layer, slot);
            openUploadList();
            for (uint32_t i = 0; i < 3; ++i) {
                D3D12_RESOURCE_BARRIER b{};
                b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                b.Transition.pResource = m_surfaceTextures[i].Get();
                b.Transition.Subresource = job->layer * m_texMips;
                b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
                b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
                m_uploadList->ResourceBarrier(1, &b);
                D3D12_TEXTURE_COPY_LOCATION dst{};
                dst.pResource = m_surfaceTextures[i].Get();
                dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                dst.SubresourceIndex = job->layer * m_texMips;
                D3D12_TEXTURE_COPY_LOCATION src{};
                src.pResource = job->staging.Get();
                src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                src.PlacedFootprint = m_mip0Footprint[i];
                src.PlacedFootprint.Offset = job->offset[i];
                m_uploadList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
                std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
                m_uploadList->ResourceBarrier(1, &b);
            }
            m_frames[m_frameIndex].staging.push_back(job->staging);
            t.slot = slot;
            t.state = TopMip::State::In; // (its clamp still 1: it fades in from here)
            ++m_topMipLoads;
        }
        m_topMipJobs.erase(m_topMipJobs.begin() + std::ptrdiff_t(k));
    }

    // Over the pool's cap (the card ran short): the sets wanted longest ago go first.
    int used = 0;
    for (const TopMip& t : m_topMips)
        used += t.slot >= 0 && t.state == TopMip::State::In;
    if (used > m_topMipSlotCap) {
        std::vector<uint32_t> held;
        for (uint32_t l = 0; l < n; ++l)
            if (m_topMips[l].state == TopMip::State::In)
                held.push_back(l);
        std::sort(held.begin(), held.end(), [&](uint32_t a, uint32_t b) { return m_topMips[a].wantedAt < m_topMips[b].wantedAt; });
        for (size_t k = 0; k < held.size() && used > m_topMipSlotCap; ++k, --used)
            m_topMips[held[k]].state = TopMip::State::Leaving;
    }
    // The cap creeps back up while there's room.
    if (m_topMipSlotCap < kTopMipMaxSlots && (m_texHeadroomMB == 0.0 || m_texHeadroomMB > 400.0) && std::fmod(now, 2.0) < dt)
        ++m_topMipSlotCap;

    // Fades, letting go, and new loads (the surfaces that want their top mip most first).
    std::vector<uint32_t> start;
    for (uint32_t l = 0; l < n; ++l) {
        TopMip& t = m_topMips[l];
        switch (t.state) {
        case TopMip::State::Out:
            if (now - t.wantedAt < kTopMipStartWithin)
                start.push_back(l);
            break;
        case TopMip::State::In:
            if (now - t.wantedAt > kTopMipKeepSeconds)
                t.state = TopMip::State::Leaving;
            t.clamp = std::max(0.0f, t.clamp - dt * kTopMipFadePerSecond);
            break;
        case TopMip::State::Leaving:
            if (now - t.wantedAt < kTopMipStartWithin && used <= m_topMipSlotCap) {
                t.state = TopMip::State::In; // wanted again before it went
                t.settled = 0;
                break;
            }
            t.clamp = std::min(1.0f, t.clamp + dt * kTopMipFadePerSecond);
            // At 1 for a few frames: no frame still to run reads it, and the queue unmaps it after those.
            if (t.clamp >= 1.0f && ++t.settled > 3) {
                unmapTopMip(l);
                m_freeTopMipSlots.push_back(t.slot);
                t.slot = -1;
                t.settled = 0;
                t.state = TopMip::State::Out;
                ++m_topMipDrops;
            }
            break;
        default:
            break;
        }
    }
    const bool room = m_texHeadroomMB == 0.0 || m_texHeadroomMB > 96.0;
    if (!start.empty() && room && m_topMipWorker) {
        std::sort(start.begin(), start.end(), [&](uint32_t a, uint32_t b) {
            const float wa = a < m_wantMip.size() ? m_wantMip[a] : 99.0f, wb = b < m_wantMip.size() ? m_wantMip[b] : 99.0f;
            return wa < wb;
        });
        int liveHeaps = 0;
        for (const auto& h : m_topMipHeaps)
            liveHeaps += h != nullptr;
        int slotsLeft = int(m_freeTopMipSlots.size()) + std::max(0, m_topMipSlotCap - liveHeaps * kTopMipSlotsPerHeap);
        slotsLeft -= loading;
        for (uint32_t l : start) {
            if (loading >= kTopMipMaxLoads || slotsLeft <= 0)
                break;
            TopMip& t = m_topMips[l];
            auto job = std::make_shared<TopMipJob>();
            job->layer = l;
            job->offset[0] = 0;
            job->offset[1] = align512(m_mip0Bytes[0]);
            job->offset[2] = align512(job->offset[1] + m_mip0Bytes[1]);
            const uint64_t total = job->offset[2] + m_mip0Bytes[2];
            const TopMip::Part parts[3] = {t.part[0], t.part[1], t.part[2]};
            const std::string path = t.path;
            ID3D12Device* device = m_device.Get();
            d3d12::DirectStorage* codec = m_storage.get();
            m_topMipWorker->post([job, parts, path, device, codec, total] {
                ComPtr<ID3D12Resource> staging;
                const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
                const D3D12_RESOURCE_DESC sd = bufferDesc(total);
                uint8_t* mapped = nullptr;
                const D3D12_RANGE noRead{0, 0};
                bool ok = SUCCEEDED(device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &sd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                                   nullptr, IID_PPV_ARGS(&staging))) &&
                          SUCCEEDED(staging->Map(0, &noRead, reinterpret_cast<void**>(&mapped)));
                std::ifstream f;
                if (ok)
                    f.open(path, std::ios::binary);
                ok = ok && bool(f);
                std::vector<uint8_t> packed;
                for (uint32_t i = 0; ok && i < 3; ++i) {
                    const TopMip::Part& p = parts[i];
                    uint8_t* at = mapped + job->offset[i];
                    if (p.codec == kCodecNone) {
                        ok = f.seekg(std::streamoff(p.offset)) && f.read(reinterpret_cast<char*>(at), std::streamsize(p.raw));
                    } else {
                        packed.resize(p.stored);
                        ok = f.seekg(std::streamoff(p.offset)) &&
                             f.read(reinterpret_cast<char*>(packed.data()), std::streamsize(p.stored)) && codec &&
                             codec->decompress(packed.data(), packed.size(), at, p.raw);
                    }
                }
                if (mapped)
                    staging->Unmap(0, nullptr);
                job->staging = staging;
                job->result.store(ok ? 1 : -1);
            });
            t.state = TopMip::State::Reading;
            m_topMipJobs.push_back(std::move(job));
            ++loading;
            --slotsLeft;
        }
    }

    // Pool heaps with nothing in them go back to the card: at once when over the cap, else after 30 s empty (the
    // GPU may still have frames reading other tiles through them in flight: released past the frame fence).
    {
        std::vector<int> usedPerHeap(m_topMipHeaps.size(), 0);
        for (const TopMip& t : m_topMips)
            if (t.slot >= 0)
                ++usedPerHeap[size_t(t.slot / kTopMipSlotsPerHeap)];
        int live = 0;
        for (const auto& h : m_topMipHeaps)
            live += h != nullptr;
        for (size_t h = 0; h < m_topMipHeaps.size(); ++h) {
            if (!m_topMipHeaps[h])
                continue;
            if (usedPerHeap[h] > 0) {
                m_topMipHeapEmptySince[h] = -1.0;
                continue;
            }
            if (m_topMipHeapEmptySince[h] < 0.0)
                m_topMipHeapEmptySince[h] = now;
            if (live * kTopMipSlotsPerHeap > m_topMipSlotCap || now - m_topMipHeapEmptySince[h] > 30.0) {
                const int first = int(h) * kTopMipSlotsPerHeap;
                m_freeTopMipSlots.erase(std::remove_if(m_freeTopMipSlots.begin(), m_freeTopMipSlots.end(),
                                                       [&](int s) { return s >= first && s < first + kTopMipSlotsPerHeap; }),
                                        m_freeTopMipSlots.end());
                m_textureBytes -= size_t(m_topMipHeaps[h]->GetDesc().SizeInBytes);
                m_retiredTopMipHeaps.push_back({m_lastSignaled + 1, std::move(m_topMipHeaps[h])});
                m_topMipHeaps[h] = nullptr;
                --live;
            }
        }
        const uint64_t done = m_fence->GetCompletedValue();
        m_retiredTopMipHeaps.erase(std::remove_if(m_retiredTopMipHeaps.begin(), m_retiredTopMipHeaps.end(),
                                                  [&](const auto& r) { return r.first <= done; }),
                                   m_retiredTopMipHeaps.end());
    }

    int in = 0;
    for (const TopMip& t : m_topMips)
        in += t.state == TopMip::State::In || t.state == TopMip::State::Leaving;
    m_stats.topMipSets = in;
    m_stats.topMipLoading = loading;
    m_stats.topMipMB = float(streamedTextureMB());
}

// ---------------------------------------------------------------------------
// Synchronisation

void D3D12Renderer::waitForFence(uint64_t value)
{
    if (m_fence->GetCompletedValue() < value) {
        check(m_fence->SetEventOnCompletion(value, m_fenceEvent), "SetEventOnCompletion");
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
}

void D3D12Renderer::signalAndWait()
{
    ++m_lastSignaled;
    check(m_queue->Signal(m_fence.Get(), m_lastSignaled), "Signal");
    waitForFence(m_lastSignaled);
    releaseCompleted();
}

void D3D12Renderer::releaseCompleted()
{
    const uint64_t done = m_fence->GetCompletedValue();
    std::erase_if(m_retired, [done](const Retired& r) { return r.fenceValue <= done; });
    if (m_memory)
        m_memory->collect(done, copyCompleted());
        m_memory->keepSpare();
}

void D3D12Renderer::openUploadList()
{
    if (m_uploadListOpen)
        return;
    Frame& f = m_frames[m_frameIndex];
    check(f.uploadAllocator->Reset(), "Resetting the upload allocator");
    check(m_uploadList->Reset(f.uploadAllocator.Get(), nullptr), "Resetting the upload list");
    m_uploadListOpen = true;
}

void D3D12Renderer::flushUploads()
{
    if (!m_uploadListOpen)
        return;
    check(m_uploadList->Close(), "Closing the upload list");
    ID3D12CommandList* lists[] = {m_uploadList.Get()};
    m_queue->ExecuteCommandLists(1, lists);
    m_uploadListOpen = false;
    m_pendingUploadBytes = 0;
    signalAndWait();
    m_frames[m_frameIndex].staging.clear();
}

void D3D12Renderer::transition(ID3D12GraphicsCommandList* cl, Texture& t, D3D12_RESOURCE_STATES to)
{
    if (t.state == to || !t.resource)
        return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = t.resource.Get();
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = t.state;
    b.Transition.StateAfter = to;
    cl->ResourceBarrier(1, &b);
    t.state = to;
}

void D3D12Renderer::drawFullscreen(ID3D12GraphicsCommandList* cl, ID3D12PipelineState* pso, Texture& target,
                                   uint32_t table, uint32_t drawIndex, const float* params, const float* rows,
                                   const glm::vec3* origin)
{
    transition(cl, target, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cl->OMSetRenderTargets(1, &target.rtv, FALSE, nullptr);
    const D3D12_VIEWPORT vp{0.0f, 0.0f, float(target.width), float(target.height), 0.0f, 1.0f};
    const D3D12_RECT sc{0, 0, LONG(target.width), LONG(target.height)};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sc);
    cl->SetPipelineState(pso);
    cl->SetGraphicsRootDescriptorTable(2, tableGpu(table));
    DrawConstants dc{};
    dc.index = drawIndex;
    if (origin)
        dc.origin = *origin;
    if (params)
        dc.params = {params[0], params[1], params[2], params[3]};
    if (rows) {
        for (int r = 0; r < 3; ++r)
            dc.rotationRows[r] = {rows[r * 4], rows[r * 4 + 1], rows[r * 4 + 2], rows[r * 4 + 3]};
        cl->SetGraphicsRoot32BitConstants(1, kDrawConstantCount, &dc, 0);
    } else {
        cl->SetGraphicsRoot32BitConstants(1, 8, &dc, 0);
    }
    cl->DrawInstanced(3, 1, 0, 0);
}

// ---------------------------------------------------------------------------
// The frame

void D3D12Renderer::render(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                           const CameraView& unjittered, const Environment& env, glm::ivec2 viewportSize)
{
    m_stats = {};
    compactGeometry(); // (before anything is recorded: a moved mesh is drawn from its new place this frame)
    updateTextureStreaming(); // (top mips that landed are copied in on the upload list, ahead of this frame's draws)
    const DebugViewPause debugPause(*this);
    if (!m_pictureTexture) // the overlay's picture slot is never empty (a 1x1 white until a game sets pictures)
        setOverlayPictures(1, 1, {255, 255, 255, 255});
    // Reflex / Frame Generation pacing: the CPU starts building this frame.
    streamline::renderStart();
    // DLSS Frame Generation switched on or off: Streamline loads its plugin
    // only while there is no swap chain, so the swap chain is made again.
    const bool wantFrameGen = frameGeneration > 1 && frameGenSupported && m_dlssMotionPso && m_overlayUiPso;
    if (wantFrameGen != streamline::frameGenLoaded())
        remakeSwapChain(wantFrameGen);
    // Upscaling: the scene is drawn at the render size, then upscaled into the window's back buffer.
    const glm::ivec2 displaySize = viewportSize;
    // DLSS (NVIDIA RTX): its own render size for the mode; it replaces TAA,
    // the resolution scale and the sharpening upscaler.
    uint32_t dlssW = 0, dlssH = 0;
    const bool dlss = dlssMode > 0 && dlssSupported && !m_dlssFailed && m_dlssMotionPso && displaySize.x > 0 &&
                      displaySize.y > 0 &&
                      streamline::renderSize(dlssMode, uint32_t(displaySize.x), uint32_t(displaySize.y), dlssW, dlssH);
    bool upscale = false;
    if (dlss) {
        viewportSize = glm::ivec2(int(dlssW), int(dlssH));
    } else {
        const float scale = std::clamp(renderScale, 0.5f, 1.0f);
        if (scale < 0.999f)
            viewportSize = glm::max(glm::ivec2(glm::vec2(displaySize) * scale + 0.5f), glm::ivec2(1));
        upscale = viewportSize != displaySize && m_upscalePso;
        if (!upscale)
            viewportSize = displaySize;
    }
    // DLSS needs the sub-pixel jitter even with TAA off, over more positions
    // the more it upscales (NVIDIA: 8 x (output / render)^2 Halton phases).
    m_jitterForUpscaler = dlss;
    m_jitterPhases = 8;
    if (dlss && viewportSize.x > 0) {
        const float ratio = float(displaySize.x) / float(viewportSize.x);
        m_jitterPhases = uint32_t(std::clamp(std::ceil(8.0f * ratio * ratio), 8.0f, 128.0f));
    }
    const CameraView camera = jitterCamera(unjittered, viewportSize); // temporal AA's sub-pixel shift
    static const char* const kDlssNames[] = {"DLSS off", "DLAA", "DLSS Quality", "DLSS Balanced", "DLSS Performance",
                                             "DLSS Ultra Performance"};
    m_stats.upscaler = dlss ? kDlssNames[std::clamp(dlssMode, 0, 5)] : upscale ? "TAA + upscale" : m_taa.active ? "TAA" : antiAliasing ? "FXAA" : "none";
    m_stats.renderWidth = viewportSize.x;
    m_stats.renderHeight = viewportSize.y;
    m_stats.outputWidth = displaySize.x;
    m_stats.outputHeight = displaySize.y;
    stepClock(env.time);
    {
        profile::Scope scope("render: gather");
        gatherDraws(meshes, instances);
    }
    if (viewportSize.x <= 0 || viewportSize.y <= 0) {
        flushUploads(); // minimised: nothing to draw, but don't let uploads pile up
        bonePalette.clear();
        occluders.clear();
        return;
    }

    if (shadowMapSize != m_allocatedShadowSize) {
        flushUploads();
        signalAndWait();
        createShadowMaps();
        for (bool& kept : m_cascadeKept)
            kept = false; // new, empty maps
    }
    if (uint32_t(viewportSize.x) != m_width || uint32_t(viewportSize.y) != m_height ||
        uint32_t(displaySize.x) != m_displayW || uint32_t(displaySize.y) != m_displayH || dlss != m_postAtDisplay) {
        flushUploads();
        signalAndWait();
        releaseSizeDependentTargets();
        m_postAtDisplay = dlss;
        // No generated frames across a resize (NVIDIA's rule), and a couple of
        // frames' rest after it while the new buffers settle.
        streamline::frameGenOff();
        m_frameGenCooldown = std::max(m_frameGenCooldown, 2);
        check(m_swapChain->ResizeBuffers(kFrames, UINT(displaySize.x), UINT(displaySize.y), kBackBufferFormat,
                                         m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0),
              "Resizing the swap chain");
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        createSizeDependentTargets(uint32_t(displaySize.x), uint32_t(displaySize.y), uint32_t(viewportSize.x),
                                   uint32_t(viewportSize.y));
    }

    // Frame Generation runs this frame (its plugin and its images are ready).
    const bool frameGenOn = wantFrameGen && streamline::frameGenLoaded() && m_frameGenTargets;
    const int frameGenMultiplier = frameGenOn ? std::clamp(frameGeneration, 2, std::max(frameGenMax, 2)) : 1;
    // DLSS: smoke, flames, rain and snow drawn into a layer of their own and laid
    // over DLSS's picture (see the scene pass). REDLINE_DLSS_PARTICLE_LAYER=0 keeps
    // them in the scene, for comparing on a real card.
    static const bool particleLayerWanted = [] {
        const char* e = std::getenv("REDLINE_DLSS_PARTICLE_LAYER");
        return !(e && e[0] == '0');
    }();
    const bool particleLayer = dlss && particleLayerWanted && !wireframe && m_particlePso && m_particleOverPso &&
                               m_particles.resource;
    bool particlesDrawn = false;

    Frame& frame = m_frames[m_frameIndex];
    // This frame slot's timestamps from kFrames ago are finished (its fence was waited on): turn them into pass times.
    if (m_timestampData && m_timestampCount[m_frameIndex] > 1) {
        const uint64_t* t = m_timestampData + size_t(m_frameIndex) * kMaxTimestamps;
        m_lastGpuPasses.clear();
        const double toMs = 1000.0 / double(m_timestampFrequency);
        for (uint32_t k = 1; k < m_timestampCount[m_frameIndex]; ++k)
            m_lastGpuPasses.push_back({m_timestampNames[m_frameIndex][k], t[k] >= t[k - 1] ? float(double(t[k] - t[k - 1]) * toMs) : 0.0f});
        const uint64_t first = t[0], last = t[m_timestampCount[m_frameIndex] - 1];
        m_lastGpuFrameMs = last >= first ? float(double(last - first) * toMs) : 0.0f;
    }
    m_stats.gpuPasses = m_lastGpuPasses;
    m_stats.gpuFrameMs = m_lastGpuFrameMs;
    // GPU cluster culling's counters from this slot's last frame (finished, like the timestamps).
    if (m_cullReadbackPtr && m_cullReadbackFilled[m_frameIndex]) {
        std::memcpy(m_lastCullStats.data(), m_cullReadbackPtr + size_t(m_frameIndex) * kCullStatSlots,
                    sizeof(uint32_t) * kCullStatSlots);
        m_cullReadbackFilled[m_frameIndex] = false;
    }
    m_timestampCount[m_frameIndex] = 0;
    const glm::vec3 camPos = camera.position;
    const glm::mat4& glProj = camera.projection;
    const float nearPlane = glProj[3][2] / (glProj[2][2] - 1.0f);
    const glm::vec3 forward = -glm::vec3(camera.view[0][2], camera.view[1][2], camera.view[2][2]);

    // Camera matrices, relative to the camera's position.
    glm::mat4 viewRot = camera.view;
    viewRot[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const glm::mat4 viewProjRel = reversedInfiniteProjection(glProj, nearPlane) * viewRot;
    const glm::mat4 toAbsolute = glm::translate(glm::mat4(1.0f), camPos); // relative -> world

    // --- Shadow cascades ---
    const uint32_t shadowSize = m_shadowMap.width;
    const glm::vec3 toSun = glm::normalize(env.sunDirection);
    CascadeFit fit = fitCascades(camPos, forward, glProj, nearPlane, shadowDistance, m_shadowMap.width, env.sunDirection);
    // Far cascades kept between redraws (m_cascadeKept): they use the light
    // matrix they were drawn with. REDLINE_SHADOW_EVERY_FRAME=1 redraws all five every frame.
    static const bool everyFrame = std::getenv("REDLINE_SHADOW_EVERY_FRAME") != nullptr;
    static const bool noSolidShadows = std::getenv("REDLINE_NO_SOLID_SHADOWS") != nullptr; // ShadowPS on every caster
    bool drawCascade[kCascades];
    {
        static constexpr uint32_t kEvery[kCascades] = {1, 1, 1, 2, 4};
        static constexpr uint32_t kPhase[kCascades] = {0, 0, 0, 1, 2}; // cascades 3 and 4 never on the same frame
        const glm::vec3 sunNow = glm::normalize(env.sunDirection);
        const bool sunTurned = glm::dot(sunNow, m_cascadeSun) < 0.99999f; // ~0.26 degrees
        ++m_cascadeFrame;
        for (uint32_t c = 0; c < kCascades; ++c) {
            bool draw = everyFrame || !shadowsEnabled || !m_cascadeKept[c] || sunTurned ||
                        (m_cascadeFrame % kEvery[c]) == kPhase[c];
            if (!draw) {
                // Moved by more than 1% of its width, or resized (field of view, shadow distance): redraw now.
                const glm::mat4& was = m_cascadeDrawnWith[c];
                const glm::mat4& now = fit.lightViewProj[c];
                draw = std::abs(now[0][0] - was[0][0]) > 1e-5f * std::abs(was[0][0]) ||
                       std::abs(now[3][0] - was[3][0]) > 0.02f || std::abs(now[3][1] - was[3][1]) > 0.02f ||
                       std::abs(now[3][2] - was[3][2]) > 0.02f;
            }
            drawCascade[c] = draw;
            if (draw)
                m_cascadeDrawnWith[c] = fit.lightViewProj[c];
            else
                fit.lightViewProj[c] = m_cascadeDrawnWith[c];
            m_cascadeKept[c] = shadowsEnabled;
        }
        if (shadowsEnabled && sunTurned) // (every cascade was redrawn for it)
            m_cascadeSun = sunNow;
    }
    const float* splits = fit.splits;
    const glm::mat4* lightViewProj = fit.lightViewProj;
    const float* cascadeTexel = fit.texel;

    // --- Constants ---
    FrameConstants fc{};
    fc.viewProj = viewProjRel;
    fc.invViewProj = glm::inverse(viewProjRel);
    // Temporal AA: last frame's (unjittered) view-projection, taking this frame's camera-relative positions.
    fc.prevViewProj = m_prevWorldViewProj * toAbsolute;
    const glm::mat4 worldViewProj = reversedInfiniteProjection(unjittered.projection, nearPlane) * unjittered.view;
    fc.viewProjNoJitter = worldViewProj * toAbsolute;
    for (uint32_t c = 0; c < kCascades; ++c)
        fc.lightViewProj[c] = lightViewProj[c] * toAbsolute;
    fc.cascadeSplits = {splits[0], splits[1], splits[2], splits[3]};
    fc.cascadeTexel = {cascadeTexel[0], cascadeTexel[1], cascadeTexel[2], cascadeTexel[3]};
    fc.cascadeLast = {splits[4], cascadeTexel[4], kCascadeBlend, 0.0f};
    fc.cameraPos = camPos;
    fc.sunDir = toSun;
    fc.sunIntensity = env.sunIntensity;
    fc.sunColor = env.sunColor;
    fc.ambientIntensity = env.ambientIntensity;
    fc.skyZenith = env.skyZenith;
    fc.twilight = env.twilight;
    fc.screenFx = glm::vec4(screenEffects.fringe, screenEffects.flash, screenEffects.backdrop, 0.0f);
    for (int i = 0; i < 4; ++i)
        fc.cloudStorms[i] = env.cloudStorms[i];
    fc.cloudAloft = glm::vec4(env.cloudAloft, 0.0f, 0.0f);
    fc.exposure = env.exposure * display.brightness;
    fc.skyHorizon = env.skyHorizon;
    fc.fogDensity = env.fogDensity;
    fc.groundBounce = env.groundBounce;
    fc.fogFalloff = env.fogHeightFalloff;
    fc.cameraForward = forward;
    fc.fogEnd = env.fogEnd;
    fc.time = env.time;
    fc.screenSize = {float(m_width), float(m_height)};
    fc.invScreenSize = {1.0f / float(m_width), 1.0f / float(m_height)};
    fc.shadowsEnabled = shadowsEnabled ? 1.0f : 0.0f;
    fc.shadowTexel = 1.0f / float(shadowSize);
    fc.wetness = env.wetness;
    fc.nightLights = env.nightLights;
    fc.nearPlane = nearPlane;
    fc.reflections = reflectionsEnabled ? std::clamp(reflectionStrength, 0.05f, 2.0f) : 0.0f; // > 0: screen-space reflections on, and their strength
    fc.bloomStrength = (bloomEnabled && m_bloomCount > 0) ? 0.06f : 0.0f;
    fc.aoEnabled = ambientOcclusion ? 1.0f : 0.0f;
    fc.displayAdjust = {display.gamma, display.filmGrain, float(display.colorblind), display.colorblindStrength};
    fc.cloudCover = env.cloudCover;
    fc.cloudDensity = env.cloudDensity;
    fc.aurora = env.aurora;
    fc.probeOn = m_probe.valid ? 1.0f : 0.0f;
    {
        const ColorGrade& g = env.grade;
        fc.gradeCurve = g.curve();
        fc.gradeBalance = glm::vec4(g.whiteBalance, g.saturation);
        fc.gradeShadows = glm::vec4(g.shadows, g.sCurve);
        fc.gradeHighlights = glm::vec4(g.highlights, autoExposure ? 1.0f : 0.0f);
        // Motion blur: the shutter as a fraction of a 60 fps frame, so it looks alike at any frame rate.
        // With Frame Generation each rendered frame is shown as several, so
        // its shutter is that much shorter (else the blur doubles up).
        const float perFrame = (m_frameDt > 0.0f ? (1.0f / 60.0f) / m_frameDt : 1.0f) /
                               float(frameGenOn && gameFrames ? frameGenMultiplier : 1);
        fc.cameraFx = {motionBlur ? motionBlurStrength * std::min(perFrame, 2.0f) : 0.0f,
                       48.0f * float(m_height) / 1080.0f, m_taa.motionValid ? 1.0f : 0.0f, lensEffects ? 1.0f : 0.0f};
        const DepthOfField& dof = depthOfField;
        // w: the first spare texture layer (the hand-built furniture's own arrays from there on).
        static const bool noSpare = [] { const char* v = std::getenv("REDLINE_NO_SPARE_LAYERS"); return v && *v && *v != '0'; }();
        fc.bounce = {std::max(bounceLight, 0.0f), grimeLayer >= 0 && grime > 0.0f ? float(grimeLayer) : -1.0f, grime,
                     noSpare ? 1.0e6f : float(m_firstSpareLayer)}; // (REDLINE_NO_SPARE_LAYERS: diagnosis, every layer from the main arrays)
        fc.volume = {std::max(volumetricSun, 0.0f), std::max(volumetricLamps * env.lampHaloStrength, 0.0f), volumetricReach, volumetricForward};
        fc.wind = {env.wind.x, env.wind.y, std::clamp(env.rain, 0.0f, 1.0f), float(grassLayer)};
        for (int w = 0; w < 16; ++w)
            fc.waves[w] = env.water.waves[w];
        fc.waveInfo = env.water.info;
        for (int c = 0; c < 25; ++c)
            fc.waveGrid[c] = env.water.grid[c];
        fc.waveGridInfo = env.water.gridInfo;
        fc.waveLook = env.water.look;
        fc.waveLook.z = std::clamp(env.lampHaloReach, 0.05f, 1.0f); // (z was spare): lamp halo reach, share of the light's reach
        for (int w = 0; w < 120; ++w)
            fc.wakes[w] = env.water.wakes[w];
        fc.wakeInfo = env.water.wakeInfo;
        // DLSS: sharper texture mips, as if drawn closer to the window's size.
        // NVIDIA suggests log2(render / display width) - 1 (-1.58 at Quality); on the
        // RTX 5060 Ti (12-25 stills) -1.0 looked the same after DLSS and cut the street's
        // scene pass from 4.05 to 3.21 ms, so half a mip less: log2(r / d) - 0.5.
        // REDLINE_DLSS_MIP_BIAS overrides.
        float mipBias = 0.0f;
        if (dlss) {
            mipBias = std::log2(float(m_width) / float(std::max(m_displayW, 1u))) - 0.5f;
            if (const char* mb = std::getenv("REDLINE_DLSS_MIP_BIAS"))
                mipBias = std::strtof(mb, nullptr);
        }
        // w: water on the lens for the tone map (ScreenEffects): the amount 0..1, plus 2 x the streak speed in 64 steps.
        const float lensWater = std::clamp(screenEffects.lensWater, 0.0f, 0.999f);
        const float lensPacked = lensWater > 0.0f ? lensWater + 2.0f * std::floor(std::clamp(screenEffects.lensStreak, 0.0f, 1.0f) * 63.0f + 0.5f) : 0.0f;
        fc.upscale = {std::clamp(mipBias, -3.0f, 0.0f), float(debugView), std::clamp(filmLook, 0.0f, 1.0f), lensPacked};
        prepareClouds(env, camPos, &fc.cloudMapInfo);
        prepareSmoke(camPos, &fc.smokeInfo);
        // Under DLSS the smoke volumes are laid by the composite, before DLSS (w 3), so DLSS sees them with the
        // scene. Laid after it (w 2, the old way: ParticleOverPS put them over the particle layer and DLSS's
        // picture), their half-size picture was spread over DLSS's sharpened one and drew thin dark lines round
        // every edge seen through smoke (PC 12-31, edgepc-: gone with the volumes before DLSS, nothing else
        // mattered). The particle layer still goes on after DLSS, so ParticleOverPS dims it by what the smoke
        // lets through: else puffs and steam inside a cloud the camera stood in showed in front of it, as bright
        // white blotches (PC 12-28). REDLINE_SMOKE_AFTER_DLSS=1 brings back the old order, for comparing.
        static const bool smokeAfterDlss = [] {
            const char* e = std::getenv("REDLINE_SMOKE_AFTER_DLSS");
            return e && e[0] == '1';
        }();
        if (particleLayer && fc.smokeInfo.x > 0.5f)
            fc.smokeInfo.w = smokeAfterDlss ? 2.0f : 3.0f;
        fc.storm = env.storm;
        fc.rainFx = env.rainFx;
        fc.snow = env.snow;
        fc.winter = env.winter;
        fc.wetFx = env.wetFx;
        fc.season = env.season;
        fc.summer = env.summer;
        fc.autumn = env.autumn;
        fc.greenRiver = env.greenRiver;
        fc.greenSeg = env.greenSeg;
        fc.cityGrid = env.cityGrid;
        fc.focus = {std::max(dof.focusDistance, 0.1f), dof.aperture, dof.nearScale, dof.enabled ? 1.0f : 0.0f};
    }
    {
        // REDLINE_NO_ROOM_LIGHTS=1: no lit rooms in the shaders (diagnosis, as above).
        static const bool noRooms = [] { const char* v = std::getenv("REDLINE_NO_ROOM_LIGHTS"); return v && *v && *v != '0'; }();
        const size_t n = noRooms ? 0 : std::min(indoorVolumes.size(), size_t(kMaxIndoorVolumes));
        for (size_t v = 0; v < n; ++v) {
            fc.indoorMin[v] = glm::vec4(indoorVolumes[v].box.min - camPos, 0.0f);
            fc.indoorMax[v] = glm::vec4(indoorVolumes[v].box.max - camPos, 0.0f);
            fc.indoorLight[v] = glm::vec4(indoorVolumes[v].light, 0.0f);
        }
        const size_t no = std::min(groundOccluders.size(), size_t(kMaxGroundOccluders));
        for (size_t o = 0; o < no; ++o) {
            fc.occluderA[o] = glm::vec4(groundOccluders[o].center - camPos, groundOccluders[o].yaw);
            fc.occluderB[o] = glm::vec4(groundOccluders[o].halfSize, groundOccluders[o].strength, 0.0f);
        }
        buildLightGrid(localLights, unjittered, viewportSize, camPos, m_lightGrid);
        fc.lightGrid = {float(m_lightGrid.headerRow), float(m_lightGrid.indexRow), LightGrid::sliceScale(),
                        m_lightGrid.lights > 0 ? 1.0f : 0.0f};
        packBlackouts(fc.blackout, &fc.blackoutLevel[0].x);
        fc.indoorInfo = {float(n), m_surfaceTextures[0] ? 1.0f : 0.0f, float(no), float(m_lightGrid.lights)};
        for (size_t l = 0; l < m_layerParams.size() && l < size_t(TextureLibrary::kMaxLayers); ++l)
            fc.layerParams[l] = m_layerParams[l];
        for (size_t l = 0; l < m_topMips.size() && l < size_t(TextureLibrary::kMaxLayers); ++l)
            fc.layerMinLod[l] = m_topMips[l].clamp;
    }
    std::memcpy(frame.constantsPtr, &fc, sizeof fc);
    if (dlss) {
        // The passes after DLSS see the window's size and an unjittered camera
        // (DLSS's picture has no jitter left in it).
        FrameConstants pc = fc;
        pc.screenSize = {float(m_postW), float(m_postH)};
        pc.invScreenSize = {1.0f / float(m_postW), 1.0f / float(m_postH)};
        pc.viewProj = fc.viewProjNoJitter;
        pc.invViewProj = glm::inverse(fc.viewProjNoJitter);
        pc.cameraFx.y = 48.0f * float(m_postH) / 1080.0f;
        std::memcpy(frame.constantsPtr + kPostConstantsOffset, &pc, sizeof pc);
    }

    // --- Record ---
    // The frame goes to the GPU as several command lists, in this order: the
    // pre-pass list (dynamic-mesh copies), one list per shadow cascade, the
    // reflection probe's, then the main list (scene, post, HUD). The cascades
    // and the probe are recorded on worker threads while this thread records
    // the main list; `cl` is the list this thread is recording.
    const auto recordStart = std::chrono::steady_clock::now();
    check(frame.allocator->Reset(), "Resetting the frame allocator");
    for (ComPtr<ID3D12CommandAllocator>& a : frame.recordAllocators)
        check(a->Reset(), "Resetting a frame allocator");
    ID3D12GraphicsCommandList* const mainList = m_commandList.Get();
    ID3D12GraphicsCommandList* const preList = m_recordLists[kRecordPre].Get();
    check(mainList->Reset(frame.allocator.Get(), nullptr), "Resetting the frame command list");
    check(preList->Reset(frame.recordAllocators[kRecordPre].Get(), nullptr), "Resetting the pre-pass command list");
    ID3D12GraphicsCommandList* cl = preList;
    ID3D12DescriptorHeap* heaps[] = {m_srvHeap.Get()};

    // --- What to draw: per pass, the visible draws grouped into instanced batches ---
    m_records.clear();
    m_batches.clear();
    size_t cascadeBatches[kCascades + 1] = {};
    for (uint32_t c = 0; c < kCascades; ++c) {
        cascadeBatches[c] = m_batches.size();
        if (!shadowsEnabled || !drawCascade[c])
            continue;
        pickCascadeCasters(fit, c, m_picked);
        // Clusters: only the pieces inside this cascade's box cast (shadows have no back faces to skip).
        ClusterPass shadowClusters;
        shadowClusters.view.frustum = Frustum(fit.lightViewProj[c]);
        shadowClusters.view.ignoreNear = true;
        m_clusterPass = &shadowClusters;
        batchDraws(m_picked, camPos, camPos, m_records, m_batches);
        m_clusterPass = nullptr;
    }
    cascadeBatches[kCascades] = m_batches.size();
    if (shadowsEnabled)
        logCascadeCasters(fit);
    for (uint32_t c = 0; c < kCascades; ++c)
        for (size_t b = cascadeBatches[c]; b < cascadeBatches[c + 1]; ++b) {
            const size_t t = batchTriangles(m_batches[b]);
            m_stats.shadowTriangles += t;
            if (c < 4)
                m_stats.cascadeTriangles[c] += t;
        }
    const size_t sceneBegin = m_batches.size();
    std::vector<std::pair<float, uint32_t>> glass;
    {
        const Frustum cameraFrustum(camera.projection * camera.view);
        const bool occlusion = prepareOcclusion(camera);
        m_picked.clear();
        for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
            const DrawEntry& d = m_draws[i];
            if (d.coarseOnly || d.shadowProxy)
                continue;
            if (!cameraFrustum.intersects(d.bounds)) {
                ++m_stats.meshesCulled;
                continue;
            }
            if (occlusion && hiddenByOccluders(d))
                continue;
            ++m_stats.meshesDrawn;
            m_stats.triangles += d.mesh->triangleCount();
            if (isGlassDraw(d.params)) {
                const glm::vec3 c = (d.bounds.min + d.bounds.max) * 0.5f - camera.position;
                glass.push_back({isShimmerDraw(d.params) ? 3.0e38f : glm::dot(c, c), i}); // (shimmer first: isShimmerDraw)
                continue;
            }
            m_picked.push_back(i);
        }
        // Clusters: skip the pieces off screen, facing away or behind the occluders.
        ClusterPass mainClusters;
        mainClusters.view.frustum = cameraFrustum;
        mainClusters.view.cones = !wireframe;
        mainClusters.view.camera = camera.position;
        mainClusters.view.occlusion = occlusion ? &m_occlusion : nullptr;
        mainClusters.main = true;
        // Virtual geometry G2: the graphics card culls them instead (two-pass Hi-Z, below).
        mainClusters.gpu = gpuCulling && clusterCulling && !wireframe && m_cullEarlyPso && m_drawIndexedSignature;
        m_clusterPass = &mainClusters;
        batchDraws(m_picked, camPos, camPos, m_records, m_batches);
        m_clusterPass = nullptr;
    }
    const size_t glassBegin = m_batches.size();
    // See-through glass: farthest first, one at a time (blending needs the order).
    std::sort(glass.begin(), glass.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    // Under DLSS, smoke, flames, rain and snow after the glass, into their own layer
    // (see the scene pass), each lot still farthest first.
    size_t particleBegin = glassBegin + glass.size();
    if (particleLayer) {
        const auto split = std::stable_partition(glass.begin(), glass.end(),
                                                 [&](const auto& g) { return !isParticleDraw(m_draws[g.second].params); });
        particleBegin = glassBegin + size_t(split - glass.begin());
    }
    for (const auto& g : glass) {
        m_batches.push_back({m_draws[g.second].mesh, uint32_t(m_records.size()), 1});
        m_records.push_back(instanceRecord(m_draws[g.second], camPos));
        ++m_stats.drawCalls;
    }
    // Scene probe faces (reflections): each face's draws, batched like the main pass.
    const size_t probeBegin = m_batches.size();
    std::vector<int> probeFaces;
    planProbeFaces(camPos, probeFaces);
    {
        // The probe is off from a cut until its last face is in (a couple a frame): the constants went up
        // above, before the faces were planned, so this frame's answer goes in now.
        const float probeOn = m_probe.valid ? 1.0f : 0.0f;
        std::memcpy(frame.constantsPtr + offsetof(FrameConstants, probeOn), &probeOn, sizeof probeOn);
    }
    static const bool probeClusterCulling = std::getenv("REDLINE_NO_PROBE_CLUSTERS") == nullptr; // to compare
    if (wireframe)
        probeFaces.clear();
    std::vector<size_t> probeEnds;
    for (int f : probeFaces) {
        m_picked.clear();
        pickProbeDraws(f, camPos, m_picked);
        // Clusters: only the pieces of a mesh inside this face's 90-degree view. Without
        // this, the chunks round the camera (which every face sees a corner of) were
        // drawn whole into all six faces: 18.9 ms for 1.7 M triangles on vvslov's RTX.
        ClusterPass probeClusters;
        probeClusters.view.frustum = Frustum(probeProjection() * glm::translate(probeView(f), -camPos));
        probeClusters.probe = true;
        m_clusterPass = probeClusterCulling ? &probeClusters : nullptr;
        batchDraws(m_picked, camPos, camPos, m_records, m_batches);
        m_clusterPass = nullptr;
        probeEnds.push_back(m_batches.size());
    }
    // Upload the records (grow this frame's buffer if needed: the GPU finished with this frame slot before render()).
    const size_t recordBytes = std::max<size_t>(m_records.size(), 1) * sizeof(InstanceRecord);
    if (recordBytes > frame.instanceBytes) {
        if (frame.instances)
            retire(std::move(frame.instances));
        const size_t capacity = std::max<size_t>(recordBytes * 3 / 2, 512 * 1024);
        const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC bd = bufferDesc(capacity);
        check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                nullptr, IID_PPV_ARGS(&frame.instances)),
              "Creating the instance buffer");
        const D3D12_RANGE noRead{0, 0};
        check(frame.instances->Map(0, &noRead, reinterpret_cast<void**>(&frame.instancesPtr)), "Mapping the instance buffer");
        frame.instanceBytes = capacity;
    }
    if (!m_records.empty())
        std::memcpy(frame.instancesPtr, m_records.data(), m_records.size() * sizeof(InstanceRecord));
    // Virtual geometry G2: the main pass's meshes whose clusters the GPU culls.
    // Each gets a run of draw slots (one per cluster) and of retest slots.
    m_cullJobs.clear();
    uint64_t cullSlots = 0;
    for (size_t b = sceneBegin; b < glassBegin; ++b) {
        const DrawBatch& batch = m_batches[b];
        if (!batch.gpuClusters)
            continue;
        const auto* gm = static_cast<const D3D12Mesh*>(batch.mesh->gpu());
        if (!gm || !gm->clusterAddress) {
            m_batches[b].gpuClusters = false; // no clusters in video memory: drawn whole
            continue;
        }
        m_cullJobs.push_back({gm, uint32_t(b), uint32_t(cullSlots)});
        cullSlots += gm->clusterCount;
    }
    const bool gpuCull = !m_cullJobs.empty();
    if (gpuCull) {
        ensureUavBuffer(m_cullArgs, m_cullArgsBytes, cullSlots * sizeof(D3D12_DRAW_INDEXED_ARGUMENTS), "Creating the cluster draw buffer");
        ensureUavBuffer(m_cullRetest, m_cullRetestBytes, cullSlots * sizeof(uint32_t), "Creating the cluster retest buffer");
        ensureUavBuffer(m_cullCounters, m_cullCounterBytes, (kCullStatSlots + 3 * m_cullJobs.size()) * sizeof(uint32_t),
                        "Creating the cluster counters");
        // The depth pyramid: level 0 is half the render size (rounded up), down to 1x1.
        if (m_hizW != m_width || m_hizH != m_height || !m_hiz) {
            uint64_t texels = 0;
            for (uint32_t w = (m_width + 1) / 2, h = (m_height + 1) / 2;; w = (w + 1) / 2, h = (h + 1) / 2) {
                texels += uint64_t(w) * h;
                if (w == 1 && h == 1)
                    break;
            }
            ensureUavBuffer(m_hiz, m_hizBytes, texels * sizeof(float), "Creating the depth pyramid");
            m_hizW = m_width;
            m_hizH = m_height;
            m_hizValid = false;
        }
        m_stats.gpuClustersTested = m_lastCullStats[0];
        m_stats.gpuClustersOffScreen = m_lastCullStats[1];
        m_stats.gpuClustersBackface = m_lastCullStats[2];
        m_stats.gpuClustersEarly = m_lastCullStats[4];
        m_stats.gpuClustersLate = m_lastCullStats[5];
        m_stats.gpuClustersOccluded = m_lastCullStats[6];
        m_stats.gpuClusterTriangles = m_lastCullStats[7];
        m_stats.triangles += m_lastCullStats[7];
    } else {
        m_hizValid = false; // not built this frame: next frame's pass 1 must not trust it
    }
    // The bone palette for skinned meshes (always bound: the root signature wants a buffer).
    const size_t paletteBytes = std::max<size_t>(bonePalette.size(), 4) * sizeof(glm::vec4);
    if (paletteBytes > frame.boneBytes) {
        if (frame.bones)
            retire(std::move(frame.bones));
        const size_t capacity = std::max<size_t>(paletteBytes * 3 / 2, 256 * 1024);
        const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC bd = bufferDesc(capacity);
        check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                nullptr, IID_PPV_ARGS(&frame.bones)),
              "Creating the bone buffer");
        const D3D12_RANGE noRead{0, 0};
        check(frame.bones->Map(0, &noRead, reinterpret_cast<void**>(&frame.bonesPtr)), "Mapping the bone buffer");
        frame.boneBytes = capacity;
    }
    if (!bonePalette.empty())
        std::memcpy(frame.bonesPtr, bonePalette.data(), bonePalette.size() * sizeof(glm::vec4));
    bonePalette.clear();
    // The clustered light grid (always bound, like the bones).
    const size_t gridBytes = std::max<size_t>(m_lightGrid.rows.size(), 4) * sizeof(glm::uvec4);
    if (gridBytes > frame.lightGridBytes) {
        if (frame.lightGrid)
            retire(std::move(frame.lightGrid));
        const size_t capacity = std::max<size_t>(gridBytes * 3 / 2, 256 * 1024);
        const D3D12_HEAP_PROPERTIES up = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC bd = bufferDesc(capacity);
        check(m_device->CreateCommittedResource(&up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                nullptr, IID_PPV_ARGS(&frame.lightGrid)),
              "Creating the light grid buffer");
        const D3D12_RANGE noRead{0, 0};
        check(frame.lightGrid->Map(0, &noRead, reinterpret_cast<void**>(&frame.lightGridPtr)),
              "Mapping the light grid buffer");
        frame.lightGridBytes = capacity;
    }
    if (!m_lightGrid.rows.empty())
        std::memcpy(frame.lightGridPtr, m_lightGrid.rows.data(), m_lightGrid.rows.size() * sizeof(glm::uvec4));

    // What every list starts with (nothing carries over from one command list to the next).
    auto bindFrame = [&](ID3D12GraphicsCommandList* l) {
        l->SetDescriptorHeaps(1, heaps);
        l->SetGraphicsRootSignature(m_rootSignature.Get());
        l->SetGraphicsRootConstantBufferView(0, frame.constants->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(3, frame.bones->GetGPUVirtualAddress());
        l->SetGraphicsRootShaderResourceView(4, frame.lightGrid->GetGPUVirtualAddress());
        l->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    };
    bindFrame(preList);
    bindFrame(mainList);

    D3D12_VERTEX_BUFFER_VIEW instanceView{};
    instanceView.BufferLocation = frame.instances->GetGPUVirtualAddress();
    instanceView.SizeInBytes = UINT(frame.instanceBytes);
    instanceView.StrideInBytes = sizeof(InstanceRecord);

    auto passConstants = [&](ID3D12GraphicsCommandList* cl, uint32_t index) {
        DrawConstants dc{};
        dc.index = index;
        cl->SetGraphicsRoot32BitConstants(1, kDrawConstantCount, &dc, 0);
        cl->IASetVertexBuffers(1, 1, &instanceView);
    };
    // Draws batches [begin, end) into list `cl` (any thread: only reads the
    // batches); the skinned ones (after the rest) with the skinned pipeline.
    // Shadow cascades pass solidPso: meshes without leaf or hair cards switch to it from the bound (cut-out) pipeline.
    // vrs: the scene pass with a shading-rate image bound: each draw asks for 2x2 (the image
    // decides) or, for people and cut-out surfaces, 1x1.
    auto drawBatches = [&](ID3D12GraphicsCommandList* cl, size_t begin, size_t end, ID3D12PipelineState* skinnedPso,
                           ID3D12PipelineState* solidPso = nullptr, ID3D12PipelineState* cutoutPso = nullptr,
                           ID3D12GraphicsCommandList5* vrs = nullptr) {
        bool skinning = false, moving = false;
        int rate = -1; // the draw rate set last (-1: not yet)
        const D3D12_SHADING_RATE_COMBINER vrsMin[2] = {D3D12_SHADING_RATE_COMBINER_PASSTHROUGH,
                                                       D3D12_SHADING_RATE_COMBINER_MIN};
        ID3D12PipelineState* bound = cutoutPso;
        for (size_t b = begin; b < end; ++b) {
            const DrawBatch& batch = m_batches[b];
            if (batch.gpuClusters)
                continue; // drawn by drawCulledClusters (GPU culling)
            const auto* gm = static_cast<const D3D12Mesh*>(batch.mesh->gpu());
            if (batch.skinned != skinning) {
                if (!skinnedPso || !gm->skinView.SizeInBytes)
                    continue;
                skinning = true;
                cl->SetPipelineState(skinnedPso);
            }
            if (!skinning && solidPso && cutoutPso) {
                ID3D12PipelineState* want = gm->shadowCutout ? cutoutPso : solidPso;
                if (want != bound) {
                    cl->SetPipelineState(want);
                    bound = want;
                }
            }
            if (vrs) {
                // (dynamic vertices: the CPU-skinned people, Teo among them, and crumpled cars)
                const int want = (skinning || gm->shadowCutout || gm->dynamicVertices) ? 0 : 1;
                if (want != rate) {
                    vrs->RSSetShadingRate(want ? D3D12_SHADING_RATE_2X2 : D3D12_SHADING_RATE_1X1, vrsMin);
                    rate = want;
                }
            }
            if (skinning)
                cl->IASetVertexBuffers(2, 1, &gm->skinView);
            const D3D12_VERTEX_BUFFER_VIEW moved = gm->motionView();
            if (moving || moved.SizeInBytes)
                cl->IASetVertexBuffers(3, 1, &moved); // empty after one that had it: back to no motion
            moving = moved.SizeInBytes != 0;
            cl->IASetVertexBuffers(0, 1, &gm->vbv);
            cl->IASetIndexBuffer(&gm->ibv);
            if (batch.rangeCount == 0) {
                cl->DrawIndexedInstanced(gm->indexCount, batch.count, 0, 0, batch.first);
            } else { // clusters: only the runs of the index buffer that show
                for (uint32_t r = 0; r < batch.rangeCount; ++r) {
                    const IndexRange& range = m_ranges[batch.firstRange + r];
                    cl->DrawIndexedInstanced(range.count, 1, range.first, 0, batch.first);
                }
            }
        }
        if (moving)
            cl->IASetVertexBuffers(3, 1, nullptr);
    };

    // GPU timestamps: one after each pass (named for the pass it ends). Slots
    // are numbered in GPU order, so a side list's stamps are reserved here, on
    // this thread, and written by whoever records that list.
    constexpr uint32_t kNoStamp = ~0u;
    auto reserveStamp = [&](const char* name) -> uint32_t {
        uint32_t& n = m_timestampCount[m_frameIndex];
        if (!m_timestamps || n >= kMaxTimestamps)
            return kNoStamp;
        m_timestampNames[m_frameIndex][n] = name;
        return n++;
    };
    auto stampAt = [&](ID3D12GraphicsCommandList* l, uint32_t slot) {
        if (slot != kNoStamp)
            l->EndQuery(m_timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, m_frameIndex * kMaxTimestamps + slot);
    };
    auto stamp = [&](const char* name) { stampAt(cl, reserveStamp(name)); };
    stamp("start");

    // Dynamic meshes changed since last frame: into video memory, once, before any pass reads them.
    if (!m_dirtyMeshes.empty()) {
        std::vector<D3D12_RESOURCE_BARRIER> barriers(m_dirtyMeshes.size());
        for (size_t k = 0; k < m_dirtyMeshes.size(); ++k) {
            D3D12_RESOURCE_BARRIER& b = barriers[k];
            b = {};
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource = m_dirtyMeshes[k]->gpuVertices.Get();
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        }
        cl->ResourceBarrier(UINT(barriers.size()), barriers.data());
        for (D3D12Mesh* m : m_dirtyMeshes)
            cl->CopyBufferRegion(m->gpuVertices.Get(), 0, m->dynamicVertices.Get(), uint64_t(m->dirtySlot) * m->dynamicSlotBytes,
                                 m->vertexBytes);
        for (D3D12_RESOURCE_BARRIER& b : barriers)
            std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        cl->ResourceBarrier(UINT(barriers.size()), barriers.data());
        m_dirtyMeshes.clear();
    }

    // 0) Cloud shadows (clouds C2): every sunlit pass below reads them (slot 15).
    drawCloudShadow(cl);
    if (m_cloudShadowDrawn && m_cloudsDrawn)
        stamp("cloud shadows");
    // 1) Shadows: each cascade on its own list (recorded on a worker).
    transition(cl, m_shadowMap, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    const uint32_t shadowStamp = reserveStamp("shadows");
    const uint32_t probeStamp = probeFaces.empty() ? kNoStamp : reserveStamp("reflection probe");
    check(preList->Close(), "Closing the pre-pass command list");
    auto recordCascade = [&](uint32_t c) {
        ID3D12GraphicsCommandList* l = m_recordLists[kRecordCascade0 + c].Get();
        check(l->Reset(frame.recordAllocators[kRecordCascade0 + c].Get(), nullptr), "Resetting a shadow command list");
        bindFrame(l);
        const D3D12_VIEWPORT vp{0.0f, 0.0f, float(shadowSize), float(shadowSize), 0.0f, 1.0f};
        const D3D12_RECT sc{0, 0, LONG(shadowSize), LONG(shadowSize)};
        l->RSSetViewports(1, &vp);
        l->RSSetScissorRects(1, &sc);
        l->SetGraphicsRootDescriptorTable(2, tableGpu(T_SHADOW));
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHandle(DSV_SHADOW0 + c);
        if (!shadowsEnabled || drawCascade[c])
            l->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        if (shadowsEnabled && drawCascade[c]) { // (a kept cascade still holds what it drew)
            l->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
            l->SetPipelineState(m_shadowPso.Get());
            passConstants(l, c);
            drawBatches(l, cascadeBatches[c], cascadeBatches[c + 1], m_shadowSkinnedPso.Get(),
                        noSolidShadows ? nullptr : m_shadowOpaquePso.Get(), m_shadowPso.Get());
        }
        check(l->Close(), "Closing a shadow command list");
    };

    // 1b) Scene probe faces (reflections): sky, the scene, then the face's mips. Its own list, after the cascades.
    auto recordProbe = [&] {
        ID3D12GraphicsCommandList* pl = m_recordLists[kRecordProbe].Get();
        check(pl->Reset(frame.recordAllocators[kRecordProbe].Get(), nullptr), "Resetting the probe command list");
        bindFrame(pl);
        stampAt(pl, shadowStamp); // the cascades end here
        auto probeBarrier = [&](uint32_t face, uint32_t mip, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
            D3D12_RESOURCE_BARRIER b{};
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource = m_probeImage.resource.Get();
            b.Transition.Subresource = mip + face * uint32_t(kProbeMips);
            b.Transition.StateBefore = from;
            b.Transition.StateAfter = to;
            pl->ResourceBarrier(1, &b);
        };
        const glm::mat4 probeProj = reversedInfiniteProjection(probeProjection(), 0.3f);
        transition(pl, m_probeDepth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        for (size_t k = 0; k < probeFaces.size(); ++k) {
            const uint32_t f = uint32_t(probeFaces[k]);
            for (uint32_t m = 0; m < uint32_t(kProbeMips); ++m)
                probeBarrier(f, m, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHandle(RTV_PROBE0 + f * kProbeMips);
            pl->ClearDepthStencilView(m_probeDepth.rtv, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
            const D3D12_VIEWPORT vp{0.0f, 0.0f, float(kProbeSize), float(kProbeSize), 0.0f, 1.0f};
            const D3D12_RECT sc{0, 0, LONG(kProbeSize), LONG(kProbeSize)};
            pl->RSSetViewports(1, &vp);
            pl->RSSetScissorRects(1, &sc);
            pl->SetGraphicsRootDescriptorTable(2, tableGpu(T_LIT));
            // The sky.
            pl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            pl->SetPipelineState(m_probeSkyPso.Get());
            DrawConstants dc{};
            dc.params = glm::vec4(kProbeFaces[f].forward, 0.0f);
            dc.rotationRows[0] = glm::vec4(kProbeFaces[f].up, 0.0f);
            pl->SetGraphicsRoot32BitConstants(1, kDrawConstantCount, &dc, 0);
            pl->DrawInstanced(3, 1, 0, 0);
            // The scene: the face's view-projection (camera-relative), row by row, in the draw constants.
            const glm::mat4 vpm = probeProj * probeView(int(f));
            glm::vec4 rows[4];
            for (int r = 0; r < 4; ++r)
                rows[r] = {vpm[0][r], vpm[1][r], vpm[2][r], vpm[3][r]};
            dc = {};
            dc.params = rows[0];
            dc.rotationRows[0] = rows[1];
            dc.rotationRows[1] = rows[2];
            dc.rotationRows[2] = rows[3];
            pl->OMSetRenderTargets(1, &rtv, FALSE, &m_probeDepth.rtv);
            pl->SetPipelineState(m_probePso.Get());
            pl->SetGraphicsRoot32BitConstants(1, kDrawConstantCount, &dc, 0);
            pl->IASetVertexBuffers(1, 1, &instanceView);
            drawBatches(pl, k == 0 ? probeBegin : probeEnds[k - 1], probeEnds[k], nullptr);
            // Mips: each level from the one above.
            pl->SetPipelineState(m_probeDownPso.Get());
            for (uint32_t m = 1; m < uint32_t(kProbeMips); ++m) {
                probeBarrier(f, m - 1, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                const uint32_t size = uint32_t(kProbeSize) >> m;
                const D3D12_VIEWPORT mvp{0.0f, 0.0f, float(size), float(size), 0.0f, 1.0f};
                const D3D12_RECT msc{0, 0, LONG(size), LONG(size)};
                pl->RSSetViewports(1, &mvp);
                pl->RSSetScissorRects(1, &msc);
                const D3D12_CPU_DESCRIPTOR_HANDLE mrtv = rtvHandle(RTV_PROBE0 + f * kProbeMips + m);
                pl->OMSetRenderTargets(1, &mrtv, FALSE, nullptr);
                pl->SetGraphicsRootDescriptorTable(2, tableGpu(T_PROBE_DOWN + f * (kProbeMips - 1) + m - 1));
                pl->DrawInstanced(3, 1, 0, 0);
            }
            probeBarrier(f, uint32_t(kProbeMips) - 1, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }

        stampAt(pl, probeStamp);
        check(pl->Close(), "Closing the probe command list");
    };

    redline::TaskGroup sideLists;
    for (uint32_t c = 0; c < kCascades; ++c) {
        if (m_parallelRecording)
            sideLists.run([&recordCascade, c] { recordCascade(c); });
        else
            recordCascade(c);
    }
    if (!probeFaces.empty()) {
        if (m_parallelRecording)
            sideLists.run(recordProbe);
        else
            recordProbe();
    }

    // The main list, from here on. Its first commands run after the side lists'.
    cl = mainList;
    if (probeFaces.empty())
        stampAt(cl, shadowStamp);
    transition(cl, m_shadowMap, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    // 2) Scene. Virtual geometry G2 first: the GPU culls the clusters of the
    // big static meshes (pass 1 against last frame's depth pyramid).
    auto bufferBarrier = [&](ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = r;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = from;
        b.Transition.StateAfter = to;
        cl->ResourceBarrier(1, &b);
    };
    auto uavBarrier = [&](ID3D12Resource* r) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        b.UAV.pResource = r;
        cl->ResourceBarrier(1, &b);
    };
    auto cullSetup = [&] {
        cl->SetComputeRootSignature(m_cullRootSignature.Get());
        cl->SetComputeRootConstantBufferView(0, frame.constants->GetGPUVirtualAddress());
        cl->SetComputeRootShaderResourceView(2, m_cullJobs.front().mesh->clusterAddress);
        cl->SetComputeRootUnorderedAccessView(3, m_cullArgs->GetGPUVirtualAddress());
        cl->SetComputeRootUnorderedAccessView(4, m_cullCounters->GetGPUVirtualAddress());
        cl->SetComputeRootUnorderedAccessView(5, m_cullRetest->GetGPUVirtualAddress());
        cl->SetComputeRootUnorderedAccessView(6, m_hiz->GetGPUVirtualAddress());
        cl->SetComputeRootDescriptorTable(7, tableGpu(T_SSAO)); // slot 1 = the scene depth
    };
    // Per mesh: its rotation rows + camera-relative origin (its instance record), its slots, flags.
    auto dispatchJobs = [&](ID3D12PipelineState* pso) {
        cl->SetPipelineState(pso);
        for (uint32_t k = 0; k < uint32_t(m_cullJobs.size()); ++k) {
            const CullJob& j = m_cullJobs[k];
            const InstanceRecord& r = m_records[m_batches[j.batch].first];
            uint32_t c[20] = {};
            std::memcpy(c, r.rows, sizeof r.rows);
            float scale = 0.0f;
            for (int col = 0; col < 3; ++col)
                scale = std::max(scale, glm::length(glm::vec3(r.rows[0][col], r.rows[1][col], r.rows[2][col])));
            c[12] = j.mesh->clusterCount;
            c[13] = j.argsBase;
            c[14] = k;
            c[15] = m_batches[j.batch].first;
            c[16] = (m_hizValid ? 1u : 0u) | 2u; // 1: last frame's pyramid holds; 2: skip clusters facing away
            c[17] = uint32_t(m_cullJobs.size());
            c[18] = (m_hizW & 0xFFFFu) | (m_hizH << 16);
            std::memcpy(&c[19], &scale, sizeof scale);
            cl->SetComputeRoot32BitConstants(1, 20, c, 0);
            cl->SetComputeRootShaderResourceView(2, j.mesh->clusterAddress);
            cl->Dispatch((j.mesh->clusterCount + 63) / 64, 1, 1);
        }
    };
    m_computeRecorded = false;
    if (gpuCull) {
        // On the compute queue when there is one (async compute: it overlaps
        // the shadow cascades on the GPU), else here in the main list. Pass 1
        // only reads the clusters and last frame's pyramid (no textures), so
        // everything it touches is a buffer the compute queue may use.
        ID3D12GraphicsCommandList* const graphicsList = cl;
        if (m_computeQueue) {
            check(frame.computeAllocator->Reset(), "Resetting the compute allocator");
            check(m_computeList->Reset(frame.computeAllocator.Get(), nullptr), "Resetting the compute command list");
            m_computeList->SetDescriptorHeaps(1, heaps);
            cl = m_computeList.Get(); // (the cull helpers record into `cl`)
        }
        cullSetup();
        const uint32_t counters = kCullStatSlots + 3 * uint32_t(m_cullJobs.size());
        uint32_t c[20] = {counters};
        cl->SetPipelineState(m_cullClearPso.Get());
        cl->SetComputeRoot32BitConstants(1, 20, c, 0);
        cl->Dispatch((counters + 63) / 64, 1, 1);
        uavBarrier(m_cullCounters.Get());
        dispatchJobs(m_cullEarlyPso.Get());
        bufferBarrier(m_cullArgs.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
        bufferBarrier(m_cullCounters.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
        if (m_computeQueue) {
            check(m_computeList->Close(), "Closing the compute command list");
            m_computeRecorded = true;
            cl = graphicsList;
        } else {
            stamp("cluster cull");
        }
    }
    // Rates per draw: the image decides (MIN of the draw's rate and the image's), except people
    // and cut-out surfaces, which ask for 1x1.
    const D3D12_SHADING_RATE_COMBINER vrsCombiners[2] = {D3D12_SHADING_RATE_COMBINER_PASSTHROUGH,
                                                         D3D12_SHADING_RATE_COMBINER_MIN};
    // The kept clusters' draws: countBase 0 = pass 1, m_cullJobs.size() = pass 2.
    auto drawCulledClusters = [&](uint32_t countBase, ID3D12GraphicsCommandList5* vrs) {
        cl->SetPipelineState(m_litPso.Get());
        for (uint32_t k = 0; k < uint32_t(m_cullJobs.size()); ++k) {
            const CullJob& j = m_cullJobs[k];
            if (vrs)
                vrs->RSSetShadingRate(j.mesh->shadowCutout ? D3D12_SHADING_RATE_1X1 : D3D12_SHADING_RATE_2X2, vrsCombiners);
            cl->IASetVertexBuffers(0, 1, &j.mesh->vbv);
            cl->IASetIndexBuffer(&j.mesh->ibv);
            cl->ExecuteIndirect(m_drawIndexedSignature.Get(), j.mesh->clusterCount, m_cullArgs.Get(),
                                uint64_t(j.argsBase) * sizeof(D3D12_DRAW_INDEXED_ARGUMENTS), m_cullCounters.Get(),
                                uint64_t(kCullStatSlots + countBase + k) * sizeof(uint32_t));
        }
    };
    // Variable rate shading: this frame's shading-rate image from last frame's picture and motion
    // (read here, before the scene pass clears the motion and the composite is drawn again).
    const bool vrsOn = m_vrsPso && m_vrsImage && variableRateShading && !wireframe && m_commandList5 && cl == mainList;
    bool vrsBound = false;
    if (vrsOn && m_vrsHistory) {
        cl->SetComputeRootSignature(m_cullRootSignature.Get());
        cl->SetComputeRootConstantBufferView(0, frame.constants->GetGPUVirtualAddress());
        transition(cl, m_composite, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        transition(cl, m_motion, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        cl->SetComputeRootDescriptorTable(7, tableGpu(T_MOTION_BLUR)); // t0 composite, t1 depth, t2 motion
        bufferBarrier(m_vrsRates.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); // (buffers decay to common)
        cl->SetComputeRootUnorderedAccessView(3, m_vrsRates->GetGPUVirtualAddress());
        uint32_t c[20] = {m_vrsTilesX, m_vrsTilesY, m_vrsTile, m_vrsRowPitch};
        std::memcpy(&c[4], &m_vrsThreshold, 4);
        std::memcpy(&c[5], &m_vrsFastPx, 4);
        c[6] = m_width;
        c[7] = m_height;
        cl->SetComputeRoot32BitConstants(1, 20, c, 0);
        cl->SetPipelineState(m_vrsPso.Get());
        const uint32_t threads = (m_vrsTilesX + 3) / 4 * m_vrsTilesY;
        cl->Dispatch((threads + 63) / 64, 1, 1);
        bufferBarrier(m_vrsRates.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_RESOURCE_BARRIER ib{};
        ib.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        ib.Transition.pResource = m_vrsImage.Get();
        ib.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        if (m_vrsImageState != D3D12_RESOURCE_STATE_COPY_DEST) {
            ib.Transition.StateBefore = m_vrsImageState;
            ib.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            cl->ResourceBarrier(1, &ib);
        }
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = m_vrsImage.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        src.pResource = m_vrsRates.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint = {DXGI_FORMAT_R8_UINT, m_vrsTilesX, m_vrsTilesY, 1, m_vrsRowPitch};
        cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        ib.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        ib.Transition.StateAfter = D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE;
        cl->ResourceBarrier(1, &ib);
        m_vrsImageState = D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE;
        vrsBound = true;
    }
    ID3D12GraphicsCommandList5* const vrsList = vrsBound ? m_commandList5.Get() : nullptr;
    transition(cl, m_sceneColor, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_surface, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_ambient, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_motion, D3D12_RESOURCE_STATE_RENDER_TARGET);
    transition(cl, m_depth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    if (vrsList) {
        vrsList->RSSetShadingRate(D3D12_SHADING_RATE_2X2, vrsCombiners);
        vrsList->RSSetShadingRateImage(m_vrsImage.Get());
    }
    m_stats.variableRateShading = vrsBound;
    {
        const float black[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        // (alpha 1: where no solid surface is drawn, the sky, the composite reads in alpha how much of
        // the sky still shows past the smoke and glass drawn over it; at 0 smoke over the sky vanished)
        const float clearColour[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        cl->ClearRenderTargetView(m_sceneColor.rtv, clearColour, 0, nullptr);
        cl->ClearRenderTargetView(m_surface.rtv, black, 0, nullptr);
        cl->ClearRenderTargetView(m_ambient.rtv, black, 0, nullptr);
        cl->ClearRenderTargetView(m_motion.rtv, black, 0, nullptr);
        cl->ClearDepthStencilView(m_depth.rtv, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
        const D3D12_CPU_DESCRIPTOR_HANDLE rtvs[] = {m_sceneColor.rtv, m_surface.rtv, m_ambient.rtv, m_motion.rtv};
        cl->OMSetRenderTargets(4, rtvs, FALSE, &m_depth.rtv);
        const D3D12_VIEWPORT vp{0.0f, 0.0f, float(m_width), float(m_height), 0.0f, 1.0f};
        const D3D12_RECT sc{0, 0, LONG(m_width), LONG(m_height)};
        cl->RSSetViewports(1, &vp);
        cl->RSSetScissorRects(1, &sc);
        cl->SetPipelineState(wireframe ? m_litWirePso.Get() : m_litPso.Get());
        cl->SetGraphicsRootDescriptorTable(2, tableGpu(T_LIT));
        passConstants(cl, 0);
        drawBatches(cl, sceneBegin, glassBegin, wireframe ? nullptr : m_litSkinnedPso.Get(), nullptr, nullptr, vrsList);
        if (gpuCull) {
            // Pass 1's clusters, then this frame's depth pyramid from everything drawn so far.
            drawCulledClusters(0, vrsList);
            transition(cl, m_depth, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            bufferBarrier(m_cullArgs.Get(), D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            bufferBarrier(m_cullCounters.Get(), D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            cullSetup();
            uavBarrier(m_hiz.Get()); // pass 1 read last frame's pyramid: done before it is overwritten
            uint32_t srcW = m_width, srcH = m_height, offset = 0;
            for (bool first = true;; first = false) {
                const uint32_t dstW = (srcW + 1) / 2, dstH = (srcH + 1) / 2;
                const uint32_t dstOffset = first ? 0 : offset + srcW * srcH;
                uint32_t c[20] = {srcW, srcH, offset, dstOffset};
                cl->SetPipelineState(first ? m_hizFirstPso.Get() : m_hizDownPso.Get());
                cl->SetComputeRoot32BitConstants(1, 20, c, 0);
                cl->Dispatch((dstW + 7) / 8, (dstH + 7) / 8, 1);
                uavBarrier(m_hiz.Get());
                if (dstW == 1 && dstH == 1)
                    break;
                srcW = dstW;
                srcH = dstH;
                offset = dstOffset;
            }
            transition(cl, m_depth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
            // Pass 2: what pass 1 thought hidden, against this frame's pyramid.
            uavBarrier(m_cullRetest.Get());
            dispatchJobs(m_cullLatePso.Get());
            bufferBarrier(m_cullArgs.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
            bufferBarrier(m_cullCounters.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
            drawCulledClusters(uint32_t(m_cullJobs.size()), vrsList);
            m_hizValid = true;
        }
        // The solid world is done: glass, flames, smoke and everything after at full rate.
        if (vrsList) {
            vrsList->RSSetShadingRateImage(nullptr);
            vrsList->RSSetShadingRate(D3D12_SHADING_RATE_1X1, nullptr);
        }
        // See-through glass last, farthest first (up to probeBegin: the probe faces' solid draws come after it).
        // (the soft depth and scene copies serve the glass and the flames in the particle layer alike)
        if (glassBegin < probeBegin && m_glassPso && !wireframe) {
            if (m_depthCopy.resource) {
                transition(cl, m_depth, D3D12_RESOURCE_STATE_COPY_SOURCE);
                transition(cl, m_depthCopy, D3D12_RESOURCE_STATE_COPY_DEST);
                cl->CopyResource(m_depthCopy.resource.Get(), m_depth.resource.Get());
                transition(cl, m_depth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
                transition(cl, m_depthCopy, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            if (m_sceneColorCopy.resource) {
                transition(cl, m_sceneColor, D3D12_RESOURCE_STATE_COPY_SOURCE);
                transition(cl, m_sceneColorCopy, D3D12_RESOURCE_STATE_COPY_DEST);
                cl->CopyResource(m_sceneColorCopy.resource.Get(), m_sceneColor.resource.Get());
                transition(cl, m_sceneColor, D3D12_RESOURCE_STATE_RENDER_TARGET);
                transition(cl, m_sceneColorCopy, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
        }
        if (glassBegin < particleBegin && m_glassPso && !wireframe) {
            cl->SetPipelineState(m_glassPso.Get());
            drawBatches(cl, glassBegin, particleBegin, nullptr);
        }
        // Under DLSS: smoke, flames, rain and snow into the particle layer. They
        // write no motion of their own (they churn and drift by themselves, over a
        // surface that moves differently), so DLSS dragged their old picture along
        // with whatever was behind: the smeared, square halo round smoke on
        // vvslov's PC (12-25). Laid over DLSS's picture instead (after DLSS, below),
        // at the render size, so they cost what they did. Its mask for this
        // ("bias current colour") is ignored by the current DLSS models.
        if (particleLayer && particleBegin < probeBegin) {
            transition(cl, m_particles, D3D12_RESOURCE_STATE_RENDER_TARGET);
            const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            cl->ClearRenderTargetView(m_particles.rtv, none, 0, nullptr);
            const D3D12_CPU_DESCRIPTOR_HANDLE rtvs[] = {m_particles.rtv, m_surface.rtv, m_ambient.rtv, m_motion.rtv};
            cl->OMSetRenderTargets(4, rtvs, FALSE, &m_depth.rtv);
            cl->SetPipelineState(m_particlePso.Get());
            drawBatches(cl, particleBegin, probeBegin, nullptr);
            transition(cl, m_particles, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            particlesDrawn = true;
        }
    }
    transition(cl, m_sceneColor, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_surface, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_ambient, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_motion, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(cl, m_depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    if (gpuCull) {
        // The cull counters, for the stats a few frames from now; back to UAV for next frame.
        bufferBarrier(m_cullArgs.Get(), D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        bufferBarrier(m_cullCounters.Get(), D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cl->CopyBufferRegion(m_cullReadback.Get(), uint64_t(m_frameIndex) * kCullStatSlots * sizeof(uint32_t),
                             m_cullCounters.Get(), 0, kCullStatSlots * sizeof(uint32_t));
        bufferBarrier(m_cullCounters.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        m_cullReadbackFilled[m_frameIndex] = true;
    }
    stamp("scene");
    // 3) Ambient occlusion (the composite pass takes the occluded sky light back out).
    if (ambientOcclusion) {
        // Ray-traced when asked for and the card can (falls back to screen space otherwise).
        if (rayTracing && m_rtaoPso && buildRayTracingScene(cl, camPos)) {
            cl->SetGraphicsRootShaderResourceView(5, m_rtFrames[m_frameIndex].tlas->GetGPUVirtualAddress());
            drawFullscreen(cl, m_rtaoPso.Get(), m_ao, T_SSAO);
        } else {
            drawFullscreen(cl, m_ssaoPso.Get(), m_ao, T_SSAO);
        }
        transition(cl, m_ao, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        drawFullscreen(cl, m_ssaoBlurPso.Get(), m_aoBlur, T_SSAO_BLUR);
    }
    transition(cl, m_aoBlur, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    stamp("ambient occl.");
    // 3b) Volumetric clouds (half size), laid over the scene by the composite.
    drawClouds(cl);
    if (m_cloudsDrawn)
        stamp("clouds");
    // 3c) Smoke volumes (half size): blasts and fire columns, laid over the clouds by the composite.
    drawSmoke(cl);
    if (m_smokeDrawn)
        stamp("smoke volumes");
    // 4) Sky + reflections.
    Texture& compositeTarget = dlss ? m_dlssColor : m_composite;
    drawFullscreen(cl, m_compositePso.Get(), compositeTarget, T_COMPOSITE);
    transition(cl, compositeTarget, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    // 4b) DLSS and Frame Generation share their inputs: motion vectors
    // (ours, plus the sky's from the camera's turn, pointing at last frame)
    // and this frame's camera.
    streamline::FrameInputs in;
    if (dlss || frameGenOn) {
        drawFullscreen(cl, m_dlssMotionPso.Get(), m_dlssMotion, T_DLSS_MOTION);
        transition(cl, m_dlssMotion, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        in.commandList = cl;
        in.mode = dlssMode;
        in.color = {m_dlssColor.resource.Get(), m_dlssColor.state, m_width, m_height};
        in.depth = {m_depth.resource.Get(), m_depth.state, m_width, m_height};
        in.motion = {m_dlssMotion.resource.Get(), m_dlssMotion.state, m_width, m_height};
        if (autoExposure)
            in.exposure = {m_exposure.resource.Get(), m_exposure.state, 1, 1};
        // DLSS wants how far the jitter moved the picture, in render pixels, x right
        // and y down (NVIDIA's Streamline sample passes its clip-space pixel offset
        // as is). Our jitter is added to projection[2][0] and [2][1] (Graphics.cpp),
        // which glm's right-handed projection divides by w = -z: the picture moves
        // the other way, -x pixels (left) and +y pixels down. Sending +x/-y (until
        // 12-25) told DLSS the opposite of every shift: it lined each frame up two
        // jitter steps off, which reads as a fine dotted grid on detailed walls and
        // an over-soft picture (NVIDIA's guide 3.7.4: "screen door", static
        // objects fuzzy), what vvslov saw on the RTX 5060 Ti.
        glm::vec2 jitterSign{-1.0f, 1.0f};
        if (const char* js = std::getenv("REDLINE_DLSS_JITTER_SIGN")) { // "-1,1" (default), for checking on a real card
            float x = -1.0f, y = 1.0f;
            if (std::sscanf(js, "%f,%f", &x, &y) == 2)
                jitterSign = {x, y};
        }
        in.jitterPixels = m_taa.jitter * jitterSign;
        const glm::mat4 viewToClip = reversedInfiniteProjection(unjittered.projection, nearPlane);
        in.viewToClip = viewToClip;
        in.clipToPrevClip = fc.prevViewProj * glm::inverse(fc.viewProjNoJitter);
        in.cameraPos = camPos;
        in.cameraRight = glm::vec3(camera.view[0][0], camera.view[1][0], camera.view[2][0]);
        in.cameraUp = glm::vec3(camera.view[0][1], camera.view[1][1], camera.view[2][1]);
        in.cameraForward = forward;
        in.nearPlane = nearPlane;
        in.farPlane = 20000.0f; // infinite projection: anything beyond the world
        in.fovY = 2.0f * std::atan(1.0f / unjittered.projection[1][1]);
        in.aspect = unjittered.projection[1][1] / unjittered.projection[0][0];
        in.reset = !m_taa.historyValid;
    }
    std::string frameGenError;
    if (frameGenOn && (!dlss || streamline::emulated()) && !streamline::setConstants(in, frameGenError))
        log::warn("Frame Generation camera: " + frameGenError);
    // DLSS: rebuild the full-size picture from this frame and the last ones.
    if (dlss) {
        transition(cl, m_composite, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        in.output = {m_composite.resource.Get(), m_composite.state, m_postW, m_postH};
        std::string error;
        bool ran = false;
        {
            profile::Scope scope("render: DLSS"); // (its first frame sets DLSS up: can take seconds)
            ran = !streamline::emulated() && streamline::evaluate(in, error);
        }
        // Streamline left its own heaps, root signature and pipeline on the list: ours again,
        // with the window-size constants for everything after this.
        cl->SetDescriptorHeaps(1, heaps);
        cl->SetGraphicsRootSignature(m_rootSignature.Get());
        cl->SetGraphicsRootConstantBufferView(0, frame.constants->GetGPUVirtualAddress() + kPostConstantsOffset);
        cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (!ran) {
            if (!streamline::emulated()) {
                // Back to Redline's own TAA from the next frame on.
                log::error("DLSS failed (" + error + "): using temporal AA instead");
                dlssStatus = "failed: " + error;
                m_dlssFailed = true;
            }
            // This frame: the render-size picture stretched to the window's size.
            drawFullscreen(cl, m_stretchPso.Get(), m_composite, T_DLSS_STRETCH);
        }
        // Smoke, flames, rain and snow over DLSS's picture (drawn at the render size, stretched).
        // The layer still carries this frame's sub-pixel jitter (DLSS takes it out of the
        // scene): read it that much over, so rain and snowflakes hold still.
        // The smoke volumes go over them here too (see prepareSmoke's caller): z = the layer was drawn this frame.
        const bool smokeOver = particleLayer && m_smokeDrawn; // (laid, or only dimming the layer: w 2 / 3)
        if (particlesDrawn || smokeOver) {
            const float shift[4] = {-m_taa.jitter.x / float(m_width), m_taa.jitter.y / float(m_height), particlesDrawn ? 1.0f : 0.0f, 0.0f};
            if (smokeOver) {
                transition(cl, m_depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                transition(cl, m_smokeLight, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                transition(cl, m_smokeDepth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            drawFullscreen(cl, m_particleOverPso.Get(), m_composite, T_PARTICLES, 0, shift);
        }
        transition(cl, m_composite, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        stamp("DLSS");
    }

    // 4b) Temporal AA: blend with last frame's result (moved to where it is now), then use it as the composite.
    if (m_taa.active && !dlss) {
        Texture& out = m_taaImages[m_taa.history ^ 1];
        const float p[4] = {m_taa.historyValid ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
        transition(cl, m_taaImages[m_taa.history], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        drawFullscreen(cl, m_taaPso.Get(), out, T_TAA0 + (m_taa.history ^ 1), 0, p);
        transition(cl, out, D3D12_RESOURCE_STATE_COPY_SOURCE);
        transition(cl, m_composite, D3D12_RESOURCE_STATE_COPY_DEST);
        cl->CopyResource(m_composite.resource.Get(), out.resource.Get());
        transition(cl, m_composite, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        transition(cl, out, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    m_prevWorldViewProj = worldViewProj;
    stamp("sky+reflect");
    // 4c) The camera: depth of field, then motion blur, each into m_cameraFx and copied back.
    auto cameraPass = [&](ID3D12PipelineState* pso, uint32_t table) {
        drawFullscreen(cl, pso, m_cameraFx, table);
        transition(cl, m_cameraFx, D3D12_RESOURCE_STATE_COPY_SOURCE);
        transition(cl, m_composite, D3D12_RESOURCE_STATE_COPY_DEST);
        cl->CopyResource(m_composite.resource.Get(), m_cameraFx.resource.Get());
        transition(cl, m_composite, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    };
    if (fc.focus.w > 0.0f && fc.focus.y > 0.0f)
        cameraPass(m_dofPso.Get(), T_DOF);
    if (fc.cameraFx.x > 0.0f && fc.cameraFx.z > 0.0f)
        cameraPass(m_motionBlurPso.Get(), T_MOTION_BLUR);
    stamp("DOF+motion blur");
    // 4) Bloom: shrink step by step, then grow back adding each level.
    if (fc.bloomStrength > 0.0f) {
        for (uint32_t i = 0; i < m_bloomCount; ++i) {
            const Texture& src = i == 0 ? m_composite : m_bloom[i - 1];
            const float p[4] = {1.0f / float(src.width), 1.0f / float(src.height), 0.0f, 0.0f};
            drawFullscreen(cl, m_bloomDownPso.Get(), m_bloom[i], T_BLOOM_DOWN + i, i, p);
            transition(cl, m_bloom[i], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
        for (int i = int(m_bloomCount) - 2; i >= 0; --i) {
            const Texture& src = m_bloom[size_t(i) + 1];
            const float p[4] = {1.0f / float(src.width), 1.0f / float(src.height), 0.0f, 0.0f};
            drawFullscreen(cl, m_bloomUpPso.Get(), m_bloom[size_t(i)], T_BLOOM_UP + uint32_t(i), uint32_t(i), p);
            transition(cl, m_bloom[size_t(i)], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
    }
    if (m_bloomCount > 0)
        transition(cl, m_bloom[0], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    stamp("bloom");
    // Auto exposure: measure the scene, then ease last frame's exposure toward what it asks for.
    if (autoExposure) {
        float dt = env.time - m_exposureClock;
        m_exposureClock = env.time;
        float k = (dt > 0.0f && dt < 0.5f) ? 1.0f - std::exp(-dt / std::max(exposureAdaptSeconds, 0.01f)) : 0.0f;
        if (resetExposure)
            k = 1.0f;
        resetExposure = false;
        drawFullscreen(cl, m_luminancePso.Get(), m_luminance, T_LUMINANCE);
        transition(cl, m_luminance, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float blend[4] = {k, k, k, k};
        cl->OMSetBlendFactor(blend);
        const float p[4] = {env.exposureKey * display.brightness, autoExposureStrength, autoExposureRange,
                            env.exposure * display.brightness};
        drawFullscreen(cl, m_exposurePso.Get(), m_exposure, T_EXPOSURE, 0, p);
        transition(cl, m_exposure, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        stamp("auto exposure");
    } else {
        resetExposure = true;
    }
    // Local exposure: the scene's brightness at 1/16 size, blurred across then
    // down (edge-aware in r, plain in g); TonemapPS reads it (tSrc3).
    const bool local = localExposure || showLocalExposure;
    if (local) {
        drawFullscreen(cl, m_localLumPso.Get(), m_localLum[0], T_LOCAL_LUM);
        transition(cl, m_localLum[0], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float across[4] = {1.0f / float(m_localLum[0].width), 0.0f, 0.0f, 0.0f};
        drawFullscreen(cl, m_localBlurPso.Get(), m_localLum[1], T_LOCAL_BLUR0, 0, across);
        transition(cl, m_localLum[1], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float down[4] = {0.0f, 1.0f / float(m_localLum[0].height), 0.0f, 0.0f};
        drawFullscreen(cl, m_localBlurPso.Get(), m_localLum[0], T_LOCAL_BLUR1, 0, down);
        stamp("local exposure");
    }
    transition(cl, m_localLum[0], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    // 5) Tone mapping, 6) anti-aliasing, into the window.
    Texture& back = m_backBuffers[m_frameIndex];
    // How the player feels (see TonemapPS): blur, double vision, wobble, vignette / grey, hue, pulse, blackout / tint / time (fringe, flash, backdrop ride in gScreenFx).
    const ScreenEffects& fx = screenEffects;
    const float fxA[4] = {fx.blur, fx.doubleVision, fx.wobble, fx.vignette};
    const float fxRows[12] = {fx.desaturate, fx.hueShift, fx.pulse, fx.blackout, fx.tint.r, fx.tint.g, fx.tint.b,
                              fx.tintAmount, fx.time,
                              // Local exposure: highlight contrast (0 = off), shadow contrast, middle grey (log2)
                              // when auto exposure is off. gMeshOrigin: blurred blend, detail strength, dev heat map.
                              local ? std::max(localHighlightContrast, 0.01f) : 0.0f, localShadowContrast,
                              std::log2(std::max(env.exposureKey, 1e-4f) / std::max(env.exposure * display.brightness, 1e-4f))};
    const glm::vec3 localMore(localBlurredBlend, localDetailStrength, showLocalExposure ? 1.0f : 0.0f);
    if (upscale) { // tone map at the render size, then upscale + sharpen into the window
        drawFullscreen(cl, m_tonemapPso.Get(), m_ldr, T_TONEMAP, 0, fxA, fxRows, &localMore);
        transition(cl, m_ldr, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float up[4] = {upscaleSharpness, 0.0f, 0.0f, 0.0f};
        drawFullscreen(cl, m_upscalePso.Get(), back, T_FXAA, 0, up);
    } else if (static const float dlssSharpen = std::getenv("REDLINE_DLSS_SHARPEN") ? std::strtof(std::getenv("REDLINE_DLSS_SHARPEN"), nullptr) : -1.0f;
               dlss && m_postAtDisplay && (dlssSharpen >= 0.0f ? dlssSharpen : dlssSharpness) > 0.0f && m_upscalePso) {
        // DLSS's picture is soft at a distance (NVIDIA dropped its own sharpening): the same
        // contrast-adaptive sharpening as the upscaler, at the window's size (its Catmull-Rom
        // filter lands on whole pixels there, so only the sharpening does anything).
        drawFullscreen(cl, m_tonemapPso.Get(), m_ldr, T_TONEMAP, 0, fxA, fxRows, &localMore);
        transition(cl, m_ldr, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float up[4] = {std::clamp(dlssSharpen >= 0.0f ? dlssSharpen : dlssSharpness, 0.0f, 1.0f), 0.0f, 0.0f, 0.0f};
        drawFullscreen(cl, m_upscalePso.Get(), back, T_FXAA, 0, up);
    } else if (antiAliasing && !m_taa.active) { // temporal AA replaces FXAA
        drawFullscreen(cl, m_tonemapPso.Get(), m_ldr, T_TONEMAP, 0, fxA, fxRows, &localMore);
        transition(cl, m_ldr, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        drawFullscreen(cl, m_fxaaPso.Get(), back, T_FXAA);
    } else {
        drawFullscreen(cl, m_tonemapPso.Get(), back, T_TONEMAP, 0, fxA, fxRows, &localMore); // same format as the LDR target
    }
    stamp("tonemap+AA");
    // A photo asked for: copy the finished world (no HUD yet) into a buffer the CPU can read.
    ComPtr<ID3D12Resource> photo;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT photoFootprint{};
    if (captureFrame) {
        photo = copyToReadback(cl, back, photoFootprint);
        if (photo)
            transition(cl, back, D3D12_RESOURCE_STATE_RENDER_TARGET);
        else
            captureFrame = false;
    }
    if (frameGenOn) {
        // Frame Generation: keep the picture before the HUD, then draw the HUD
        // writing its opacity too, so generated frames move the world under
        // a HUD that stays sharp.
        transition(cl, back, D3D12_RESOURCE_STATE_COPY_SOURCE);
        transition(cl, m_hudless, D3D12_RESOURCE_STATE_COPY_DEST);
        cl->CopyResource(m_hudless.resource.Get(), back.resource.Get());
        transition(cl, m_hudless, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        transition(cl, back, D3D12_RESOURCE_STATE_RENDER_TARGET);
        transition(cl, m_uiAlpha, D3D12_RESOURCE_STATE_RENDER_TARGET);
        const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        cl->ClearRenderTargetView(m_uiAlpha.rtv, clear, 0, nullptr);
        drawOverlay(cl, back, &m_uiAlpha);
        transition(cl, m_uiAlpha, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        streamline::FrameGenInputs fg;
        fg.commandList = cl;
        fg.multiplier = frameGenMultiplier;
        // Not in menus, pauses or loading (nothing moves: generated frames would
        // only add lag), nor for a moment after a resize.
        fg.paused = !gameFrames || m_frameGenCooldown > 0;
        fg.depth = {m_depth.resource.Get(), m_depth.state, m_width, m_height};
        fg.motion = {m_dlssMotion.resource.Get(), m_dlssMotion.state, m_width, m_height};
        fg.hudless = {m_hudless.resource.Get(), m_hudless.state, m_displayW, m_displayH};
        fg.uiAlpha = {m_uiAlpha.resource.Get(), m_uiAlpha.state, m_displayW, m_displayH};
        fg.backBufferCount = kFrames;
        fg.backBufferFormat = kBackBufferFormat;
        bool fgOk = true;
        {
            profile::Scope scope("render: frame generation");
            fgOk = streamline::frameGeneration(fg, frameGenError);
        }
        if (!fgOk) {
            // Give it up for this run: next frame remakes the swap chain without it.
            log::error("DLSS Frame Generation failed (" + frameGenError + "): turning it off");
            frameGenStatus = "failed: " + frameGenError;
            frameGenSupported = false;
        }
        m_stats.frameGenMultiplier = fg.paused ? 1 : frameGenMultiplier;
    } else {
        drawOverlay(cl, back);
    }
    if (m_frameGenCooldown > 0)
        --m_frameGenCooldown;
    stamp("HUD");
    if (m_timestamps && m_timestampCount[m_frameIndex] > 0)
        cl->ResolveQueryData(m_timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, m_frameIndex * kMaxTimestamps,
                             m_timestampCount[m_frameIndex], m_timestampReadback.Get(),
                             uint64_t(m_frameIndex) * kMaxTimestamps * sizeof(uint64_t));

    // A screenshot asked for: copy the finished frame into a buffer the CPU can read.
    ComPtr<ID3D12Resource> screenshot;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT shotFootprint{};
    if (!screenshotPath.empty()) {
        screenshot = copyToReadback(cl, back, shotFootprint);
        if (!screenshot)
            screenshotPath.clear();
    }

    transition(cl, back, D3D12_RESOURCE_STATE_PRESENT);
    check(cl->Close(), "Closing the frame command list");
    {
        profile::Scope scope("render: side lists");
        sideLists.wait(); // (rethrows a worker's failure here, on the main thread)
    }
    m_recordMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - recordStart).count();

    // --- Submit: new meshes first, then the frame ---
    // Streamed meshes go on the copy queue. The streamer only hands over
    // ones whose copy has landed; anything else drawn this frame (a caller
    // that doesn't check) makes the graphics queue wait for its copy on the
    // GPU, never showing a half-copied buffer.
    if (m_copyFence) {
        flushPrepared();
        const uint64_t copied = copyCompleted();
        uint64_t need = 0;
        auto note = [&](const Mesh* mesh) {
            // (A freed one is dropped from the draws in gatherDraws: never read it here either.)
            if (mesh && meshAlive(mesh) && mesh->gpu()) {
                const uint64_t v = static_cast<const D3D12Mesh*>(mesh->gpu())->copyValue;
                if (v > copied)
                    need = std::max(need, v);
            }
        };
        for (const Mesh* mesh : meshes)
            note(mesh);
        for (const MeshInstance& inst : instances) {
            note(inst.mesh);
            note(inst.shadowMesh);
        }
        for (const Mesh* mesh : coarseMeshes)
            note(mesh);
        if (need > 0) {
            m_queue->Wait(m_copyFence.Get(), need);
            ++m_copyWaits;
        }
    }
    if (m_uploadListOpen) {
        check(m_uploadList->Close(), "Closing the upload list");
        ID3D12CommandList* uploads[] = {m_uploadList.Get()};
        m_queue->ExecuteCommandLists(1, uploads);
        m_uploadListOpen = false;
        m_pendingUploadBytes = 0;
    }
    {
        profile::Scope scope("render: submit"); // (a new pipeline's first use can wait here for the driver)
        // (12-31 on vvslov's PC: one 321 ms submit in the sports room, heaps growing. A slow one is logged with what the
        // memory looked like, to name the cause next time.)
        const auto submitFrom = std::chrono::steady_clock::now();
        struct SlowSubmitLog {
            std::chrono::steady_clock::time_point from;
            RenderStats& stats;
            d3d12::GpuMemory* memory;
            IDXGIAdapter* adapter;
            ~SlowSubmitLog()
            {
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
                if (ms < 50.0)
                    return;
                const d3d12::GpuMemoryStats m = memory ? memory->stats() : d3d12::GpuMemoryStats{};
                // (Asked now: the frame's own figures are filled in later, and in the first frames not at all yet.)
                ComPtr<IDXGIAdapter3> adapter3;
                if (adapter && SUCCEEDED(adapter->QueryInterface(IID_PPV_ARGS(&adapter3)))) {
                    DXGI_QUERY_VIDEO_MEMORY_INFO local{}, system{};
                    if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local))) {
                        stats.gpuMemoryMB = float(double(local.CurrentUsage) / (1024.0 * 1024.0));
                        stats.gpuBudgetMB = float(double(local.Budget) / (1024.0 * 1024.0));
                    }
                    if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &system)))
                        stats.gpuSystemMemoryMB = float(double(system.CurrentUsage) / (1024.0 * 1024.0));
                }
                char line[300];
                std::snprintf(line, sizeof line,
                              "Slow submit: %.0f ms; video memory %.0f of %.0f MB (system RAM %.0f), geometry heaps %.0f MB (%.0f used), "
                              "%llu made so far",
                              ms, double(stats.gpuMemoryMB), double(stats.gpuBudgetMB), double(stats.gpuSystemMemoryMB), m.heapMB, m.usedMB,
                              (unsigned long long)m.heapsMade);
                log::info(line);
            }
        } slowSubmit{submitFrom, m_stats, m_memory.get(), m_adapter.Get()};
        ID3D12CommandList* lists[kRecordLists + 1];
        UINT listCount = 0;
        lists[listCount++] = preList;
        for (uint32_t c = 0; c < kCascades; ++c)
            lists[listCount++] = m_recordLists[kRecordCascade0 + c].Get();
        if (!probeFaces.empty())
            lists[listCount++] = m_recordLists[kRecordProbe].Get();
        if (m_computeRecorded) {
            // Async compute: the compute queue starts once the graphics queue has
            // done everything before this frame (last frame's depth pyramid, this
            // frame's uploads, the wait for streamed copies) and runs beside the
            // shadow lists; the main list waits for it.
            check(m_queue->Signal(m_gfxSyncFence.Get(), ++m_gfxSyncSignaled), "Signalling the graphics sync fence");
            // (The graphics queue's wait for streamed copies, above, comes before this signal: so it covers those.)
            check(m_computeQueue->Wait(m_gfxSyncFence.Get(), m_gfxSyncSignaled), "Compute queue waiting for graphics");
            ID3D12CommandList* compute[] = {m_computeList.Get()};
            m_computeQueue->ExecuteCommandLists(1, compute);
            check(m_computeQueue->Signal(m_computeFence.Get(), ++m_computeSignaled), "Signalling the compute fence");
            m_queue->ExecuteCommandLists(listCount, lists);
            check(m_queue->Wait(m_computeFence.Get(), m_computeSignaled), "Graphics queue waiting for compute");
            ID3D12CommandList* rest[] = {mainList};
            m_queue->ExecuteCommandLists(1, rest);
            m_lastListCount = listCount + 2;
        } else {
            lists[listCount++] = mainList;
            m_queue->ExecuteCommandLists(listCount, lists);
            m_lastListCount = listCount;
        }
    }
    streamline::renderEnd();

    if (m_window)
        m_vsync = m_window->vsync();
    const bool tear = !m_vsync && m_tearingSupported;
    HRESULT hr;
    {
        profile::Scope wait("gpu wait"); // Present blocks for vsync / a full queue: not CPU work
        streamline::presentStart();
        hr = m_swapChain->Present(m_vsync ? 1 : 0, tear ? DXGI_PRESENT_ALLOW_TEARING : 0);
        streamline::presentEnd();
    }
    m_stats.framesPresented = streamline::framesPresented();
    drainDebugMessages();
    if (isDeviceLost(hr)) {
        const std::string gpu = reportDeviceLost();
        throw std::runtime_error("The graphics card stopped responding (Direct3D device removed, reason " +
                                 hex(m_device->GetDeviceRemovedReason()) + "). Try updating the graphics driver." + gpu);
    }
    check(hr, "Present");

    frame.fenceValue = ++m_lastSignaled;
    ++m_frameNumber;
    check(m_queue->Signal(m_fence.Get(), frame.fenceValue), "Signal");

    if (photo) {
        waitForFence(frame.fenceValue);
        uint8_t* mapped = nullptr;
        if (SUCCEEDED(photo->Map(0, nullptr, reinterpret_cast<void**>(&mapped)))) {
            storeCapture(mapped + photoFootprint.Offset, photoFootprint.Footprint.Width, photoFootprint.Footprint.Height,
                         photoFootprint.Footprint.RowPitch, false);
            const D3D12_RANGE noWrite{0, 0};
            photo->Unmap(0, &noWrite);
        } else {
            log::error("Could not read the photo back");
            captureFrame = false;
        }
    }
    if (screenshot) {
        waitForFence(frame.fenceValue);
        uint8_t* mapped = nullptr;
        // Read range null = the whole buffer (its last row isn't padded to the
        // full pitch, so rowPitch x height would run past its end).
        const HRESULT mapped_hr = screenshot->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
        if (SUCCEEDED(mapped_hr)) {
            saveScreenshot(mapped + shotFootprint.Offset, shotFootprint.Footprint.Width, shotFootprint.Footprint.Height,
                           shotFootprint.Footprint.RowPitch, false);
            const D3D12_RANGE noWrite{0, 0};
            screenshot->Unmap(0, &noWrite);
        } else {
            log::error("Could not read the screenshot back (" + hex(mapped_hr) + ")");
            screenshotPath.clear();
        }
    }

    // Move to the next back buffer, waiting only if the GPU is a whole
    // kFrames behind.
    finishTaaFrame();
    m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
    {
        profile::Scope wait("gpu wait"); // the GPU is a whole kFrames behind
        waitForFence(m_frames[m_frameIndex].fenceValue);
    }
    m_frames[m_frameIndex].staging.clear();
    releaseCompleted();

    ComPtr<IDXGIAdapter3> adapter3;
    if (SUCCEEDED(m_adapter.As(&adapter3))) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
            m_stats.gpuMemoryMB = float(double(info.CurrentUsage) / (1024.0 * 1024.0));
            m_stats.gpuBudgetMB = float(double(info.Budget) / (1024.0 * 1024.0));
            if (budgetCapMB > 0.0f) // (--gpu-profile: run as a smaller card)
                m_stats.gpuBudgetMB = std::min(m_stats.gpuBudgetMB, budgetCapMB);
        }
        DXGI_QUERY_VIDEO_MEMORY_INFO system{};
        if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &system)))
            m_stats.gpuSystemMemoryMB = float(double(system.CurrentUsage) / (1024.0 * 1024.0));
    }
    if (m_memory) {
        const d3d12::GpuMemoryStats ms = m_memory->stats();
        m_stats.streamHeapMB = float(ms.heapMB);
        m_stats.streamUsedMB = float(ms.usedMB);
        m_stats.streamDedicatedMB = float(ms.dedicatedMB);
        m_stats.stagingMB = float(ms.stagingMB);
        m_stats.copiesInFlight = uint32_t(m_copySignaled - std::min(m_copySignaled, copyCompleted()));
        m_stats.copyWaits = m_copyWaits;
    }
    {
        uint64_t targets = 0;
        for (const auto& [tex, held] : m_targetSizes)
            if (tex->resource.Get() == held.first)
                targets += held.second;
        m_stats.targetMB = float(double(targets) / (1024.0 * 1024.0));
        m_stats.textureMB = float(double(m_textureBytes) / (1024.0 * 1024.0));
        m_stats.rayTracingMB = float(double(m_blasBytes) / (1024.0 * 1024.0));
    }
    m_stats.recordMs = m_recordMs;
    m_stats.commandLists = m_lastListCount;
    m_stats.parallelRecording = m_parallelRecording && parallelWorkers() > 0;
    m_vrsHistory = m_vrsImage != nullptr; // the composite and motion now hold a frame at this size
    m_stats.asyncCompute = m_computeRecorded;
}

// ---------------------------------------------------------------------------
// Ray tracing (look step 15): ray-traced ambient occlusion

// ---------------------------------------------------------------------------
// Pipeline library: the driver's compiled pipelines kept on disk
// (cache/d3d12-pipelines), so later launches skip the driver's shader
// compiler. Direct3D refuses a library made by another driver or card; it is
// then simply rebuilt.

void D3D12Renderer::openPipelineLibrary()
{
    m_pipelinesMade.clear();
    m_pipelineLibrary.Reset();
    m_pipelineLibraryBlob.clear();
    m_pipelineLibraryDirty = false;
    m_pipelineLibraryPath.clear();
    if (!cache::enabled() || FAILED(m_device.As(&m_device1)))
        return;

    // One file per card + driver + shader compiler.
    DXGI_ADAPTER_DESC1 desc{};
    if (m_adapter)
        m_adapter->GetDesc1(&desc);
    LARGE_INTEGER driver{};
    if (m_adapter)
        m_adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
    const cache::Key key = cache::Hasher()
                               .addU64(desc.VendorId)
                               .addU64(desc.DeviceId)
                               .addU64(desc.SubSysId)
                               .addU64(desc.Revision)
                               .addU64(uint64_t(driver.QuadPart))
                               .add(m_deviceName)
                               .add(g_useDxc ? "dxc" : "fxc")
#if defined(_DEBUG)
                               .add("debug")
#endif
                               .key();
    m_pipelineLibraryPath = cache::folder("d3d12-pipelines") + "/" + key.hex() + ".bin";

    HRESULT hr = E_FAIL;
    if (cache::readFile(m_pipelineLibraryPath, m_pipelineLibraryBlob) && !m_pipelineLibraryBlob.empty())
        hr = m_device1->CreatePipelineLibrary(m_pipelineLibraryBlob.data(), m_pipelineLibraryBlob.size(),
                                              IID_PPV_ARGS(&m_pipelineLibrary));
    if (FAILED(hr)) {
        if (!m_pipelineLibraryBlob.empty()) {
            // D3D12_ERROR_DRIVER_VERSION_MISMATCH, ADAPTER_NOT_FOUND or a damaged file.
            log::info("Pipeline library from another driver or card: rebuilding it");
            cache::removeFile(m_pipelineLibraryPath);
        }
        m_pipelineLibraryBlob.clear();
        m_pipelineLibrary.Reset();
        // An empty library still works, and tells us whether this driver supports them at all.
        if (FAILED(m_device1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&m_pipelineLibrary)))) {
            log::info("Pipeline libraries not supported by this driver: pipelines are built every launch");
            m_pipelineLibrary.Reset();
            m_device1.Reset();
        }
    }
}

cache::Key D3D12Renderer::pipelineKey(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d) const
{
    cache::Hasher h;
    h.addU64(m_rootSignatureKey.a).addU64(m_rootSignatureKey.b);
    for (const D3D12_SHADER_BYTECODE* code : {&d.VS, &d.PS, &d.DS, &d.HS, &d.GS}) {
        h.addU64(code->BytecodeLength);
        if (code->pShaderBytecode)
            h.add(code->pShaderBytecode, code->BytecodeLength);
    }
    // The state structs are value-initialised before use (no stray padding).
    h.add(&d.BlendState, sizeof d.BlendState);
    h.addU64(d.SampleMask);
    h.add(&d.RasterizerState, sizeof d.RasterizerState);
    h.add(&d.DepthStencilState, sizeof d.DepthStencilState);
    for (UINT i = 0; i < d.InputLayout.NumElements; ++i) {
        const D3D12_INPUT_ELEMENT_DESC& e = d.InputLayout.pInputElementDescs[i];
        h.add(e.SemanticName).addU64(e.SemanticIndex).addU64(e.Format).addU64(e.InputSlot);
        h.addU64(e.AlignedByteOffset).addU64(e.InputSlotClass).addU64(e.InstanceDataStepRate);
    }
    h.addU64(d.IBStripCutValue).addU64(d.PrimitiveTopologyType).addU64(d.NumRenderTargets);
    for (DXGI_FORMAT f : d.RTVFormats)
        h.addU64(f);
    h.addU64(d.DSVFormat).addU64(d.SampleDesc.Count).addU64(d.SampleDesc.Quality).addU64(d.NodeMask).addU64(d.Flags);
    return h.key();
}

HRESULT D3D12Renderer::createPipeline(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d, ComPtr<ID3D12PipelineState>& pso,
                                      const char* name)
{
    // Named by what it is and a hash of everything in it: a changed shader
    // or state makes a new name, never a mismatched hit.
    const std::wstring id = widenAscii(name) + L" " + widenAscii(pipelineKey(d).hex());
    if (m_pipelineLibrary &&
        SUCCEEDED(m_pipelineLibrary->LoadGraphicsPipeline(id.c_str(), &d, IID_PPV_ARGS(&pso)))) {
        cache::count("d3d12-pipelines", true);
        m_pipelinesMade.emplace_back(id, pso);
        return S_OK;
    }
    if (m_pipelineLibrary)
        cache::count("d3d12-pipelines", false);
    // A pipeline the cache didn't have can take a few hundred ms: keep the window answering between them.
    if (m_window)
        m_window->keepAnswering();
    const HRESULT hr = m_device->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&pso));
    if (SUCCEEDED(hr)) {
        m_pipelinesMade.emplace_back(id, pso);
        m_pipelineLibraryDirty = true;
    }
    return hr;
}

void D3D12Renderer::savePipelineLibrary()
{
    if (!m_pipelineLibraryDirty || !m_device1 || m_pipelineLibraryPath.empty())
        return;
    // A fresh library with exactly this launch's pipelines, so old entries
    // (from shaders that have since changed) never pile up.
    ComPtr<ID3D12PipelineLibrary> fresh;
    if (FAILED(m_device1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&fresh))))
        return;
    for (const auto& [id, pso] : m_pipelinesMade)
        fresh->StorePipeline(id.c_str(), pso.Get()); // E_INVALIDARG for a repeat: fine
    std::vector<uint8_t> data(fresh->GetSerializedSize());
    if (data.empty() || FAILED(fresh->Serialize(data.data(), data.size())))
        return;
    if (cache::writeFileAtomic(m_pipelineLibraryPath, data.data(), data.size())) {
        m_pipelineLibraryDirty = false;
        log::info("Pipeline library saved: " + std::to_string(m_pipelinesMade.size()) + " pipelines, " +
                  std::to_string(data.size() / 1024) + " KB");
    }
}

void D3D12Renderer::createRayTracing(const std::string& postSource)
{
    m_rtaoPso.Reset();
    m_device5.Reset();
    rayTracingSupported = false;
    std::string why = "needs Shader Model 6 shaders (DXC)";
#ifdef REDLINE_HAS_DXC
    if (g_useDxc) {
        // Compiled whenever DXC is on, even without a ray tracing card, so the
        // Windows CI (REDLINE_REQUIRE_DXC) catches shader mistakes everywhere.
        ComPtr<ID3DBlob> vs, ps;
        try {
            const std::string src = postSource + d3d12shaders::kRayTracing;
            vs = compileShader(src, "FullscreenVS", "vs_6_5");
            ps = compileShader(src, "RtaoPS", "ps_6_5");
        } catch (const std::exception& e) {
            if (g_requireDxc)
                throw;
            why = e.what();
        }
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 o5{};
        D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_5};
        if (!ps) {
        } else if (FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &o5, sizeof o5)) ||
                   o5.RaytracingTier < D3D12_RAYTRACING_TIER_1_1) {
            why = "the graphics card or driver has no DXR 1.1";
        } else if (FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) ||
                   sm.HighestShaderModel < D3D_SHADER_MODEL_6_5) {
            why = "the driver has no Shader Model 6.5";
        } else if (FAILED(m_device.As(&m_device5))) {
            why = "no ID3D12Device5";
        } else {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC d = defaultPipeline(m_rootSignature.Get());
            d.VS = bytecode(vs);
            d.PS = bytecode(ps);
            d.NumRenderTargets = 1;
            d.RTVFormats[0] = kAoFormat;
            if (SUCCEEDED(createPipeline(d, m_rtaoPso, "Ray-traced AO pipeline"))) {
                rayTracingSupported = true;
                log::info("Ray tracing available (DXR 1.1): ray-traced ambient occlusion");
                return;
            }
            why = "the ray-traced AO pipeline was refused";
            m_device5.Reset();
        }
    }
#endif
    log::info("Ray tracing off: " + why);
}

void D3D12Renderer::createVrs()
{
    m_vrsPso.Reset();
    m_commandList5.Reset();
    variableRateShadingSupported = false;
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 o6{};
    std::string why;
    const char* env = std::getenv("REDLINE_VRS");
    const bool forced = env && *env && *env != '0', refused = env && *env == '0';
    if (FAILED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6, &o6, sizeof o6)) ||
        o6.VariableShadingRateTier < D3D12_VARIABLE_SHADING_RATE_TIER_2 || o6.ShadingRateImageTileSize == 0) {
        why = "this graphics card has no shading-rate images (VRS Tier 2)";
    } else if (!m_cullRootSignature) {
        why = "no compute root signature (GPU culling failed to start)";
    } else if (FAILED(m_commandList.As(&m_commandList5))) {
        why = "no ID3D12GraphicsCommandList5 (update Windows)";
    } else {
        variableRateShadingSupported = true;
        if (refused)
            why = "REDLINE_VRS=0";
        else if (m_softwareAdapter && !forced)
            why = "software renderer (REDLINE_VRS=1 turns it on)";
    }
    if (const char* t = std::getenv("REDLINE_VRS_THRESHOLD"); t && *t)
        m_vrsThreshold = std::max(0.0f, std::strtof(t, nullptr));
    if (const char* f = std::getenv("REDLINE_VRS_FAST_PX"); f && *f)
        m_vrsFastPx = std::max(1.0f, std::strtof(f, nullptr));
    if (why.empty()) {
        try {
            const ShaderSources sources;
            ShaderBatch batch;
            ComPtr<ID3DBlob>& cs = batch.add(sources.cull, "VrsRateCS", "cs_5_0");
            batch.run();
            D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
            d.pRootSignature = m_cullRootSignature.Get();
            d.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
            check(m_device->CreateComputePipelineState(&d, IID_PPV_ARGS(&m_vrsPso)), "Shading rate pipeline");
            m_vrsTile = o6.ShadingRateImageTileSize;
        } catch (const std::exception& e) {
            if (g_requireDxc)
                throw;
            m_vrsPso.Reset();
            why = e.what();
        }
    }
    if (!m_vrsPso) {
        m_commandList5.Reset();
        log::info("Variable rate shading off: " + why);
        return;
    }
    char line[160];
    std::snprintf(line, sizeof line, "Variable rate shading on: %u-pixel tiles, contrast under %.3f or motion past %.0f px goes coarse",
                  m_vrsTile, m_vrsThreshold, m_vrsFastPx);
    log::info(line);
    if (m_width > 0)
        createVrsTargets();
}

void D3D12Renderer::createVrsTargets()
{
    m_vrsRates.Reset();
    m_vrsImage.Reset();
    m_vrsHistory = false;
    if (!m_vrsPso || m_vrsTile == 0 || m_width == 0 || m_height == 0)
        return;
    m_vrsTilesX = (m_width + m_vrsTile - 1) / m_vrsTile;
    m_vrsTilesY = (m_height + m_vrsTile - 1) / m_vrsTile;
    // Rows 256 bytes apart: the layout CopyTextureRegion reads a buffer in (and a multiple of
    // the 4 tiles one shader thread writes as a uint).
    m_vrsRowPitch = (m_vrsTilesX + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) / D3D12_TEXTURE_DATA_PITCH_ALIGNMENT *
                    D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
    const D3D12_HEAP_PROPERTIES def = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_RESOURCE_DESC bd = bufferDesc(uint64_t(m_vrsRowPitch) * m_vrsTilesY);
    bd.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    D3D12_RESOURCE_DESC td{};
    td.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    td.Width = m_vrsTilesX;
    td.Height = m_vrsTilesY;
    td.DepthOrArraySize = 1;
    td.MipLevels = 1;
    td.Format = DXGI_FORMAT_R8_UINT;
    td.SampleDesc.Count = 1;
    if (FAILED(m_device->CreateCommittedResource(&def, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                 IID_PPV_ARGS(&m_vrsRates))) ||
        FAILED(m_device->CreateCommittedResource(&def, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                 IID_PPV_ARGS(&m_vrsImage)))) {
        log::warn("Variable rate shading: couldn't make its shading-rate image; off");
        m_vrsRates.Reset();
        m_vrsImage.Reset();
        return;
    }
    m_vrsRates->SetName(L"Redline shading rates (buffer)");
    m_vrsImage->SetName(L"Redline shading-rate image");
    m_vrsImageState = D3D12_RESOURCE_STATE_COMMON;
}

void D3D12Renderer::createGpuCulling()
{
    m_cullEarlyPso.Reset();
    m_cullLatePso.Reset();
    m_cullClearPso.Reset();
    m_hizFirstPso.Reset();
    m_hizDownPso.Reset();
    m_drawIndexedSignature.Reset();
    m_cullRootSignature.Reset();
    m_hizValid = false;
    try {
        // Root signature (compute):
        //   0: frame constants (b0)  1: 20 cull constants (b2)  2: the mesh's clusters (t20)
        //   3-6: draws, counters, retest list, depth pyramid (u0-u3)  7: texture table (t0-t9: the depth at t1)
        D3D12_DESCRIPTOR_RANGE range{};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = kTableSize;
        range.BaseShaderRegister = 0;
        range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        D3D12_ROOT_PARAMETER params[8]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[0].Descriptor.ShaderRegister = 0;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants.ShaderRegister = 2;
        params[1].Constants.Num32BitValues = 20;
        params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[2].Descriptor.ShaderRegister = 20;
        for (uint32_t u = 0; u < 4; ++u) {
            params[3 + u].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[3 + u].Descriptor.ShaderRegister = u;
        }
        params[7].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[7].DescriptorTable.NumDescriptorRanges = 1;
        params[7].DescriptorTable.pDescriptorRanges = &range;
        for (D3D12_ROOT_PARAMETER& p : params)
            p.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC rs{};
        rs.NumParameters = UINT(std::size(params));
        rs.pParameters = params;
        ComPtr<ID3DBlob> blob, errors;
        if (FAILED(D3D12SerializeRootSignature(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors)))
            throw std::runtime_error(std::string("cull root signature: ") +
                                     (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "unknown error"));
        check(m_device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                            IID_PPV_ARGS(&m_cullRootSignature)),
              "Creating the cull root signature");

        const ShaderSources sources;
        ShaderBatch batch;
        const CullShaders sh = queueCullShaders(batch, sources);
        batch.run();
        auto make = [&](const ComPtr<ID3DBlob>& cs, ComPtr<ID3D12PipelineState>& pso, const char* name) {
            D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
            d.pRootSignature = m_cullRootSignature.Get();
            d.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
            check(m_device->CreateComputePipelineState(&d, IID_PPV_ARGS(&pso)), name);
        };
        make(*sh.early, m_cullEarlyPso, "Cluster culling pipeline (pass 1)");
        make(*sh.late, m_cullLatePso, "Cluster culling pipeline (pass 2)");
        make(*sh.clear, m_cullClearPso, "Cull counter clear pipeline");
        make(*sh.hizFirst, m_hizFirstPso, "Depth pyramid pipeline (first level)");
        make(*sh.hizDown, m_hizDownPso, "Depth pyramid pipeline");

        // One indirect draw = D3D12_DRAW_INDEXED_ARGUMENTS (the instance record rides in StartInstanceLocation).
        D3D12_INDIRECT_ARGUMENT_DESC arg{};
        arg.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC sd{};
        sd.ByteStride = sizeof(D3D12_DRAW_INDEXED_ARGUMENTS);
        sd.NumArgumentDescs = 1;
        sd.pArgumentDescs = &arg;
        check(m_device->CreateCommandSignature(&sd, nullptr, IID_PPV_ARGS(&m_drawIndexedSignature)),
              "Creating the indirect draw signature");

        if (!m_cullReadback) {
            const D3D12_HEAP_PROPERTIES rb = heapProps(D3D12_HEAP_TYPE_READBACK);
            const D3D12_RESOURCE_DESC bd = bufferDesc(uint64_t(kFrames) * kCullStatSlots * sizeof(uint32_t));
            check(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST,
                                                    nullptr, IID_PPV_ARGS(&m_cullReadback)),
                  "Creating the cull stats readback buffer");
            void* mapped = nullptr;
            check(m_cullReadback->Map(0, nullptr, &mapped), "Mapping the cull stats readback buffer");
            m_cullReadbackPtr = static_cast<const uint32_t*>(mapped);
        }
        log::info("GPU cluster culling on: two-pass Hi-Z occlusion, ExecuteIndirect");
    } catch (const std::exception& e) {
        if (g_requireDxc)
            throw; // CI: a shader mistake fails the build check
        m_cullEarlyPso.Reset();
        m_cullLatePso.Reset();
        m_cullClearPso.Reset();
        m_hizFirstPso.Reset();
        m_hizDownPso.Reset();
        m_drawIndexedSignature.Reset();
        log::info(std::string("GPU cluster culling off (the CPU culls clusters): ") + e.what());
    }
}

void D3D12Renderer::ensureUavBuffer(ComPtr<ID3D12Resource>& buffer, uint64_t& capacity, uint64_t bytes, const char* what)
{
    if (buffer && capacity >= bytes)
        return;
    if (buffer)
        retire(std::move(buffer));
    capacity = std::max<uint64_t>((bytes * 3 / 2 + 255) & ~uint64_t(255), 64 * 1024);
    const D3D12_HEAP_PROPERTIES heap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_RESOURCE_DESC d = bufferDesc(capacity);
    d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                            nullptr, IID_PPV_ARGS(&buffer)),
          what);
}

void D3D12Renderer::forgetBlas(const D3D12Mesh* mesh)
{
    const auto it = m_blas.find(mesh);
    if (it == m_blas.end())
        return;
    m_blasBytes -= std::min(m_blasBytes, it->second.bytes);
    retire(std::move(it->second.buffer));
    m_blas.erase(it);
}

bool D3D12Renderer::buildRayTracingScene(ID3D12GraphicsCommandList* cl, const glm::vec3& camPos)
{
    ComPtr<ID3D12GraphicsCommandList4> cl4;
    if (!m_device5 || FAILED(cl->QueryInterface(IID_PPV_ARGS(&cl4))))
        return false;
    ++m_rtFrame;
    RtFrame& f = m_rtFrames[m_frameIndex];
    const D3D12_HEAP_PROPERTIES gpuHeap = heapProps(D3D12_HEAP_TYPE_DEFAULT);
    auto uavBuffer = [&](uint64_t bytes, D3D12_RESOURCE_STATES state, ComPtr<ID3D12Resource>& out) {
        D3D12_RESOURCE_DESC d = bufferDesc(bytes);
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        return SUCCEEDED(m_device->CreateCommittedResource(&gpuHeap, D3D12_HEAP_FLAG_NONE, &d, state, nullptr,
                                                           IID_PPV_ARGS(&out)));
    };

    // The top level, sized once for the most instances it can hold.
    if (!f.tlas) {
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
        in.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
        in.NumDescs = kMaxRtInstances;
        in.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
        m_device5->GetRaytracingAccelerationStructurePrebuildInfo(&in, &info);
        const D3D12_HEAP_PROPERTIES uploadHeap = heapProps(D3D12_HEAP_TYPE_UPLOAD);
        const D3D12_RESOURCE_DESC id = bufferDesc(sizeof(D3D12_RAYTRACING_INSTANCE_DESC) * kMaxRtInstances);
        if (!uavBuffer(info.ResultDataMaxSizeInBytes, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, f.tlas) ||
            !uavBuffer(info.ScratchDataSizeInBytes, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, f.scratch) ||
            FAILED(m_device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &id,
                                                     D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                     IID_PPV_ARGS(&f.instances))) ||
            FAILED(f.instances->Map(0, nullptr, reinterpret_cast<void**>(&f.instancesPtr)))) {
            log::warn("Ray tracing: could not make the scene buffers, switching it off");
            f = {};
            m_rtaoPso.Reset();
            rayTracingSupported = false;
            return false;
        }
    }

    // Nearby solid things: no glass, smoke, rain, grass, horizon, people (skinned) or deforming meshes,
    // and only what is drawn: a shadow stand-in (a car's or boat's coarser far body, a prop's simple
    // shape) sits in the same place as the real thing, a little bigger or smaller, so ambient-occlusion
    // rays hit it where nothing shows. That was the black, speckled patches with straight edges on
    // the vehicle showroom's floor, walls and boats (vvslov's 12-25 and 12-26 playtests).
    constexpr float kReach = 120.0f;
    m_rtPicked.clear();
    for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
        const DrawEntry& d = m_draws[i];
        const int flags = int(d.params.w + 0.5f);
        if (d.coarseOnly || d.shadowProxy || d.bones >= 0 || (flags & (16 | 32 | 128 | 512)) || !d.mesh || !d.mesh->gpu())
            continue;
        const auto* gm = static_cast<const D3D12Mesh*>(d.mesh->gpu());
        if (gm->dynamicVertices || gm->skinView.SizeInBytes || gm->indexCount < 3)
            continue;
        const glm::vec3 c = (d.bounds.min + d.bounds.max) * 0.5f;
        const float r = glm::length(d.bounds.max - d.bounds.min) * 0.5f;
        const float dist = glm::length(c - camPos) - r;
        if (dist > kReach)
            continue;
        m_rtPicked.push_back({std::max(dist, 0.0f), i});
    }
    std::sort(m_rtPicked.begin(), m_rtPicked.end());

    // Bottom levels for meshes seen for the first time: a few per frame, nearest first.
    std::vector<D3D12_RESOURCE_BARRIER> built;
    uint32_t newBuilds = 0;
    auto* descs = reinterpret_cast<D3D12_RAYTRACING_INSTANCE_DESC*>(f.instancesPtr);
    uint32_t count = 0;
    for (const auto& [dist, index] : m_rtPicked) {
        if (count >= kMaxRtInstances)
            break;
        const DrawEntry& d = m_draws[index];
        const auto* gm = static_cast<const D3D12Mesh*>(d.mesh->gpu());
        auto it = m_blas.find(gm);
        if (it == m_blas.end()) {
            if (newBuilds >= 12)
                continue; // next frame
            D3D12_RAYTRACING_GEOMETRY_DESC g{};
            g.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
            g.Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
            g.Triangles.VertexBuffer.StartAddress = gm->vbv.BufferLocation;
            g.Triangles.VertexBuffer.StrideInBytes = gm->vbv.StrideInBytes;
            g.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
            g.Triangles.VertexCount = gm->vbv.SizeInBytes / gm->vbv.StrideInBytes;
            g.Triangles.IndexBuffer = gm->ibv.BufferLocation;
            g.Triangles.IndexFormat = gm->ibv.Format;
            g.Triangles.IndexCount = gm->indexCount;
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS in{};
            in.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
            in.NumDescs = 1;
            in.pGeometryDescs = &g;
            in.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
            D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
            m_device5->GetRaytracingAccelerationStructurePrebuildInfo(&in, &info);
            Blas b;
            ComPtr<ID3D12Resource> scratch;
            if (!uavBuffer(info.ResultDataMaxSizeInBytes, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE, b.buffer) ||
                !uavBuffer(info.ScratchDataSizeInBytes, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, scratch))
                continue;
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC bd{};
            bd.Inputs = in;
            bd.DestAccelerationStructureData = b.buffer->GetGPUVirtualAddress();
            bd.ScratchAccelerationStructureData = scratch->GetGPUVirtualAddress();
            cl4->BuildRaytracingAccelerationStructure(&bd, 0, nullptr);
            D3D12_RESOURCE_BARRIER uav{};
            uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
            uav.UAV.pResource = b.buffer.Get();
            built.push_back(uav);
            m_frames[m_frameIndex].staging.push_back(std::move(scratch)); // freed once this frame is done
            b.bytes = info.ResultDataMaxSizeInBytes;
            m_blasBytes += b.bytes;
            it = m_blas.emplace(gm, std::move(b)).first;
            ++newBuilds;
        }
        it->second.lastUsed = m_rtFrame;
        D3D12_RAYTRACING_INSTANCE_DESC& out = descs[count++];
        out = {};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c)
                out.Transform[r][c] = d.rotation[c][r];
            out.Transform[r][3] = d.origin[r] - camPos[r]; // camera-relative, like the shaders
        }
        out.InstanceMask = 0xFF;
        out.AccelerationStructure = it->second.buffer->GetGPUVirtualAddress();
    }
    // Free bottom levels nothing near has used for a while (the city streams past).
    for (auto it = m_blas.begin(); it != m_blas.end();) {
        if (m_rtFrame - it->second.lastUsed > 600) {
            m_blasBytes -= std::min(m_blasBytes, it->second.bytes);
            retire(std::move(it->second.buffer));
            it = m_blas.erase(it);
        } else {
            ++it;
        }
    }
    if (!built.empty())
        cl->ResourceBarrier(UINT(built.size()), built.data());

    // The top level, rebuilt every frame (instances move with the camera).
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC td{};
    td.Inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    td.Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    td.Inputs.NumDescs = count;
    td.Inputs.InstanceDescs = f.instances->GetGPUVirtualAddress();
    td.Inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
    td.DestAccelerationStructureData = f.tlas->GetGPUVirtualAddress();
    td.ScratchAccelerationStructureData = f.scratch->GetGPUVirtualAddress();
    cl4->BuildRaytracingAccelerationStructure(&td, 0, nullptr);
    D3D12_RESOURCE_BARRIER uav{};
    uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    uav.UAV.pResource = f.tlas.Get();
    cl->ResourceBarrier(1, &uav);
    return true;
}

// ---------------------------------------------------------------------------
// Build-time shader bake (tools/shaderbake): compiles every shader into the
// shader cache without a graphics card, so the first launch after a build
// reads them all from disk.

bool bakeShaders(std::string& report)
{
    const auto start = std::chrono::steady_clock::now();
#ifdef REDLINE_HAS_DXC
    std::string why;
    if (!dxc::load(why)) {
        report = "DXC not available (" + why + "): nothing baked";
        return false;
    }
    g_useDxc = true;
    try {
        const ShaderSources sources;
        ShaderBatch batch;
        queueSceneShaders(batch, sources);
        queueExtraShaders(batch, sources);
        queueCullShaders(batch, sources);
        batch.run();
        const cache::Counters c = cache::counters("d3d12-shaders");
        char line[200];
        std::snprintf(line, sizeof line, "%zu shaders baked with %s in %.0f ms (%u compiled, %u already in the cache)",
                      batch.size(), dxc::version().c_str(), msSince(start), c.misses, c.hits);
        report = line;
        return true;
    } catch (const std::exception& e) {
        report = std::string("Shader bake failed: ") + e.what();
        return false;
    }
#else
    (void)start;
    report = "this build has no DXC: shaders compile at first launch (FXC)";
    return false;
#endif
}

} // namespace redline
