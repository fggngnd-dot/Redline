#pragma once
// Redline's radio stations as programmes, not audio (radio R1).
//
// A station is a running schedule of short pieces, the way real radio
// automation works and the way GTA and Saints Row build theirs: songs, DJ
// links, ad breaks, station IDs, later news. A StationClock knows which piece
// is on and how far in; it runs on the play clock whether anyone listens or
// not, so tuning in drops you into the middle of a song, and every radio on
// the same station (your car, the corner shop, a passing car) plays the same
// moment. Nothing here touches audio: GameRadio turns the clock into sound.
//
// The hour follows a format clock (TuneTracker's "Understanding format
// clocks"): an ID at the top of the hour, ad breaks spread out (default
// :10, :31, :49 of a broadcast hour), a song never twice in a row or by the
// same artist inside the separation window, energy alternating so the hour
// doesn't tire, and a DJ link over about one song intro in three, timed to
// finish just before the vocal comes in (the "post").
//
// Content lives in assets/sounds/stations/: stations.txt lists the stations
// in dial order; each <id>/station.txt names its songs (with their intro and
// outro marks), links and IDs; ads/ads.txt is the shared ad pool. Every file
// is a real recording (songs) or a rendered voice (DJs, ads), see CREDITS.md.

#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>

namespace sandbox::radio {

struct Song {
    std::string file;  // under assets/sounds, no extension: "stations/blues/songs/mud_on_the_dial"
    std::string id;    // the file's last part: "mud_on_the_dial" (DJ links name songs by it)
    std::string title, artist, licence;
    float length = 0.0f;     // seconds
    float introEnd = 0.0f;   // the "post": where the vocal or the theme comes in (DJs finish before it)
    float outroStart = 0.0f; // where the song starts winding down
    float bpm = 0.0f;
    int energy = 2;          // 1 low .. 3 high
};

// Anything spoken or jingled: a DJ link, a station ID, an ad.
struct Spot {
    std::string file;
    std::string kind;  // "link", "id", "ad", "news"
    std::string tag;   // links: "intro:<song id>", "outro:<song id>", "time:morning|day|evening|night",
                       // "weather:rain|snow|storm|fog|clear", "general"; ads: the brand
    float length = 0.0f;
};

enum class Band { FM, AM };

struct StationInfo {
    std::string id, name, dial, dj, genre;
    Band band = Band::FM;
    std::vector<Song> songs;
    std::vector<Spot> spots;              // links and IDs
    std::vector<float> adBreaks{10.0f, 31.0f, 49.0f}; // minutes past the broadcast hour
    int adsPerBreak = 2;
    float linkChance = 0.35f;             // a DJ link over a song's intro
    float artistGapSeconds = 1800.0f;     // the same artist not again inside this
};

// What the DJs can talk about right now.
struct RadioContext {
    float hour = 12.0f; // game clock, 0..24
    bool rain = false, snow = false, storm = false, fog = false;
    const char* timeOfDay() const;   // "morning", "day", "evening", "night"
    const char* weather() const;     // "storm", "snow", "rain", "fog", "clear"
};

enum class SegmentKind { Song, Link, Ad, Id, Silence };

// One piece on air.
struct Segment {
    uint64_t serial = 0;          // a new number for every piece the station plays
    SegmentKind kind = SegmentKind::Silence;
    std::string file;             // the main recording (empty: dead air)
    float length = 5.0f;          // seconds
    // A DJ talking over the start of a song (empty: none). Ends before the post.
    std::string overlay;
    float overlayAt = 0.0f, overlayLength = 0.0f;
    int song = -1;                // index in StationInfo::songs
    std::string title, artist;    // for the HUD ("now playing")
};

class StationClock {
public:
    // `seed`: the station's own luck (same seed, same broadcast). `startAt`:
    // seconds into the broadcast when play begins (stations don't all start
    // on a song's first bar).
    // `ads`: the shared ad pool (RadioLibrary::ads()); both must outlive the clock.
    StationClock(const StationInfo& info, const std::vector<Spot>& ads, uint32_t seed, double startAt = 0.0,
                 const RadioContext& ctx = {});

    // Moves the broadcast on by `seconds` of play (0 while paused).
    void advance(double seconds, const RadioContext& ctx);

    const StationInfo& info() const { return *m_info; }
    const Segment& segment() const { return m_now; }
    double position() const { return m_pos; }        // seconds into the segment
    double broadcastSeconds() const { return m_clock; }
    // Minutes past the broadcast hour (0..60).
    float minuteOfHour() const;
    // The last few pieces, newest first (checks and the dev overlay).
    const std::deque<Segment>& history() const { return m_history; }

private:
    void next(const RadioContext& ctx);
    Segment pickSong(const RadioContext& ctx);
    const Spot* pickSpot(const std::vector<Spot>& from, const std::string& kind, const std::string& tag, float maxLength);
    const Spot* pickLink(const Song& song, const RadioContext& ctx, float maxLength);

    const StationInfo* m_info;
    const std::vector<Spot>* m_ads;
    std::mt19937 m_rng;
    Segment m_now;
    double m_pos = 0.0, m_clock = 0.0;
    uint64_t m_serial = 0;
    std::deque<Segment> m_queue;   // pieces already decided (an ad break, its ID)
    std::deque<Segment> m_history;
    std::vector<int> m_recentSongs;
    std::vector<std::pair<std::string, double>> m_artistPlayed; // artist, broadcast seconds
    std::vector<std::string> m_recentSpots;
    int m_lastBreak = -1;  // broadcast hour * 100 + break index of the last ad break played
    int m_lastIdHour = -1;
    int m_lastEnergy = 0;
    bool m_lastWasLink = false;
};

// Every station and the shared ad pool, read once from assets/sounds/stations.
class RadioLibrary {
public:
    // `soundsFolder`: assets/sounds (SoundBank::shared().folder()).
    bool load(const std::string& soundsFolder);
    const std::vector<StationInfo>& stations() const { return m_stations; }
    const std::vector<Spot>& ads() const { return m_ads; }
    const std::string& folder() const { return m_folder; }
    // A piece's recording: "name.mp3" as written, or "name" = name.flac.
    std::string path(const std::string& file) const { return m_folder + "/" + withExtension(file); }
    static std::string withExtension(const std::string& file)
    {
        const auto dot = file.find_last_of('.');
        const auto slash = file.find_last_of('/');
        return (dot != std::string::npos && (slash == std::string::npos || dot > slash)) ? file : file + ".flac";
    }
    // Problems found while loading (a missing file, a link longer than its intro...).
    const std::vector<std::string>& problems() const { return m_problems; }

    // The game's library (assets/sounds/stations), loaded on first use.
    static const RadioLibrary& shared();

private:
    bool loadStation(const std::string& id, StationInfo& out);
    std::vector<StationInfo> m_stations;
    std::vector<Spot> m_ads;
    std::string m_folder;
    std::vector<std::string> m_problems;
};

// One "key=value | key=value" line from a station file.
std::vector<std::pair<std::string, std::string>> parseFields(const std::string& line);

} // namespace sandbox::radio
