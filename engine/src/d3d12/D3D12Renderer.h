#pragma once
// The Direct3D 12 renderer: Redline's main renderer on Windows.
//
// Frame, in order:
//   1. Shadows: four cascades (sharp up close, wide far away) from the sun.
//   2. Scene: every visible mesh, lit with physically based (GGX) lighting,
//      into a high-dynamic-range colour target plus a "surface" target that
//      remembers each pixel's normal and how mirror-like it is.
//   3. Composite: sky, and screen-space reflections on glass and wet streets.
//   3b. With DLSS (Streamline.h): DLSS rebuilds the picture at the window's
//      size here; everything after runs at that size. Otherwise temporal AA.
//   4. Bloom: bright things glow.
//   5. Tone mapping: HDR -> screen colours, with a filmic curve.
//   6. FXAA anti-aliasing, straight into the window.
#include "redline/DiskCache.h"
#include "redline/Renderer.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include "DirectStorage.h"
#include "GpuMemory.h"

#include <array>
#include <unordered_map>
#include <unordered_set>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace redline {

class Window;
using Microsoft::WRL::ComPtr;

class D3D12Renderer;

class D3D12Mesh final : public GpuMesh {
public:
    D3D12Mesh(D3D12Renderer& owner, ComPtr<ID3D12Resource> buffer, const D3D12_VERTEX_BUFFER_VIEW& vbv,
              const D3D12_INDEX_BUFFER_VIEW& ibv, uint32_t indexCount);
    ~D3D12Mesh() override;
    void updateVertices(const Vertex* vertices, size_t count) override;
    void updatePacked(const GpuVertex* vertices, size_t count) override;
    // Streamed meshes: false until the copy queue has copied its data in.
    bool resident() const override;
    void trackMotion() override;
    // Slot 3 for this frame's drawing: how far each vertex moved; empty = not tracked, or not updated this frame.
    D3D12_VERTEX_BUFFER_VIEW motionView() const;

    D3D12_VERTEX_BUFFER_VIEW vbv{};
    D3D12_INDEX_BUFFER_VIEW ibv{};
    D3D12_VERTEX_BUFFER_VIEW skinView{}; // skinned meshes: SkinVertex per vertex (slot 2); empty otherwise
    uint32_t indexCount = 0;
    // Virtual geometry G2: the mesh's clusters (redline::Cluster, 40 bytes
    // each) in video memory, after its indices; 0 = not clustered.
    D3D12_GPU_VIRTUAL_ADDRESS clusterAddress = 0;
    uint32_t clusterCount = 0;
    // Has leaf or hair cards (Material::Leaves/Strands) whose outline cuts holes in its
    // shadow: drawn into the cascades with the pixel shader that cuts them. Everything
    // else casts with no pixel shader at all (depth only, the GPU's fast path).
    bool shadowCutout = true;

    // Dynamic meshes (CPU-skinned people, crumpled cars): the CPU writes the
    // vertices into shared memory, one copy per frame in flight, and each
    // frame that changed them copies them into video memory once before
    // drawing (gpuVertices). Drawn straight from shared memory, every pass
    // (four shadow cascades, the scene, the probe) read them over PCIe:
    // the explosion stress test spent ~28 ms in the shadow pass doing that.
    ComPtr<ID3D12Resource> dynamicVertices;
    ComPtr<ID3D12Resource> gpuVertices;
    uint8_t* dynamicMapped = nullptr;
    uint64_t dynamicSlotBytes = 0;
    uint64_t vertexBytes = 0;
    uint32_t dirtySlot = 0; // the frame slot written last

    // Streamed meshes (D3D12Renderer::prepare/finish): where the buffer sits
    // in the geometry heaps, and the copy-fence value its copy signals.
    d3d12::GeometryBlock block;
    uint64_t copyValue = 0; // 0 = uploaded the old way (on the graphics queue)
    // Compaction (D3D12Renderer::compactGeometry): its data now sits in `buffer` (copied there by the copy queue,
    // done at `moveValue`): every view follows, the old buffer and its heap range are retired.
    void moveTo(ComPtr<ID3D12Resource> buffer, const d3d12::GeometryBlock& to, uint64_t moveValue);
    ID3D12Resource* buffer() const { return m_buffer.Get(); }

private:
    D3D12Renderer& m_owner;
    ComPtr<ID3D12Resource> m_buffer;
    // trackMotion(): where every vertex was, and its step since (glm::vec3 each, one copy per frame in flight).
    ComPtr<ID3D12Resource> m_motion;
    glm::vec3* m_motionMapped = nullptr;
    std::vector<glm::vec3> m_was;
    uint64_t m_motionFrame = 0; // the frame (D3D12Renderer::frameNumber) written last
};

