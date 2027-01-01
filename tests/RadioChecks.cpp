// Headless checks of the radio stations (radio R1):
//
//   * Springfield's dial by year, for the time travel game;
//   * the scheduler: an ID at the top of every hour; ad breaks at their
//     minutes, never too long; a song never twice running; the artist gap
//     kept; a DJ only over an intro long enough, finishing before the post;
//     the same seed is the same broadcast; one big step = many small ones;
//   * streaming from disk: a stream opened part way in starts there, plays
//     to its end and stops; recordingSeconds matches what is decoded;
//   * the radio in play (a test station built from real recordings): the car
//     radio plays; changing station plays static between; the DJ ducks the
//     record; the radio is still heard from the parked car after you get
//     out; a shop radio fades with distance; the nearest radios win;
//   * the shipped stations (assets/sounds/stations): every file there, every
//     song with a licence, every DJ link short enough for what it's tied to.
//
// Run RedlineRadioChecks; non-zero exit if any check failed.

#include "radio/GameRadio.h"
#include "radio/Station.h"

#include <redline/Audio.h>
#include <redline/AudioStream.h>
#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {
int g_failed = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("[%s] %s (%g)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failed;
}

using namespace sandbox::radio;
namespace fs = std::filesystem;

StationInfo testStation()
{
    StationInfo st;
    st.id = "test";
    st.name = "Test FM";
    for (int i = 0; i < 24; ++i) {
        Song s;
        s.file = "songs/s" + std::to_string(i);
        s.id = "s" + std::to_string(i);
        s.title = "Song " + std::to_string(i);
        s.artist = "Artist " + std::to_string(i % 16);
        s.length = 150.0f + float((i * 37) % 120);
        s.introEnd = (i % 3 == 0) ? 2.0f : 8.0f + float(i % 5) * 3.0f; // a third too short for a DJ
        s.energy = 1 + i % 3;
        st.songs.push_back(s);
    }
    auto spot = [&](const std::string& kind, const std::string& tag, float len, int n) {
        Spot s;
        s.file = "spots/" + kind + "_" + tag + "_" + std::to_string(n);
        s.kind = kind;
        s.tag = tag;
        s.length = len;
        st.spots.push_back(s);
    };
    for (int i = 0; i < 4; ++i)
        spot("id", "", 5.0f, i);
    for (int i = 0; i < 6; ++i)
        spot("link", "general", 4.0f + float(i) * 2.5f, i);
    spot("link", "intro:s4", 6.0f, 0);
    spot("link", "time:night", 7.0f, 0);
    spot("link", "weather:rain", 6.5f, 0);
    st.linkChance = 0.4f;
    return st;
}

std::vector<Spot> testAds()
{
    std::vector<Spot> ads;
    for (int i = 0; i < 10; ++i) {
        Spot a;
        a.file = "ads/ad" + std::to_string(i);
        a.kind = "ad";
        a.tag = "Brand " + std::to_string(i);
        a.length = 30.0f + float(i % 3) * 15.0f;
        ads.push_back(a);
    }
    return ads;
}

