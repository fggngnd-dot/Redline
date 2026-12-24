#include "radio/Station.h"

#include <redline/AudioStream.h>
#include <redline/Log.h>
#include <redline/SoundBank.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sandbox::radio {

namespace {

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return {};
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

float toFloat(const std::string& s, float fallback)
{
    try {
        size_t used = 0;
        const float v = std::stof(s, &used);
        return used > 0 ? v : fallback;
    } catch (...) {
        return fallback;
    }
}

std::string lastPart(const std::string& file)
{
    // "stations/blueline/night_shift.mp3" -> "night_shift" (intro:<id> tags use it)
    const size_t slash = file.find_last_of('/');
    std::string name = slash == std::string::npos ? file : file.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

} // namespace

// ---- Context --------------------------------------------------------------------

const char* RadioContext::timeOfDay() const
{
    if (hour >= 5.0f && hour < 11.0f)
        return "morning";
    if (hour >= 11.0f && hour < 17.0f)
        return "day";
    if (hour >= 17.0f && hour < 21.0f)
        return "evening";
    return "night";
}

const char* RadioContext::weather() const
{
    if (storm)
        return "storm";
    if (snow)
        return "snow";
    if (rain)
        return "rain";
    if (fog)
        return "fog";
    return "clear";
}

// ---- The clock ------------------------------------------------------------------

StationClock::StationClock(const StationInfo& info, const std::vector<Spot>& ads, uint32_t seed, double startAt,
                           const RadioContext& ctx)
    : m_info(&info), m_ads(&ads), m_rng(seed)
{
    next(ctx);
    // A station switched on mid-broadcast: run it forward to where it would be.
    if (startAt > 0.0)
        advance(startAt, ctx);
}

float StationClock::minuteOfHour() const
{
    return float(std::fmod(m_clock, 3600.0) / 60.0);
}

void StationClock::advance(double seconds, const RadioContext& ctx)
{
    if (seconds <= 0.0)
        return;
    // Piece by piece, so each next pick sees the broadcast clock as it was when
    // that piece ended (one long step lands where many short ones would).
    int guard = 0;
    while (guard++ < 100000) {
        const double left = double(std::max(m_now.length, 0.25f)) - m_pos;
        if (seconds < left) {
            m_pos += seconds;
            m_clock += seconds;
            return;
        }
        m_clock += left;
        seconds -= left;
        m_pos = 0.0;
        next(ctx);
    }
}

const Spot* StationClock::pickSpot(const std::vector<Spot>& from, const std::string& kind, const std::string& tag,
                                   float maxLength)
{
    std::vector<const Spot*> fit, fresh;
    for (const Spot& s : from) {
        if (s.kind != kind || (!tag.empty() && s.tag != tag) || s.length > maxLength || s.length <= 0.0f)
            continue;
        fit.push_back(&s);
        if (std::find(m_recentSpots.begin(), m_recentSpots.end(), s.file) == m_recentSpots.end())
            fresh.push_back(&s);
    }
    const auto& pool = fresh.empty() ? fit : fresh;
    if (pool.empty())
        return nullptr;
    const Spot* s = pool[std::uniform_int_distribution<size_t>(0, pool.size() - 1)(m_rng)];
    m_recentSpots.push_back(s->file);
    if (m_recentSpots.size() > 8)
        m_recentSpots.erase(m_recentSpots.begin());
    return s;
}

const Spot* StationClock::pickLink(const Song& song, const RadioContext& ctx, float maxLength)
{
    // The DJ's own words for this record first, then the hour or the weather, then anything.
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    if (const Spot* s = pickSpot(m_info->spots, "link", "intro:" + song.id, maxLength))
        return s;
    const std::string weather = ctx.weather();
    if (weather != "clear" && u(m_rng) < 0.6f)
        if (const Spot* s = pickSpot(m_info->spots, "link", "weather:" + weather, maxLength))
            return s;
    if (u(m_rng) < 0.5f)
        if (const Spot* s = pickSpot(m_info->spots, "link", std::string("time:") + ctx.timeOfDay(), maxLength))
            return s;
    return pickSpot(m_info->spots, "link", "general", maxLength);
}

Segment StationClock::pickSong(const RadioContext& ctx)
{
    const auto& songs = m_info->songs;
    Segment seg;
    seg.kind = SegmentKind::Song;
    if (songs.empty())
        return seg;
    const size_t keepOut = std::min<size_t>(songs.size() / 2, 8);
    auto recent = [&](int i) {
        const size_t n = std::min(keepOut, m_recentSongs.size());
        return std::find(m_recentSongs.end() - long(n), m_recentSongs.end(), i) != m_recentSongs.end();
    };
    auto artistRecent = [&](const std::string& a) {
        for (const auto& [artist, when] : m_artistPlayed)
            if (artist == a && m_clock - when < double(m_info->artistGapSeconds))
                return true;
        return false;
    };
    std::vector<int> pool;
    for (int pass = 0; pass < 3 && pool.empty(); ++pass)
        for (int i = 0; i < int(songs.size()); ++i) {
            if (pass < 2 && recent(i))
                continue;
            if (pass < 1 && artistRecent(songs[size_t(i)].artist))
                continue;
            if (songs.size() > 1 && !m_recentSongs.empty() && m_recentSongs.back() == i)
                continue; // never the same song twice running
            pool.push_back(i);
        }
    if (pool.empty())
        pool.push_back(0);
    // Alternate energy: a change of pace weighs more than more of the same.
    std::vector<float> weight;
    float total = 0.0f;
    for (int i : pool) {
        const float w = songs[size_t(i)].energy != m_lastEnergy ? 1.6f : 1.0f;
        weight.push_back(w);
        total += w;
    }
    float r = std::uniform_real_distribution<float>(0.0f, total)(m_rng);
    int pick = pool.back();
    for (size_t k = 0; k < pool.size(); ++k) {
        r -= weight[k];
        if (r <= 0.0f) {
            pick = pool[k];
            break;
        }
    }
    const Song& s = songs[size_t(pick)];
    seg.file = s.file;
    seg.length = std::max(s.length, 1.0f);
    seg.song = pick;
    seg.title = s.title;
    seg.artist = s.artist;
    m_recentSongs.push_back(pick);
    if (m_recentSongs.size() > 32)
        m_recentSongs.erase(m_recentSongs.begin());
    m_artistPlayed.emplace_back(s.artist, m_clock);
    if (m_artistPlayed.size() > 32)
        m_artistPlayed.erase(m_artistPlayed.begin());
    m_lastEnergy = s.energy;
    // The DJ over the intro, finishing just before the post.
    if (s.introEnd >= 3.0f && std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng) < m_info->linkChance)
        if (const Spot* link = pickLink(s, ctx, s.introEnd - 0.4f)) {
            seg.overlay = link->file;
            seg.overlayLength = link->length;
            seg.overlayAt = std::max(0.3f, s.introEnd - link->length - 0.3f);
        }
    return seg;
}