class D3D12Renderer final : public Renderer {
public:
    // Throws std::runtime_error if Direct3D 12 can't start on this PC.
    explicit D3D12Renderer(Window& window);
    ~D3D12Renderer() override;

    std::unique_ptr<GpuMesh> upload(const MeshData& data, MeshUsage usage) override;
    // Streamed uploads (WorldStreamer): prepare() on a worker packs the mesh
    // into upload memory and places its buffer in a geometry heap; finish()
    // on the main thread only records the copy on the copy queue.
    std::unique_ptr<PreparedUpload> prepare(const MeshData& data) override;
    std::unique_ptr<GpuMesh> finish(std::unique_ptr<PreparedUpload> prepared) override;
    void flushPrepared() override;
    void setTextures(const TextureSetData& textures) override;
    bool updateTextureLayer(uint32_t layer, const TextureSetData& one) override;
    bool hasOwnTextureCache(const std::string& cacheId) const override;
    void wantTextureMips(const std::vector<float>& finestMip, double headroomMB) override;
    double streamedTextureMB() const override;
    double shrinkStreamedTextures(double wantMB) override;
    void setOverlayImage(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) override;
    void setOverlayPictures(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) override;
    uint64_t frameNumber() const { return m_frameNumber; } // counts drawn frames
    ComPtr<ID3D12Resource> motionBuffer(uint64_t bytes);  // CPU-writable, for D3D12Mesh::trackMotion
    uint32_t frameSlot() const { return m_frameIndex; } // which per-frame copy the CPU may write now
    using Renderer::render;
    void beginFrame() override;
    void render(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                const CameraView& camera, const Environment& env,
                glm::ivec2 viewportSize) override;
    GraphicsApi api() const override { return GraphicsApi::Direct3D12; }
    const std::string& deviceName() const override { return m_deviceName; }

    int shadowMapSize = 2048; // pixels per side, per cascade (changing it takes effect at once)

    // Called by D3D12Mesh: frees a GPU buffer once the GPU has finished with it.
    void retire(ComPtr<ID3D12Resource> resource);
    // Called by D3D12Mesh: its vertices changed this frame (copied to video memory before drawing).
    void markDirty(D3D12Mesh* mesh);
    void forgetDynamic(D3D12Mesh* mesh);
    // Called by D3D12Mesh: drops its ray tracing structure (look step 15).
    void forgetBlas(const D3D12Mesh* mesh);
    // Called by D3D12Mesh: the copy queue's progress, and freeing a streamed mesh's heap range.
    uint64_t copyCompleted() const;
    void retireGeometry(const d3d12::GeometryBlock& block, uint64_t copyValue);
    // Called by D3D12Mesh: a streamed mesh is gone (compaction stops tracking it, and drops a move under way).
    void forgetStreamed(D3D12Mesh* mesh);

private:
public:
    static constexpr uint32_t kFrames = 3;       // back buffers = frames the CPU may run ahead
private:
    static constexpr uint32_t kCascades = kShadowCascades; // the close one + four slices
    // Command lists recorded beside the main one each frame: the pre-pass list
    // (dynamic-mesh copies), one per shadow cascade, and the reflection probe's.
    // The cascades and the probe are recorded on worker threads while the main
    // thread records the scene (multithreaded recording, perf Q3).
    static constexpr uint32_t kRecordPre = 0, kRecordCascade0 = 1, kRecordProbe = 1 + kCascades,
                              kRecordLists = 2 + kCascades;
    static constexpr uint32_t kBloomLevels = 6;
    static constexpr uint32_t kTableSize = 16;   // shader-resource slots per pass (10-14: clouds)

    struct Texture {
        ComPtr<ID3D12Resource> resource;
        D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
        D3D12_CPU_DESCRIPTOR_HANDLE rtv{}; // or DSV, for depth textures
        uint32_t width = 0, height = 0;
    };

