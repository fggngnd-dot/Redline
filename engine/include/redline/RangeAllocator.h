#pragma once
// Hands out pieces of one big block (a GPU buffer, a heap) by offset.
// Best fit from a free list kept two ways (by size, to find a piece; by
// offset, to merge a freed piece with its free neighbours), so the block
// doesn't fragment into slivers as chunks of the world come and go.
// O(log n) per call. Not thread-safe: the owner locks.
#include <cstdint>
#include <iterator>
#include <map>

namespace redline {

class RangeAllocator {
public:
    static constexpr uint64_t kInvalid = ~uint64_t(0);

    RangeAllocator() = default;
    explicit RangeAllocator(uint64_t size) { reset(size); }

    void reset(uint64_t size)
    {
        m_bySize.clear();
        m_byOffset.clear();
        m_size = size;
        m_used = 0;
        if (size > 0)
            insertFree(0, size);
    }

    // An offset aligned to `align` (a power of two) for `bytes`, or kInvalid
    // if no free piece is big enough. The piece really taken may be up to
    // align-1 bytes bigger (its start padded); free() takes the offset given here.
    uint64_t allocate(uint64_t bytes, uint64_t align = 256)
    {
        if (bytes == 0)
            bytes = 1;
        // The smallest piece that could hold it even after padding to the
        // alignment; padding is at most align - 1.
        for (auto it = m_bySize.lower_bound(bytes); it != m_bySize.end(); ++it) {
            const uint64_t start = it->second, size = it->first;
            const uint64_t aligned = (start + align - 1) & ~(align - 1);
            const uint64_t pad = aligned - start;
            if (size < pad + bytes)
                continue;
            eraseFree(it);
            if (pad > 0)
                insertFree(start, pad);
            const uint64_t tail = size - pad - bytes;
            if (tail > 0)
                insertFree(aligned + bytes, tail);
            m_taken[aligned] = bytes;
            m_used += bytes;
            return aligned;
        }
        return kInvalid;
    }

    // Gives back a piece returned by allocate(). Unknown offsets are ignored.
    void free(uint64_t offset)
    {
        const auto t = m_taken.find(offset);
        if (t == m_taken.end())
            return;
        uint64_t start = offset, size = t->second;
        m_used -= size;
        m_taken.erase(t);
        // Merge with the free piece just after...
        auto next = m_byOffset.find(start + size);
        if (next != m_byOffset.end()) {
            size += next->second;
            eraseFreeAt(next->first, next->second);
        }
        // ...and the one just before.
        auto after = m_byOffset.lower_bound(start);
        if (after != m_byOffset.begin()) {
            const auto prev = std::prev(after);
            if (prev->first + prev->second == start) {
                start = prev->first;
                size += prev->second;
                eraseFreeAt(prev->first, prev->second);
            }
        }
        insertFree(start, size);
    }

    uint64_t size() const { return m_size; }
    uint64_t used() const { return m_used; }   // bytes handed out (without alignment padding)
    bool empty() const { return m_taken.empty(); }
    size_t pieces() const { return m_taken.size(); }
    size_t freePieces() const { return m_byOffset.size(); }
    uint64_t largestFree() const { return m_bySize.empty() ? 0 : std::prev(m_bySize.end())->first; }

private:
    void insertFree(uint64_t offset, uint64_t size)
    {
        m_byOffset[offset] = size;
        m_bySize.emplace(size, offset);
    }
    void eraseFree(std::multimap<uint64_t, uint64_t>::iterator it)
    {
        m_byOffset.erase(it->second);
        m_bySize.erase(it);
    }
    void eraseFreeAt(uint64_t offset, uint64_t size)
    {
        auto range = m_bySize.equal_range(size);
        for (auto it = range.first; it != range.second; ++it)
            if (it->second == offset) {
                m_bySize.erase(it);
                break;
            }
        m_byOffset.erase(offset);
    }

    uint64_t m_size = 0, m_used = 0;
    std::multimap<uint64_t, uint64_t> m_bySize; // size -> offset (free pieces)
    std::map<uint64_t, uint64_t> m_byOffset;    // offset -> size (free pieces)
    std::map<uint64_t, uint64_t> m_taken;       // offset -> size (handed out)
};

} // namespace redline
