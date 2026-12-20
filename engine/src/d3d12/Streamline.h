#pragma once
// NVIDIA DLSS Super Resolution through NVIDIA Streamline, for the Direct3D 12
// renderer. Only this file and Streamline.cpp know Streamline exists.
//
// How it hooks in ("manual hooking", the integration NVIDIA recommends):
//   - The device is created as always. If its graphics card is NVIDIA's,
//     Streamline's loader (sl.interposer.dll, next to the game) is checked for
//     NVIDIA's digital signature, loaded, started, and told about the device.
//   - The swap chain is made through Streamline's proxy of the DXGI factory,
//     so Streamline sees every Present (it needs to, once per frame).
//   - Each frame with DLSS on: tag the inputs (colour, depth, motion vectors,
//     exposure) and the output, set the camera constants, evaluate.
// Without the SDK at build time, or on any other graphics card, every call is
// a cheap no-op and available() is false: the renderer uses its own TAA.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <dxgi1_6.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <string>

namespace redline::streamline {

// Settings modes, as Renderer::dlssMode: 0 off, 1 DLAA, 2 Quality,
// 3 Balanced, 4 Performance, 5 Ultra Performance.
const char* modeName(int mode);

// Right after the device is made, before the swap chain. Loads and starts
// Streamline when this adapter is NVIDIA's and DLSS can run on it (driver,
// Windows version, RTX card). `status` says what happened either way.
void start(ID3D12Device* device, IDXGIAdapter1* adapter, std::string& status);
// Streamline is loaded (its proxies must be used for the swap chain).
bool loaded();
// DLSS Super Resolution can run here (or is emulated).
bool available();
// REDLINE_DLSS_EMULATE=1: available() and renderSize() act as if DLSS were
// here, but evaluate() must not be called: the renderer stretches the
// render-size picture itself. Lets CI's software renderer run the DLSS path.
bool emulated();
// Replaces `factory` with Streamline's proxy of it (same object when not
// loaded). Make the swap chain through the result. Pass a reference you
// own: the proxy takes it over, and you own the one returned.
IDXGIFactory2* upgradeFactory(IDXGIFactory2* factory);

// The size to draw the world at for this mode and output size. False if DLSS
// can't say (not available, mode off).
bool renderSize(int mode, uint32_t outputWidth, uint32_t outputHeight, uint32_t& width, uint32_t& height);

struct Image {
    ID3D12Resource* resource = nullptr;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON; // its state when the command list reaches DLSS
    uint32_t width = 0, height = 0;                             // the part of it in use
};

struct FrameInputs {
    ID3D12GraphicsCommandList* commandList = nullptr;
    int mode = 0;
    Image color;    // render size, linear HDR (before exposure and tone mapping)
    Image depth;    // render size, reversed Z (1 near, 0 far)
    Image motion;   // render size, RG: where each pixel was last frame minus where it is now, in UV units
    Image exposure; // 1x1, R = the exposure tone mapping will use; null = let DLSS measure it
    Image output;   // output size, needs D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS
    glm::vec2 jitterPixels{0.0f}; // how far the jitter moved the picture, in render pixels (x right, y down)
    // Camera-relative and without jitter, glm (column-vector) convention.
    glm::mat4 viewToClip{1.0f};
    glm::mat4 clipToPrevClip{1.0f};
    glm::vec3 cameraPos{0.0f}, cameraRight{1, 0, 0}, cameraUp{0, 1, 0}, cameraForward{0, 0, -1};
    float nearPlane = 0.1f, farPlane = 20000.0f, fovY = 1.0f, aspect = 1.0f;
    bool reset = false; // a cut: last frame has nothing to do with this one
};

// ---------------------------------------------------------------------------
// Frame Generation (DLSS-G) and NVIDIA Reflex.
//
// DLSS Frame Generation presents 1-3 AI-made frames between each pair the
// game renders, on its own thread, from the finished picture, depth, motion
// vectors, the picture before the HUD and the HUD's opacity. It needs Reflex
// (which keeps the CPU from running ahead of the GPU, cutting input lag), an
// RTX 40 or 50 card, Windows 10 20H1+ and hardware-accelerated GPU scheduling.

// Frame Generation can run (2x at least); the most frames it can multiply
// to (2..6), and why not if it can't.
bool frameGenAvailable();
int frameGenMaxMultiplier();
const std::string& frameGenStatus();
// Reflex low latency can run on this PC.
bool reflexAvailable();

// The command queue frames are presented from: made through Streamline's
// proxy device when it is loaded (Frame Generation must know it).
HRESULT createCommandQueue(ID3D12Device* device, const D3D12_COMMAND_QUEUE_DESC& desc, ID3D12CommandQueue** queue);

// Loads or unloads the Frame Generation plugin. Only while no swap chain
// exists: the caller remakes the swap chain afterwards (with it loaded the
// game draws into Streamline's own buffers, which costs a copy when off).
void setFrameGenLoaded(bool loaded);
bool frameGenLoaded();

// Frame pacing markers, in this order every frame. beginFrame() at the very
// start of the game loop (Reflex sleeps there until the best moment to start
// the frame); the renderer calls the rest. If beginFrame() wasn't called
// this frame, renderStart() starts the frame itself.
// reflexMode: 0 off, 1 on, 2 on + boost.
void beginFrame(int reflexMode);
void renderStart();
void renderEnd();
void presentStart();
void presentEnd();

struct FrameGenInputs {
    ID3D12GraphicsCommandList* commandList = nullptr;
    int multiplier = 1;     // 1 = off, 2..6
    bool paused = false;    // menus, pause, loading, resizing: off for now (keeps its memory)
    Image depth;            // same as DLSS's: render size
    Image motion;
    Image hudless;          // the finished picture before the HUD, window size, back buffer format
    Image uiAlpha;          // the HUD's opacity, window size, R8
    uint32_t backBufferCount = 3;
    DXGI_FORMAT backBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
};
// Sets this frame's Frame Generation options and tags its inputs (they must
// stay untouched until Present). Needs setConstants() for this frame first.
bool frameGeneration(const FrameGenInputs& in, std::string& error);
// Turns Frame Generation off right away (before the swap chain is resized):
// NVIDIA's rule is no generated frames across a resize.
void frameGenOff();
// Frames shown since the last call (generated ones included); 0 if unknown.
uint32_t framesPresented();

// This frame's camera constants for every Streamline feature (call once a
// frame before evaluate() / frameGeneration()). Uses FrameInputs' camera
// fields and jitter only.
bool setConstants(const FrameInputs& in, std::string& error);

// Records DLSS into in.commandList. The list's descriptor heaps, root
// signature and pipeline are left changed: the caller sets its own again.
// False (with `error` set the first time) if it couldn't.
bool evaluate(const FrameInputs& in, std::string& error);

// Before the device and swap chain go away (the GPU must be idle).
void shutdown();

} // namespace redline::streamline