    struct Frame {
        ComPtr<ID3D12CommandAllocator> allocator;
        std::array<ComPtr<ID3D12CommandAllocator>, kRecordLists> recordAllocators; // one per extra list
        ComPtr<ID3D12CommandAllocator> computeAllocator;                         // async compute (when on)
        ComPtr<ID3D12CommandAllocator> uploadAllocator;
        ComPtr<ID3D12Resource> constants; // upload heap, mapped for its whole life
        uint8_t* constantsPtr = nullptr;
        uint64_t fenceValue = 0;
        std::vector<ComPtr<ID3D12Resource>> staging; // mesh data on its way to the GPU
        ComPtr<ID3D12Resource> overlayVertices;      // upload heap, mapped: this frame's HUD triangles
        uint8_t* overlayPtr = nullptr;
        size_t overlayBytes = 0;
        ComPtr<ID3D12Resource> instances;            // upload heap, mapped: this frame's per-instance data
        uint8_t* instancesPtr = nullptr;
        size_t instanceBytes = 0;
        ComPtr<ID3D12Resource> bones;                // upload heap, mapped: this frame's bone palette
        uint8_t* bonesPtr = nullptr;
        size_t boneBytes = 0;
        ComPtr<ID3D12Resource> lightGrid;            // upload heap, mapped: this frame's clustered lights
        uint8_t* lightGridPtr = nullptr;
        size_t lightGridBytes = 0;
    };
    // GPU timestamps between passes, kMaxTimestamps per frame slot (stats().gpuPasses).
    static constexpr uint32_t kMaxTimestamps = 16;
    ComPtr<ID3D12QueryHeap> m_timestamps;
    ComPtr<ID3D12Resource> m_timestampReadback; // mapped
    const uint64_t* m_timestampData = nullptr;
    uint64_t m_timestampFrequency = 0;
    std::array<std::array<const char*, kMaxTimestamps>, kFrames> m_timestampNames{};
    std::array<uint32_t, kFrames> m_timestampCount{};
    std::vector<RenderStats::GpuPass> m_lastGpuPasses;
    float m_lastGpuFrameMs = 0.0f;
    // This frame's instance records and draw batches (reused to avoid allocations).
    std::vector<InstanceRecord> m_records;
    std::vector<DrawBatch> m_batches;
    std::vector<uint32_t> m_picked;

    // Device setup.
    void createDevice();
    void createSwapChain(const Window& window);
    // DLSS Frame Generation turned on or off: the swap chain is remade with
    // its plugin loaded or not (loaded, the game draws into Streamline's
    // buffers; NVIDIA asks for this so "off" costs nothing).
    void remakeSwapChain(bool frameGen);
    void createRootSignatureAndPipelines();
    // Pipelines go through the on-disk pipeline library (see openPipelineLibrary).
    void openPipelineLibrary();
    void savePipelineLibrary();
    HRESULT createPipeline(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d, ComPtr<ID3D12PipelineState>& pso, const char* name);
    cache::Key pipelineKey(const D3D12_GRAPHICS_PIPELINE_STATE_DESC& d) const;
    ComPtr<ID3D12Device1> m_device1;
    ComPtr<ID3D12PipelineLibrary> m_pipelineLibrary;
    std::vector<uint8_t> m_pipelineLibraryBlob; // must outlive m_pipelineLibrary
    std::vector<std::pair<std::wstring, ComPtr<ID3D12PipelineState>>> m_pipelinesMade;
    std::string m_pipelineLibraryPath;
    bool m_pipelineLibraryDirty = false;
    cache::Key m_rootSignatureKey;
    double m_shaderMs = 0.0, m_pipelineMs = 0.0;
    // The window's size (back buffers) and the size the scene is drawn at (render scale < 1 = upscaled).
    void createSizeDependentTargets(uint32_t width, uint32_t height, uint32_t renderWidth, uint32_t renderHeight);
    void writeSizeDependentViews();
    void createShadowMaps();
    void createProbe();
    void writeProbeViews();
    void releaseSizeDependentTargets();
    void createTexture(Texture& t, DXGI_FORMAT resourceFormat, uint32_t w, uint32_t h, uint32_t arraySize,
                       bool depth, const float* clearColor, bool unorderedAccess = false);

    // Descriptors.
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle(uint32_t index) const;
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle(uint32_t index) const;
    D3D12_GPU_DESCRIPTOR_HANDLE tableGpu(uint32_t table) const;
    void writeSrv(uint32_t table, uint32_t slot, ID3D12Resource* resource, DXGI_FORMAT format, uint32_t arraySize = 0);
    void fillTablesWithNulls();
    void writeTaaTables();

    // Synchronisation.
    void signalAndWait();
    void waitForFence(uint64_t value);
    void releaseCompleted();
    void openUploadList();
    void flushUploads();
    // The copy queue (streamed meshes).
    void createCopyQueue();
    void createComputeQueue();
    void openCopyList();
    void waitForCopies();

    void transition(ID3D12GraphicsCommandList* cl, Texture& t, D3D12_RESOURCE_STATES to);
    // rows: 12 more floats (the draw constants' rotation rows), for passes that need them.
    void drawFullscreen(ID3D12GraphicsCommandList* cl, ID3D12PipelineState* pso, Texture& target, uint32_t table,
                        uint32_t drawIndex = 0, const float* params = nullptr, const float* rows = nullptr,
                        const glm::vec3* origin = nullptr); // origin: gMeshOrigin, three more floats

    std::string m_deviceName;
    bool m_vsync = true;
    Window* m_window = nullptr; // vsync can change in the settings
    bool m_tearingSupported = false;