void schedulerChecks()
{
    const StationInfo st = testStation();
    const std::vector<Spot> ads = testAds();
    RadioContext ctx;
    ctx.hour = 22.0f;
    StationClock clock(st, ads, 1234u);
    std::vector<Segment> played{clock.segment()};
    std::vector<double> startedAt{0.0};
    uint64_t last = clock.segment().serial;
    const double hours = 6.0;
    for (double t = 0.0; t < hours * 3600.0; t += 0.25) {
        clock.advance(0.25, ctx);
        if (clock.segment().serial != last) {
            last = clock.segment().serial;
            played.push_back(clock.segment());
            startedAt.push_back(clock.broadcastSeconds() - clock.position());
        }
    }
    // An ID near the top of every hour; ad breaks at their minutes.
    std::vector<int> idsInHour(size_t(hours) + 1, 0), breaksInHour(size_t(hours) + 1, 0);
    int run = 0, worstRun = 0, songs = 0, withDj = 0, djEligible = 0, repeats = 0, artistClash = 0, badOverlay = 0;
    double adSeconds = 0.0;
    std::map<std::string, double> artistLast;
    for (size_t i = 0; i < played.size(); ++i) {
        const Segment& s = played[i];
        const int hour = int(startedAt[i] / 3600.0);
        const double minute = std::fmod(startedAt[i], 3600.0) / 60.0;
        if (s.kind == SegmentKind::Id && minute < 10.0)
            ++idsInHour[size_t(hour)];
        if (s.kind == SegmentKind::Ad) {
            adSeconds += s.length;
            if (run == 0)
                ++breaksInHour[size_t(hour)];
            ++run;
            worstRun = std::max(worstRun, run);
        } else {
            run = 0;
        }
        if (s.kind == SegmentKind::Song) {
            ++songs;
            const Song& song = st.songs[size_t(s.song)];
            if (song.introEnd >= 3.0f)
                ++djEligible;
            if (!s.overlay.empty()) {
                ++withDj;
                if (s.overlayAt + s.overlayLength > song.introEnd + 0.01f || song.introEnd < 3.0f)
                    ++badOverlay;
            }
            for (size_t k = i; k-- > 0;)
                if (played[k].kind == SegmentKind::Song) {
                    repeats += played[k].song == s.song ? 1 : 0;
                    break;
                }
            auto it = artistLast.find(s.artist);
            if (it != artistLast.end() && startedAt[i] - it->second < st.artistGapSeconds)
                ++artistClash;
            artistLast[s.artist] = startedAt[i];
        }
    }
    int hoursWithId = 0, hoursWithBreaks = 0;
    for (size_t h = 0; h < size_t(hours); ++h) {
        hoursWithId += idsInHour[h] > 0 ? 1 : 0;
        hoursWithBreaks += breaksInHour[h] >= 2 ? 1 : 0;
    }
    check(hoursWithId == int(hours), "a station ID at the top of every hour", hoursWithId);
    check(hoursWithBreaks == int(hours), "at least two ad breaks every hour", hoursWithBreaks);
    check(worstRun <= st.adsPerBreak, "an ad break is never longer than its spots", worstRun);
    check(adSeconds / hours < 8.0 * 60.0, "under 8 minutes of ads an hour", adSeconds / hours / 60.0);
    const double perHour = double(songs) / hours;
    check(perHour >= 10.0 && perHour <= 20.0, "10 to 20 songs an hour", perHour);
    check(repeats == 0, "never the same song twice running", repeats);
    check(artistClash == 0, "the same artist not again inside 30 minutes", artistClash);
    check(badOverlay == 0, "every DJ link ends before the song's post", badOverlay);
    const double djShare = djEligible > 0 ? double(withDj) / djEligible : 0.0;
    check(djShare > 0.2 && djShare < 0.6, "a DJ over about a third of the intros", djShare);

    // Same seed, same broadcast; one long step lands where many short ones do.
    StationClock a(st, ads, 99u), b(st, ads, 99u);
    for (int i = 0; i < 4 * 3600; ++i)
        a.advance(1.0, ctx);
    b.advance(4.0 * 3600.0, ctx);
    check(a.segment().serial == b.segment().serial && std::fabs(a.position() - b.position()) < 1e-3,
          "a long step lands on the same piece as many short ones", double(a.segment().serial));
    StationClock c(st, ads, 100u);
    c.advance(4.0 * 3600.0, ctx);
    check(c.segment().file != b.segment().file || c.position() != b.position(), "a different seed is a different broadcast");

    // The DJ's own words for a record win when they fit.
    bool usedIntro = false;
    StationClock d(st, ads, 7u);
    for (int i = 0; i < 20 * 3600 && !usedIntro; ++i) {
        d.advance(1.0, ctx);
        usedIntro = d.segment().overlay.find("intro:s4") != std::string::npos;
    }
    check(usedIntro, "a song's own DJ intro gets played over it");
    // The weather comes up when it's raining.
    RadioContext wet = ctx;
    wet.rain = true;
    bool rainTalk = false;
    StationClock e(st, ads, 8u);
    for (int i = 0; i < 20 * 3600 && !rainTalk; ++i) {
        e.advance(1.0, wet);
        rainTalk = e.segment().overlay.find("weather:rain") != std::string::npos ||
                   e.segment().file.find("weather:rain") != std::string::npos;
    }
    check(rainTalk, "the DJ talks about the rain when it rains");
}

