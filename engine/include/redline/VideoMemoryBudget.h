#pragma once
// Keeps the game inside the video memory Windows gives it.
//
// On an 8 GB card (the RTX 5060) the city, its textures and the renderer's
// targets come close to the whole card. Past the budget Windows starts
// paging video memory over PCIe and frames hitch for whole seconds, so the
// things that can give memory back register here, cheapest to lose first:
//
//   * the world streamer's cache of chunks it recently unloaded (lost: a
//     rebuild if you drive back), see WorldStreamer::useBudget;
//   * streaming texture tiles (virtual textures, G4; lost: blurrier far textures);
//   * then the streamer pulls the detailed level's reach in
//     (WorldStreamer: detailScale, down to StreamerSettings::minDetailScale).
//
// Once a frame, update() takes the renderer's numbers (RenderStats
// gpuMemoryMB / gpuBudgetMB, from DXGI's QueryVideoMemoryInfo). When usage
// passes the target (the budget less a reserve for spikes: new render
// targets on a resize, the driver, other programs) it asks the categories,
// in order, to free the difference. headroomMB() tells the ones that grow
// (caches) how much they may still take.
//
// With no budget reported (OpenGL), known() is false: categories keep their
// own fixed limits.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace redline {

class VideoMemoryBudget {
public:
    struct Category {
        std::string name;
        int order = 0;                                // lower = asked to shrink first
        std::function<double()> usedMB;               // what it holds now
        std::function<double(double wantMB)> shrink;  // free about wantMB; returns MB freed
    };

    // Returns an id for remove().
    int add(Category category);
    void remove(int id);

    // Once a frame. usageMB/budgetMB <= 0 = not known.
    void update(double usageMB, double budgetMB);

    bool known() const { return m_budget > 0.0; }
    double usageMB() const { return m_usage; }
    double budgetMB() const { return m_budget; }
    // The budget less the reserve: where shrinking starts.
    double targetMB() const { return m_target; }
    // usage / target: past 1 = shrinking; 0 when not known.
    double pressure() const { return m_target > 0.0 ? m_usage / m_target : 0.0; }
    // Room left under the target (negative = over). 0 when not known.
    double headroomMB() const { return m_target > 0.0 ? m_target - m_usage : 0.0; }
    // MB the categories gave back since the start, and times asked.
    double freedMB() const { return m_freed; }
    uint64_t shrinks() const { return m_shrinks; }

    // What each category holds, for the stats screen: "cache 412 MB, tiles 96 MB".
    std::string summary() const;

    // Reserve kept free below Windows' budget: max(kReserveMB, kReserveShare x budget).
    static constexpr double kReserveMB = 320.0;
    static constexpr double kReserveShare = 0.05;

private:
    struct Entry {
        int id;
        Category category;
    };
    std::vector<Entry> m_entries; // sorted by order
    int m_nextId = 1;
    double m_usage = 0.0, m_budget = 0.0, m_target = 0.0, m_freed = 0.0;
    uint64_t m_shrinks = 0;
};

} // namespace redline