    ComPtr<IDXGIFactory4> m_factory;
    ComPtr<IDXGIAdapter1> m_adapter;
    bool m_softwareAdapter = false; // WARP: async compute and parallel recording start off
    ComPtr<ID3D12Device> m_device;
    ComPtr<ID3D12CommandQueue> m_queue;
    ComPtr<IDXGISwapChain3> m_swapChain;
    ComPtr<ID3D12Fence> m_fence;
    void* m_fenceEvent = nullptr; // a Windows HANDLE
    uint64_t m_lastSignaled = 0;
    uint64_t m_frameNumber = 1;

    ComPtr<ID3D12GraphicsCommandList> m_commandList;
    std::array<ComPtr<ID3D12GraphicsCommandList>, kRecordLists> m_recordLists; // closed between frames
    float m_recordMs = 0.0f;
    uint32_t m_lastListCount = 0;
    bool m_parallelRecording = true; // REDLINE_NO_PARALLEL_RECORD=1: the side lists are recorded in turn on the main thread
    ComPtr<ID3D12GraphicsCommandList> m_uploadList;
    bool m_uploadListOpen = false;
    size_t m_pendingUploadBytes = 0;
    std::array<Frame, kFrames> m_frames;
    uint32_t m_frameIndex = 0;

    // Streaming: a copy queue next to the graphics one, so a chunk's 20-odd
    // MB cross PCIe while frames keep drawing; the streamer draws a mesh
    // only once its copy has landed (D3D12Mesh::resident).
    std::shared_ptr<d3d12::GpuMemory> m_memory; // shared with prepared uploads still on the workers
    ComPtr<ID3D12CommandQueue> m_copyQueue;
    ComPtr<ID3D12Fence> m_copyFence;
    void* m_copyEvent = nullptr;
    uint64_t m_copySignaled = 0;
    ComPtr<ID3D12GraphicsCommandList> m_copyList;
    struct CopyAllocator {
        ComPtr<ID3D12CommandAllocator> allocator;
        uint64_t fenceValue = 0; // copy-fence value that frees it
    };
    std::vector<CopyAllocator> m_copyAllocators;

    // Async compute (perf Q3): a compute queue beside the graphics one. The
    // clusters' first culling pass (virtual geometry G2) runs there while the
    // graphics queue draws the shadow cascades; the graphics queue waits for
    // it just before the scene. m_gfxSync marks "the graphics queue got this
    // far" (everything before this frame's lists: last frame's depth pyramid,
    // this frame's uploads) for the compute queue to wait on. Separate from
    // m_fence, whose values mean "a frame is done". REDLINE_NO_ASYNC_COMPUTE=1
    // keeps the culling on the graphics queue.
    // DirectStorage (perf Q4): the texture cache straight into video memory.
    // Each texture set has a file in cache/textures-d3d12 holding its three
    // array slices as GDeflate blobs in the GPU's copy layout.
    std::unique_ptr<d3d12::DirectStorage> m_storage;
    std::string m_gpuTextureFolder; // empty: no own texture cache
    std::string gpuTexturePath(const std::string& cacheId) const;
    void writeGpuTextureCache(const TextureSetData& tex, const std::vector<uint32_t>& layers);

    ComPtr<ID3D12CommandQueue> m_computeQueue;
    ComPtr<ID3D12Fence> m_computeFence, m_gfxSyncFence;
    uint64_t m_computeSignaled = 0, m_gfxSyncSignaled = 0;
    ComPtr<ID3D12GraphicsCommandList> m_computeList;
    bool m_computeRecorded = false; // this frame has work in m_computeList
    size_t m_copyAllocatorOpen = 0;
    bool m_copyListOpen = false;
    uint64_t m_copyListBytes = 0;
    uint64_t m_copyWaits = 0; // frames that drew a mesh still being copied (the graphics queue waited)

    ComPtr<ID3D12DescriptorHeap> m_rtvHeap, m_dsvHeap, m_srvHeap;
    uint32_t m_rtvSize = 0, m_dsvSize = 0, m_srvSize = 0;