// ---- The newsroom (radio R5) ------------------------------------------------------

void newsChecks()
{
    check(newsCategory("someone shot") == "shooting" && newsCategory("shots fired") == "shooting",
          "a shooting is a shooting story");
    check(newsCategory("a carjacking") == "carjacking" && newsCategory("a fire") == "fire" &&
          newsCategory("a car on fire") == "car_fire" && newsCategory("an explosion at the nuclear plant") == "nuclear",
          "carjackings, fires, car fires and the plant each get their own story");
    check(newsCategory("caught on a security camera: a carjacking") == "camera", "camera footage is its own story");
    check(newsCategory("a caller asking for police").empty(), "a plain call for police isn't news");
    check(newsPlace("Elm and 5th, Pilsner") == "pilsner" && newsPlace("Oak near Main, The Ring") == "the_ring",
          "the place is the district after the street");
    check(newsPlace("the county road outside Millbrook") == "millbrook" &&
          newsPlace("the back roads of Lark County") == "lark_county" && newsPlace("the countryside") == "kaskaw",
          "out of town, the town or the county");

    StationInfo st = testStation();
    st.news = true;
    auto spot = [&](const std::string& tag, float len) {
        Spot s;
        s.file = "news/" + tag;
        s.kind = "news";
        s.tag = tag;
        s.length = len;
        st.spots.push_back(s);
    };
    spot("flash", 3.0f);
    spot("headlines", 4.0f);
    spot("lead:shooting:now", 5.0f);
    spot("lead:shooting:earlier", 5.5f);
    spot("place:pilsner", 1.2f);
    spot("place:kaskaw", 1.0f);
    const std::vector<Spot> ads = testAds();
    RadioContext ctx;
    StationClock clock(st, ads, 55u);
    clock.advance(600.0, ctx);
    NewsItem n;
    n.id = 42;
    n.what = "someone shot";
    n.place = "Elm and 5th, Pilsner";
    n.minutesAgo = 1.0f;
    ctx.news.push_back(n);
    int stories = 0, flashes = 0;
    bool placed = false, inTime = false;
    uint64_t last = clock.segment().serial;
    for (int i = 0; i < 1800 * 4; ++i) {
        clock.advance(0.25, ctx);
        const Segment& g = clock.segment();
        if (g.serial == last)
            continue;
        last = g.serial;
        if (g.kind != SegmentKind::News)
            continue;
        if (g.file == "news/flash")
            ++flashes;
        if (g.file.rfind("news/lead:shooting", 0) == 0) {
            ++stories;
            placed = placed || g.overlay == "news/place:pilsner";
            inTime = g.overlayAt + g.overlayLength <= g.length + 0.01f;
        }
    }
    check(flashes == 1, "breaking news is flashed once", flashes);
    check(stories >= 1, "the station reads out the shooting", stories);
    check(placed, "and says where it was");
    check(inTime, "the place fits inside the story");
    StationInfo music = testStation();
    StationClock quiet(music, ads, 55u);
    int musicNews = 0;
    for (int i = 0; i < 3600; ++i) {
        quiet.advance(1.0, ctx);
        musicNews += quiet.segment().kind == SegmentKind::News ? 1 : 0;
    }
    check(musicNews == 0, "music stations leave the news to the newsroom", musicNews);
}