std::string newsCategory(const std::string& w0)
{
    std::string w = w0;
    std::transform(w.begin(), w.end(), w.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    auto has = [&](const char* s) { return w.find(s) != std::string::npos; };
    if (has("caught on a security camera"))
        return "camera";
    if (has("nuclear"))
        return "nuclear";
    if (has("explosion"))
        return "explosion";
    if (has("car on fire"))
        return "car_fire";
    if (has("fire") && !has("fired"))
        return "fire";
    if (has("hit-and-run"))
        return "hit_and_run";
    if (has("carjacking"))
        return "carjacking";
    if (has("shot") || has("shots fired") || has("person with a gun"))
        return "shooting";
    if (has("waving a gun") || has("threatening") || has("weapon"))
        return "armed";
    if (has("beaten") || has("a fight"))
        return "assault";
    return {};
}

std::string newsPlace(const std::string& place)
{
    std::string p = place;
    const size_t comma = p.rfind(", ");
    if (comma != std::string::npos)
        p = p.substr(comma + 2);
    for (const char* lead : {"the county road outside ", "the back roads of "})
        if (p.rfind(lead, 0) == 0)
            p = p.substr(std::strlen(lead));
    if (p == "the countryside")
        return "kaskaw";
    std::string out;
    for (unsigned char c : p) {
        if (std::isalnum(c))
            out += char(std::tolower(c));
        else if (!out.empty() && out.back() != '_')
            out += '_';
    }
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out;
}

bool StationClock::queueStory(const NewsItem& item, bool headline)
{
    const std::string cat = newsCategory(item.what);
    if (cat.empty())
        return false;
    const char* when = item.minutesAgo < 6.0f && !headline ? "now" : "earlier";
    const Spot* lead = pickSpot(m_info->spots, "news", "lead:" + cat + ":" + when, 40.0f);
    if (!lead)
        lead = pickSpot(m_info->spots, "news", "lead:" + cat + ":" + (when[0] == 'n' ? "earlier" : "now"), 40.0f);
    if (!lead)
        return false;
    const Spot* where = pickSpot(m_info->spots, "news", "place:" + newsPlace(item.place), 10.0f);
    if (!where)
        where = pickSpot(m_info->spots, "news", "place:kaskaw", 10.0f);
    Segment s;
    s.kind = SegmentKind::News;
    s.file = lead->file;
    s.length = lead->length;
    s.title = "News";
    if (where) { // the place follows straight on (it rides the overlay, so no gap)
        s.overlay = where->file;
        s.overlayAt = std::max(0.0f, lead->length - 0.05f);
        s.overlayLength = where->length;
        s.length = s.overlayAt + where->length + 0.35f;
    }
    m_queue.push_back(s);
    return true;
}

bool StationClock::newsBreak(const RadioContext& ctx)
{
    // Breaking news: a fresh call nobody here has read out yet.
    for (const NewsItem& n : ctx.news) {
        if (n.minutesAgo > 45.0f || newsCategory(n.what).empty())
            continue;
        if (std::find(m_reported.begin(), m_reported.end(), n.id) != m_reported.end())
            continue;
        m_reported.push_back(n.id);
        if (m_reported.size() > 64)
            m_reported.erase(m_reported.begin());
        if (const Spot* flash = pickSpot(m_info->spots, "news", "flash", 15.0f)) {
            Segment f;
            f.kind = SegmentKind::News;
            f.file = flash->file;
            f.length = flash->length;
            f.title = "News";
            m_queue.push_back(f);
        }
        if (!queueStory(n, false)) {
            m_queue.clear();
            continue;
        }
        return true;
    }
    // Headlines on the hour and the half hour: the last hour's stories again.
    const int half = int(m_clock / 1800.0);
    if (half != m_lastHeadlines && std::fmod(m_clock, 1800.0) < 480.0) {
        m_lastHeadlines = half;
        int told = 0;
        if (const Spot* open = pickSpot(m_info->spots, "news", "headlines", 20.0f)) {
            Segment h;
            h.kind = SegmentKind::News;
            h.file = open->file;
            h.length = open->length;
            h.title = "Headlines";
            m_queue.push_back(h);
        }
        for (const NewsItem& n : ctx.news)
            if (told < 3 && n.minutesAgo < 60.0f && queueStory(n, true))
                ++told;
        if (told == 0) {
            m_queue.clear();
            return false;
        }
        return true;
    }
    return false;
}

void StationClock::next(const RadioContext& ctx)
{
    if (m_now.serial > 0) {
        m_history.push_front(m_now);
        if (m_history.size() > 32)
            m_history.pop_back();
    }
    Segment seg;
    if (m_queue.empty() && m_info->news && newsBreak(ctx)) {
        seg = m_queue.front();
        m_queue.pop_front();
    } else if (!m_queue.empty()) {
        seg = m_queue.front();
        m_queue.pop_front();
    } else {
        const int hour = int(m_clock / 3600.0);
        const float minute = minuteOfHour();
        bool decided = false;
        // The station ID at the top of the hour.
        if (hour != m_lastIdHour && minute < 8.0f) {
            m_lastIdHour = hour;
            if (const Spot* id = pickSpot(m_info->spots, "id", "", 30.0f)) {
                seg.kind = SegmentKind::Id;
                seg.file = id->file;
                seg.length = id->length;
                decided = true;
            }
        }
        // An ad break when its minute comes round (once each per hour), closed by an ID.
        for (size_t b = 0; !decided && b < m_info->adBreaks.size(); ++b) {
            const int key = hour * 100 + int(b);
            const float at = m_info->adBreaks[b];
            if (minute >= at && minute < at + 8.0f && key > m_lastBreak) {
                m_lastBreak = key;
                for (int k = 0; k < m_info->adsPerBreak; ++k)
                    if (const Spot* ad = pickSpot(*m_ads, "ad", "", 75.0f)) {
                        Segment a;
                        a.kind = SegmentKind::Ad;
                        a.file = ad->file;
                        a.length = ad->length;
                        a.title = ad->tag;
                        m_queue.push_back(a);
                    }
                if (const Spot* id = pickSpot(m_info->spots, "id", "", 30.0f)) {
                    Segment i;
                    i.kind = SegmentKind::Id;
                    i.file = id->file;
                    i.length = id->length;
                    m_queue.push_back(i);
                }
                if (!m_queue.empty()) {
                    seg = m_queue.front();
                    m_queue.pop_front();
                    decided = true;
                }
            }
        }
        // Now and then the DJ talks on their own between records.
        if (!decided && !m_lastWasLink && !m_info->songs.empty() &&
            std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng) < 0.1f) {
            const std::string weather = ctx.weather();
            const Spot* link = weather != "clear" ? pickSpot(m_info->spots, "link", "weather:" + weather, 40.0f) : nullptr;
            if (!link)
                link = pickSpot(m_info->spots, "link", std::string("time:") + ctx.timeOfDay(), 40.0f);
            if (link) {
                seg.kind = SegmentKind::Link;
                seg.file = link->file;
                seg.length = link->length;
                decided = true;
            }
        }
        if (!decided) {
            seg = pickSong(ctx);
            if (seg.file.empty()) { // nothing to play: dead air
                seg.kind = SegmentKind::Silence;
                seg.length = 5.0f;
            }
        }
    }
    m_lastWasLink = seg.kind == SegmentKind::Link;
    seg.serial = ++m_serial;
    m_now = seg;
}