    ComPtr<ID3D12RootSignature> m_rootSignature;
    ComPtr<ID3D12PipelineState> m_shadowPso, m_litPso, m_litWirePso, m_compositePso, m_bloomDownPso, m_bloomUpPso,
        m_tonemapPso, m_fxaaPso, m_upscalePso, m_ssaoPso, m_ssaoBlurPso, m_luminancePso, m_exposurePso, m_localLumPso, m_localBlurPso, m_taaPso,
        m_dofPso, m_motionBlurPso;
    ComPtr<ID3D12PipelineState> m_particlePso;     // DLSS: smoke, flames, rain and snow into m_particles (glass's, own alpha)
    ComPtr<ID3D12PipelineState> m_particleOverPso; // DLSS: m_particles laid over DLSS's picture
    ComPtr<ID3D12PipelineState> m_dlssMotionPso; // DLSS: full motion vectors (the sky too), pointing at last frame
    ComPtr<ID3D12PipelineState> m_stretchPso;    // DLSS's stand-in: a plain stretch (emulated or failed)
    ComPtr<ID3D12PipelineState> m_shadowOpaquePso; // solid casters: depth only, no pixel shader
    ComPtr<ID3D12PipelineState> m_shadowSkinnedPso, m_litSkinnedPso; // GPU-skinned meshes (people, animals)
    ComPtr<ID3D12PipelineState> m_probePso, m_probeSkyPso, m_probeDownPso; // scene probe faces: scene, sky, mips
    ComPtr<ID3D12PipelineState> m_glassPso; // see-through glass: blended, no depth writes (null if it failed)
    // Volumetric clouds (clouds C1): half-size light + see-through, and where
    // the cloud starts / turns opaque; last frame's light for the temporal blend.
    ComPtr<ID3D12PipelineState> m_cloudPso;   // null if it failed: the sky's old flat layer then
    Texture m_cloudLight, m_cloudDepth, m_cloudHistory;
    ComPtr<ID3D12Resource> m_cloudPlace, m_cloudShape, m_cloudDetail; // engine-made noise (Clouds.h)
    ComPtr<ID3D12Resource> m_cloudWeather;    // the game's weather map (Renderer::setCloudMap)
    ComPtr<ID3D12Resource> m_cloudMapUpload;  // upload heap, mapped: one slice per frame in flight
    uint8_t* m_cloudMapUploadPtr = nullptr;
    uint32_t m_cloudWeatherSize = 0, m_cloudWeatherVersion = ~0u, m_cloudUploadPitch = 0;
    uint32_t m_cloudFrame = 0;
    bool m_cloudHistoryValid = false, m_cloudsDrawn = false, m_cloudWeatherPending = false;
    glm::vec3 m_cloudLastCamera{0.0f};
    void createCloudTextures();
    void createCloudTargets();
    void writeCloudViews();
    void writeSrv3d(uint32_t table, uint32_t slot, ID3D12Resource* resource, DXGI_FORMAT format);
    // Before recording: the weather map's upload, the pass's five constant rows
    // (FrameConstants::cloudMapInfo on, six rows). Then drawClouds records the pass
    // (after ambient occlusion, before the composite).
    void prepareClouds(const Environment& env, const glm::vec3& cameraPos, glm::vec4* constants);
    void drawClouds(ID3D12GraphicsCommandList* cl);
    void drawCloudShadow(ID3D12GraphicsCommandList* cl);
    void uploadCloudWeather(ID3D12GraphicsCommandList* cl);
    static constexpr uint32_t kCloudShadowSize = 512;
    static constexpr float kCloudShadowArea = 24000.0f; // m: 12 km round the camera
    ComPtr<ID3D12PipelineState> m_cloudShadowPso;
    Texture m_cloudShadow; // RGBA16F: sun transmittance, coverage, base, top (slot 15 of every table)
    bool m_cloudShadowDrawn = false;
    // Smoke volumes (smoke round 8): SmokePS (D3D12SmokeShaders.inl) at half size after the
    // clouds, read by the composite (its slots 14 light and 6 start / opaque).
    ComPtr<ID3D12PipelineState> m_smokePso;
    Texture m_smokeLight, m_smokeDepth;
    uint32_t m_smokeFrame = 0;
    bool m_smokeDrawn = false;
    void createSmokeTargets();
    void prepareSmoke(const glm::vec3& cameraPos, glm::vec4* constants); // FrameConstants::smokeInfo on (65 rows)
    void drawSmoke(ID3D12GraphicsCommandList* cl);