// ---- A test station on disk, from the game's own real recordings -------------------

std::string makeTestLibrary()
{
    const std::string src = redline::audio::SoundBank::shared().folder();
    const std::string dir = (fs::temp_directory_path() / "redline_radio_checks").string();
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir + "/stations/test/songs", ec);
    fs::create_directories(dir + "/stations/talk/songs", ec);
    fs::create_directories(dir + "/stations/ads", ec);
    fs::create_directories(dir + "/radio", ec);
    auto copy = [&](const std::string& from, const std::string& to) {
        fs::copy_file(src + "/" + from + ".flac", dir + "/" + to + ".flac", fs::copy_options::overwrite_existing, ec);
    };
    copy("score/heat/drums", "stations/test/songs/drums");     // ~30 s each
    copy("score/heat/violins", "stations/test/songs/violins");
    copy("score/heat/piano", "stations/talk/songs/piano");
    copy("people/crowd_panic_1", "stations/test/dj");          // something loud over the intro
    copy("score/heat/stinger_star_up", "stations/test/id");
    copy("score/heat/stinger_evaded", "stations/ads/ad1");
    copy("radio/static", "radio/static");
    std::ofstream("" + dir + "/stations/stations.txt") << "test\ntalk\n";
    std::ofstream(dir + "/stations/test/station.txt")
        << "station | name=Test FM | dial=99.9 FM | genre=Checks\n"
        << "song | file=stations/test/songs/drums | title=Drums | artist=A | intro=6 | licence=CC0\n"
        << "song | file=stations/test/songs/violins | title=Violins | artist=B | intro=6 | licence=CC0\n"
        << "spot | kind=link | tag=general | file=stations/test/dj\n"
        << "spot | kind=id | file=stations/test/id\n";
    std::ofstream(dir + "/stations/talk/station.txt")
        << "station | name=Talk AM | dial=720 AM | band=am | links=0\n"
        << "song | file=stations/talk/songs/piano | title=Piano | artist=C | licence=CC0\n";
    std::ofstream(dir + "/stations/ads/ads.txt") << "spot | file=stations/ads/ad1 | tag=Test Brand\n";
    return dir;
}

float rms(const std::vector<float>& x, size_t from, size_t to)
{
    double e = 0.0;
    to = std::min(to, x.size());
    for (size_t i = from; i < to; ++i)
        e += double(x[i]) * x[i];
    return to > from ? float(std::sqrt(e / double(to - from))) : 0.0f;
}

void streamChecks(const std::string& dir)
{
    using redline::audio::AudioStream;
    AudioStream::setSynchronous(true);
    const std::string file = dir + "/stations/test/songs/drums.flac";
    const double len = redline::audio::recordingSeconds(file);
    check(len > 20.0, "recordingSeconds reads a song's length without decoding", len);
    auto s = AudioStream::open(file, 48000.0f, len - 2.0);
    std::vector<float> buf(4096 * 2);
    int got = 0;
    for (int i = 0; i < 60 && !s->ended(); ++i)
        got += s->read(buf.data(), 4096);
    check(std::fabs(double(got) / 48000.0 - 2.0) < 0.05, "a stream opened 2 s before the end plays 2 s", double(got) / 48000.0);
    check(s->ended(), "and then it has ended");
    auto missing = AudioStream::open(dir + "/nope.flac", 48000.0f);
    missing->read(buf.data(), 16);
    check(missing->failed() && missing->ended(), "a missing file fails quietly");
    AudioStream::setSynchronous(false);
}

