#pragma once
// The front end's sound, all real recordings like the rest of Redline's audio:
//   * the logo sting: a real engine starting and revving, then a heavy metal hit
//   * the menu theme: a boom-bap hip-hop loop (64 s of "Corner Store
//     Philosophy", Redline's own song on real drum, bass, piano, vibes and
//     violin recordings), looping (music volume). The only music on the title:
//     the score stays out until play starts.
//   * interface clicks: real switches and levers (interface volume)

#include <redline/Audio.h>

#include <atomic>
#include <memory>

namespace sandbox::ui {

enum class UiSound { Move, Confirm, Back, Slider, Error };

class MenuMusic;

class MenuAudio {
public:
    explicit MenuAudio(redline::audio::AudioDevice& device);
    ~MenuAudio();

    // The logo sting; `hitAt` seconds after this call is when the engine hits the red line.
    void playSting();
    static constexpr float kStingHit = 1.65f;
    // The menu theme: 0 = silent, 1 = full; `muffled` = as if through a wall (pause menu).
    void setMusic(float level, bool muffled);
    void play(UiSound sound);

private:
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<MenuMusic> m_music;
};

// Writes the sting and a minute of the theme to a WAV file (for listening in tests).
bool renderMenuAudioDemo(const std::string& path);

} // namespace sandbox::ui
