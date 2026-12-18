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
        check(top >= 4000.0f, "engine " + std::to_string(int(e)) + " recordings reach high revs", double(top));
    }

    // The demos render: sound, no clipping, no NaN.
    for (int demo = 0; demo < 3; ++demo) {
        const std::string path = std::string("sound_check_") + std::to_string(demo) + ".wav";
        const bool ok = demo == 0 ? sandbox::renderCarAudioDemo(path)
                                  : demo == 1 ? sandbox::combat::renderGunAudioDemo(path) : sandbox::ui::renderMenuAudioDemo(path);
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
        check(bank.loadedCount() >= 40, "recordings loaded", double(bank.loadedCount()));
    }

#ifdef REDLINE_SOURCE_DIR
    // No synthesiser anywhere: every Voice subclass in the code is one that plays recordings.
    const std::set<std::string> recordingVoices = {"OneShotVoice", "LoopVoice", "EngineVoice", "MenuMusic", "ClipVoice"};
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