void playChecks(const std::string& dir)
{
    using namespace redline::audio;
    AudioStream::setSynchronous(true);
    RadioLibrary lib;
    check(lib.load(dir) && lib.stations().size() == 2, "the test library loads", double(lib.stations().size()));
    check(lib.problems().empty(), "with no problems", double(lib.problems().size()));
    AudioDevice mixer(false);
    const float rate = mixer.sampleRate();
    GameRadio radio(mixer, lib);
    std::vector<float> out, block(512 * 2);
    RadioInput in;
    std::vector<RadioEmitter> none;
    auto run = [&](float seconds, const std::vector<RadioEmitter>& em) {
        const size_t from = out.size();
        for (int b = 0; b < int(seconds * rate / 512.0f); ++b) {
            radio.update(in, em, 512.0f / rate);
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            out.insert(out.end(), block.begin(), block.end());
        }
        return std::make_pair(from, out.size());
    };
    // Off in the street: silent.
    auto [q0, q1] = run(1.0f, none);
    check(rms(out, q0, q1) < 1e-4f, "no radio on foot, nothing heard", rms(out, q0, q1));
    // A car that comes on to the test station.
    uint32_t car = 1;
    while (radio.presetFor(car) != 0)
        ++car;
    in.inCar = true;
    in.carId = car;
    auto [c0, c1] = run(4.0f, none);
    check(radio.carRadioOn() && radio.carStation() == 0, "a car comes on to its station");
    check(rms(out, c0, c1) > 0.01f, "the car radio plays", rms(out, c0, c1));
    // To the next station (static between: duckChecks), then past the last one: off.
    radio.stepCarStation(+1);
    run(0.5f, none);
    check(radio.carStation() == 1, "a tap moves to the next station", radio.carStation());
    radio.stepCarStation(+1);
    auto [o0, o1] = run(1.0f, none);
    check(!radio.carRadioOn() && rms(out, o0 + size_t(0.4f * rate) * 2, o1) < 1e-3f, "and past the last station: off",
          rms(out, o0 + size_t(0.4f * rate) * 2, o1));
    radio.setCarStation(0);
    run(2.0f, none);
    // Out of the car: it plays on in the parked car, quieter, and goes as you walk off.
    auto [i0, i1] = run(1.0f, none);
    const float inside = rms(out, i0, i1);
    in.inCar = false;
    in.carPosition = glm::vec3(0.0f);
    in.listener = glm::vec3(3.0f, 1.7f, 0.0f);
    auto [p0, p1] = run(1.5f, none);
    const float parked = rms(out, p0 + size_t(0.5f * rate) * 2, p1);
    check(parked > 1e-3f && parked < inside, "the parked car's radio is still heard, quieter", parked);
    in.listener = glm::vec3(80.0f, 1.7f, 0.0f);
    auto [f0, f1] = run(1.0f, none);
    check(rms(out, f0 + size_t(0.3f * rate) * 2, f1) < 1e-4f, "and not from 80 m off", rms(out, f0 + size_t(0.3f * rate) * 2, f1));
    // A shop radio: louder near, gone past its range; the nearest six of many.
    RadioEmitter shop;
    shop.key = 5;
    shop.station = 1;
    shop.position = glm::vec3(0.0f, 2.0f, 0.0f);
    shop.range = 30.0f;
    in.listener = glm::vec3(3.0f, 1.7f, 0.0f);
    auto [n0, n1] = run(1.0f, {shop});
    in.listener = glm::vec3(20.0f, 1.7f, 0.0f);
    auto [m0, m1] = run(1.0f, {shop});
    const float nearR = rms(out, n0 + size_t(0.3f * rate) * 2, n1), farR = rms(out, m0 + size_t(0.3f * rate) * 2, m1);
    check(nearR > farR * 2.0f && farR > 0.0f, "a shop radio fades with distance", nearR / std::max(farR, 1e-9f));
    std::vector<RadioEmitter> many;
    for (int i = 0; i < 10; ++i) {
        RadioEmitter e = shop;
        e.key = 100 + uint64_t(i);
        e.position = glm::vec3(float(i) * 2.0f, 2.0f, 0.0f);
        many.push_back(e);
    }
    in.listener = glm::vec3(0.0f, 1.7f, 0.0f);
    run(0.2f, many);
    check(radio.worldVoicesPlaying() == 6, "the nearest six radios of ten are heard", radio.worldVoicesPlaying());
    AudioStream::setSynchronous(false);
}

