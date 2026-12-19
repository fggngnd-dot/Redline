#pragma once
// Teo's phone on screen and in the ears: the Plumm Ego drawn bottom right as
// it comes up in his hand (the 3D phone in his hand matches it), the banners
// at the top of the screen, the words of a call as captions, and its real
// recorded sounds (ringtones, the buzz on silent, taps, the pocket, the lock).
// Also reads the keys and the gamepad for it (Phone.h has the controls).

#include "phone/Phone.h"

#include <redline/Audio.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <redline/Window.h>

#include <memory>
#include <vector>

namespace sandbox::phone {

class PhoneView {
public:
    explicit PhoneView(redline::audio::AudioDevice* device);
    ~PhoneView();

    void loadHud();
    // This frame's buttons. `allowed`: free to use the phone (on foot or
    // driving, not in a menu, the map or a wheel). Combat inputs (aim, fire,
    // a fight) come in as forceAway from the caller.
    PhoneInput readInput(const redline::Window& window, bool allowed);
    // The bindings to use while the phone is up: the arrows and the D-pad
    // drive the phone, not Teo (W A S D and the stick still move him).
    static std::vector<redline::InputBinding> phoneBindings(const std::vector<redline::InputBinding>& normal);

    // Plays what the phone asked for, and stops the ringtone once nobody's calling.
    void playSounds(const Phone& phone, const PhoneOutput& out);
    // The pad buzzes like the phone in Teo's pocket: a pulse with each ring (when
    // he isn't holding it), a tick for a text.
    void padFeel(redline::Window& window, const Phone& phone, const PhoneOutput& out, float strength);
    // `hidden`: no HUD this frame (still keeps the ringtone going).
    void drawHud(redline::Renderer& renderer, glm::ivec2 size, const Phone& phone, const PhoneContext& ctx, float uiScale = 1.0f);
    // The words being said on a call (caption under the middle of the screen).
    void setCaption(const std::string& who, const std::string& text, float seconds);

private:
    void drawPhone(glm::ivec2 size, const Phone& phone, const PhoneContext& ctx, float s);
    void drawBanners(glm::ivec2 size, const Phone& phone, float s);
    void drawCaption(glm::ivec2 size, float s);
    void play(const char* name, float gain, redline::audio::Bus bus, bool ring = false);

    redline::audio::AudioDevice* m_device;
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
    std::shared_ptr<redline::audio::Voice> m_ring;
    float m_nextBuzz = 0.0f;
    std::string m_captionWho, m_captionText;
    float m_captionUntil = 0.0f, m_clock = 0.0f;
    uint32_t m_take = 0;
};

} // namespace sandbox::phone
