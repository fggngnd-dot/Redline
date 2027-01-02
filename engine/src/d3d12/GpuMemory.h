#pragma once
// Video memory for streamed meshes (the world's chunks), and the upload
// memory their data travels through.
//
// Before this, every chunk piece got two resources of its own made on the
// main thread (a video-memory buffer and an upload-heap copy: 23 MB and
// up to 16 pieces per detailed chunk), and the vertices were packed there
// too. Making and freeing resources is slow and uneven (the driver maps and
// zeroes pages, the OS updates its residency lists), so streaming the city
// at speed hitched. Now:
//
//   * meshes live in big heaps (256 MB) as placed buffers: making one only
//     records where it sits, freeing one only gives its range back
//     (RangeAllocator, best fit, merged with free neighbours);
//   * their data is written into one persistently mapped upload buffer
//     (also handed out by range), and only past that into a resource of its own;
//   * all of it runs on the streamer's worker threads (D3D12Renderer::prepare),
//     the main thread only records a copy on the copy queue (finish).
//
// Thread-safe: workers allocate, the main thread retires and collects.
#include "redline/RangeAllocator.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>

namespace redline::d3d12 {

using Microsoft::WRL::ComPtr;

// Where a streamed mesh's buffer sits in video memory.
struct GeometryBlock {
    int heap = -1;        // index of its heap; -1 = a committed resource of its own (or nothing)
    uint64_t offset = 0;  // in the heap
    uint64_t bytes = 0;   // taken (rounded up to the 64 KB placement alignment)
};

// A piece of upload memory with the data on its way to video memory.
struct StagingBlock {
    ID3D12Resource* resource = nullptr; // the shared ring, or `own`
    ComPtr<ID3D12Resource> own;         // set when the ring was full
    uint64_t offset = RangeAllocator::kInvalid; // in the ring (kInvalid with `own`)
    uint64_t bytes = 0;
    uint8_t* mapped = nullptr;          // CPU address of the first byte
};

struct GpuMemoryStats {
    uint32_t heaps = 0;
    double heapMB = 0.0;       // video memory reserved in heaps
    double usedMB = 0.0;       // given out to meshes (in heaps and their own resources)
    double dedicatedMB = 0.0;  // the part in resources of their own (meshes over kDedicatedFrom)
    double stagingMB = 0.0;    // upload memory waiting for the copy queue (ring + own)
    double stagingOverflowMB = 0.0; // the part in resources of their own (the ring was full)
    uint64_t heapsMade = 0;    // since start
    uint64_t heapsGivenBack = 0; // emptied heaps released, since start
    uint64_t overflows = 0;    // staging allocations that missed the ring, since start
};

class GpuMemory {
public:
    static constexpr uint64_t kHeapBytes = 256ull << 20;
    static constexpr uint64_t kDedicatedFrom = 64ull << 20; // a mesh this big gets its own resource
    static constexpr uint64_t kStagingBytes = 160ull << 20; // ~7 detailed chunks in flight at once
    static constexpr uint64_t kPlacement = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT; // 64 KB

    explicit GpuMemory(ID3D12Device* device);
    ~GpuMemory();
    GpuMemory(const GpuMemory&) = delete;
    GpuMemory& operator=(const GpuMemory&) = delete;

    // Any thread. A buffer for `bytes` in the COMMON state, or null if video
    // memory ran out. `block` says where it is, for retire/free.
    // newHeap false: only in a heap there is already, else null (never another 256 MB heap, nor a resource of its
    // own: either, taken while a blast's pieces go up with the card nearly full, had Windows page memory in for
    // 300-950 ms before the GPU could draw, bendpc4).
    ComPtr<ID3D12Resource> createBuffer(uint64_t bytes, GeometryBlock& block, bool newHeap = true);
    // Any thread. Upload memory for `bytes` (256-byte aligned); false if even
    // a resource of its own couldn't be made.
    bool allocateStaging(uint64_t bytes, StagingBlock& out);

    // Any thread: give back pieces the GPU never saw (an upload thrown away
    // before it was copied).
    void freeGeometryNow(GeometryBlock& block);
    void freeStagingNow(StagingBlock& block);

    // Main thread: give back pieces once the GPU is done with them, i.e.
    // once the graphics fence has passed `graphicsValue` (it may still be
    // drawing with it) and the copy fence `copyValue` (it may still be
    // copying into or out of it).
    void retireGeometry(const GeometryBlock& block, uint64_t graphicsValue, uint64_t copyValue);
    void retireStaging(StagingBlock&& block, uint64_t copyValue);
    // Main thread, once a frame: frees what both fences have passed, and
    // heaps that have stood empty for a while (beyond the first).
    void collect(uint64_t graphicsDone, uint64_t copyDone);
    // Main thread, once a frame after collect(): when the heaps' free space runs short (kSpareBytes), the next heap is
    // made now, in a frame of its own, instead of in the frame whose meshes need it. (12-31 on vvslov's PC: the sports
    // room's 321 ms "render: submit" came as the heaps grew by one, mid-load of the near car bodies.)
    void keepSpare();
    static constexpr uint64_t kSpareBytes = 48ull << 20;

    GpuMemoryStats stats() const;

    // Compaction (D3D12Renderer::compactGeometry): a heap kept alive by a few meshes is emptied by moving them into
    // the others, then given back like any empty heap. Main thread.
    // The heap worth emptying: the emptiest one past the first that holds under `maxShare` of a heap, if the
    // others have room for it all. -1 = none.
    int heapToDrain(double maxShare) const;
    // A buffer in any heap but `avoid`, never a new heap: null if none has room.
    ComPtr<ID3D12Resource> createBufferElsewhere(uint64_t bytes, int avoid, GeometryBlock& block);
    // New meshes stay out of this heap while it drains (-1 = none).
    void setDraining(int heap);
    int draining() const { return m_draining; }

private:
    struct Heap {
        ComPtr<ID3D12Heap> heap;
        RangeAllocator ranges;
        std::chrono::steady_clock::time_point emptySince{}; // when collect() first found it empty (zero: in use)
    };
    struct RetiredGeometry {
        GeometryBlock block;
        uint64_t graphicsValue, copyValue;
    };
    struct RetiredStaging {
        StagingBlock block;
        uint64_t copyValue;
    };
    void freeGeometryLocked(const GeometryBlock& block);
    // One more heap in the list (outside the lock). Logs a slow one. False when the driver won't (out of memory).
    bool makeHeap(const char* why);
    uint64_t freeBytesLocked() const; // across the heaps, the draining one left out
    void freeStagingLocked(StagingBlock& block);

    ID3D12Device* m_device;
    mutable std::mutex m_mutex;
    std::vector<Heap> m_heaps; // slots keep their index; a released heap leaves a null slot
    uint64_t m_dedicatedBytes = 0;
    ComPtr<ID3D12Resource> m_ring; // the shared upload buffer, mapped for its whole life
    uint8_t* m_ringMapped = nullptr;
    RangeAllocator m_ringRanges;
    uint64_t m_overflowBytes = 0;
    uint64_t m_heapsMade = 0, m_overflows = 0, m_heapsGivenBack = 0;
    std::atomic<int> m_draining{-1}; // setDraining()
    std::vector<RetiredGeometry> m_retiredGeometry;
    std::vector<RetiredStaging> m_retiredStaging;
};

} // namespace redline::d3d12