void duckChecks(const std::string& dir)
{
    using namespace redline::audio;
    AudioStream::setSynchronous(true);
    // The DJ over the record: the record dips while they talk.
    AudioDevice mixer(false);
    auto v = std::make_shared<RadioVoice>(Speaker::Bare);
    mixer.add(v);
    v->play(AudioStream::open(dir + "/stations/test/songs/drums.flac", mixer.sampleRate()),
            AudioStream::open(dir + "/stations/test/dj.flac", mixer.sampleRate()), 0.5, 1, false);
    std::vector<float> block(512 * 2);
    float least = 1.0f;
    for (int b = 0; b < int(2.5f * mixer.sampleRate() / 512.0f); ++b) {
        std::fill(block.begin(), block.end(), 0.0f);
        mixer.mix(block.data(), 512);
        least = std::min(least, v->duckNow());
    }
    check(least < 0.7f, "the record ducks under the DJ", least);
    v->tuneStatic(0.3f);
    std::fill(block.begin(), block.end(), 0.0f);
    mixer.mix(block.data(), 512);
    check(v->staticNow() > 0.5f, "tuning plays a burst of static", v->staticNow());
    v->stop();
    for (int b = 0; b < 4; ++b)
        mixer.mix(block.data(), 512);
    v->collect();
    AudioStream::setSynchronous(false);
}

void shippedChecks()
{
    const RadioLibrary& lib = RadioLibrary::shared();
    if (lib.stations().empty()) {
        std::printf("[ -- ] no stations shipped yet (assets/sounds/stations)\n");
        return;
    }
    check(lib.problems().empty(), "every shipped station file is there", double(lib.problems().size()));
    for (const std::string& p : lib.problems())
        std::printf("       %s\n", p.c_str());
    int noLicence = 0, longLinks = 0, songs = 0;
    std::set<std::string> names;
    for (const StationInfo& st : lib.stations()) {
        names.insert(st.name);
        for (const Song& s : st.songs) {
            ++songs;
            noLicence += s.licence.empty() ? 1 : 0;
        }
        for (const Spot& sp : st.spots)
            if (sp.tag.rfind("intro:", 0) == 0)
                for (const Song& s : st.songs)
                    if ("intro:" + s.id == sp.tag && sp.length > s.introEnd - 0.4f)
                        ++longLinks;
    }
    check(names.size() == lib.stations().size(), "every station has its own name", double(names.size()));
    for (const StationInfo& st : lib.stations()) {
        if (!st.news)
            continue;
        int missingLeads = 0, places = 0;
        for (const char* cat : {"shooting", "assault", "carjacking", "armed", "explosion", "nuclear", "fire", "car_fire",
                                "hit_and_run", "camera"})
            for (const char* when : {"now", "earlier"}) {
                bool found = false;
                for (const Spot& sp : st.spots)
                    found = found || (sp.kind == "news" && sp.tag == std::string("lead:") + cat + ":" + when);
                missingLeads += found ? 0 : 1;
            }
        for (const Spot& sp : st.spots)
            places += sp.kind == "news" && sp.tag.rfind("place:", 0) == 0 ? 1 : 0;
        check(missingLeads == 0, "the newsroom has a story for every kind of call", missingLeads);
        check(places >= 50, "and a recording of every district, town and county", places);
    }
    check(noLicence == 0, "every shipped song names its licence", noLicence);
    check(longLinks == 0, "every song's own DJ intro fits before its post", longLinks);
    std::printf("       %zu stations, %d songs, %zu ads\n", lib.stations().size(), songs, lib.ads().size());
}

