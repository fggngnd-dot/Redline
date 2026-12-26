#include "CarPacks.h"

#include "CarModels.h"

#include <redline/Log.h>

#include <chrono>
#include <cstdio>
#include <future>
#include <memory>
#include <mutex>

namespace sandbox::carpacks {

namespace {

constexpr float kKeepSeconds = 60.0f; // a model with no car about is let go this long after the last one left

struct Slot {
    enum class State { Idle, Loading, Ready } state = State::Idle;
    std::future<std::unique_ptr<CarModelData>> load;
    float unused = 0.0f;
};

std::mutex g_lock;
bool g_waitForReads = false; // waitForReads()
std::vector<CarModelData>* g_models = nullptr;
std::vector<Slot> g_slots;

std::unique_ptr<CarModelData> readPack(int model, CarShape shape)
{
    auto out = std::make_unique<CarModelData>();
    if (!loadCarPackMeshes(carCatalogue()[size_t(model)], shape, *out))
        out.reset();
    return out;
}

void takeIn(int model, CarModelData& from)
{
    CarModelData& m = (*g_models)[size_t(model)];
    m.body = std::move(from.body);
    m.glass = std::move(from.glass);
    m.bodyMid = std::move(from.bodyMid);
    m.bodyFar = std::move(from.bodyFar);
    m.wheel = std::move(from.wheel);
    m.wheelFar = std::move(from.wheelFar);
    m.wheelRear = std::move(from.wheelRear);
    m.wheelRearFar = std::move(from.wheelRearFar);
    m.wheelRim = std::move(from.wheelRim);
    m.wheelRimFar = std::move(from.wheelRimFar);
    m.tyreFlat = std::move(from.tyreFlat);
    m.tyreFlatFar = std::move(from.tyreFlatFar);
    m.caliper = std::move(from.caliper);
    m.caliperRear = std::move(from.caliperRear);
    // A heavy truck's work pieces cut out of the light bodies: matched to its parts by name.
    m.lightPieces = std::move(from.lightPieces);
    for (auto& lp : m.lightPieces)
        for (size_t k = 0; k < m.parts.size(); ++k)
            if (lp.part < 0 && m.parts[k].name == lp.name)
                lp.part = int(k);
    ++m.packVersion;
}

void note(const char* what, int model)
{
    const CarDesign& d = carCatalogue()[size_t(model)];
    redline::log::info(std::string("Car pack: ") + what + " " + d.make + " " + d.model);
}

void letGo(int model)
{
    note("let go of", model);
    CarModelData& m = (*g_models)[size_t(model)];
    for (redline::MeshData* d : {&m.body, &m.glass, &m.bodyMid, &m.bodyFar, &m.wheel, &m.wheelFar, &m.wheelRear, &m.wheelRearFar,
                                 &m.wheelRim, &m.wheelRimFar, &m.tyreFlat, &m.tyreFlatFar, &m.caliper, &m.caliperRear})
        *d = redline::MeshData{};
    m.lightPieces.clear();
    m.lightPieces.shrink_to_fit();
    ++m.packVersion;
}

bool lazy(int model)
{
    return g_models && model >= 0 && size_t(model) < g_models->size() && (*g_models)[size_t(model)].lazyPack;
}

size_t meshBytes(const redline::MeshData& d)
{
    return d.vertices.size() * sizeof(redline::Vertex) + d.indices.size() * sizeof(uint32_t);
}

} // namespace

void attach(std::vector<CarModelData>* models)
{
    std::lock_guard<std::mutex> l(g_lock);
    for (Slot& s : g_slots)
        if (s.load.valid())
            s.load.wait();
    g_models = models;
    g_slots.clear();
    if (models)
        g_slots.resize(models->size());
}

void detach(const std::vector<CarModelData>* models)
{
    if (g_models == models)
        attach(nullptr);
}

void waitForReads(bool on)
{
    g_waitForReads = on;
}

bool ready(int model)
{
    if (!lazy(model))
        return true;
    std::lock_guard<std::mutex> l(g_lock);
    return g_slots[size_t(model)].state == Slot::State::Ready;
}

void request(int model)
{
    if (!lazy(model))
        return;
    std::lock_guard<std::mutex> l(g_lock);
    Slot& s = g_slots[size_t(model)];
    s.unused = 0.0f;
    if (s.state != Slot::State::Idle)
        return;
    s.state = Slot::State::Loading;
    s.load = std::async(std::launch::async, readPack, model, (*g_models)[size_t(model)].shape);
}

void loadNow(int model)
{
    if (!lazy(model))
        return;
    std::unique_lock<std::mutex> l(g_lock);
    Slot& s = g_slots[size_t(model)];
    s.unused = 0.0f;
    if (s.state == Slot::State::Ready)
        return;
    const auto t0 = std::chrono::steady_clock::now();
    std::unique_ptr<CarModelData> got = s.state == Slot::State::Loading ? s.load.get() : readPack(model, (*g_models)[size_t(model)].shape);
    if (got)
        takeIn(model, *got);
    s.state = got ? Slot::State::Ready : Slot::State::Idle;
    char msg[160];
    std::snprintf(msg, sizeof msg, "Car pack: read %s %s at once (%.0f ms)", carCatalogue()[size_t(model)].make.c_str(),
                  carCatalogue()[size_t(model)].model.c_str(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
}

void update(const std::vector<bool>& inUse, float seconds)
{
    if (!g_models)
        return;
    std::lock_guard<std::mutex> l(g_lock);
    for (size_t i = 0; i < g_slots.size(); ++i) {
        Slot& s = g_slots[i];
        if (s.state == Slot::State::Loading && (g_waitForReads || s.load.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
            std::unique_ptr<CarModelData> got = s.load.get();
            if (got) {
                takeIn(int(i), *got);
                note("read in the background", int(i));
            }
            s.state = got ? Slot::State::Ready : Slot::State::Idle;
            s.unused = 0.0f;
        } else if (s.state == Slot::State::Ready) {
            if (i < inUse.size() && inUse[i])
                s.unused = 0.0f;
            else if ((s.unused += seconds) > kKeepSeconds) {
                letGo(int(i));
                s.state = Slot::State::Idle;
                s.unused = 0.0f;
            }
        }
    }
}

void letGoSoon(int model)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (lazy(model) && size_t(model) < g_slots.size() && g_slots[size_t(model)].state == Slot::State::Ready)
        g_slots[size_t(model)].unused = kKeepSeconds;
}

int residentCount()
{
    std::lock_guard<std::mutex> l(g_lock);
    int n = 0;
    for (const Slot& s : g_slots)
        n += s.state == Slot::State::Ready ? 1 : 0;
    return n;
}

size_t residentBytes()
{
    std::lock_guard<std::mutex> l(g_lock);
    size_t b = 0;
    for (size_t i = 0; i < g_slots.size(); ++i)
        if (g_slots[i].state == Slot::State::Ready) {
            const CarModelData& m = (*g_models)[i];
            for (const redline::MeshData* d : {&m.body, &m.glass, &m.bodyMid, &m.bodyFar, &m.wheel, &m.wheelFar, &m.wheelRear, &m.wheelRearFar,
                                               &m.wheelRim, &m.wheelRimFar, &m.tyreFlat, &m.tyreFlatFar, &m.caliper, &m.caliperRear})
                b += meshBytes(*d);
            for (const auto& lp : m.lightPieces)
                b += meshBytes(lp.mesh);
        }
    return b;
}

void finishLoads()
{
    std::vector<bool> none;
    {
        std::lock_guard<std::mutex> l(g_lock);
        for (Slot& s : g_slots)
            if (s.state == Slot::State::Loading)
                s.load.wait();
    }
    update(none, 0.0f);
}

} // namespace sandbox::carpacks
