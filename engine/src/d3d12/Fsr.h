#pragma once
// AMD FidelityFX Super Resolution (FSR 3.1 and up) through AMD's FidelityFX
// API, for the Direct3D 12 renderer: the temporal upscaler on cards without
// DLSS (the GTX 1060 minimum, AMD and Intel cards). Only this file and Fsr.cpp
// know FidelityFX exists.
//
// amd_fidelityfx_loader_dx12.dll (next to the game, fetched by cmake/Fsr.cmake)
// is loaded on first use; it picks the newest FSR the card runs from
// amd_fidelityfx_upscaler_dx12.dll. The inputs are DLSS's (Streamline.h
// FrameInputs: colour, depth, motion vectors, exposure, jitter), so the
// renderer feeds both the same way. Without the SDK at build time, or if the
// DLLs won't load, every call is a cheap no-op and available() is false: the
// renderer keeps its own temporal AA + sharpening upscaler.
#include "Streamline.h"

#include <string>

namespace redline::fsr {

// Load the DLLs (once). false: FSR can't run here; `status` says why.
bool start(ID3D12Device* device, std::string& status);
bool available();
// Rebuild the window-size picture from `in` (render size) into in.output. The context is made
// (again) the first time and whenever the sizes change; `sharpness` 0..1 is FSR's own sharpening.
bool evaluate(const streamline::FrameInputs& in, uint32_t outputWidth, uint32_t outputHeight, float frameMs,
              float sharpness, std::string& error);
// The name of the FSR the loader picked ("FSR 3.1.5"...), once a context is made.
const std::string& versionName();
void shutdown();

} // namespace redline::fsr