// ---- Loading --------------------------------------------------------------------

std::vector<std::pair<std::string, std::string>> parseFields(const std::string& line)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::stringstream in(line);
    std::string part;
    while (std::getline(in, part, '|')) {
        part = trim(part);
        if (part.empty())
            continue;
        const size_t eq = part.find('=');
        if (eq == std::string::npos)
            out.emplace_back(part, std::string());
        else
            out.emplace_back(trim(part.substr(0, eq)), trim(part.substr(eq + 1)));
    }
    return out;
}

namespace {

float lengthOf(const std::string& folder, const std::string& file, float given, std::vector<std::string>& problems)
{
    namespace fs = std::filesystem;
    const std::string path = folder + "/" + RadioLibrary::withExtension(file);
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        problems.push_back("missing " + RadioLibrary::withExtension(file));
        return 0.0f;
    }
    if (given > 0.0f)
        return given;
    return float(redline::audio::recordingSeconds(path));
}

} // namespace

bool RadioLibrary::loadStation(const std::string& id, StationInfo& st)
{
    std::ifstream in(m_folder + "/stations/" + id + "/station.txt");
    if (!in) {
        m_problems.push_back("no stations/" + id + "/station.txt");
        return false;
    }
    st.id = id;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        const auto f = parseFields(line);
        if (f.empty())
            continue;
        const std::string& what = f[0].first;
        auto get = [&](const char* key) -> std::string {
            for (const auto& [k, v] : f)
                if (k == key)
                    return v;
            return {};
        };
        if (what == "station") {
            st.name = get("name");
            st.dial = get("dial");
            st.dj = get("dj");
            st.genre = get("genre");
            st.band = get("band") == "am" ? Band::AM : Band::FM;
            if (!get("breaks").empty()) {
                st.adBreaks.clear();
                std::stringstream b(get("breaks"));
                float m;
                while (b >> m)
                    st.adBreaks.push_back(m);
            }
            if (!get("ads").empty())
                st.adsPerBreak = std::clamp(int(toFloat(get("ads"), 2.0f)), 0, 4);
            if (!get("links").empty())
                st.linkChance = std::clamp(toFloat(get("links"), 0.35f), 0.0f, 1.0f);
            if (!get("artist_gap").empty())
                st.artistGapSeconds = std::max(0.0f, toFloat(get("artist_gap"), 1800.0f));
            st.news = get("news") == "1";
            st.town = get("town");
            st.from = int(toFloat(get("from"), 0.0f));
            st.to = int(toFloat(get("to"), 9999.0f));
        } else if (what == "song") {
            Song s;
            s.file = get("file");
            s.id = lastPart(s.file);
            s.title = get("title");
            s.artist = get("artist");
            s.licence = get("licence");
            s.length = lengthOf(m_folder, s.file, toFloat(get("length"), 0.0f), m_problems);
            s.introEnd = toFloat(get("intro"), 0.0f);
            s.outroStart = toFloat(get("outro"), s.length);
            s.bpm = toFloat(get("bpm"), 0.0f);
            s.energy = std::clamp(int(toFloat(get("energy"), 2.0f)), 1, 3);
            if (s.length > 0.0f)
                st.songs.push_back(s);
        } else if (what == "spot") {
            Spot s;
            s.file = get("file");
            s.kind = get("kind");
            s.tag = get("tag");
            s.length = lengthOf(m_folder, s.file, toFloat(get("length"), 0.0f), m_problems);
            if (s.length > 0.0f)
                st.spots.push_back(s);
        }
    }
    if (st.name.empty())
        st.name = id;
    return true;
}