    // Render targets.
    std::array<Texture, kFrames> m_backBuffers;
    Texture m_sceneColor;   // lit scene, HDR
    Texture m_surface;      // normal + reflection weight
    Texture m_ambient;      // the sky / bounce light part of the scene colour (ambient occlusion takes some back out)
    Texture m_ao, m_aoBlur; // ambient occlusion, raw and smoothed
    Texture m_depth;        // reversed-Z
    Texture m_depthCopy;    // m_depth as the solid pass left it, read by the see-through pass (soft fire)
    Texture m_sceneColorCopy; // the scene colour likewise (the heat shimmer over a fire)
    Texture m_composite;    // scene + sky + reflections, HDR
    Texture m_ldr;          // tone-mapped, before anti-aliasing
    std::array<Texture, 2> m_taaImages; // temporal AA: this frame's result and last frame's (m_taa.history)
    glm::mat4 m_prevWorldViewProj{1.0f}; // last frame's, unjittered, world space (Direct3D style)
    Texture m_luminance;    // auto exposure: log2 brightness of 32x16 patches of the screen
    Texture m_localLum[2];  // local exposure: log2 brightness at 1/16 size (r edge-aware, g plain blur)
    Texture m_exposure;     // auto exposure: 1x1, this frame's exposure (eased over time)
    float m_exposureClock = 0.0f; // Environment::time at the last exposure update
    Texture m_motion;       // screen motion since last frame (motion blur; later upscaling)
    Texture m_cameraFx;     // depth of field / motion blur result before it is copied back into m_composite
    // DLSS (Streamline.h). While it runs, the composite pass draws at the
    // render size into m_dlssColor, DLSS rebuilds it at the window's size into
    // m_composite (and every pass after it: depth of field, motion blur,
    // bloom, exposure, tone mapping runs at the window's size).
    Texture m_dlssColor;    // render size, HDR: the composite before DLSS
    Texture m_particles;    // render size, DLSS only: smoke, flames, rain and snow, premultiplied; alpha = how much they cover
    Texture m_dlssMotion;   // render size: motion vectors for every pixel, sky included (last frame minus now, UV)
    bool m_postAtDisplay = false; // the targets above are made for DLSS (m_composite at the window's size, UAV)
    bool m_dlssFailed = false;    // DLSS failed this session: back to TAA
    uint32_t m_postW = 0, m_postH = 0; // size of m_composite and the passes after it
    // Frame Generation's inputs besides depth and motion: the picture before
    // the HUD (copied from the back buffer) and the HUD's opacity.
    Texture m_hudless, m_uiAlpha;
    bool m_frameGenTargets = false; // made for the swap chain as it is (plugin loaded)
    int m_frameGenCooldown = 0;     // frames to keep it paused after a resize
    ComPtr<IDXGIFactory2> m_presentFactory; // the factory swap chains are made from (Streamline's proxy when loaded)
    std::array<Texture, kBloomLevels> m_bloom;
    uint32_t m_bloomCount = 0;
    Texture m_shadowMap;    // one array slice per cascade
    Texture m_probeImage;        // scene probe (Renderer::sceneProbe): 6 slices (faces) x kProbeMips; between passes all in PIXEL_SHADER_RESOURCE
    Texture m_probeDepth;   // its depth while a face is drawn (reversed-Z)
    // Surface textures: colour, normal and ARM arrays (one layer per texture set).
    std::array<ComPtr<ID3D12Resource>, 3> m_surfaceTextures;
    // The spare layers (TextureSetData::spareLayers) in arrays of their own: one long array makes every surface slower to
    // draw (RTX 5060 Ti, 2048 px sets, a bar indoors: 136 layers 16.3 ms a frame, 144 18.0, 256 26.6).
    std::array<ComPtr<ID3D12Resource>, 3> m_spareTextures;
    uint32_t m_firstSpareLayer = 0;
    std::vector<TextureLayerParams> m_layerParams;
    void writeSurfaceTextureViews();
    // Texture streaming (D3D12TextureStreaming.cpp): with tiled resources (tier 2+), the three arrays are reserved
    // resources. Every set's mips from 1 down stay mapped; a set's top mip (3/4 of its memory) is mapped from a
    // pool of tile heaps while TextureUseMeter says its surfaces come close enough, read from the texture cache
    // on a worker thread and copied in on the upload list. Its clamp (FrameConstants::layerMinLod) fades 1 -> 0
    // once it lands and 0 -> 1 before it goes, so it sharpens and softens instead of popping.
    // REDLINE_NO_TEXTURE_STREAMING=1: every mip resident, as before.
    struct TopMipJob;
    struct TopMip {
        enum class State : uint8_t { Fixed, Out, Reading, In, Leaving, Failed };
        State state = State::Fixed; // Fixed: always on the card (not in the cache, or streaming off)
        float clamp = 0.0f;         // the finest mip the shaders may read now
        double wantedAt = -1e9;     // when its surfaces last wanted the top mip
        int slot = -1;              // pool slot holding its top mip
        int settled = 0;            // frames at clamp 1 while leaving
        struct Part { uint64_t offset = 0; uint32_t stored = 0, raw = 0, codec = 0; } part[3]; // its top mip in the file
        std::string path;
    };
    std::vector<TopMip> m_topMips;
    bool m_texStreamingSupported = false; // tiled resources tier 2+ and not switched off
    bool m_texStreaming = false;          // this set of textures streams
    uint32_t m_texSize = 0, m_texMips = 0;
    UINT m_mip0Tiles[3] = {};             // tiles of one layer's top mip, per array
    uint64_t m_mip0Bytes[3] = {};         // its bytes in the copy layout, per array
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT m_mip0Footprint[3] = {};
    std::vector<ComPtr<ID3D12Heap>> m_residentTileHeaps; // the mips that stay
    std::vector<ComPtr<ID3D12Heap>> m_topMipHeaps;       // the pool: kTopMipSlotsPerHeap slots each (null: given back)
    std::vector<double> m_topMipHeapEmptySince;          // when each last had nothing in it (-1 = in use)
    std::vector<std::pair<uint64_t, ComPtr<ID3D12Heap>>> m_retiredTopMipHeaps; // kept until the GPU passes the fence value
    std::vector<int> m_freeTopMipSlots;
    int m_topMipSlotCap = 64;                            // slots at most (lowered when the card runs short)
    uint64_t m_residentTileBytes = 0;
    std::vector<float> m_wantMip;
    double m_texHeadroomMB = 0.0;
    double m_texClock = 0.0;
    uint64_t m_topMipLoads = 0, m_topMipDrops = 0;
    std::vector<std::shared_ptr<TopMipJob>> m_topMipJobs;
    struct TopMipWorker;
    std::unique_ptr<TopMipWorker> m_topMipWorker;
    // setTextures' part: make the reserved arrays and map what stays (false: streaming can't be used here).
    bool createStreamedTextures(uint32_t size, uint32_t mips, uint32_t layers, const std::vector<uint8_t>& streamable);
    void stopTextureStreaming();
    void updateTextureStreaming(); // once a frame, before recording
    bool mapTopMip(uint32_t layer, int slot);
    void unmapTopMip(uint32_t layer);
    int takeTopMipSlot();
    // The 2D overlay. If its pipeline can't be made, the HUD is simply not drawn.
    void createOverlayPipeline();
    void chooseShaderCompiler();
    // Ray tracing (look step 15): ray-traced ambient occlusion with inline
    // ray queries (DXR 1.1, Shader Model 6.5). Bottom-level structures are
    // built once per static mesh as it is first seen near the camera (a few
    // per frame), the top level every frame from the nearby draws.
    void createRayTracing(const std::string& postSource);
    bool buildRayTracingScene(ID3D12GraphicsCommandList* cl, const glm::vec3& camPos);
    ComPtr<ID3D12Device5> m_device5;
    ComPtr<ID3D12PipelineState> m_rtaoPso;
    struct Blas {
        ComPtr<ID3D12Resource> buffer;
        uint64_t lastUsed = 0; // frame number; unused ones are freed after a while
        uint64_t bytes = 0;
    };
    std::unordered_map<const D3D12Mesh*, Blas> m_blas;
    // Geometry heap compaction (compactGeometry): every streamed mesh in a heap, and the moves under way.
    struct GeometryMove {
        ComPtr<ID3D12Resource> buffer;
        d3d12::GeometryBlock block;
        uint64_t copyValue = 0;
    };
    std::unordered_set<D3D12Mesh*> m_streamed;
    std::unordered_map<D3D12Mesh*, GeometryMove> m_moves;
    uint64_t m_compactFrame = 0;
    uint32_t m_drainIdle = 0; // compaction rounds with nothing left to move from the heap being emptied
    uint64_t m_movedMeshes = 0, m_movedBytes = 0;
    void compactGeometry();
    uint64_t m_blasBytes = 0; // what the bottom levels take (the memory breakdown)
    // Every render target and its size, for the memory breakdown (a texture counts while it still holds the
    // resource it was made with).
    std::unordered_map<const Texture*, std::pair<const ID3D12Resource*, uint64_t>> m_targetSizes;
    uint64_t m_rtFrame = 0;
    struct RtFrame {
        ComPtr<ID3D12Resource> instances; // upload heap, mapped
        uint8_t* instancesPtr = nullptr;
        ComPtr<ID3D12Resource> tlas, scratch;
    };
    std::array<RtFrame, kFrames> m_rtFrames;
    static constexpr uint32_t kMaxRtInstances = 4096;
    // Virtual geometry G2: clusters culled on the GPU (kCull shaders), drawn
    // with ExecuteIndirect, two-pass occlusion against a depth pyramid.
    // Off (null PSOs) if anything here fails: the CPU culling (G1) stays.
    void createGpuCulling();
    // Grows a default-heap UAV buffer to hold `bytes` (contents are dropped).
    void ensureUavBuffer(ComPtr<ID3D12Resource>& buffer, uint64_t& capacity, uint64_t bytes, const char* what);
    static constexpr uint32_t kCullStatSlots = 16; // gCounters' first slots (the shaders' STAT_*)
    ComPtr<ID3D12RootSignature> m_cullRootSignature;
    ComPtr<ID3D12PipelineState> m_cullEarlyPso, m_cullLatePso, m_cullClearPso, m_hizFirstPso, m_hizDownPso;
    ComPtr<ID3D12CommandSignature> m_drawIndexedSignature;
    ComPtr<ID3D12Resource> m_cullArgs, m_cullCounters, m_cullRetest, m_hiz; // default heap, UAV
    uint64_t m_cullArgsBytes = 0, m_cullCounterBytes = 0, m_cullRetestBytes = 0, m_hizBytes = 0;
    uint32_t m_hizW = 0, m_hizH = 0; // the depth size the pyramid was built for
    bool m_hizValid = false;          // holds last frame's depth (pass 1 may trust it)
    // Variable rate shading (engine list item 6; VRS Tier 2): VrsRateCS (in kCull, on the cull root
    // signature) writes a rate per tile into m_vrsRates (a buffer, rows m_vrsRowPitch bytes apart),
    // which is copied into the R8_UINT shading-rate image the scene pass's solid world uses.
    // Off (m_vrsPso null) on cards without Tier 2 (GTX 10 and older), on WARP unless REDLINE_VRS=1,
    // or with REDLINE_VRS=0.
    void createVrs();
    void createVrsTargets();
    ComPtr<ID3D12GraphicsCommandList5> m_commandList5;
    ComPtr<ID3D12PipelineState> m_vrsPso;
    ComPtr<ID3D12Resource> m_vrsRates, m_vrsImage;
    D3D12_RESOURCE_STATES m_vrsImageState = D3D12_RESOURCE_STATE_COMMON;
    uint32_t m_vrsTile = 0, m_vrsTilesX = 0, m_vrsTilesY = 0, m_vrsRowPitch = 0;
    float m_vrsThreshold = 0.035f, m_vrsFastPx = 24.0f;
    bool m_vrsHistory = false; // the composite and motion hold a frame at this size (after a resize: not yet)
    ComPtr<ID3D12Resource> m_cullReadback; // kFrames x kCullStatSlots uints, mapped
    const uint32_t* m_cullReadbackPtr = nullptr;
    std::array<bool, kFrames> m_cullReadbackFilled{};
    std::array<uint32_t, kCullStatSlots> m_lastCullStats{}; // a few frames late
    struct CullJob {
        const D3D12Mesh* mesh;
        uint32_t batch;     // into m_batches
        uint32_t argsBase;  // first slot in m_cullArgs / m_cullRetest
    };
    std::vector<CullJob> m_cullJobs;
    std::vector<std::pair<float, uint32_t>> m_rtPicked;          // Shader Model 6 (DXC) when possible, else 5.0 (FXC)
    std::string shaderCompilerName() const;
    void writeOverlayView();
    void drawOverlay(ID3D12GraphicsCommandList* cl, Texture& target, Texture* uiAlpha = nullptr);
    // Copies a texture into a new read-back buffer (photos, screenshots).
    ComPtr<ID3D12Resource> copyToReadback(ID3D12GraphicsCommandList* cl, Texture& source,
                                          D3D12_PLACED_SUBRESOURCE_FOOTPRINT& footprint);
    ComPtr<ID3D12PipelineState> m_overlayPso;
    ComPtr<ID3D12PipelineState> m_overlayUiPso; // Frame Generation: also writes the HUD's opacity (second target)
    ComPtr<ID3D12Resource> m_overlayTexture;
    ComPtr<ID3D12Resource> m_pictureTexture; // setOverlayPictures (1x1 white from the start)
    void uploadOverlayTexture(ComPtr<ID3D12Resource>& texture, uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba,
                              const char* what);
    int m_allocatedShadowSize = 0;
    // Far cascades are redrawn every 2nd (cascade 2) and 4th (cascade 3) frame
    // and kept, with the light matrix they were drawn with, in between: the
    // world they show is still and 0.13-0.54 m a pixel. Redrawn at once when
    // the camera moves them more than a little, the sun turns or the map resizes.
    glm::mat4 m_cascadeDrawnWith[kCascades]{};
    glm::vec3 m_cascadeSun{0.0f};
    bool m_cascadeKept[kCascades] = {};
    uint64_t m_cascadeFrame = 0;
    uint32_t m_width = 0, m_height = 0;               // render size (every scene target)
    uint32_t m_displayW = 0, m_displayH = 0;          // window size (back buffers)

    struct Retired {
        uint64_t fenceValue;
        ComPtr<ID3D12Resource> resource;
    };
    std::vector<Retired> m_retired;
    std::vector<D3D12Mesh*> m_dirtyMeshes; // dynamic meshes changed since the last frame was recorded
};

} // namespace redline
