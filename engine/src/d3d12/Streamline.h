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

// Records DLSS into in.commandList. The list's descriptor heaps, root
// signature and pipeline are left changed: the caller sets its own again.
// False (with `error` set the first time) if it couldn't.
bool evaluate(const FrameInputs& in, std::string& error);

// Before the device and swap chain go away (the GPU must be idle).
void shutdown();

} // namespace redline::streamline
