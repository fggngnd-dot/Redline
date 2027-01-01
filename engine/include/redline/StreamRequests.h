#pragma once
// Streaming request lists: cutting across the map without a loading screen.
//
// Rockstar's games keep, for every scripted sequence (cutscenes, the opening
// credits montage), a recorded list of where the camera is at each moment
// and what the world has to have loaded for it ("Streaming Request Lists",
// used since at least GTA 5). Because the list knows every cut in advance,
// the streamer reads a few seconds ahead and loads the next shot's place,
// across town or across the map, before the cut happens. Black title cards
// are load windows: the camera already sits at the next shot behind them.
// Research doc: "How Rockstar cuts across the map instantly: study breakdown
// and Redline plan" (https://claude.ai/artifact/HZtLmGE56TYWc799EJMsDh).
//
// Here:
//   Sequence   the list: shots (with their camera, sampled), and per shot the
//              chunk layers it needs and when each is first needed. Saved as
//              a small text file (.srl) so it can be recorded once from play,
//              checked in CI and drawn on a map (tools/srl/).
//   Recorder   builds one from camera samples (the streamer says what a
//              camera at each sample would draw: WorldStreamer::wantedFrom).
//   Player     each frame, given the sequence's clock, hands the streamer the
//              next few seconds' needs with deadlines (setRequests), keeps
//              more future shots loaded when there's room (an SSD and spare
//              video memory: "much more aggressively"), and says whether the
//              next shot is ready (a card can be held a moment if not).
//   compare    the check that a recorded list still matches the sequence as
//              it plays now (the study notes the lists "diverge at times").

#include "redline/WorldStreamer.h"

#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace redline::srl {

struct CameraSample {
    float t = 0.0f;                        // seconds into the sequence
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    float fovY = 60.0f;                    // degrees
    float groundLevel = 0.0f;              // StreamView::groundLevel
};

struct Shot {
    std::string name;
    float start = 0.0f, end = 0.0f; // seconds into the sequence
    // A black card (a title or credits card): nothing of the world shows,
    // but the camera already sits at the next shot. Its needs are the next
    // shot's, due when the card ends.
    bool card = false;
    std::vector<CameraSample> cameras;
};

struct Need {
    ChunkCoord chunk;
    int layer = 0;
    float from = 0.0f; // seconds into the sequence when first needed
};

// What the streamer was set up with when a list was recorded: a list is only
// good for the same chunks and detail ranges.
struct StreamerShape {
    float chunkSize = 0.0f;
    glm::vec2 origin{0.0f};
    std::vector<float> lodRanges, extraRanges;
    float fadeBand = 0.0f, unloadMargin = 0.0f;
    static StreamerShape of(const StreamerSettings& s);
    bool matches(const StreamerSettings& s) const;
};

struct Sequence {
    std::string name;
    StreamerShape shape;
    std::vector<Shot> shots;
    std::vector<std::vector<Need>> needs; // per shot, by `from`

    float length() const { return shots.empty() ? 0.0f : shots.back().end; }
    int shotAt(float t) const;            // -1 before the start / after the end
    // Distinct chunk layers over the whole sequence (the study's sequence: 27,418 assets).
    size_t distinctLayers() const;
    // Seconds of the longest single jump between shots (metres), for the report.
    float longestCut() const;
};

// Text form (one line each: header, shots, camera samples, needs).
std::string save(const Sequence& s);
bool load(const std::string& text, Sequence& out, std::string* error = nullptr);
bool saveFile(const std::string& path, const Sequence& s);
bool loadFile(const std::string& path, Sequence& out, std::string* error = nullptr);

// Builds a list from camera samples. Shots in order; samples in time order.
class Recorder {
public:
    Recorder(std::string name, const WorldStreamer& streamer);
    // Starts a shot (ends the last one at `t`).
    void shot(const std::string& name, float t, bool card);
    void sample(const CameraSample& cam);
    // Ends the last shot at `t` and works out every shot's needs.
    Sequence finish(float t);

private:
    Sequence m_seq;
    const WorldStreamer& m_streamer;
};

// Works a sequence's needs out again from its camera samples, for the
// streamer as it is set up now (a list recorded with other ranges, or one
// made from a sequence whose cameras are known in code).
void derive(Sequence& s, const WorldStreamer& streamer);

// How a recorded list differs from the sequence as it plays now.
struct Drift {
    struct ShotDrift {
        std::string name;
        float metres = 0.0f;   // camera position, worst sample
        float degrees = 0.0f;  // camera direction, worst sample
        size_t missing = 0;    // layers needed now that the list doesn't have
        size_t extra = 0;      // layers the list has that aren't needed now
    };
    std::vector<ShotDrift> shots;  // only the ones that drift
    bool shapeChanged = false;     // the streamer's chunks or ranges changed
    bool shotsChanged = false;     // a different number or order of shots
    bool any() const { return shapeChanged || shotsChanged || !shots.empty(); }
    std::string report() const;
};
Drift compare(const Sequence& recorded, const Sequence& now, float metres = 2.0f, float degrees = 3.0f);

struct PlayerSettings {
    // Always look at least this far ahead (seconds), and never further than
    // the second figure.
    float minLookahead = 3.0f;
    float maxLookahead = 14.0f;
    // Past the minimum, keep adding future shots while the list stays under
    // this many chunk layers. Raise it with spare video memory and fast
    // storage (setRoom); it falls under memory pressure.
    size_t maxLayers = 2400;
    // A card may be held this much longer (seconds) when the next shot isn't ready.
    float maxHold = 3.0f;
    // A shot counts as ready at this share of its needs loaded.
    float readyShare = 0.97f;
};

struct PlayerStats {
    size_t cuts = 0;          // shots started
    size_t lateCuts = 0;      // started with less than readyShare loaded
    float worstReadiness = 1.0f;
    float holdSeconds = 0.0f; // time cards were held, in all
    float lookahead = 0.0f;   // seconds ahead the list covers now
    size_t requested = 0;     // layers on the list now
    size_t requestedPeak = 0;
    float lastCutReadiness = 1.0f;
    std::string lastLate;     // the last late shot's name
};

class Player {
public:
    explicit Player(PlayerSettings settings = {}) : m_settings(settings) {}

    void start(const Sequence* sequence);
    void stop(WorldStreamer& streamer);
    bool playing() const { return m_seq != nullptr; }
    const Sequence* sequence() const { return m_seq; }

    // Call every frame with the sequence's clock (seconds; wraps are the
    // caller's business: start() again). Sets the streamer's request list.
    void update(WorldStreamer& streamer, float t);

    // The share of a shot's needs on the GPU now.
    float readiness(const WorldStreamer& streamer, int shot) const;
    // True while a card should be held: the card has run its time and the
    // shot after it isn't ready (at most maxHold seconds per card).
    bool hold(const WorldStreamer& streamer, float t, float dt);

    // Room for looking ahead: e.g. layers that fit in the video memory spare.
    void setRoom(size_t maxLayers) { m_settings.maxLayers = maxLayers; }
    const PlayerSettings& settings() const { return m_settings; }
    const PlayerStats& stats() const { return m_stats; }

private:
    PlayerSettings m_settings;
    const Sequence* m_seq = nullptr;
    PlayerStats m_stats;
    int m_lastShot = -1;
    int m_heldCard = -1;
    float m_heldFor = 0.0f;
    std::vector<StreamRequest> m_list;
};

} // namespace redline::srl
