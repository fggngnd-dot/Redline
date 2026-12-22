#include "DirectStorage.h"

#include "redline/Log.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <unordered_map>

#ifdef REDLINE_HAS_DIRECTSTORAGE
#include <wrl/client.h>

#include <dstorage.h>
#endif

namespace redline::d3d12 {

#ifdef REDLINE_HAS_DIRECTSTORAGE

using Microsoft::WRL::ComPtr;

namespace {

std::string hex(HRESULT hr)
{
    char b[16];
    std::snprintf(b, sizeof b, "0x%08lx", static_cast<unsigned long>(hr));
    return b;
}

} // namespace

struct DirectStorage::Impl {
    HMODULE module = nullptr;
    ComPtr<IDStorageFactory> factory;
    ComPtr<IDStorageQueue> queue;
    ComPtr<ID3D12Fence> fence;
    HANDLE event = nullptr;
    uint64_t signaled = 0;
    std::unordered_map<std::string, ComPtr<IDStorageFile>> files; // open until finish()
    decltype(&DStorageCreateCompressionCodec) createCodec = nullptr;
    std::mutex codecMutex;
    std::vector<ComPtr<IDStorageCompressionCodec>> codecs; // spare ones, one per thread at a time

    ComPtr<IDStorageCompressionCodec> takeCodec()
    {
        {
            std::lock_guard lock(codecMutex);
            if (!codecs.empty()) {
                ComPtr<IDStorageCompressionCodec> c = std::move(codecs.back());
                codecs.pop_back();
                return c;
            }
        }
        ComPtr<IDStorageCompressionCodec> c;
        if (!createCodec || FAILED(createCodec(DSTORAGE_COMPRESSION_FORMAT_GDEFLATE, 1, IID_PPV_ARGS(&c))))
            return nullptr;
        return c;
    }
    void giveBack(ComPtr<IDStorageCompressionCodec> c)
    {
        if (!c)
            return;
        std::lock_guard lock(codecMutex);
        codecs.push_back(std::move(c));
    }

    ~Impl()
    {
        files.clear();
        codecs.clear();
        queue.Reset();
        factory.Reset();
        if (event)
            CloseHandle(event);
        // (dstorage.dll stays loaded: it may keep worker threads until the process ends.)
    }
};

std::unique_ptr<DirectStorage> DirectStorage::create(ID3D12Device* device, std::string& why)
{
    if (const char* off = std::getenv("REDLINE_NO_DIRECTSTORAGE"); off && *off && *off != '0') {
        why = "off (REDLINE_NO_DIRECTSTORAGE)";
        return nullptr;
    }
    auto impl = std::make_unique<Impl>();
    impl->module = LoadLibraryW(L"dstorage.dll");
    if (!impl->module) {
        why = "dstorage.dll not found next to the game (re-run CMake configure to download it)";
        return nullptr;
    }
    auto getFactory = reinterpret_cast<decltype(&DStorageGetFactory)>(GetProcAddress(impl->module, "DStorageGetFactory"));
    impl->createCodec =
        reinterpret_cast<decltype(&DStorageCreateCompressionCodec)>(GetProcAddress(impl->module, "DStorageCreateCompressionCodec"));
    if (!getFactory || !impl->createCodec) {
        why = "dstorage.dll is too old (no DStorageGetFactory / DStorageCreateCompressionCodec)";
        return nullptr;
    }
    HRESULT hr = getFactory(IID_PPV_ARGS(&impl->factory));
    if (FAILED(hr)) {
        why = "DStorageGetFactory failed (" + hex(hr) + ")";
        return nullptr;
    }
    DSTORAGE_QUEUE_DESC qd{};
    qd.SourceType = DSTORAGE_REQUEST_SOURCE_FILE;
    qd.Capacity = DSTORAGE_MAX_QUEUE_CAPACITY;
    qd.Priority = DSTORAGE_PRIORITY_NORMAL;
    qd.Name = "Redline textures";
    qd.Device = device;
    hr = impl->factory->CreateQueue(&qd, IID_PPV_ARGS(&impl->queue));
    if (FAILED(hr)) {
        why = "could not make a DirectStorage queue (" + hex(hr) + ")";
        return nullptr;
    }
    hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&impl->fence));
    impl->event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (FAILED(hr) || !impl->event) {
        why = "could not make a fence for DirectStorage";
        return nullptr;
    }
    why = "ready (GDeflate)";
    return std::unique_ptr<DirectStorage>(new DirectStorage(std::move(impl)));
}

