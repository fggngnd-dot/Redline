#pragma once
// Microsoft DirectStorage for the Direct3D 12 renderer (perf Q4): reads
// files straight into video memory, decompressing GDeflate on the GPU (or
// on DirectStorage's own CPU threads where the GPU can't), with no upload
// buffer and no copy on the CPU in between. Only this file's .cpp knows
// dstorage.h; dstorage.dll is loaded at run time (LoadLibrary), so without
// it (or without the SDK at build time) create() says why and the renderer
// loads the old way.
//
// Used for the texture cache: each texture set's three arrays are stored as
// GDeflate blobs of one array slice's mip chain, in the GPU's copy layout
// (D3D12 GetCopyableFootprints), and requested as a whole slice at once
// (DSTORAGE_REQUEST_DESTINATION_MULTIPLE_SUBRESOURCES_RANGE).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace redline::d3d12 {

class DirectStorage {
public:
    // Null (and `why` set) when DirectStorage isn't there or won't start.
    // REDLINE_NO_DIRECTSTORAGE=1 turns it off.
    static std::unique_ptr<DirectStorage> create(ID3D12Device* device, std::string& why);
    ~DirectStorage();
    DirectStorage(const DirectStorage&) = delete;
    DirectStorage& operator=(const DirectStorage&) = delete;

    // Queues a read of `storedBytes` at `offset` in `path` into subresources
    // [first, first + count) of `texture` (which must be in the COMMON
    // state). `rawBytes` is the data's size after decompression, laid out as
    // GetCopyableFootprints lays out those subresources. False if the file
    // can't be opened.
    bool readSubresources(const std::string& path, uint64_t offset, uint32_t storedBytes, uint32_t rawBytes, bool gdeflate,
                          ID3D12Resource* texture, uint32_t first, uint32_t count);
    // Sends everything queued and waits for it. False (and `why`) if any
    // request failed; then none of this batch can be trusted.
    bool finish(std::string& why);
    size_t queued() const { return m_queued; }

    // GDeflate on the CPU, with DirectStorage's own codec (to write the cache,
    // and to read an entry back if the GPU path failed). Thread-safe.
    bool compress(const void* data, size_t bytes, std::vector<uint8_t>& out);
    bool decompress(const void* data, size_t bytes, void* out, size_t outBytes);

    struct Impl;

private:
    explicit DirectStorage(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
    size_t m_queued = 0;
};

} // namespace redline::d3d12
