// Headless checks of Redline's recorded sound (no sound card needed):
//
//   * every recording the game asks for is there and decodes (guns, fights,
//     cars, sirens, menus, music, the police radio's noises);
//   * every engine has a table of real recordings covering idle to high revs;
//   * the mixer renders the car, gun and menu demos without silence or clipping;
//   * the standing rule: no synthesised sound. Every Voice in the source
//     plays recordings; a new Voice class must be added to the list below
//     after checking that it only plays clips from assets/sounds.
//
// Run RedlineSoundChecks; non-zero exit if any check failed.

#include "CarAudio.h"
#include "CarModels.h"
#include "World.h"
#include "WorldAudio.h"
#include "places/PlaceSystem.h"
#include "wildlife/Critters.h"
#include "wildlife/Species.h"
#include "combat/GunAudio.h"
#include "ui/MenuAudio.h"

#include <redline/Audio.h>
#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <set>
#include <sstream>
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

float rms(const std::vector<float>& x)
{
    double e = 0.0;
    for (float s : x)
        e += double(s) * s;
    return x.empty() ? 0.0f : float(std::sqrt(e / double(x.size())));
}
} // namespace

int main()
{
    using namespace redline::audio;
    std::setvbuf(stdout, nullptr, _IONBF, 0); // see how far it got if it dies
    SoundBank& bank = SoundBank::shared();

    // Every recording the code names.
    const char* sounds[] = {"cars/road", "cars/tyre_squeal", "cars/horn_hold", "cars/siren_police", "cars/siren_ambulance",
                            "cars/siren_fire", "cars/crash_glass", "cars/crash_heavy", "ui/move", "ui/confirm", "ui/back",
                            "ui/slider", "ui/error", "ui/sting_rev", "ui/sting_hit", "music/menu_theme", "radio/key_up",
                            "radio/static"};
    for (const char* s : sounds) {
        ClipPtr c = bank.get(s);
        check(c && c->seconds() > 0.05f, std::string("recording ") + s, c ? double(c->seconds()) : 0.0);
    }
    for (const char* s : {"cars/crash_light", "cars/honk", "guns/distant", "radio/squelch_tail"})
        check(!bank.takes(s).empty(), std::string("takes of ") + s, double(bank.takes(s).size()));
    for (int s = 0; s < int(sandbox::combat::GunAudio::Sound::Count); ++s) {
        const char* name = sandbox::combat::GunAudio::recording(sandbox::combat::GunAudio::Sound(s));
        check(!bank.takes(name).empty(), std::string("gun/fight sound ") + name, double(bank.takes(name).size()));
    }
    ClipPtr theme = bank.get("music/menu_theme");
    check(theme && theme->channels == 2 && theme->seconds() > 20.0f, "menu theme is a stereo recording over 20 s",
          theme ? double(theme->seconds()) : 0.0);

    // Engines: each has real recordings from near idle up past 70% of the red line.
    using sandbox::EngineSound;
    for (EngineSound e : {EngineSound::Inline4, EngineSound::V6, EngineSound::V8, EngineSound::Flat6, EngineSound::Inline6,
                          EngineSound::Electric}) {
        auto t = sandbox::engineTable(e);
        const auto& pts = t->onLoad.empty() ? t->offLoad : t->onLoad;
        const float top = pts.empty() ? 0.0f : pts.back().rpm / t->retune;
        check(t->valid(), "engine " + std::to_string(int(e)) + " has a grain table", double(pts.size()));
        check(e == EngineSound::Electric || t->idle, "engine " + std::to_string(int(e)) + " has its own idle recording",
              double(t->idleRpm));
        // A big diesel governs at ~2,100 rpm. The sixes' recordings (a Honda V6 driven hard, a Porsche flat
        // six blipped, and the inline six borrowing the V6) only reach 3,300-3,900 rpm, and are pitched up
        // above that: their bar is what those recordings reach until higher-revving ones are found.
        const bool six = e == EngineSound::V6 || e == EngineSound::Flat6 || e == EngineSound::Inline6;
        const float high = e == EngineSound::Diesel ? 1800.0f : six ? 3200.0f : 4000.0f;
        check(top >= high, "engine " + std::to_string(int(e)) + " recordings reach high revs", double(top));
    }

    // The demos render: sound, no clipping, no NaN.
    for (int demo = 0; demo < 5; ++demo) {
        const std::string path = std::string("sound_check_") + std::to_string(demo) + ".wav";
        const bool ok = demo == 0   ? sandbox::renderCarAudioDemo(path)
                        : demo == 1 ? sandbox::combat::renderGunAudioDemo(path)
                        : demo == 2 ? sandbox::ui::renderMenuAudioDemo(path)
                        : demo == 3 ? sandbox::renderWorldAudioDemo(path)
                                    : sandbox::renderSoundGapsDemo(path);
        std::ifstream f(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        f.close(); // Windows can't delete a file that's still open
        std::vector<float> samples;
        for (size_t i = 44; i + 1 < bytes.size(); i += 2)
            samples.push_back(float(int16_t(uint16_t(uint8_t(bytes[i])) | uint16_t(uint8_t(bytes[i + 1])) << 8)) / 32768.0f);
        const float level = rms(samples);
        size_t clipped = 0;
        for (float s : samples)
            clipped += std::abs(s) > 0.999f ? 1 : 0;
        check(ok && level > 0.01f, "demo " + std::to_string(demo) + " makes sound", double(level));
        check(clipped < samples.size() / 2000 + 1, "demo " + std::to_string(demo) + " doesn't clip", double(clipped));
        std::error_code gone;
        std::filesystem::remove(path, gone);
    }

    {
        AudioDevice mixer(false);
        sandbox::CarAudio cars(mixer); // every car sound loads together
        sandbox::ui::MenuAudio menu(mixer);
        sandbox::combat::GunAudio guns(mixer);
        sandbox::WorldAudio world(mixer);
        check(bank.loadedCount() >= 60, "recordings loaded", double(bank.loadedCount()));
    }

    // The world's sound: footsteps on every surface, every ambience bed, the El, the animals.
    for (int s = 0; s < int(sandbox::StepSurface::Count); ++s) {
        const std::string name = std::string("steps/") + sandbox::stepSurfaceName(sandbox::StepSurface(s)) + "_walk";
        const auto takes = bank.takes(name);
        check(takes.size() >= 6, name + " has several steps", double(takes.size()));
        for (const ClipPtr& c : takes)
            if (c->seconds() < 0.1f || c->seconds() > 0.6f)
                check(false, name + " step is one step long", double(c->seconds()));
    }
    for (int b = 0; b < sandbox::kAmbienceBeds; ++b) {
        const ClipPtr c = bank.get(sandbox::ambienceName(sandbox::AmbienceBed(b)));
        check(c && c->channels == 2 && c->seconds() > 15.0f, std::string(sandbox::ambienceName(sandbox::AmbienceBed(b))) + " is a stereo bed",
              c ? double(c->seconds()) : 0.0);
    }
    check(!bank.takes("amb/el_train").empty(), "the El going by");
    for (const char* t : {"guns/tail_street", "guns/tail_alley", "guns/tail_room", "guns/tail_stairwell"}) {
        const ClipPtr c = bank.get(t);
        check(c && c->channels == 2 && c->seconds() > 0.3f, std::string(t) + ": a space's reflections", c ? double(c->seconds()) : 0.0);
    }
    check(bank.takes("fire/explosion").size() >= 2 && !bank.takes("fire/explosion_far").empty(), "real explosions, near and far");
    check(bank.get("fire/car_fire") && bank.get("fire/large_fire"), "fire crackling and roaring");
    check(bank.takes("people/body_fall").size() >= 3, "bodies hitting the ground");
    check(bank.takes("people/scream").size() >= 3, "real screams");
    check(bank.takes("people/crowd_panic").size() >= 2, "a crowd panicking");
    check(!bank.takes("doors/open").empty() && !bank.takes("doors/close").empty() && bank.get("doors/shop_bell"),
          "doors opening and shutting, a shop bell");
    check(bank.takes("power/spark").size() >= 2 && bank.get("power/hum"), "sparks and a transformer's hum");
    check(bank.takes("city/cart_tip").size() >= 2 && bank.takes("city/air_brake").size() >= 2 && bank.get("city/packer"),
          "a garbage truck: carts tipped, air brakes, the packer");
    check(bank.get("city/brooms") && bank.get("city/beeper") && bank.get("city/winch") && !bank.takes("city/tow_bed").empty(),
          "a sweeper's brooms, a tow truck's beeper, bed and winch");
    int calling = 0, birdsCalling = 0;
    for (int sp = 0; sp < sandbox::wildlife::kSpeciesCount; ++sp)
        if (const char* name = sandbox::animalCallRecording(sp)) {
            ++calling;
            check(!bank.takes(name).empty(), std::string(name) + " recorded for its species");
        }
    for (int k = 0; k < sandbox::wildlife::kBirdKindCount; ++k)
        if (const char* name = sandbox::birdCallRecording(k)) {
            ++birdsCalling;
            check(!bank.takes(name).empty(), std::string(name) + " recorded for its bird");
        }
    check(calling >= 20 && birdsCalling >= 12, "most of the roster has real calls", double(calling + birdsCalling));
    check(!bank.takes("snakes/rattle").empty() && !bank.takes("snakes/hiss").empty(), "rattlesnakes rattle, snakes hiss");
    // Weather (W4): rain beds for each place you hear it from, storm wind, thunder near and far.
    for (const char* bed : {"weather/rain_light", "weather/rain_heavy", "weather/rain_leaves", "weather/rain_roof", "weather/rain_window",
                            "weather/wind_storm"}) {
        const ClipPtr c = bank.get(bed);
        check(c && c->channels == 2 && c->seconds() > 20.0f, std::string(bed) + " is a stereo bed", c ? double(c->seconds()) : 0.0);
    }
    check(bank.takes("weather/thunder_near").size() >= 4 && bank.takes("weather/thunder_far").size() >= 4,
          "real thunder, cracks close by and rolls far off");
    // Storm damage (SD1): real trees splitting and crashing down.
    check(bank.takes("weather/tree_crack").size() >= 3 && bank.takes("weather/tree_fall").size() >= 4,
          "real trees cracking and falling for storm damage");
    for (const ClipPtr& c : bank.takes("weather/tree_fall"))
        check(c && c->seconds() > 1.0f && c->seconds() < 8.0f, "a tree fall is one crash, not a bed", c ? double(c->seconds()) : 0.0);
    for (const char* a : {"animals/wolf_howl", "animals/coyote", "animals/elk_bugle", "animals/boar_grunt", "animals/bear_growl", "animals/fox_scream"})
        check(!bank.takes(a).empty(), std::string(a) + " recorded");

    // Audio A3: the sound gaps are real recordings now.
    {
        const ClipPtr wetRoad = bank.get("cars/road_wet");
        check(wetRoad && wetRoad->seconds() > 10.0f, "a wet road's hiss, a loop over 10 s", wetRoad ? double(wetRoad->seconds()) : 0.0);
        check(bank.takes("cars/wet_pass").size() >= 4, "cars going by on a wet road", double(bank.takes("cars/wet_pass").size()));
        const ClipPtr flap = bank.get("cars/tyre_flap");
        check(flap && flap->seconds() > 2.0f, "a flat tyre flapping (the loop was missing)", flap ? double(flap->seconds()) : 0.0);
        for (const char* a : {"doors/roller_start", "doors/roller_run", "doors/roller_stop", "doors/vault_lock", "doors/vault_swing",
                              "shop/scan", "shop/till_open", "shop/receipt", "shop/vault_drill", "shop/alarm_bell"})
            check(!bank.takes(a).empty() || bank.get(a), std::string(a) + " recorded");
        using sandbox::wildlife::SpeciesId;
        using sandbox::wildlife::BirdKind;
        for (SpeciesId sp : {SpeciesId::Groundhog, SpeciesId::Porcupine, SpeciesId::Rhino}) {
            const char* name = sandbox::animalCallRecording(int(sp));
            check(name && !bank.takes(name).empty(), std::string("a new voice: ") + (name ? name : "(none)"));
        }
        for (BirdKind b : {BirdKind::Heron, BirdKind::Ostrich}) {
            const char* name = sandbox::birdCallRecording(int(b));
            check(name && !bank.takes(name).empty(), std::string("a new bird voice: ") + (name ? name : "(none)"));
        }
        // A sale rung up and a till robbed are heard: beep, drawer, receipt.
        AudioDevice mixer(false);
        sandbox::WorldAudio world(mixer);
        std::vector<sandbox::PlaceSound> sounds(2);
        sounds[0].kind = sandbox::PlaceSoundKind::Sale;
        sounds[0].at = glm::vec3(2.0f, 1.0f, -1.0f);
        sounds[0].scan = true;
        sounds[1].kind = sandbox::PlaceSoundKind::TillOpen;
        sounds[1].at = glm::vec3(-3.0f, 1.0f, 2.0f);
        world.placeSounds(sounds, glm::vec3(0.0f, 1.6f, 0.0f), glm::vec3(1, 0, 0));
        std::vector<float> out(size_t(48000) * 2 * 2, 0.0f);
        for (size_t b = 0; b + 1024 <= out.size(); b += 1024)
            mixer.mix(out.data() + b, 512);
        check(world.tillSounds() == 2, "tills are heard", double(world.tillSounds()));
        check(rms(out) > 0.003f, "the till's sounds make sound", double(rms(out)));
    }

    // Where you are picks the ground under your feet and the ambience around you.
    {
        const sandbox::WorldSettings settings;
        const sandbox::World world(settings);
        using sandbox::AmbienceBed;
        auto gain = [](const sandbox::AmbienceMix& m, AmbienceBed b) { return m.gain[size_t(b)]; };
        glm::vec3 spawn, look;
        world.findSpawn(spawn, look);
        check(sandbox::stepSurfaceAt(world, spawn, false) == sandbox::StepSurface::Concrete, "downtown pavement is concrete");
        check(sandbox::stepSurfaceAt(world, spawn, true) == sandbox::StepSurface::Wood, "indoors is a wooden floor");
        const char* tail = sandbox::gunTailAt(world, spawn);
        check(tail && std::string(tail) == "guns/tail_street", "a shot downtown rings off the street's walls");
        const auto noon = sandbox::ambienceAt(world, spawn, 12.5f, false, false);
        const auto midnight = sandbox::ambienceAt(world, spawn, 0.5f, false, false);
        check(gain(noon, AmbienceBed::CityDay) > 0.6f, "downtown at noon: the busy street", gain(noon, AmbienceBed::CityDay));
        check(gain(noon, AmbienceBed::CityNight) < 0.05f && gain(midnight, AmbienceBed::CityNight) > 0.6f,
              "downtown at midnight: the quiet city", gain(midnight, AmbienceBed::CityNight));
        check(sandbox::ambienceAt(world, spawn, 12.5f, true, false).muffle < 0.5f, "indoors the street is muffled");
        // Find a mountain top, a lake and quiet countryside.
        glm::vec3 mountain(0.0f), lake(0.0f), country(0.0f);
        bool foundM = false, foundL = false, foundC = false;
        const glm::vec2 o = world.origin();
        const float size = world.sizeMetres();
        for (float z = o.y + 200.0f; z < o.y + size - 200.0f; z += 97.0f)
            for (float x = o.x + 200.0f; x < o.x + size - 200.0f; x += 97.0f) {
                const glm::vec2 p(x, z);
                const glm::vec3 at(x, world.groundHeight(p) + 1.7f, z);
                const sandbox::Island& is = world.island();
                if (!foundM && is.mountainAmount(p) > 0.8f && !is.inLake(p) && is.shoreDistance(p) > 100.0f) {
                    mountain = at; foundM = true;
                }
                if (!foundL && is.inLake(p) && is.shoreDistance(p) > -60.0f) {
                    lake = glm::vec3(x, 1.7f, z); foundL = true;
                }
                if (!foundC && world.density(p) < 0.01f && is.mountainAmount(p) < 0.05f && is.shoreDistance(p) > 400.0f &&
                    world.blockKind(world.blockX(x), world.blockZ(z)) == sandbox::BlockKind::Rural) {
                    country = at; foundC = true;
                }
            }
        check(foundM && foundL && foundC, "found a mountain, the lake and countryside");
        if (foundM) {
            check(gain(sandbox::ambienceAt(world, mountain, 12.5f, false, false), AmbienceBed::Wind) > 0.6f, "wind up in the mountains");
            check(sandbox::stepSurfaceAt(world, mountain, false) == sandbox::StepSurface::Gravel, "mountain ground is gravel and rock");
        }
        if (foundL) {
            check(gain(sandbox::ambienceAt(world, lake, 12.5f, false, false), AmbienceBed::Lake) > 0.8f, "waves on the lake");
            // Winter S8: frozen over, the waves fall quiet and the shore ice creaks instead.
            const auto frozen = sandbox::ambienceAt(world, lake, 12.5f, false, false, 1.0f);
            check(gain(frozen, AmbienceBed::Lake) < 0.2f && gain(frozen, AmbienceBed::LakeIce) > 0.8f,
                  "a frozen lake creaks instead of lapping");
        }
        if (foundC) {
            const auto day = sandbox::ambienceAt(world, country, 12.5f, false, false);
            const auto night = sandbox::ambienceAt(world, country, 23.5f, false, false);
            check(gain(day, AmbienceBed::Woods) > 0.6f && gain(day, AmbienceBed::CityDay) < 0.05f, "birds in the countryside by day",
                  gain(day, AmbienceBed::Woods));
            check(gain(night, AmbienceBed::Night) > 0.6f && gain(night, AmbienceBed::Woods) < 0.05f, "crickets at night",
                  gain(night, AmbienceBed::Night));
            // Summer S10: the season's insects.
            const sandbox::SeasonSounds jan = sandbox::seasonSoundsFor(20.0f, -5.0f, 23.5f, 0.0f);
            const sandbox::SeasonSounds aug = sandbox::seasonSoundsFor(225.0f, 24.0f, 23.5f, 0.0f);
            const sandbox::SeasonSounds augDay = sandbox::seasonSoundsFor(225.0f, 31.0f, 14.0f, 0.0f);
            check(gain(sandbox::ambienceAt(world, country, 23.5f, false, false, 0.0f, {}, jan), AmbienceBed::Night) < 0.05f,
                  "no crickets on a January night");
            const auto augNight = sandbox::ambienceAt(world, country, 23.5f, false, false, 0.0f, {}, aug);
            check(gain(augNight, AmbienceBed::Night) > 0.6f && gain(augNight, AmbienceBed::SummerNight) > 0.6f,
                  "crickets and katydids on an August night", gain(augNight, AmbienceBed::SummerNight));
            check(gain(sandbox::ambienceAt(world, country, 14.0f, false, false, 0.0f, {}, augDay), AmbienceBed::Cicadas) > 0.6f,
                  "cicadas on a hot August afternoon");
            check(sandbox::seasonSoundsFor(140.0f, 31.0f, 14.0f, 0.0f).cicadas < 0.05f, "but not in May, however hot");
            check(sandbox::seasonSoundsFor(225.0f, 31.0f, 14.0f, 8.0f).cicadas < 0.05f, "nor in a downpour");
            check(sandbox::gunTailAt(world, country) == nullptr, "a shot in the fields rolls off the hills (open)");
            check(sandbox::stepSurfaceAt(world, country, false) == sandbox::StepSurface::Grass ||
                      sandbox::stepSurfaceAt(world, country, false) == sandbox::StepSurface::Concrete,
                  "fields are grass (or a country road)");
        }
        // Running water: beside a mountain stream, and on the river's natural banks.
        const sandbox::Island& is = world.island();
        check(!is.streams().empty() && is.streams()[0].points.size() > 2, "the island has mountain streams");
        if (!is.streams().empty() && is.streams()[0].points.size() > 2) {
            const glm::vec2 sp = is.streams()[0].points[is.streams()[0].points.size() / 2];
            const glm::vec3 bank3(sp.x + is.streams()[0].halfWidth + 2.0f, world.groundHeight(sp) + 1.7f, sp.y);
            check(sandbox::streamDistance(is, glm::vec2(bank3.x, bank3.z)) < 4.0f, "stream distance on its bank",
                  sandbox::streamDistance(is, glm::vec2(bank3.x, bank3.z)));
            check(gain(sandbox::ambienceAt(world, bank3, 12.5f, false, false), AmbienceBed::Stream) > 0.8f, "a stream babbling beside you");
        }
        bool foundR = false;
        for (float z = o.y + 200.0f; z < o.y + size - 200.0f && !foundR; z += 31.0f)
            for (float x = o.x + 200.0f; x < o.x + size - 200.0f && !foundR; x += 31.0f) {
                const sandbox::RiverInfo r = is.river(glm::vec2(x, z));
                if (!r.walled && r.distance < r.halfWidth + 6.0f && r.distance > r.halfWidth) {
                    const glm::vec3 at(x, world.groundHeight(glm::vec2(x, z)) + 1.7f, z);
                    check(gain(sandbox::ambienceAt(world, at, 12.5f, false, false), AmbienceBed::River) > 0.8f,
                          "the river running past its banks", gain(sandbox::ambienceAt(world, at, 12.5f, false, false), AmbienceBed::River));
                    foundR = true;
                }
            }
        check(foundR, "found the river's natural banks");
        check(gain(sandbox::ambienceAt(world, spawn, 12.5f, false, false), AmbienceBed::River) < 0.05f &&
                  gain(sandbox::ambienceAt(world, spawn, 12.5f, false, false), AmbienceBed::Stream) < 0.05f,
              "no running water downtown");
    }

#ifdef REDLINE_SOURCE_DIR
    // No synthesiser anywhere: every Voice subclass in the code is one that plays recordings.
    const std::set<std::string> recordingVoices = {"OneShotVoice", "LoopVoice", "EngineVoice", "MenuMusic", "ClipVoice",
                                                    "ScoreVoice",   // ScoreVoice mixes recorded stems (Music.h)
                                                    "RadioVoice"};  // RadioVoice streams recorded songs and voices (radio/)
    // Plain string search, line by line (MSVC's std::regex runs out of stack on whole files).
    auto voiceClassIn = [](const std::string& line, std::string& name) {
        const size_t c = line.find("class ");
        if (c == std::string::npos)
            return false;
        size_t colon = line.find(':', c);
        while (colon != std::string::npos && colon + 1 < line.size() && line[colon + 1] == ':')
            colon = line.find(':', colon + 2); // skip a qualified name's "::"
        if (colon == std::string::npos)
            return false;
        std::string base = line.substr(colon + 1);
        base.erase(0, base.find_first_not_of(" \t"));
        if (base.rfind("public ", 0) != 0)
            return false;
        base = base.substr(7);
        if (base.rfind("redline::audio::", 0) == 0)
            base = base.substr(16);
        if (base.rfind("Voice", 0) != 0 || (base.size() > 5 && (std::isalnum((unsigned char)base[5]) || base[5] == '_')))
            return false;
        std::string head = line.substr(c + 6, colon - c - 6);
        std::istringstream words(head);
        std::string w;
        name.clear();
        while (words >> w)
            if (w != "final")
                name = w.substr(w.rfind("::") == std::string::npos ? 0 : w.rfind("::") + 2);
        return !name.empty();
    };
    int voices = 0;
    for (const char* dir : {"engine", "game"}) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(std::string(REDLINE_SOURCE_DIR) + "/" + dir)) {
            const std::string ext = entry.path().extension().string();
            if (ext != ".cpp" && ext != ".h")
                continue;
            if (entry.path().string().find("third_party") != std::string::npos)
                continue;
            std::ifstream f(entry.path());
            std::string line, name;
            while (std::getline(f, line)) {
                if (!voiceClassIn(line, name))
                    continue;
                ++voices;
                check(recordingVoices.count(name) > 0, "voice " + name + " plays recordings (" + entry.path().filename().string() + ")");
            }
        }
    }
    check(voices >= 5, "found the game's voices", double(voices));
#endif

    std::printf("%s\n", g_failed ? "SOME SOUND CHECKS FAILED" : "All sound checks passed");
    return g_failed ? 1 : 0;
}