bool RadioLibrary::load(const std::string& soundsFolder)
{
    m_folder = soundsFolder;
    m_stations.clear();
    m_ads.clear();
    m_problems.clear();
    std::ifstream list(m_folder + "/stations/stations.txt");
    if (!list) {
        m_problems.push_back("no stations/stations.txt");
        return false;
    }
    std::string line;
    while (std::getline(list, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        StationInfo st;
        if (loadStation(line, st))
            m_stations.push_back(std::move(st));
    }
    std::ifstream ads(m_folder + "/stations/ads/ads.txt");
    while (ads && std::getline(ads, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        const auto f = parseFields(line);
        if (f.empty() || f[0].first != "spot")
            continue;
        Spot s;
        for (const auto& [k, v] : f) {
            if (k == "file")
                s.file = v;
            else if (k == "tag")
                s.tag = v;
            else if (k == "length")
                s.length = toFloat(v, 0.0f);
        }
        s.kind = "ad";
        s.length = lengthOf(m_folder, s.file, s.length, m_problems);
        if (s.length > 0.0f)
            m_ads.push_back(s);
    }
    for (const std::string& p : m_problems)
        redline::log::warn("Radio: " + p);
    return !m_stations.empty();
}

RadioLibrary RadioLibrary::dial(const std::string& town, int year) const
{
    RadioLibrary l;
    l.m_folder = m_folder;
    l.m_year = year;
    // The shared adverts are for today's shops.
    if (town.empty())
        l.m_ads = m_ads;
    for (const StationInfo& s : m_stations)
        if (s.town == town && (town.empty() || (year >= s.from && year <= s.to)))
            l.m_stations.push_back(s);
    return l;
}
const RadioLibrary& RadioLibrary::shared()
{
    static RadioLibrary lib = [] {
        RadioLibrary l;
        l.load(redline::audio::SoundBank::shared().folder());
        return l;
    }();
    return lib;
}

} // namespace sandbox::radio