DirectStorage::DirectStorage(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

DirectStorage::~DirectStorage()
{
    if (m_queued > 0) {
        std::string ignored;
        finish(ignored); // nothing may still be writing into textures when they go
    }
}

bool DirectStorage::readSubresources(const std::string& path, uint64_t offset, uint32_t storedBytes, uint32_t rawBytes,
                                     bool gdeflate, ID3D12Resource* texture, uint32_t first, uint32_t count)
{
    Impl& s = *m_impl;
    auto it = s.files.find(path);
    if (it == s.files.end()) {
        ComPtr<IDStorageFile> file;
        if (FAILED(s.factory->OpenFile(std::filesystem::path(path).wstring().c_str(), IID_PPV_ARGS(&file))))
            return false;
        it = s.files.emplace(path, std::move(file)).first;
    }
    DSTORAGE_REQUEST r{};
    r.Options.SourceType = DSTORAGE_REQUEST_SOURCE_FILE;
    r.Options.DestinationType = DSTORAGE_REQUEST_DESTINATION_MULTIPLE_SUBRESOURCES_RANGE;
    r.Options.CompressionFormat = gdeflate ? DSTORAGE_COMPRESSION_FORMAT_GDEFLATE : DSTORAGE_COMPRESSION_FORMAT_NONE;
    r.Source.File.Source = it->second.Get();
    r.Source.File.Offset = offset;
    r.Source.File.Size = storedBytes;
    r.UncompressedSize = rawBytes;
    r.Destination.MultipleSubresourcesRange.Resource = texture;
    r.Destination.MultipleSubresourcesRange.FirstSubresource = first;
    r.Destination.MultipleSubresourcesRange.NumSubresources = count;
    s.queue->EnqueueRequest(&r);
    ++m_queued;
    return true;
}

bool DirectStorage::finish(std::string& why)
{
    Impl& s = *m_impl;
    if (m_queued == 0)
        return true;
    s.queue->EnqueueSignal(s.fence.Get(), ++s.signaled);
    s.queue->Submit();
    if (s.fence->GetCompletedValue() < s.signaled) {
        s.fence->SetEventOnCompletion(s.signaled, s.event);
        WaitForSingleObject(s.event, INFINITE);
    }
    m_queued = 0;
    s.files.clear();
    DSTORAGE_ERROR_RECORD record{};
    s.queue->RetrieveErrorRecord(&record);
    if (record.FailureCount > 0) {
        why = std::to_string(record.FailureCount) + " request(s) failed, first " + hex(record.FirstFailure.HResult);
        return false;
    }
    return true;
}

bool DirectStorage::compress(const void* data, size_t bytes, std::vector<uint8_t>& out)
{
    ComPtr<IDStorageCompressionCodec> codec = m_impl->takeCodec();
    if (!codec)
        return false;
    out.resize(codec->CompressBufferBound(bytes));
    size_t written = 0;
    const HRESULT hr = codec->CompressBuffer(data, bytes, DSTORAGE_COMPRESSION_DEFAULT, out.data(), out.size(), &written);
    m_impl->giveBack(std::move(codec));
    if (FAILED(hr))
        return false;
    out.resize(written);
    return true;
}

bool DirectStorage::decompress(const void* data, size_t bytes, void* out, size_t outBytes)
{
    ComPtr<IDStorageCompressionCodec> codec = m_impl->takeCodec();
    if (!codec)
        return false;
    size_t written = 0;
    const HRESULT hr = codec->DecompressBuffer(data, bytes, out, outBytes, &written);
    m_impl->giveBack(std::move(codec));
    return SUCCEEDED(hr) && written == outBytes;
}

#else // no SDK at build time

struct DirectStorage::Impl {};

std::unique_ptr<DirectStorage> DirectStorage::create(ID3D12Device*, std::string& why)
{
    why = "not built in (no DirectStorage SDK at configure time)";
    return nullptr;
}
DirectStorage::DirectStorage(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
DirectStorage::~DirectStorage() = default;
bool DirectStorage::readSubresources(const std::string&, uint64_t, uint32_t, uint32_t, bool, ID3D12Resource*, uint32_t, uint32_t)
{
    return false;
}
bool DirectStorage::finish(std::string&) { return true; }
bool DirectStorage::compress(const void*, size_t, std::vector<uint8_t>&) { return false; }
bool DirectStorage::decompress(const void*, size_t, void*, size_t) { return false; }

#endif

} // namespace redline::d3d12
