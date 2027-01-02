#include "GpuMemory.h"
#include "redline/Log.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

namespace redline::d3d12 {

namespace {

D3D12_RESOURCE_DESC bufferDescription(uint64_t bytes)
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

D3D12_HEAP_PROPERTIES heapOfType(D3D12_HEAP_TYPE type)
{
    D3D12_HEAP_PROPERTIES p{};
    p.Type = type;
    p.CreationNodeMask = 1;
    p.VisibleNodeMask = 1;
    return p;
}

constexpr double kMB = 1024.0 * 1024.0;

// An emptied heap (past the first) goes back after this long: long enough that a streamer emptying and refilling one
// as it drives along keeps it, short enough that a teleport's left-behind heaps don't sit on the card (12-28 on
// vvslov's PC: 600 frames, 20 s at the sports room's 30 FPS, held 1,280 MB of empty heaps over its peak).
constexpr std::chrono::seconds kEmptyHeapTime{4};

} // namespace

GpuMemory::GpuMemory(ID3D12Device* device) : m_device(device)
{
    const D3D12_HEAP_PROPERTIES upload = heapOfType(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC desc = bufferDescription(kStagingBytes);
    if (SUCCEEDED(m_device->CreateCommittedResource(&upload, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                    nullptr, IID_PPV_ARGS(&m_ring)))) {
        const D3D12_RANGE noRead{0, 0};
        void* p = nullptr;
        if (SUCCEEDED(m_ring->Map(0, &noRead, &p))) {
            m_ringMapped = static_cast<uint8_t*>(p);
            m_ringRanges.reset(kStagingBytes);
            m_ring->SetName(L"Redline streaming upload ring");
        } else {
            m_ring.Reset();
        }
    }
    if (!m_ring)
        log::warn("Streaming: no shared upload buffer, every upload gets its own");
}

GpuMemory::~GpuMemory()
{
    if (m_ring && m_ringMapped)
        m_ring->Unmap(0, nullptr);
}

ComPtr<ID3D12Resource> GpuMemory::createBuffer(uint64_t bytes, GeometryBlock& block)
{
    block = {};
    const uint64_t size = (std::max<uint64_t>(bytes, 1) + kPlacement - 1) & ~(kPlacement - 1);
    ComPtr<ID3D12Resource> buffer;
    if (size <= kDedicatedFrom) {
        // A range in a heap: try the ones there are, then make another
        // (outside the lock: making 256 MB takes the driver a while, and the
        // main thread retires into the same lists every frame).
        for (int attempt = 0; attempt < 4; ++attempt) {
            int heapIndex = -1;
            uint64_t offset = RangeAllocator::kInvalid;
            ID3D12Heap* heap = nullptr;
            uint64_t madeBefore = 0;
            {
                std::lock_guard lock(m_mutex);
                madeBefore = m_heapsMade;
                // The fullest heap that fits, so emptier ones can drain and be given back (never the one
                // being emptied on purpose, compactStep()).
                uint64_t best = 0;
                for (size_t h = 0; h < m_heaps.size(); ++h) {
                    Heap& hp = m_heaps[h];
                    if (!hp.heap || hp.ranges.largestFree() < size || int(h) == m_draining)
                        continue;
                    if (heapIndex < 0 || hp.ranges.used() > best) {
                        heapIndex = int(h);
                        best = hp.ranges.used();
                    }
                }
                if (heapIndex >= 0) {
                    offset = m_heaps[size_t(heapIndex)].ranges.allocate(size, kPlacement);
                    if (offset == RangeAllocator::kInvalid)
                        heapIndex = -1; // (largestFree counts the padding: very rare)
                    else {
                        m_heaps[size_t(heapIndex)].emptySince = {};
                        heap = m_heaps[size_t(heapIndex)].heap.Get();
                    }
                }
            }
            if (heapIndex >= 0) {
                const D3D12_RESOURCE_DESC desc = bufferDescription(size);
                if (SUCCEEDED(m_device->CreatePlacedResource(heap, offset, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                             IID_PPV_ARGS(&buffer)))) {
                    block.heap = heapIndex;
                    block.offset = offset;
                    block.bytes = size;
                    return buffer;
                }
                std::lock_guard lock(m_mutex);
                m_heaps[size_t(heapIndex)].ranges.free(offset);
                break; // fall back to a resource of its own
            }
            if (attempt == 3)
                break;
            // No room: one more heap, made by one thread at a time. The loader threads all ran out of room at once
            // (the first GTX 1050 laptop run): each made a heap of its own, six in 0.4 s, 3 GB reserved for 1.3 GB
            // of meshes on a 2 GB card. So a thread that waited here looks again first: a heap another thread made
            // meanwhile may have room for it too.
            std::lock_guard grow(m_growMutex);
            {
                std::lock_guard lock(m_mutex);
                if (m_heapsMade != madeBefore)
                    continue;
            }
            if (!makeHeap("a mesh needed room"))
                break; // out of video memory: a resource of its own may still fit
        }
    }
    // Too big for a heap (or no heap could be made): a resource of its own.
    const D3D12_HEAP_PROPERTIES gpu = heapOfType(D3D12_HEAP_TYPE_DEFAULT);
    const D3D12_RESOURCE_DESC desc = bufferDescription(size);
    if (FAILED(m_device->CreateCommittedResource(&gpu, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                 IID_PPV_ARGS(&buffer))))
        return nullptr;
    block.heap = -1;
    block.bytes = size;
    std::lock_guard lock(m_mutex);
    m_dedicatedBytes += size;
    return buffer;
}

bool GpuMemory::allocateStaging(uint64_t bytes, StagingBlock& out)
{
    out = {};
    out.bytes = std::max<uint64_t>(bytes, 1);
    if (m_ring) {
        std::lock_guard lock(m_mutex);
        const uint64_t offset = m_ringRanges.allocate(out.bytes, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (offset != RangeAllocator::kInvalid) {
            out.offset = offset;
            out.resource = m_ring.Get();
            out.mapped = m_ringMapped + offset;
            return true;
        }
    }
    // The ring is full (a burst of chunks at once): this one gets its own.
    const D3D12_HEAP_PROPERTIES upload = heapOfType(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC desc = bufferDescription(out.bytes);
    if (FAILED(m_device->CreateCommittedResource(&upload, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                 nullptr, IID_PPV_ARGS(&out.own))))
        return false;
    const D3D12_RANGE noRead{0, 0};
    void* p = nullptr;
    if (FAILED(out.own->Map(0, &noRead, &p))) {
        out.own.Reset();
        return false;
    }
    out.mapped = static_cast<uint8_t*>(p);
    out.resource = out.own.Get();
    std::lock_guard lock(m_mutex);
    m_overflowBytes += out.bytes;
    ++m_overflows;
    return true;
}

void GpuMemory::freeGeometryLocked(const GeometryBlock& block)
{
    if (block.bytes == 0)
        return;
    if (block.heap < 0) {
        m_dedicatedBytes -= std::min(m_dedicatedBytes, block.bytes);
        return;
    }
    if (size_t(block.heap) < m_heaps.size() && m_heaps[size_t(block.heap)].heap)
        m_heaps[size_t(block.heap)].ranges.free(block.offset);
}

void GpuMemory::freeStagingLocked(StagingBlock& block)
{
    if (block.own) {
        block.own->Unmap(0, nullptr);
        m_overflowBytes -= std::min(m_overflowBytes, block.bytes);
        block.own.Reset();
    } else if (block.offset != RangeAllocator::kInvalid) {
        m_ringRanges.free(block.offset);
    }
    block = {};
}

void GpuMemory::freeGeometryNow(GeometryBlock& block)
{
    std::lock_guard lock(m_mutex);
    freeGeometryLocked(block);
    block = {};
}

void GpuMemory::freeStagingNow(StagingBlock& block)
{
    std::lock_guard lock(m_mutex);
    freeStagingLocked(block);
}

void GpuMemory::retireGeometry(const GeometryBlock& block, uint64_t graphicsValue, uint64_t copyValue)
{
    if (block.bytes == 0)
        return;
    std::lock_guard lock(m_mutex);
    m_retiredGeometry.push_back({block, graphicsValue, copyValue});
}

void GpuMemory::retireStaging(StagingBlock&& block, uint64_t copyValue)
{
    std::lock_guard lock(m_mutex);
    m_retiredStaging.push_back({std::move(block), copyValue});
    block = {};
}

bool GpuMemory::makeHeap(const char* why)
{
    const auto from = std::chrono::steady_clock::now();
    D3D12_HEAP_DESC hd{};
    hd.SizeInBytes = kHeapBytes;
    hd.Properties = heapOfType(D3D12_HEAP_TYPE_DEFAULT);
    hd.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    hd.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
    ComPtr<ID3D12Heap> made;
    if (FAILED(m_device->CreateHeap(&hd, IID_PPV_ARGS(&made))))
        return false;
    made->SetName(L"Redline streamed geometry heap");
    // The world's meshes are read by every pass, shadows most of all: when the card is
    // over-committed, Windows should demote something else to system RAM first.
    ComPtr<ID3D12Device1> device1;
    if (SUCCEEDED(m_device->QueryInterface(IID_PPV_ARGS(&device1)))) {
        ID3D12Pageable* pageable = made.Get();
        const D3D12_RESIDENCY_PRIORITY high = D3D12_RESIDENCY_PRIORITY_HIGH;
        device1->SetResidencyPriority(1, &pageable, &high);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    size_t count = 0;
    {
        std::lock_guard lock(m_mutex);
        ++m_heapsMade;
        auto slot = std::find_if(m_heaps.begin(), m_heaps.end(), [](const Heap& h) { return !h.heap; });
        if (slot == m_heaps.end())
            slot = m_heaps.insert(m_heaps.end(), Heap{});
        slot->heap = std::move(made);
        slot->ranges.reset(kHeapBytes);
        slot->emptySince = {};
        for (const Heap& h : m_heaps)
            count += h.heap ? 1 : 0;
    }
    if (ms > 5.0) {
        char line[200];
        std::snprintf(line, sizeof line, "Streaming: a geometry heap took %.1f ms to make (%s; %zu heaps, %.0f MB)", ms, why, count,
                      double(count * kHeapBytes) / kMB);
        log::info(line);
    }
    return true;
}

uint64_t GpuMemory::freeBytesLocked() const
{
    uint64_t free = 0;
    for (size_t i = 0; i < m_heaps.size(); ++i)
        if (m_heaps[i].heap && int(i) != m_draining)
            free += kHeapBytes - m_heaps[i].ranges.used();
    return free;
}

void GpuMemory::keepSpare()
{
    if (m_lean)
        return; // (a card under 3 GB can't keep 256 MB standing empty: heaps come as meshes need them)
    std::unique_lock grow(m_growMutex, std::try_to_lock);
    if (!grow.owns_lock())
        return; // a loader thread is making one right now
    {
        std::lock_guard lock(m_mutex);
        // (Before the first mesh there is nothing to keep ahead of; past it, short of room: one more.)
        if (m_heapsMade == 0 || freeBytesLocked() >= kSpareBytes)
            return;
    }
    makeHeap("made ahead");
}

void GpuMemory::collect(uint64_t graphicsDone, uint64_t copyDone)
{
    std::lock_guard lock(m_mutex);
    std::erase_if(m_retiredGeometry, [&](const RetiredGeometry& r) {
        if (r.graphicsValue > graphicsDone || r.copyValue > copyDone)
            return false;
        freeGeometryLocked(r.block);
        return true;
    });
    std::erase_if(m_retiredStaging, [&](RetiredStaging& r) {
        if (r.copyValue > copyDone)
            return false;
        freeStagingLocked(r.block);
        return true;
    });
    // Give back heaps that stood empty a while; the first stays.
    bool first = true;
    for (Heap& h : m_heaps) {
        if (!h.heap)
            continue;
        if (first) {
            first = false;
            continue;
        }
        if (!h.ranges.empty()) {
            h.emptySince = {};
            continue;
        }
        // (Not while it is the room kept ahead: the others nearly full. keepSpare would only make it again.)
        if (freeBytesLocked() - (kHeapBytes - h.ranges.used()) < 2 * kSpareBytes) {
            h.emptySince = {};
            continue;
        }
        const auto now = std::chrono::steady_clock::now();
        if (h.emptySince == std::chrono::steady_clock::time_point{})
            h.emptySince = now;
        if (now - h.emptySince >= kEmptyHeapTime) {
            ++m_heapsGivenBack;
            if (int(&h - m_heaps.data()) == m_draining)
                m_draining = -1;
            h.heap.Reset();
            h.ranges.reset(0);
            h.emptySince = {};
        }
    }
}

int GpuMemory::heapToDrain(double maxShare) const
{
    std::lock_guard lock(m_mutex);
    int first = -1, pick = -1;
    uint64_t pickUsed = 0, otherFree = 0, total = 0;
    for (size_t h = 0; h < m_heaps.size(); ++h) {
        const Heap& hp = m_heaps[h];
        if (!hp.heap)
            continue;
        ++total;
        if (first < 0) {
            first = int(h); // (kept even when empty: never worth draining)
            continue;
        }
        if (hp.ranges.empty() || double(hp.ranges.used()) > maxShare * double(kHeapBytes))
            continue;
        if (pick < 0 || hp.ranges.used() < pickUsed) {
            pick = int(h);
            pickUsed = hp.ranges.used();
        }
    }
    if (pick < 0 || total < 2)
        return -1;
    for (size_t h = 0; h < m_heaps.size(); ++h)
        if (m_heaps[h].heap && int(h) != pick)
            otherFree += kHeapBytes - m_heaps[h].ranges.used();
    // Room for all of it elsewhere, with a margin for fragments and for the streamer's next chunks.
    return otherFree > pickUsed * 2 + (32ull << 20) ? pick : -1;
}

ComPtr<ID3D12Resource> GpuMemory::createBufferElsewhere(uint64_t bytes, int avoid, GeometryBlock& block)
{
    block = {};
    const uint64_t size = (std::max<uint64_t>(bytes, 1) + kPlacement - 1) & ~(kPlacement - 1);
    int heapIndex = -1;
    uint64_t offset = RangeAllocator::kInvalid;
    ID3D12Heap* heap = nullptr;
    {
        std::lock_guard lock(m_mutex);
        uint64_t best = 0;
        for (size_t h = 0; h < m_heaps.size(); ++h) {
            Heap& hp = m_heaps[h];
            if (!hp.heap || int(h) == avoid || hp.ranges.largestFree() < size)
                continue;
            if (heapIndex < 0 || hp.ranges.used() > best) {
                heapIndex = int(h);
                best = hp.ranges.used();
            }
        }
        if (heapIndex < 0)
            return nullptr;
        offset = m_heaps[size_t(heapIndex)].ranges.allocate(size, kPlacement);
        if (offset == RangeAllocator::kInvalid)
            return nullptr;
        m_heaps[size_t(heapIndex)].emptySince = {};
        heap = m_heaps[size_t(heapIndex)].heap.Get();
    }
    ComPtr<ID3D12Resource> buffer;
    const D3D12_RESOURCE_DESC desc = bufferDescription(size);
    if (FAILED(m_device->CreatePlacedResource(heap, offset, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&buffer)))) {
        std::lock_guard lock(m_mutex);
        m_heaps[size_t(heapIndex)].ranges.free(offset);
        return nullptr;
    }
    block.heap = heapIndex;
    block.offset = offset;
    block.bytes = size;
    return buffer;
}

void GpuMemory::setDraining(int heap)
{
    std::lock_guard lock(m_mutex);
    m_draining = heap;
}

GpuMemoryStats GpuMemory::stats() const
{
    std::lock_guard lock(m_mutex);
    GpuMemoryStats s;
    uint64_t used = m_dedicatedBytes;
    for (const Heap& h : m_heaps)
        if (h.heap) {
            ++s.heaps;
            used += h.ranges.used();
        }
    s.heapMB = double(uint64_t(s.heaps) * kHeapBytes) / kMB;
    s.usedMB = double(used) / kMB;
    s.dedicatedMB = double(m_dedicatedBytes) / kMB;
    s.stagingMB = double(m_ringRanges.used() + m_overflowBytes) / kMB;
    s.stagingOverflowMB = double(m_overflowBytes) / kMB;
    s.heapsMade = m_heapsMade;
    s.heapsGivenBack = m_heapsGivenBack;
    s.overflows = m_overflows;
    return s;
}

} // namespace redline::d3d12
