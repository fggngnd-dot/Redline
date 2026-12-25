#pragma once
// Teo's phone on screen and in the ears: the Plumm Ego drawn bottom right as
// it comes up in his hand (the 3D phone in his hand matches it), the banners
// at the top of the screen, the words of a call as captions, and its real
// recorded sounds (ringtones, the buzz on silent, taps, the pocket, the lock).
// Also reads the keys and the gamepad for it (Phone.h has the controls).

#include "phone/Phone.h"

#include <redline/Audio.h>
#include <redline/Image.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <redline/Window.h>

#include <map>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::phone {

class PhoneView;
// "9:05 PM".
std::string clockText(float hour);
// Where photos go: REDLINE_PHOTO_DIR, else a Photos folder beside the saves
// (%APPDATA%\Redline\Photos on Windows). Thumbnails in its "thumbs" folder.
std::string photoDirectory();
// Saves a photo (JPEG, written on a background thread) and its thumbnail; returns
// its file name in photoDirectory() ("" if it couldn't).
std::string savePhoto(redline::image::Rgba image, PhoneView& view);
void deletePhotoFiles(const std::string& file);

class PhoneView {
public:
    explicit PhoneView(redline::audio::AudioDevice* device);
    ~PhoneView();

    void loadHud();
    // Someone else (the save menu) put its own picture in the overlay's picture image: rebuild ours next time.
    void forgetPictures() { m_atlasReady = false; }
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
    // Draws an app another part of the game runs (hostedApp: the gig apps) into
    // the screen: canvas, screen, the screen's top-left and size (pixels), UI scale, fade.
    std::function<void(redline::OverlayCanvas&, Screen, glm::vec2, glm::vec2, float, float)> drawApp;
    // The words being said on a call (caption under the middle of the screen).
    void setCaption(const std::string& who, const std::string& text, float seconds);

    // ---- Photos ----
    // Where the photos are (photoDirectory()): thumbnails in its "thumbs" folder.
    void setPhotoDirectory(const std::string& dir) { m_photoDir = dir; }
    // A photo just taken: its thumbnail, so the gallery needn't read it back.
    void rememberThumbnail(const std::string& file, redline::image::Rgba thumb);
    // Keeps the renderer's picture image (the gallery's thumbnails and the photo
    // being viewed) in step with the phone. Cheap when nothing changed.
    void updatePictures(redline::Renderer& renderer, const Phone& phone);
    // Something else has put its own picture in the renderer: the photos go back up when the phone is next looked at.
    void picturesLost() { m_atlasReady = false; }
    static constexpr uint32_t kThumb = 160; // thumbnail size, pixels (square)

private:
    void drawPhone(glm::ivec2 size, const Phone& phone, const PhoneContext& ctx, float s);
    void drawBanners(glm::ivec2 size, const Phone& phone, float s);
    void drawCaption(glm::ivec2 size, float s);
    void drawViewfinder(glm::ivec2 size, const Phone& phone, float s);
    // Draws slot `slot` of the picture image's thumbnails (false: not loaded).
    bool drawThumb(int slot, glm::vec2 at, float side, float alpha);
    const redline::image::Rgba& thumbnail(const std::string& file);
    void play(const char* name, float gain, redline::audio::Bus bus, bool ring = false);

    redline::audio::AudioDevice* m_device;
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
    std::shared_ptr<redline::audio::Voice> m_ring;
    float m_nextBuzz = 0.0f;
    std::string m_captionWho, m_captionText;
    float m_captionUntil = 0.0f, m_clock = 0.0f;
    uint32_t m_take = 0;
    // The picture image: kThumbCols x kThumbRows thumbnails (photos newest first from
    // m_firstThumb), then the photo being viewed below them.
    static constexpr int kThumbCols = 6, kThumbRows = 3;
    static constexpr uint32_t kAtlasW = 1024, kAtlasH = 512 + 576, kViewY = 512, kViewW = 1024, kViewH = 576;
    std::string m_photoDir;
    std::map<std::string, redline::image::Rgba> m_thumbs;
    std::vector<std::string> m_slotFiles; // what each thumbnail slot holds now
    std::string m_viewFile;               // what the view area holds now
    uint32_t m_atlasVersion = 0;
    int m_firstThumb = 0;                 // gallery index (newest first) of slot 0
    bool m_atlasReady = false; // (also false when something else has used the picture texture: picturesLost)
};

} // namespace sandbox::phone