// Springfield's dial by year, and the car radio crossing from one year to another.
void dialChecks()
{
    using namespace redline::audio;
    const RadioLibrary& all = RadioLibrary::shared();
    if (all.stations().empty())
        return;
    const RadioLibrary kaskaw = all.dial(""), past = all.dial("springfield", 1955), now = all.dial("springfield", 2026);
    bool mixed = false, am = true, fm = true, ghost = false;
    for (const StationInfo& s : kaskaw.stations())
        mixed = mixed || !s.town.empty();
    for (const StationInfo& s : past.stations())
        am = am && s.band == Band::AM;
    for (const StationInfo& s : now.stations()) {
        fm = fm && s.band == Band::FM;
        for (const StationInfo& p : past.stations())
            ghost = ghost || p.id == s.id;
    }
    check(!mixed && kaskaw.stations().size() >= 9, "the crime game keeps its own dial", double(kaskaw.stations().size()));
    check(past.stations().size() == 4 && am, "1955 Springfield: four stations, all AM", double(past.stations().size()));
    check(now.stations().size() == 4 && fm && !ghost, "today: four others, all FM", double(now.stations().size()));
    check(all.dial("springfield", 1910).stations().empty(), "nothing on the air in 1910");
    check(all.dial("springfield", 1941).stations().size() == 2, "two stations in 1941", double(all.dial("springfield", 1941).stations().size()));
    size_t fewest = 99;
    for (int y = 1933; y <= 2030; ++y)
        for (const StationInfo& s : all.dial("springfield", y).stations())
            fewest = std::min(fewest, s.songs.size());
    check(fewest >= 5, "every Springfield station has songs enough", double(fewest));

    AudioStream::setSynchronous(true);
    AudioDevice mixer(false);
    GameRadio radio(mixer, now);
    std::vector<float> block(512 * 2);
    RadioInput in;
    auto run = [&](float seconds, float skip) {
        double sum = 0.0;
        size_t n = 0;
        const int blocks = int(seconds * mixer.sampleRate() / 512.0f);
        for (int b = 0; b < blocks; ++b) {
            radio.update(in, {}, 512.0f / mixer.sampleRate());
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            if (float(b) * 512.0f / mixer.sampleRate() >= skip)
                for (float v : block) {
                    sum += double(v) * double(v);
                    ++n;
                }
        }
        return float(std::sqrt(sum / double(std::max<size_t>(n, 1))));
    };
    in.inCar = true;
    in.carId = 1;
    run(0.2f, 0.0f);
    radio.setCarStation(1);
    run(0.5f, 0.0f);
    radio.setDial(now);
    check(radio.carStation() == 1, "the same dial again changes nothing", radio.carStation());
    radio.setDial(past);
    check(radio.carRadioOn() && radio.clock(radio.carStation()).info().town == "springfield" && radio.stationCount() == 4,
          "over to 1955: the set stays on and finds a station", radio.carStation());
    check(run(4.0f, 2.0f) > 0.005f, "and it plays");
    radio.setDial(all.dial("springfield", 1910));
    check(!radio.carRadioOn() && radio.stationCount() == 0, "over to 1910: no stations", radio.stationCount());
    check(run(3.0f, 2.2f) < 1e-3f, "only a burst of static, then silence");
    radio.stepCarStation(+1);
    check(run(0.5f, 0.1f) > 1e-3f, "and more static if you try the dial");
    radio.setDial(past);
    check(radio.carRadioOn(), "back to 1955: it finds a station again");
    AudioStream::setSynchronous(false);
}

} // namespace

int main()
{
    schedulerChecks();
    newsChecks();
    const std::string dir = makeTestLibrary();
    streamChecks(dir);
    playChecks(dir);
    duckChecks(dir);
    shippedChecks();
    dialChecks();
    std::printf("%s\n", g_failed ? "SOME RADIO CHECKS FAILED" : "all radio checks passed");
    return g_failed ? 1 : 0;
}
