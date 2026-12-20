#include "phone/PhoneView.h"
#include "phone/Social.h"

#include "story/SaveGame.h"

#include <redline/SoundBank.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <redline/Log.h>
#include <cstdlib>
#include <thread>
#include <ctime>

namespace sandbox::phone {

using redline::Rgba;
using redline::TextAlign;
namespace in = redline::input;

namespace {

Rgba hex(uint32_t c, float a = 1.0f)
{
    return {float((c >> 16) & 0xff) / 255.0f, float((c >> 8) & 0xff) / 255.0f, float(c & 0xff) / 255.0f, a};
}

float smooth(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void roundRect(redline::OverlayCanvas& c, glm::vec2 at, glm::vec2 size, float r, Rgba color)
{
    r = std::min(r, std::min(size.x, size.y) * 0.5f);
    c.rect(at + glm::vec2(r, 0.0f), {size.x - 2.0f * r, size.y}, color);
    c.rect(at + glm::vec2(0.0f, r), {r, size.y - 2.0f * r}, color);
    c.rect(at + glm::vec2(size.x - r, r), {r, size.y - 2.0f * r}, color);
    constexpr float kPi = 3.14159265f;
    c.arc(at + glm::vec2(r, r), 0.0f, r, kPi, 1.5f * kPi, color, 10);
    c.arc(at + glm::vec2(size.x - r, r), 0.0f, r, 1.5f * kPi, 2.0f * kPi, color, 10);
    c.arc(at + glm::vec2(size.x - r, size.y - r), 0.0f, r, 0.0f, 0.5f * kPi, color, 10);
    c.arc(at + glm::vec2(r, size.y - r), 0.0f, r, 0.5f * kPi, kPi, color, 10);
}

// Splits text into lines no wider than `width`.
std::vector<std::string> wrap(const redline::OverlayCanvas& c, const std::string& text, float width, float px)
{
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&] {
        if (word.empty())
            return;
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && c.textWidth(tryLine, px) > width) {
            out.push_back(line);
            line = word;
        } else {
            line = tryLine;
        }
        word.clear();
    };
    for (char ch : text) {
        if (ch == ' ')
            flush();
        else
            word += ch;
    }
    flush();
    if (!line.empty())
        out.push_back(line);
    return out;
}

std::string clockTextImpl(float hour)
{
    int h = int(std::floor(hour)) % 24, m = int((hour - std::floor(hour)) * 60.0f) % 60;
    const char* ap = h < 12 ? "AM" : "PM";
    h = h % 12 == 0 ? 12 : h % 12;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%d:%02d %s", h, m, ap);
    return buf;
}

std::string initials(const std::string& name)
{
    std::string o;
    bool start = true;
    for (char ch : name) {
        if (start && std::isalnum(static_cast<unsigned char>(ch)))
            o += char(std::toupper(static_cast<unsigned char>(ch)));
        start = ch == ' ';
        if (o.size() >= 2)
            break;
    }
    return o.empty() ? "?" : o;
}

std::string clip(const redline::OverlayCanvas& c, std::string text, float width, float px)
{
    if (c.textWidth(text, px) <= width)
        return text;
    while (!text.empty() && c.textWidth(text + "...", px) > width)
        text.pop_back();
    return text + "...";
}

} // namespace

PhoneView::PhoneView(redline::audio::AudioDevice* device) : m_device(device) {}

PhoneView::~PhoneView()
{
    if (m_device && m_ring)
        m_device->remove(m_ring.get());
}

void PhoneView::loadHud()
{
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    // A plain face for messages (Bebas is capitals only). Baked exactly as the
    // front end bakes it, so this canvas's image matches the renderer's one overlay image.
    m_hud.addFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"), {24.0f, 44.0f});
}

PhoneInput PhoneView::readInput(const redline::Window& window, bool allowed)
{
    PhoneInput p;
    if (!allowed)
        return p;
    p.toggle = window.wasKeyPressed(redline::Key::Up); // the "phone" action (Up arrow / D-pad up by default)
    p.up = window.rawPressed(in::key(redline::Key::Up)) || window.rawPressed(in::pad(in::PadUp));
    p.down = window.rawPressed(in::key(redline::Key::Down)) || window.rawPressed(in::pad(in::PadDown));
    p.left = window.rawPressed(in::key(redline::Key::Left)) || window.rawPressed(in::pad(in::PadLeft));
    p.right = window.rawPressed(in::key(redline::Key::Right)) || window.rawPressed(in::pad(in::PadRight));
    p.select = window.rawPressed(in::key(redline::Key::Enter)) || window.rawPressed(335 /* numpad Enter */) ||
               window.rawPressed(in::pad(in::PadA));
    p.back = window.rawPressed(in::key(redline::Key::Backspace)) || window.rawPressed(in::pad(in::PadB));
    // The camera app's own (the caller only passes these on while it's open).
    p.shutter = window.wasMousePressed(redline::MouseButton::Left);
    p.flip = window.rawPressed(in::key(redline::Key::F)) || window.rawPressed(in::pad(in::PadY));
    p.zoom = window.scrollDelta();
    return p;
}

std::vector<redline::InputBinding> PhoneView::phoneBindings(const std::vector<redline::InputBinding>& normal)
{
    std::vector<redline::InputBinding> out = normal;
    const int taken[] = {in::key(redline::Key::Up),   in::key(redline::Key::Down), in::key(redline::Key::Left),
                         in::key(redline::Key::Right), in::key(redline::Key::Enter), in::key(redline::Key::Backspace),
                         in::pad(in::PadUp),          in::pad(in::PadDown),       in::pad(in::PadLeft),
                         in::pad(in::PadRight),       in::pad(in::PadA),          in::pad(in::PadB)};
    for (redline::InputBinding& b : out) {
        if (b.action == in::key(redline::Key::Up))
            continue; // the phone's own key
        for (int t : taken) {
            for (int& k : b.keys)
                if (k == t)
                    k = in::kNone;
            if (b.pad == t)
                b.pad = in::kNone;
        }
    }
    return out;
}

void PhoneView::play(const char* name, float gain, redline::audio::Bus bus, bool ring)
{
    if (!m_device)
        return;
    redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
    redline::audio::ClipPtr clip = bank.get(name);
    if (!clip) {
        const auto takes = bank.takes(name);
        if (!takes.empty())
            clip = takes[(m_take++) % takes.size()];
    }
    if (!clip)
        return;
    redline::audio::OneShotVoice::Params p;
    p.gain = gain;
    p.bus = bus;
    auto v = std::make_shared<redline::audio::OneShotVoice>(clip, p);
    if (ring) {
        if (m_ring)
            m_device->remove(m_ring.get());
        m_ring = v;
    }
    m_device->add(v);
}

void PhoneView::playSounds(const Phone& phone, const PhoneOutput& out)
{
    using redline::audio::Bus;
    for (PhoneSound s : out.sounds) {
        switch (s) {
        case PhoneSound::Ring:
            play(ringtones()[size_t(std::clamp(phone.settings.ringtone, 0, int(ringtones().size()) - 1))].sound, 0.55f, Bus::Effects, true);
            break;
        case PhoneSound::Vibrate: play("phone/vibrate", 0.5f, Bus::Effects, true); break;
        case PhoneSound::Notify:
            if (!phone.settings.silent)
                play(notifySounds()[size_t(std::clamp(phone.settings.notifySound, 0, int(notifySounds().size()) - 1))].sound, 0.45f,
                     Bus::Effects);
            else
                play("phone/vibrate", 0.3f, Bus::Effects);
            break;
        case PhoneSound::Tap: play("phone/tap", 0.3f, Bus::Interface); break;
        case PhoneSound::Pocket: play("phone/pocket", 0.35f, Bus::Effects); break;
        case PhoneSound::Lock: play("phone/lock", 0.3f, Bus::Effects); break;
        case PhoneSound::Shutter: play("phone/shutter", 0.5f, Bus::Effects); break;
        }
    }
    // Answered, declined or gone to missed: the ring stops at once.
    if (m_ring && m_device && !phone.ringing() && phone.screen() != Screen::Settings) {
        m_device->remove(m_ring.get());
        m_ring.reset();
    }
}

void PhoneView::padFeel(redline::Window& window, const Phone& phone, const PhoneOutput& out, float strength)
{
    if (strength <= 0.0f)
        return;
    const float now = phone.realTime();
    for (PhoneSound s : out.sounds)
        if (s == PhoneSound::Notify)
            window.rumble(0.0f, 0.25f * strength, 0.1f);
    if (phone.ringing() && !phone.up()) {
        if (now >= m_nextBuzz) {
            window.rumble(0.3f * strength, 0.15f * strength, 0.4f); // the buzz, then a pause, like a real vibrate pattern
            m_nextBuzz = now + 1.4f;
        }
    } else {
        m_nextBuzz = 0.0f;
    }
}

void PhoneView::setCaption(const std::string& who, const std::string& text, float seconds)
{
    m_captionWho = who;
    m_captionText = text;
    m_captionUntil = m_clock + seconds;
}

void PhoneView::drawHud(redline::Renderer& renderer, glm::ivec2 size, const Phone& phone, const PhoneContext& ctx, float uiScale)
{
    m_clock = phone.realTime();
    if (!m_ready || size.x <= 0 || size.y <= 0)
        return;
    m_hud.append(renderer.overlay);
    const float s = float(size.y) / 1080.0f * uiScale;
    if (phone.inCamera())
        drawViewfinder(size, phone, s);
    else if (phone.raise() > 0.0f)
        drawPhone(size, phone, ctx, s);
    drawBanners(size, phone, s);
    drawCaption(size, s);
}

void PhoneView::drawCaption(glm::ivec2 size, float s)
{
    if (m_clock > m_captionUntil || m_captionText.empty())
        return;
    m_hud.setFont(1);
    const float px = 30.0f * s;
    const std::string line = m_captionWho + ": " + m_captionText;
    const auto lines = wrap(m_hud, line, float(size.x) * 0.55f, px);
    float y = float(size.y) * 0.80f;
    for (const std::string& l : lines) {
        m_hud.shadowedText(l, {float(size.x) * 0.5f, y}, px, Rgba::white(), TextAlign::Center);
        y += px * 1.2f;
    }
    m_hud.setFont(0);
}

void PhoneView::drawBanners(glm::ivec2 size, const Phone& phone, float s)
{
    const float now = phone.realTime();
    const float w = 520.0f * s, h = 78.0f * s;
    // Below the compass and the street name under it.
    float y = 84.0f * s;
    const float x = (float(size.x) - w) * 0.5f;
    // An incoming call with the phone in the pocket.
    if (phone.ringing() && !phone.up()) {
        const Contact* c = phone.contact(phone.call().contact);
        roundRect(m_hud, {x, y}, {w, h}, 18.0f * s, Rgba{0.06f, 0.07f, 0.09f, 0.92f});
        const float pulse = 0.5f + 0.5f * std::sin(now * 6.0f);
        m_hud.disc({x + 40.0f * s, y + h * 0.5f}, 24.0f * s, hex(0x2fb35a, 0.7f + 0.3f * pulse));
        m_hud.text("CALL", {x + 40.0f * s, y + h * 0.5f + 8.0f * s}, 20.0f * s, Rgba::white(), TextAlign::Center);
        m_hud.text(c ? c->name : phone.call().contact, {x + 80.0f * s, y + 34.0f * s}, 30.0f * s, Rgba::white());
        m_hud.text("UP ARROW / D-PAD UP: ANSWER", {x + 80.0f * s, y + 62.0f * s}, 20.0f * s, Rgba::white(0.7f));
        y += h + 10.0f * s;
    }
    for (const Notification& n : phone.notifications()) {
        if (phone.up())
            break; // the screen itself shows them
        const float at = n.at < 0.0f ? -n.at - 1.0f : n.at;
        if (n.at < 0.0f)
            continue; // quiet ones go straight to the badge
        const float age = now - at;
        if (age < 0.0f || age > 5.0f)
            continue;
        const float in = smooth(age / 0.25f), out = 1.0f - smooth((age - 4.5f) / 0.5f);
        const float a = std::min(in, out);
        const float yy = y - (1.0f - in) * 24.0f * s;
        roundRect(m_hud, {x, yy}, {w, h}, 18.0f * s, Rgba{0.95f, 0.95f, 0.97f, 0.94f * a});
        m_hud.text(n.title, {x + 22.0f * s, yy + 32.0f * s}, 26.0f * s, Rgba{0.08f, 0.08f, 0.1f, a});
        m_hud.text("YAPP", {x + w - 22.0f * s, yy + 30.0f * s}, 18.0f * s, Rgba{0.4f, 0.42f, 0.48f, a}, TextAlign::Right);
        m_hud.setFont(1);
        m_hud.text(clip(m_hud, n.text, w - 44.0f * s, 22.0f * s), {x + 22.0f * s, yy + 62.0f * s}, 22.0f * s,
                   Rgba{0.15f, 0.15f, 0.18f, a});
        m_hud.setFont(0);
        y = yy + h + 10.0f * s;
    }
}

void PhoneView::drawPhone(glm::ivec2 size, const Phone& phone, const PhoneContext& ctx, float s)
{
    const float r = smooth(phone.raise());
    const glm::vec2 body(330.0f * s, 640.0f * s);
    const glm::vec2 at(float(size.x) - body.x - 70.0f * s, float(size.y) - (body.y + 50.0f * s) * r + (1.0f - r) * 40.0f * s);
    const float a = std::clamp(r * 1.4f, 0.0f, 1.0f);
    // The Plumm Ego: a dark aluminium frame, glass, the screen.
    roundRect(m_hud, at - glm::vec2(3.0f * s), body + glm::vec2(6.0f * s), 46.0f * s, Rgba{0.42f, 0.42f, 0.45f, a});
    roundRect(m_hud, at, body, 44.0f * s, Rgba{0.03f, 0.03f, 0.04f, a});
    const glm::vec2 scrAt = at + glm::vec2(12.0f * s);
    const glm::vec2 scr = body - glm::vec2(24.0f * s);
    const Wallpaper& wp = wallpapers()[size_t(std::clamp(phone.settings.wallpaper, 0, int(wallpapers().size()) - 1))];
    const Screen screen = phone.screen();
    const bool onWallpaper = screen == Screen::Home || screen == Screen::Call;
    if (onWallpaper)
        m_hud.verticalGradient(scrAt + glm::vec2(0, 20 * s), scr - glm::vec2(0, 40 * s), hex(wp.top, a), hex(wp.bottom, a));
    else
        m_hud.verticalGradient(scrAt + glm::vec2(0, 20 * s), scr - glm::vec2(0, 40 * s), Rgba{0.97f, 0.97f, 0.98f, a},
                               Rgba{0.93f, 0.94f, 0.96f, a});
    roundRect(m_hud, scrAt, {scr.x, 40.0f * s}, 34.0f * s, onWallpaper ? hex(wp.top, a) : Rgba{0.97f, 0.97f, 0.98f, a});
    roundRect(m_hud, scrAt + glm::vec2(0, scr.y - 40.0f * s), {scr.x, 40.0f * s}, 34.0f * s,
              onWallpaper ? hex(wp.bottom, a) : Rgba{0.93f, 0.94f, 0.96f, a});
    const Rgba ink = onWallpaper ? Rgba::white(a) : Rgba{0.07f, 0.07f, 0.09f, a};
    const Rgba soft = onWallpaper ? Rgba::white(0.75f * a) : Rgba{0.35f, 0.36f, 0.4f, a};
    // The camera notch.
    roundRect(m_hud, {at.x + body.x * 0.5f - 46.0f * s, scrAt.y + 8.0f * s}, {92.0f * s, 22.0f * s}, 11.0f * s, Rgba{0, 0, 0, a});

    // Status bar: time, signal, battery.
    const float big = phone.settings.textSize ? 1.18f : 1.0f;
    m_hud.text(clockTextImpl(ctx.hour), {scrAt.x + 28.0f * s, scrAt.y + 30.0f * s}, 22.0f * s, ink);
    for (int b = 0; b < 4; ++b) {
        const float bh = (5.0f + 3.5f * float(b)) * s;
        m_hud.rect({scrAt.x + scr.x - 92.0f * s + float(b) * 7.0f * s, scrAt.y + 28.0f * s - bh}, {5.0f * s, bh},
                   b < ctx.signal ? ink : ink.withAlpha(0.3f));
    }
    float statusLeft = scrAt.x + scr.x - 98.0f * s; // right edge of the words left of the bars
    // Battery: the fill shows what's left, red under 20%, green on a charger.
    {
        const float bat = phone.battery();
        const glm::vec2 b0(scrAt.x + scr.x - 54.0f * s, scrAt.y + 15.0f * s);
        m_hud.frame(b0, {30.0f * s, 14.0f * s}, 1.5f * s, ink);
        m_hud.rect({b0.x + 30.0f * s, b0.y + 4.0f * s}, {2.5f * s, 6.0f * s}, ink);
        const Rgba fill = phone.charging() ? hex(0x34c759, a) : bat < 0.2f ? hex(0xff3b30, a) : ink;
        m_hud.rect({b0.x + 2.5f * s, b0.y + 2.5f * s}, {std::max(1.5f, 25.0f * bat) * s, 9.0f * s}, fill);
        if (bat < 0.2f || phone.charging()) {
            m_hud.text(std::to_string(int(std::round(bat * 100.0f))) + "%", {statusLeft, b0.y + 13.0f * s}, 16.0f * s, ink,
                       TextAlign::Right);
            statusLeft -= 44.0f * s;
        }
    }
    if (ctx.signal == 0)
        m_hud.text("NO SIGNAL", {statusLeft, scrAt.y + 28.0f * s}, 16.0f * s, ink, TextAlign::Right);

    const float left = scrAt.x + 20.0f * s, width = scr.x - 40.0f * s;
    float y = scrAt.y + 70.0f * s;
    auto title = [&](const std::string& t) {
        m_hud.text(t, {left, y + 20.0f * s}, 40.0f * s, ink);
        y += 52.0f * s;
    };
    auto row = [&](int i, float h) {
        if (i == phone.cursor())
            roundRect(m_hud, {left - 8.0f * s, y}, {width + 16.0f * s, h}, 12.0f * s,
                      onWallpaper ? Rgba::white(0.22f * a) : Rgba{0.82f, 0.86f, 0.95f, a});
    };

    switch (screen) {
    case Screen::Home: {
        m_hud.text(clockTextImpl(ctx.hour).substr(0, clockTextImpl(ctx.hour).size() - 3), {at.x + body.x * 0.5f, y + 62.0f * s}, 92.0f * s, ink,
                   TextAlign::Center);
        m_hud.text(ctx.date.empty() ? std::string("PLUMM EGO") : ctx.date, {at.x + body.x * 0.5f, y + 96.0f * s}, 20.0f * s, soft,
                   TextAlign::Center);
        const auto& list = apps();
        const float cell = width / 4.0f;
        const float gy = scrAt.y + scr.y - 70.0f * s - float((list.size() + 3) / 4) * 100.0f * s;
        for (size_t i = 0; i < list.size(); ++i) {
            const glm::vec2 c(left + cell * (float(i % 4) + 0.5f), gy + float(i / 4) * 100.0f * s);
            if (int(i) == phone.cursor())
                roundRect(m_hud, c - glm::vec2(34.0f * s), glm::vec2(68.0f * s), 18.0f * s, Rgba::white(0.85f * a));
            roundRect(m_hud, c - glm::vec2(29.0f * s), glm::vec2(58.0f * s), 15.0f * s, hex(list[i].color, a));
            m_hud.text(list[i].glyph, c + glm::vec2(0.0f, 10.0f * s), 30.0f * s, Rgba::white(a), TextAlign::Center);
            m_hud.text(list[i].name, c + glm::vec2(0.0f, 52.0f * s), 18.0f * s, ink, TextAlign::Center);
            int badge = 0;
            if (list[i].screen == Screen::Messages)
                badge = phone.unreadTexts();
            if (list[i].screen == Screen::Contacts)
                badge = phone.missedCalls();
            if (phone.social) {
                if (list[i].screen == Screen::News)
                    badge = std::min(99, phone.social->unreadNews());
                if (list[i].screen == Screen::Squawk)
                    badge = std::min(99, phone.social->newPosts(Network::Squawk));
                if (list[i].screen == Screen::Flexagram)
                    badge = std::min(99, phone.social->newPosts(Network::Flexagram));
            }
            if (badge > 0) {
                m_hud.disc(c + glm::vec2(27.0f * s, -27.0f * s), 12.0f * s, Rgba{0.9f, 0.15f, 0.15f, a});
                m_hud.text(std::to_string(badge), c + glm::vec2(27.0f * s, -21.0f * s), 18.0f * s, Rgba::white(a), TextAlign::Center);
            }
        }
        break;
    }
    case Screen::Contacts: {
        title("CONTACTS");
        if (phone.missedCalls() > 0) {
            m_hud.text(std::to_string(phone.missedCalls()) + " MISSED", {left, y + 6.0f * s}, 18.0f * s, Rgba{0.85f, 0.15f, 0.15f, a});
            y += 22.0f * s;
        }
        const auto list = phone.knownContacts(ctx);
        for (size_t i = 0; i < list.size(); ++i) {
            const float h = 62.0f * s * big;
            row(int(i), h);
            m_hud.disc({left + 24.0f * s, y + h * 0.5f}, 22.0f * s, hex(list[i]->color, a));
            m_hud.text(initials(list[i]->name), {left + 24.0f * s, y + h * 0.5f + 8.0f * s}, 22.0f * s, Rgba::white(a), TextAlign::Center);
            m_hud.text(list[i]->name, {left + 58.0f * s, y + 30.0f * s * big}, 28.0f * s * big, ink);
            m_hud.setFont(1);
            m_hud.text(list[i]->number, {left + 58.0f * s, y + 52.0f * s * big}, 16.0f * s * big, soft);
            m_hud.setFont(0);
            y += h;
        }
        break;
    }
    case Screen::Emergency: {
        title("EMERGENCY");
        const char* opts[3] = {"POLICE", "AMBULANCE", "FIRE"};
        const uint32_t cols[3] = {0x2457c5, 0xe8e8e8, 0xd8262c};
        for (int i = 0; i < 3; ++i) {
            const float h = 92.0f * s;
            if (i == phone.cursor())
                roundRect(m_hud, {left - 6.0f * s, y - 6.0f * s}, {width + 12.0f * s, h + 12.0f * s}, 20.0f * s, Rgba{0.1f, 0.1f, 0.12f, a});
            roundRect(m_hud, {left, y}, {width, h}, 16.0f * s, hex(cols[i], a));
            m_hud.text(opts[i], {left + width * 0.5f, y + h * 0.5f + 13.0f * s}, 40.0f * s, i == 1 ? Rgba{0.7f, 0.1f, 0.1f, a} : Rgba::white(a),
                       TextAlign::Center);
            y += h + 18.0f * s;
        }
        m_hud.setFont(1);
        for (const std::string& l : wrap(m_hud, "Calls from your own phone are traced. Crying wolf gets you a star.", width, 16.0f * s)) {
            m_hud.text(l, {left, y + 14.0f * s}, 16.0f * s, soft);
            y += 20.0f * s;
        }
        m_hud.setFont(0);
        break;
    }
    case Screen::Messages: {
        title("YAPP");
        if (phone.threads().empty())
            m_hud.text("NO MESSAGES YET", {left, y + 20.0f * s}, 24.0f * s, soft);
        for (size_t i = 0; i < phone.threads().size() && y < scrAt.y + scr.y - 80.0f * s; ++i) {
            const Thread& t = phone.threads()[i];
            const Contact* c = phone.contact(t.contact);
            const float h = 70.0f * s * big;
            row(int(i), h);
            m_hud.disc({left + 24.0f * s, y + h * 0.5f}, 22.0f * s, hex(c ? c->color : 0x888888, a));
            m_hud.text(initials(c ? c->name : t.contact), {left + 24.0f * s, y + h * 0.5f + 8.0f * s}, 22.0f * s, Rgba::white(a),
                       TextAlign::Center);
            m_hud.text(c ? c->name : t.contact, {left + 58.0f * s, y + 30.0f * s * big}, 26.0f * s * big, ink);
            if (!t.messages.empty()) {
                m_hud.setFont(1);
                m_hud.text(clip(m_hud, t.messages.back().text, width - 90.0f * s, 16.0f * s * big), {left + 58.0f * s, y + 54.0f * s * big},
                           16.0f * s * big, soft);
                m_hud.setFont(0);
            }
            if (t.unread > 0)
                m_hud.disc({left + width - 10.0f * s, y + h * 0.5f}, 9.0f * s, Rgba{0.15f, 0.55f, 0.95f, a});
            y += h;
        }
        break;
    }
    case Screen::Thread: {
        const Contact* c = phone.contact(phone.openThread());
        title(c ? c->name : phone.openThread());
        const Thread* t = phone.thread(phone.openThread());
        if (!t)
            break;
        const float px = 20.0f * s * big;
        m_hud.setFont(1);
        // Newest at the bottom: lay out from the bottom up, above the replies.
        const float repliesTop = scrAt.y + scr.y - 40.0f * s - float(t->replies.size()) * 50.0f * s;
        float bottom = repliesTop - 10.0f * s;
        for (size_t k = t->messages.size(); k-- > 0;) {
            const Message& m = t->messages[k];
            const auto lines = wrap(m_hud, m.text, width * 0.72f, px);
            float w = 0.0f;
            for (const auto& l : lines)
                w = std::max(w, m_hud.textWidth(l, px));
            const float h = float(lines.size()) * px * 1.25f + 16.0f * s;
            const float top = bottom - h;
            if (top < y)
                break;
            const float bx = m.fromTeo ? left + width - w - 24.0f * s : left;
            roundRect(m_hud, {bx, top}, {w + 24.0f * s, h}, 14.0f * s, m.fromTeo ? Rgba{0.15f, 0.55f, 0.95f, a} : Rgba{0.86f, 0.87f, 0.9f, a});
            float ly = top + 8.0f * s + px;
            for (const auto& l : lines) {
                m_hud.text(l, {bx + 12.0f * s, ly - 3.0f * s}, px, m.fromTeo ? Rgba::white(a) : Rgba{0.05f, 0.05f, 0.07f, a});
                ly += px * 1.25f;
            }
            bottom = top - 8.0f * s;
        }
        float ry = repliesTop;
        for (size_t i = 0; i < t->replies.size(); ++i) {
            const bool sel = int(i) == phone.cursor();
            roundRect(m_hud, {left, ry}, {width, 42.0f * s}, 21.0f * s, sel ? Rgba{0.15f, 0.55f, 0.95f, a} : Rgba{1, 1, 1, a});
            m_hud.text(clip(m_hud, t->replies[i], width - 30.0f * s, px), {left + 16.0f * s, ry + 28.0f * s}, px,
                       sel ? Rgba::white(a) : Rgba{0.15f, 0.55f, 0.95f, a});
            ry += 50.0f * s;
        }
        m_hud.setFont(0);
        break;
    }
    case Screen::Settings: {
        title("SETTINGS");
        const PhoneSettings& st = phone.settings;
        const std::string rows[6][2] = {
            {"RINGTONE", ringtones()[size_t(std::clamp(st.ringtone, 0, int(ringtones().size()) - 1))].name},
            {"NOTIFICATIONS", notifySounds()[size_t(std::clamp(st.notifySound, 0, int(notifySounds().size()) - 1))].name},
            {"SILENT (VIBRATE)", st.silent ? "On" : "Off"},
            {"WALLPAPER", wallpapers()[size_t(std::clamp(st.wallpaper, 0, int(wallpapers().size()) - 1))].name},
            {"TEXT SIZE", st.textSize ? "Large" : "Normal"},
            {"DO NOT DISTURB", st.doNotDisturb ? "On" : "Off"},
        };
        for (int i = 0; i < 6; ++i) {
            const float h = 64.0f * s;
            row(i, h);
            m_hud.text(rows[i][0], {left, y + 28.0f * s}, 22.0f * s, ink);
            m_hud.setFont(1);
            m_hud.text(clip(m_hud, rows[i][1], width - 20.0f * s, 18.0f * s), {left, y + 52.0f * s}, 18.0f * s, soft);
            m_hud.setFont(0);
            if (i == phone.cursor()) {
                m_hud.text("<", {left + width - 34.0f * s, y + 40.0f * s}, 26.0f * s, ink, TextAlign::Center);
                m_hud.text(">", {left + width - 8.0f * s, y + 40.0f * s}, 26.0f * s, ink, TextAlign::Center);
            }
            y += h;
        }
        break;
    }
    case Screen::Call: {
        const Call& call = phone.call();
        const Contact* c = phone.contact(call.contact);
        const glm::vec2 mid(at.x + body.x * 0.5f, y + 120.0f * s);
        m_hud.disc(mid, 66.0f * s, hex(c ? c->color : 0x888888, a));
        m_hud.text(initials(c ? c->name : call.contact), mid + glm::vec2(0.0f, 20.0f * s), 56.0f * s, Rgba::white(a), TextAlign::Center);
        m_hud.text(c ? c->name : call.contact, mid + glm::vec2(0.0f, 120.0f * s), 40.0f * s, ink, TextAlign::Center);
        std::string state;
        switch (call.state) {
        case CallState::Ringing: state = "INCOMING CALL"; break;
        case CallState::Dialing: state = call.emergency ? "CONNECTING..." : "CALLING..."; break;
        case CallState::Talking: state = "ON CALL"; break;
        case CallState::Ended: {
            state = call.endText;
            for (char& ch : state)
                ch = char(std::toupper(static_cast<unsigned char>(ch)));
            break;
        }
        default: break;
        }
        m_hud.text(state, mid + glm::vec2(0.0f, 156.0f * s), 22.0f * s, soft, TextAlign::Center);
        const float by = scrAt.y + scr.y - 120.0f * s;
        if (call.state == CallState::Ringing) {
            m_hud.disc({mid.x - 70.0f * s, by}, 34.0f * s, Rgba{0.85f, 0.15f, 0.15f, a});
            m_hud.disc({mid.x + 70.0f * s, by}, 34.0f * s, Rgba{0.15f, 0.7f, 0.3f, a});
            m_hud.text("DECLINE", {mid.x - 70.0f * s, by + 58.0f * s}, 18.0f * s, ink, TextAlign::Center);
            m_hud.text("ANSWER", {mid.x + 70.0f * s, by + 58.0f * s}, 18.0f * s, ink, TextAlign::Center);
        } else if (call.state == CallState::Talking || call.state == CallState::Dialing) {
            m_hud.disc({mid.x, by}, 34.0f * s, Rgba{0.85f, 0.15f, 0.15f, a});
            m_hud.text("END", {mid.x, by + 58.0f * s}, 18.0f * s, ink, TextAlign::Center);
        }
        break;
    }
    case Screen::Gallery: {
        title("PHOTOS");
        const auto& photos = phone.photos();
        if (photos.empty()) {
            m_hud.setFont(1);
            m_hud.text("No photos yet.", {left, y + 20.0f * s}, 20.0f * s, soft);
            m_hud.text("Open Camera to take one.", {left, y + 46.0f * s}, 20.0f * s, soft);
            m_hud.setFont(0);
            break;
        }
        m_hud.text(std::to_string(photos.size()) + (photos.size() == 1 ? " PHOTO" : " PHOTOS"), {left + width, y - 30.0f * s},
                   18.0f * s, soft, TextAlign::Right);
        const float gap = 6.0f * s, side = (width - 2.0f * gap) / 3.0f;
        for (int slot = 0; slot < kThumbCols * kThumbRows; ++slot) {
            const int i = m_firstThumb + slot; // gallery index, newest first
            if (i >= int(photos.size()))
                break;
            const int row = (i - m_firstThumb) / 3, col = i % 3;
            const glm::vec2 c(left + float(col) * (side + gap), y + float(row) * (side + gap));
            if (c.y + side > scrAt.y + scr.y - 16.0f * s)
                break;
            if (i == phone.cursor())
                roundRect(m_hud, c - glm::vec2(4.0f * s), glm::vec2(side + 8.0f * s), 8.0f * s, hex(0x2a7de1, a));
            if (!drawThumb(slot, c, side, a))
                m_hud.rect(c, {side, side}, Rgba{0.8f, 0.8f, 0.82f, a});
            if (photos[photos.size() - 1 - size_t(i)].selfie)
                m_hud.text("S", c + glm::vec2(side - 8.0f * s, 18.0f * s), 16.0f * s, Rgba::white(0.9f * a), TextAlign::Right);
        }
        break;
    }
    case Screen::Photo: {
        const auto& photos = phone.photos();
        m_hud.rect(scrAt + glm::vec2(0.0f, 40.0f * s), {scr.x, scr.y - 80.0f * s}, Rgba{0.0f, 0.0f, 0.0f, a});
        const int v = phone.viewedPhoto();
        if (v < 0 || v >= int(photos.size()))
            break;
        const Photo& ph = photos[size_t(v)];
        // The photo across the screen, its own shape (16:9).
        const float pw = scr.x - 8.0f * s, phh = pw * float(kViewH) / float(kViewW);
        const glm::vec2 pAt(scrAt.x + 4.0f * s, scrAt.y + scr.y * 0.42f - phh * 0.5f);
        if (m_atlasReady && m_viewFile == ph.file)
            m_hud.picture(pAt, {pw, phh}, {0.0f, float(kViewY) / float(kAtlasH)}, {1.0f, float(kViewY + kViewH) / float(kAtlasH)},
                          Rgba::white(a));
        else
            m_hud.rect(pAt, {pw, phh}, Rgba{0.15f, 0.15f, 0.16f, a});
        const Rgba light = Rgba::white(0.9f * a), dim = Rgba::white(0.6f * a);
        float ty = pAt.y + phh + 34.0f * s;
        m_hud.text(ph.when, {left, ty}, 24.0f * s, light);
        ty += 26.0f * s;
        m_hud.setFont(1);
        m_hud.text(clip(m_hud, ph.place, width, 18.0f * s), {left, ty}, 18.0f * s, dim);
        ty += 22.0f * s;
        m_hud.text(std::string(ph.selfie ? "Selfie" : "Photo") + " - " +
                       photoFilters()[size_t(std::clamp(ph.filter, 0, int(photoFilters().size()) - 1))].name,
                   {left, ty}, 18.0f * s, dim);
        m_hud.setFont(0);
        m_hud.text(std::to_string(int(photos.size()) - v) + " / " + std::to_string(photos.size()), {left + width, scrAt.y + 70.0f * s},
                   18.0f * s, dim, TextAlign::Right);
        if (ph.posted)
            m_hud.text("ON FLEXAGRAM", {left + width, ty}, 16.0f * s, hex(0xf58529, a), TextAlign::Right);
        if (phone.photoMenu() >= 0) {
            // The menu, sliding up from the bottom.
            const auto rows = Phone::photoMenuRows();
            const float rh = 50.0f * s;
            glm::vec2 b(left - 6.0f * s, scrAt.y + scr.y - 52.0f * s - rh * float(rows.size()) - 12.0f * s);
            roundRect(m_hud, b, {width + 12.0f * s, rh * float(rows.size()) + 12.0f * s}, 16.0f * s, Rgba{0.12f, 0.12f, 0.14f, 0.96f * a});
            for (size_t i = 0; i < rows.size(); ++i) {
                const glm::vec2 r0 = b + glm::vec2(6.0f * s, 6.0f * s + rh * float(i));
                if (int(i) == phone.photoMenu())
                    roundRect(m_hud, r0, {width, rh - 4.0f * s}, 12.0f * s, i == 1 ? Rgba{0.8f, 0.12f, 0.12f, a} : Rgba{0.3f, 0.32f, 0.38f, a});
                const bool done = i == 0 && ph.posted;
                m_hud.text(done ? "Post to Flexagram again" : rows[i], r0 + glm::vec2(width * 0.5f, 32.0f * s), 21.0f * s,
                           i == 1 && int(i) != phone.photoMenu() ? Rgba{1.0f, 0.45f, 0.42f, a} : Rgba::white(a), TextAlign::Center);
            }
        }
        break;
    }
    default:
        if (socialApp(screen))
            drawSocial(phone, ctx, scrAt, scr, y, a, s);
        break;
    }

    // A note on the screen itself (the banners are hidden while it's in the hand).
    for (auto it = phone.notifications().rbegin(); it != phone.notifications().rend(); ++it) {
        const float at0 = it->at < 0.0f ? -it->at - 1.0f : it->at;
        const float age = m_clock - at0;
        if (age < 0.0f || age > 2.5f || screen == Screen::Call)
            break;
        const float fade = std::min(1.0f, (2.5f - age) / 0.4f) * a;
        const glm::vec2 b(left - 6.0f * s, scrAt.y + 46.0f * s);
        roundRect(m_hud, b, {width + 12.0f * s, 56.0f * s}, 14.0f * s, Rgba{0.1f, 0.1f, 0.12f, 0.92f * fade});
        m_hud.text(it->title, b + glm::vec2(14.0f * s, 22.0f * s), 18.0f * s, Rgba::white(fade));
        m_hud.setFont(1);
        m_hud.text(clip(m_hud, it->text, width - 16.0f * s, 16.0f * s), b + glm::vec2(14.0f * s, 44.0f * s), 16.0f * s,
                   Rgba::white(0.8f * fade));
        m_hud.setFont(0);
        break;
    }

    // What the keys do, under the phone.
    std::string hint;
    if (screen == Screen::Call)
        hint = phone.ringing() ? "ENTER ANSWER   BACKSPACE DECLINE" : phone.onCall() ? "BACKSPACE HANG UP" : "";
    else if (screen == Screen::Settings)
        hint = "ARROWS CHANGE   BACKSPACE BACK";
    else if (screen == Screen::Home)
        hint = "ARROWS   ENTER OPEN   BACKSPACE PUT AWAY";
    else if (screen == Screen::Photo)
        hint = phone.photoMenu() >= 0 ? "UP DOWN   ENTER PICK   BACKSPACE CLOSE" : "LEFT RIGHT BROWSE   ENTER MENU   BACKSPACE BACK";
    else if (screen == Screen::Article)
        hint = "UP DOWN SCROLL   BACKSPACE BACK";
    else if (screen == Screen::Squawk || screen == Screen::Flexagram)
        hint = "UP DOWN   ENTER LIKE / POST   BACKSPACE BACK";
    else if (screen == Screen::Compose || screen == Screen::Caption)
        hint = "UP DOWN   ENTER POST   BACKSPACE CANCEL";
    else
        hint = "ARROWS   ENTER SELECT   BACKSPACE BACK";
    if (!hint.empty() && at.y + body.y + 30.0f * s < float(size.y))
        m_hud.shadowedText(hint, {at.x + body.x * 0.5f, at.y + body.y + 30.0f * s}, 18.0f * s, Rgba::white(0.85f * a), TextAlign::Center);
}

// ---- Photos on disk ------------------------------------------------------------------

std::string clockText(float hour) { return clockTextImpl(hour); }

std::string photoDirectory()
{
    namespace fs = std::filesystem;
    if (const char* env = std::getenv("REDLINE_PHOTO_DIR"); env && *env)
        return env;
    // Beside the saves: %APPDATA%\Redline\Photos on Windows, ~/.config/redline/Photos elsewhere.
    return (fs::path(story::saveDirectory()).parent_path() / "Photos").string();
}

std::string savePhoto(redline::image::Rgba image, PhoneView& view)
{
    namespace fs = std::filesystem;
    if (image.empty())
        return {};
    const fs::path dir = photoDirectory();
    std::error_code ec;
    fs::create_directories(dir / "thumbs", ec);
    if (ec) {
        redline::log::warn("Photos: can't make " + dir.string() + " (" + ec.message() + ")");
        return {};
    }
    // A name of its own: the real date and time, then a number if two land in one second.
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char stamp[64];
    std::strftime(stamp, sizeof stamp, "Redline %Y-%m-%d %H-%M-%S", &tm);
    std::string file = std::string(stamp) + ".jpg";
    for (int n = 2; fs::exists(dir / file, ec); ++n)
        file = std::string(stamp) + " (" + std::to_string(n) + ").jpg";
    redline::image::Rgba thumb = redline::image::fit(image, PhoneView::kThumb, PhoneView::kThumb);
    view.rememberThumbnail(file, thumb);
    // JPEG encoding takes a few tens of milliseconds at 1080p: off the main thread. Written to a
    // temporary name first so the gallery never reads half a file.
    const std::string full = (dir / file).string(), small = (dir / "thumbs" / file).string();
    std::thread([image = std::move(image), thumb = std::move(thumb), full, small]() {
        const std::string part = full + ".part";
        if (redline::image::writeJpeg(part, image, 92)) {
            std::error_code e;
            std::filesystem::rename(part, full, e);
        }
        redline::image::writeJpeg(small, thumb, 85);
    }).detach();
    return file;
}

void deletePhotoFiles(const std::string& file)
{
    namespace fs = std::filesystem;
    if (file.empty() || file.find_first_of("/\\") != std::string::npos)
        return;
    std::error_code ec;
    fs::remove(fs::path(photoDirectory()) / file, ec);
    fs::remove(fs::path(photoDirectory()) / "thumbs" / file, ec);
}

// ---- The camera ----------------------------------------------------------------------

void PhoneView::drawViewfinder(glm::ivec2 size, const Phone& phone, float s)
{
    const CameraState& cam = phone.camera();
    const glm::vec2 full(float(size.x), float(size.y));
    const Rgba white = Rgba::white(0.92f), soft = Rgba::white(0.55f);
    // The thirds and the corner brackets.
    for (int i = 1; i < 3; ++i) {
        m_hud.line({full.x * float(i) / 3.0f, 0.0f}, {full.x * float(i) / 3.0f, full.y}, 1.0f, Rgba::white(0.16f));
        m_hud.line({0.0f, full.y * float(i) / 3.0f}, {full.x, full.y * float(i) / 3.0f}, 1.0f, Rgba::white(0.16f));
    }
    const float inset = 46.0f * s, arm = 54.0f * s, th = 3.0f * s;
    const glm::vec2 corners[4] = {{inset, inset}, {full.x - inset, inset}, {full.x - inset, full.y - inset}, {inset, full.y - inset}};
    for (int c = 0; c < 4; ++c) {
        const float dx = (c == 0 || c == 3) ? 1.0f : -1.0f, dy = c < 2 ? 1.0f : -1.0f;
        m_hud.line(corners[c], corners[c] + glm::vec2(dx * arm, 0.0f), th, white);
        m_hud.line(corners[c], corners[c] + glm::vec2(0.0f, dy * arm), th, white);
    }
    // The focus square in the middle (rear camera).
    if (!cam.selfie) {
        const glm::vec2 c = full * 0.5f;
        const float h = 34.0f * s;
        m_hud.frame(c - glm::vec2(h), glm::vec2(2.0f * h), 1.5f * s, Rgba{1.0f, 0.82f, 0.2f, 0.8f});
    }

    // Top: the mode, the filter and the zoom (or the pose).
    const float top = 92.0f * s;
    const char* filter = photoFilters()[size_t(std::clamp(cam.filter, 0, int(photoFilters().size()) - 1))].name;
    std::string f = filter;
    for (char& ch : f)
        ch = char(std::toupper(static_cast<unsigned char>(ch)));
    m_hud.shadowedText(cam.selfie ? "SELFIE" : "PHOTO", {full.x * 0.5f, top}, 30.0f * s, Rgba{1.0f, 0.82f, 0.2f, 1.0f},
                       TextAlign::Center);
    m_hud.shadowedText("<  " + f + "  >", {full.x * 0.5f, top + 34.0f * s}, 24.0f * s, white, TextAlign::Center);
    if (cam.selfie) {
        std::string pose = selfiePoseName(cam.pose);
        for (char& ch : pose)
            ch = char(std::toupper(static_cast<unsigned char>(ch)));
        m_hud.shadowedText("POSE: " + pose, {full.x - inset - 8.0f * s, top}, 24.0f * s, white, TextAlign::Right);
    } else {
        char z[16];
        std::snprintf(z, sizeof z, "%.1fx", double(cam.zoom));
        m_hud.shadowedText(z, {full.x - inset - 8.0f * s, top}, 28.0f * s, white, TextAlign::Right);
    }

    // Bottom: the shutter, the last photo, the flip.
    const glm::vec2 shutter(full.x * 0.5f, full.y - 110.0f * s);
    const float press = std::clamp(cam.sinceShot / 0.18f, 0.0f, 1.0f);
    m_hud.ring(shutter, 40.0f * s, 5.0f * s, white);
    m_hud.disc(shutter, (30.0f - 5.0f * (1.0f - press)) * s, Rgba::white(0.85f));
    const glm::vec2 last(full.x * 0.5f - 190.0f * s, shutter.y - 32.0f * s);
    if (!phone.photos().empty()) {
        roundRect(m_hud, last - glm::vec2(3.0f * s), glm::vec2(70.0f * s), 10.0f * s, Rgba::white(0.9f));
        if (!drawThumb(0, last, 64.0f * s, 1.0f))
            m_hud.rect(last, glm::vec2(64.0f * s), Rgba{0.3f, 0.3f, 0.32f, 1.0f});
    }
    m_hud.disc({full.x * 0.5f + 190.0f * s, shutter.y}, 30.0f * s, Rgba{0.0f, 0.0f, 0.0f, 0.35f});
    m_hud.shadowedText("F", {full.x * 0.5f + 190.0f * s, shutter.y + 10.0f * s}, 28.0f * s, white, TextAlign::Center);
    m_hud.shadowedText(cam.selfie ? "REAR" : "SELFIE", {full.x * 0.5f + 190.0f * s, shutter.y + 56.0f * s}, 18.0f * s, soft,
                       TextAlign::Center);
    const std::string hint = cam.selfie ? "CLICK OR ENTER  SHOOT     LEFT RIGHT  FILTER     UP DOWN  POSE     MOUSE  ANGLE     BACKSPACE  CLOSE"
                                        : "CLICK OR ENTER  SHOOT     LEFT RIGHT  FILTER     UP DOWN OR WHEEL  ZOOM     BACKSPACE  CLOSE";
    m_hud.shadowedText(hint, {full.x * 0.5f, full.y - 30.0f * s}, 18.0f * s, Rgba::white(0.8f), TextAlign::Center);

    // The shutter's flash, then "Saved".
    if (cam.sinceShot < 0.16f)
        m_hud.rect({0.0f, 0.0f}, full, Rgba::white(0.85f * (1.0f - cam.sinceShot / 0.16f)));
    if (cam.sinceShot < 1.6f) {
        const float fade = std::min(1.0f, (1.6f - cam.sinceShot) / 0.4f);
        m_hud.shadowedText("SAVED TO PHOTOS", {full.x * 0.5f, shutter.y - 70.0f * s}, 22.0f * s, Rgba::white(fade), TextAlign::Center);
    }
}

void PhoneView::rememberThumbnail(const std::string& file, redline::image::Rgba thumb)
{
    m_thumbs[file] = std::move(thumb);
    m_atlasVersion = 0; // rebuild
}

const redline::image::Rgba& PhoneView::thumbnail(const std::string& file)
{
    auto it = m_thumbs.find(file);
    if (it != m_thumbs.end())
        return it->second;
    namespace fs = std::filesystem;
    redline::image::Rgba img;
    if (!m_photoDir.empty()) {
        img = redline::image::read((fs::path(m_photoDir) / "thumbs" / file).string());
        if (img.empty()) { // no thumbnail on disk: make one from the photo (slower) and keep it
            const redline::image::Rgba full = redline::image::read((fs::path(m_photoDir) / file).string());
            if (!full.empty()) {
                img = redline::image::fit(full, kThumb, kThumb);
                std::error_code ec;
                fs::create_directories(fs::path(m_photoDir) / "thumbs", ec);
                redline::image::writeJpeg((fs::path(m_photoDir) / "thumbs" / file).string(), img, 85);
            }
        }
        if (!img.empty() && (img.width != kThumb || img.height != kThumb))
            img = redline::image::fit(img, kThumb, kThumb);
    }
    return m_thumbs.emplace(file, std::move(img)).first->second;
}

void PhoneView::updatePictures(redline::Renderer& renderer, const Phone& phone)
{
    const auto& photos = phone.photos();
    const int n = int(photos.size());
    // Which photos the screens want: the gallery's rows round the cursor (newest first), the one viewed.
    int first = 0;
    if (phone.screen() == Screen::Gallery || phone.screen() == Screen::Photo) {
        const int cur = phone.screen() == Screen::Photo ? n - 1 - phone.viewedPhoto() : phone.cursor();
        first = std::max(0, (cur / 3 - 3) * 3);
    }
    std::vector<std::string> want;
    if (phone.social && (phone.screen() == Screen::Flexagram || phone.screen() == Screen::Caption)) {
        // Flexagram: the photo being posted, and Teo's posts round the cursor.
        if (const Photo* p = phone.social->pendingPhoto())
            want.push_back(p->file);
        const auto feed = phone.social->feed(Network::Flexagram);
        const int from = std::max(0, phone.cursor() - 4);
        for (int i = from; i < int(feed.size()) && int(want.size()) < kThumbCols * kThumbRows; ++i)
            if (feed[size_t(i)]->teo && !feed[size_t(i)]->photo.empty() &&
                std::find(want.begin(), want.end(), feed[size_t(i)]->photo) == want.end())
                want.push_back(feed[size_t(i)]->photo);
    } else {
        for (int slot = 0; slot < kThumbCols * kThumbRows && first + slot < n; ++slot)
            want.push_back(photos[size_t(n - 1 - (first + slot))].file);
    }
    std::string view;
    if (phone.screen() == Screen::Photo && phone.viewedPhoto() >= 0 && phone.viewedPhoto() < n)
        view = photos[size_t(phone.viewedPhoto())].file;
    if (m_atlasReady && m_atlasVersion == phone.photosVersion() && want == m_slotFiles && (view.empty() || view == m_viewFile)) {
        m_firstThumb = first;
        return;
    }
    redline::image::Rgba atlas;
    atlas.width = kAtlasW;
    atlas.height = kAtlasH;
    atlas.pixels.assign(size_t(kAtlasW) * kAtlasH * 4, 255);
    for (size_t i = 0; i < want.size(); ++i) {
        const redline::image::Rgba& t = thumbnail(want[i]);
        if (!t.empty())
            redline::image::blit(atlas, t, uint32_t(i % kThumbCols) * kThumb, uint32_t(i / kThumbCols) * kThumb);
    }
    bool viewLoaded = true;
    if (!view.empty() && !m_photoDir.empty()) {
        const redline::image::Rgba full = redline::image::read((std::filesystem::path(m_photoDir) / view).string());
        viewLoaded = !full.empty();
        if (viewLoaded)
            redline::image::blit(atlas, redline::image::fit(full, kViewW, kViewH), 0, kViewY);
        else
            redline::image::blit(atlas, redline::image::fit(thumbnail(view), kViewW, kViewH), 0, kViewY);
    }
    renderer.setOverlayPictures(atlas.width, atlas.height, atlas.pixels);
    m_slotFiles = want;
    // A photo just taken is still being written on its own thread: show its thumbnail and look again next frame.
    m_viewFile = viewLoaded ? view : std::string();
    m_firstThumb = first;
    m_atlasVersion = phone.photosVersion();
    m_atlasReady = true;
}

bool PhoneView::drawThumb(int slot, glm::vec2 at, float side, float alpha)
{
    if (!m_atlasReady || slot < 0 || slot >= int(m_slotFiles.size()))
        return false;
    const glm::vec2 uv0(float(slot % kThumbCols) * float(kThumb) / float(kAtlasW), float(slot / kThumbCols) * float(kThumb) / float(kAtlasH));
    const glm::vec2 uv1 = uv0 + glm::vec2(float(kThumb) / float(kAtlasW), float(kThumb) / float(kAtlasH));
    m_hud.picture(at, {side, side}, uv0, uv1, Rgba::white(alpha));
    return true;
}

// ---- The news and the social apps (phone/Social.h) ------------------------------------

namespace {

std::string thousands(int n)
{
    if (n >= 10000)
        return std::to_string(n / 1000) + "K";
    if (n >= 1000) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "%d,%03d", n / 1000, n % 1000);
        return buf;
    }
    return std::to_string(n);
}

uint32_t mix(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

float unit(uint32_t seed, int k) { return float(mix(seed + uint32_t(k) * 0x9e3779b9u) % 1000u) / 1000.0f; }

} // namespace

int PhoneView::thumbSlot(const std::string& file) const
{
    for (size_t i = 0; i < m_slotFiles.size(); ++i)
        if (m_slotFiles[i] == file)
            return int(i);
    return -1;
}

// An NPC's picture, drawn from shapes (they post a lot; we don't ship their photos).
void PhoneView::drawArt(Art art, uint32_t seed, glm::vec2 at, glm::vec2 size, float a)
{
    const float w = size.x, h = size.y;
    auto R = [&](float x, float y, float rw, float rh, Rgba c) { m_hud.rect(at + glm::vec2(x * w, y * h), {rw * w, rh * h}, c); };
    auto D = [&](float x, float y, float r, Rgba c) { m_hud.disc(at + glm::vec2(x * w, y * h), r * w, c); };
    auto skyline = [&](float base, float top, Rgba c, bool windows) {
        float x = 0.0f;
        for (int i = 0; x < 1.0f; ++i) {
            const float bw = 0.05f + 0.07f * unit(seed, i);
            const float bh = (top * (0.35f + 0.65f * unit(seed, i + 40)));
            R(x, base - bh, bw - 0.006f, bh, c);
            if (windows)
                for (int wy = 0; wy < int(bh * 30.0f); ++wy)
                    for (int wx = 0; wx < 3; ++wx)
                        if (unit(seed, i * 97 + wy * 7 + wx) > 0.55f)
                            R(x + 0.01f + float(wx) * bw * 0.28f, base - bh + 0.02f + float(wy) * 0.033f, bw * 0.12f, 0.012f,
                              Rgba{1.0f, 0.85f, 0.55f, 0.85f * a});
            // The tallest gets antennas (Wheelie's Tower).
            if (bh > top * 0.9f) {
                R(x + bw * 0.25f, base - bh - 0.06f, 0.006f, 0.06f, c);
                R(x + bw * 0.6f, base - bh - 0.06f, 0.006f, 0.06f, c);
            }
            x += bw;
        }
    };
    const float hue = unit(seed, 1);
    switch (art) {
    case Art::Skyline: {
        const Rgba top = hue < 0.5f ? Rgba{0.18f, 0.16f, 0.42f, a} : Rgba{0.12f, 0.28f, 0.55f, a};
        const Rgba bottom = hue < 0.5f ? Rgba{0.98f, 0.55f, 0.32f, a} : Rgba{0.95f, 0.75f, 0.55f, a};
        m_hud.verticalGradient(at, size, top, bottom);
        D(0.25f + 0.5f * unit(seed, 2), 0.62f, 0.07f, Rgba{1.0f, 0.88f, 0.6f, 0.9f * a});
        skyline(0.82f, 0.55f, Rgba{0.07f, 0.07f, 0.12f, a}, hue < 0.5f);
        m_hud.verticalGradient(at + glm::vec2(0.0f, 0.82f * h), {w, 0.18f * h}, Rgba{0.1f, 0.12f, 0.2f, a}, Rgba{0.05f, 0.05f, 0.09f, a});
        break;
    }
    case Art::Lakefront: {
        m_hud.verticalGradient(at, {w, 0.5f * h}, Rgba{0.35f, 0.62f, 0.92f, a}, Rgba{0.78f, 0.88f, 0.97f, a});
        skyline(0.5f, 0.16f, Rgba{0.45f, 0.52f, 0.62f, a}, false);
        m_hud.verticalGradient(at + glm::vec2(0.0f, 0.5f * h), {w, 0.3f * h}, Rgba{0.15f, 0.42f, 0.62f, a}, Rgba{0.22f, 0.58f, 0.72f, a});
        for (int i = 0; i < 9; ++i)
            R(0.1f + 0.8f * unit(seed, i + 3), 0.54f + 0.24f * unit(seed, i + 20), 0.06f + 0.05f * unit(seed, i), 0.006f,
              Rgba::white(0.55f * a));
        m_hud.verticalGradient(at + glm::vec2(0.0f, 0.8f * h), {w, 0.2f * h}, Rgba{0.93f, 0.84f, 0.64f, a}, Rgba{0.86f, 0.74f, 0.52f, a});
        // An umbrella and a towel.
        m_hud.arc(at + glm::vec2(0.72f * w, 0.8f * h), 0.0f, 0.1f * w, 3.14159f, 6.28318f, hex(hue < 0.5f ? 0xe8453c : 0x2b8fd6, a), 16);
        R(0.718f, 0.8f, 0.006f, 0.12f, Rgba{0.3f, 0.3f, 0.3f, a});
        R(0.2f, 0.88f, 0.16f, 0.05f, hex(0xf2c14e, a));
        break;
    }
    case Art::Food: {
        // A checked tablecloth, a plate, an Italian beef (or a hot dog), peppers.
        R(0.0f, 0.0f, 1.0f, 1.0f, Rgba{0.95f, 0.95f, 0.93f, a});
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                if ((x + y) % 2 == 0)
                    R(float(x) / 8.0f, float(y) / 8.0f, 0.125f, 0.125f, Rgba{0.82f, 0.18f, 0.16f, 0.85f * a});
        D(0.5f, 0.52f, 0.36f, Rgba{0.98f, 0.98f, 0.97f, a});
        D(0.5f, 0.52f, 0.3f, Rgba{0.93f, 0.93f, 0.92f, a});
        roundRect(m_hud, at + glm::vec2(0.22f * w, 0.42f * h), {0.56f * w, 0.2f * h}, 0.08f * w, hex(0xd9a35b, a));
        roundRect(m_hud, at + glm::vec2(0.24f * w, 0.47f * h), {0.52f * w, 0.1f * h}, 0.04f * w, hex(hue < 0.5f ? 0x7a3b1d : 0xb5452a, a));
        for (int i = 0; i < 7; ++i)
            D(0.28f + 0.44f * unit(seed, i + 5), 0.47f + 0.08f * unit(seed, i + 12), 0.02f,
              hex(i % 2 ? 0x3d8b37 : 0xe9c43b, a));
        break;
    }
    case Art::Car: {
        m_hud.verticalGradient(at, {w, 0.6f * h}, Rgba{0.55f, 0.68f, 0.85f, a}, Rgba{0.85f, 0.85f, 0.88f, a});
        skyline(0.6f, 0.25f, Rgba{0.5f, 0.52f, 0.58f, a}, false);
        R(0.0f, 0.6f, 1.0f, 0.4f, Rgba{0.25f, 0.25f, 0.27f, a});
        R(0.0f, 0.78f, 1.0f, 0.01f, Rgba{0.95f, 0.85f, 0.2f, a});
        const uint32_t paints[] = {0xc8102e, 0x1f4fa8, 0xf2f2f2, 0x161616, 0xe0a100, 0x2e7d4f};
        const Rgba paint = hex(paints[mix(seed) % 6u], a);
        roundRect(m_hud, at + glm::vec2(0.12f * w, 0.52f * h), {0.76f * w, 0.16f * h}, 0.05f * w, paint);
        roundRect(m_hud, at + glm::vec2(0.3f * w, 0.4f * h), {0.4f * w, 0.16f * h}, 0.06f * w, paint);
        R(0.34f, 0.43f, 0.15f, 0.09f, Rgba{0.15f, 0.2f, 0.28f, a});
        R(0.51f, 0.43f, 0.15f, 0.09f, Rgba{0.15f, 0.2f, 0.28f, a});
        R(0.14f, 0.55f, 0.72f, 0.015f, Rgba::white(0.45f * a)); // the gleam down its flank
        for (float x : {0.27f, 0.73f}) {
            D(x, 0.69f, 0.075f, Rgba{0.06f, 0.06f, 0.06f, a});
            D(x, 0.69f, 0.042f, Rgba{0.75f, 0.76f, 0.8f, a});
        }
        D(0.86f, 0.57f, 0.02f, Rgba{1.0f, 0.95f, 0.75f, a});
        break;
    }
    case Art::Neon: {
        R(0.0f, 0.0f, 1.0f, 1.0f, Rgba{0.05f, 0.03f, 0.09f, a});
        const char* signs[] = {"OPEN", "LIVE", "BAR", "LATE"};
        const Rgba glow = hue < 0.5f ? hex(0xff3fa4, a) : hex(0x3fd7ff, a);
        const glm::vec2 c = at + glm::vec2(0.5f * w, 0.48f * h);
        for (int k = 3; k >= 1; --k)
            m_hud.text(signs[mix(seed) % 4u], c, 0.26f * w + float(k) * 2.0f, glow.withAlpha(0.18f * a), TextAlign::Center);
        m_hud.text(signs[mix(seed) % 4u], c, 0.26f * w, Rgba{1.0f, 0.92f, 0.98f, a}, TextAlign::Center);
        m_hud.frame(at + glm::vec2(0.18f * w, 0.25f * h), {0.64f * w, 0.32f * h}, 3.0f, glow);
        for (int i = 0; i < 12; ++i)
            D(unit(seed, i + 30), 0.72f + 0.25f * unit(seed, i + 50), 0.01f + 0.02f * unit(seed, i), hex(i % 2 ? 0xffc04d : 0x8a5cff, 0.6f * a));
        break;
    }
    case Art::Gym: {
        m_hud.verticalGradient(at, size, Rgba{0.96f, 0.66f, 0.45f, a}, Rgba{0.42f, 0.6f, 0.82f, a});
        skyline(0.7f, 0.3f, Rgba{0.2f, 0.22f, 0.3f, a}, false);
        R(0.0f, 0.7f, 1.0f, 0.3f, Rgba{0.35f, 0.38f, 0.42f, a});
        R(0.15f, 0.58f, 0.7f, 0.025f, Rgba{0.7f, 0.72f, 0.75f, a});
        for (float x : {0.14f, 0.2f, 0.8f, 0.86f})
            R(x - 0.02f, 0.5f, 0.04f, 0.2f, Rgba{0.1f, 0.1f, 0.12f, a});
        break;
    }
    case Art::Coffee: {
        m_hud.verticalGradient(at, size, hex(0x8a5a3c, a), hex(0x5e3a24, a));
        for (int i = 0; i < 6; ++i)
            R(0.0f, float(i) / 6.0f + 0.07f, 1.0f, 0.006f, hex(0x4a2c1a, 0.5f * a));
        D(0.5f, 0.55f, 0.34f, Rgba{0.96f, 0.95f, 0.92f, a});
        D(0.5f, 0.52f, 0.24f, Rgba{0.94f, 0.94f, 0.94f, a});
        D(0.5f, 0.52f, 0.2f, hex(0x9b6a43, a));
        // Latte art: a heart, more or less.
        D(0.46f, 0.5f, 0.06f, hex(0xf3e2c9, a));
        D(0.54f, 0.5f, 0.06f, hex(0xf3e2c9, a));
        m_hud.triangle(at + glm::vec2(0.4f * w, 0.52f * h), at + glm::vec2(0.6f * w, 0.52f * h), at + glm::vec2(0.5f * w, 0.62f * h),
                       hex(0xf3e2c9, a));
        R(0.76f, 0.47f, 0.08f, 0.06f, Rgba{0.96f, 0.95f, 0.92f, a});
        break;
    }
    case Art::Street:
    default: {
        // Night under the El tracks: girders, a streetlamp, wet pavement. Odd seeds: police lights.
        m_hud.verticalGradient(at, size, Rgba{0.06f, 0.07f, 0.12f, a}, Rgba{0.18f, 0.16f, 0.2f, a});
        skyline(0.75f, 0.45f, Rgba{0.1f, 0.1f, 0.14f, a}, true);
        R(0.0f, 0.12f, 1.0f, 0.06f, Rgba{0.16f, 0.2f, 0.18f, a});
        for (int i = 0; i < 6; ++i)
            R(0.05f + float(i) * 0.18f, 0.18f, 0.025f, 0.57f, Rgba{0.14f, 0.18f, 0.16f, a});
        R(0.0f, 0.75f, 1.0f, 0.25f, Rgba{0.12f, 0.12f, 0.14f, a});
        D(0.8f, 0.3f, 0.05f, Rgba{1.0f, 0.8f, 0.45f, 0.35f * a});
        D(0.8f, 0.3f, 0.02f, Rgba{1.0f, 0.9f, 0.7f, a});
        R(0.78f, 0.8f, 0.04f, 0.18f, Rgba{1.0f, 0.8f, 0.45f, 0.18f * a}); // its reflection
        if (seed & 1u) {
            for (int i = 0; i < 3; ++i) {
                const float x = 0.2f + 0.25f * float(i);
                D(x, 0.72f, 0.09f, Rgba{0.9f, 0.1f, 0.12f, 0.28f * a});
                D(x + 0.08f, 0.72f, 0.09f, Rgba{0.1f, 0.3f, 1.0f, 0.28f * a});
                R(x - 0.06f, 0.7f, 0.22f, 0.06f, Rgba{0.85f, 0.85f, 0.88f, a}); // a squad car
                D(x, 0.68f, 0.018f, Rgba{1.0f, 0.2f, 0.2f, a});
                D(x + 0.08f, 0.68f, 0.018f, Rgba{0.3f, 0.5f, 1.0f, a});
            }
            R(0.0f, 0.86f, 1.0f, 0.012f, hex(0xf2c200, a)); // the tape
        }
        break;
    }
    }
}

void PhoneView::drawSocial(const Phone& phone, const PhoneContext& ctx, glm::vec2 scrAt, glm::vec2 scr, float y, float a, float s)
{
    const Social* so = phone.social;
    const Screen screen = phone.screen();
    const float left = scrAt.x + 20.0f * s, width = scr.x - 40.0f * s;
    const float bottom = scrAt.y + scr.y - 44.0f * s;
    const Rgba ink{0.07f, 0.07f, 0.09f, a}, soft{0.38f, 0.39f, 0.43f, a};
    const float big = phone.settings.textSize ? 1.15f : 1.0f;
    const int cursor = phone.cursor();
    auto masthead = [&](const std::string& name, uint32_t colour, const std::string& sub) {
        m_hud.rect({scrAt.x, y - 24.0f * s}, {scr.x, 62.0f * s}, hex(colour, a));
        m_hud.text(name, {scrAt.x + scr.x * 0.5f, y + 16.0f * s}, 32.0f * s, Rgba::white(a), TextAlign::Center);
        if (!sub.empty()) {
            m_hud.setFont(1);
            m_hud.text(sub, {scrAt.x + scr.x * 0.5f, y + 32.0f * s}, 12.0f * s, Rgba::white(0.8f * a), TextAlign::Center);
            m_hud.setFont(0);
        }
        y += 50.0f * s;
    };
    auto lines = [&](const std::string& text, float px, float maxW, Rgba c, int maxLines, float lead = 1.2f) {
        int n = 0;
        for (const std::string& l : wrap(m_hud, text, maxW, px)) {
            if (n == maxLines - 1 && maxLines > 0) {
                m_hud.text(clip(m_hud, l + " ...", maxW, px), {left, y + px}, px, c);
                y += px * lead;
                ++n;
                break;
            }
            m_hud.text(l, {left, y + px}, px, c);
            y += px * lead;
            if (++n == maxLines)
                break;
        }
    };
    auto avatar = [&](glm::vec2 c, float r, uint32_t colour, const std::string& name) {
        m_hud.disc(c, r, hex(colour, a));
        m_hud.text(initials(name), c + glm::vec2(0.0f, r * 0.36f), r * 0.95f, Rgba::white(a), TextAlign::Center);
    };
    if (!so) {
        m_hud.text("NO CONNECTION", {left, y + 30.0f * s}, 22.0f * s, soft);
        return;
    }
    switch (screen) {
    case Screen::News: {
        masthead("TRIBULATION", 0x1c2433, "THE SHY TOWN TRIBULATION  +  WGUN CHANNEL 9");
        const auto& news = so->news();
        if (news.empty()) {
            m_hud.setFont(1);
            m_hud.text("Nothing new in Shy Town.", {left, y + 24.0f * s}, 19.0f * s, soft);
            m_hud.text("(Give it time.)", {left, y + 48.0f * s}, 19.0f * s, soft);
            m_hud.setFont(0);
            break;
        }
        const int count = int(news.size());
        const int first = std::max(0, cursor - 2);
        for (int row = first; row < count && y < bottom - 40.0f * s; ++row) {
            const NewsStory& st = news[size_t(count - 1 - row)];
            const float top = y;
            m_hud.setFont(1);
            std::vector<std::string> head = wrap(m_hud, st.headline, width - 8.0f * s, 18.0f * s * big);
            if (head.size() > 3)
                head.resize(3);
            const float h = (30.0f + 21.0f * float(head.size()) * big + 22.0f) * s;
            if (row == cursor)
                roundRect(m_hud, {left - 8.0f * s, top}, {width + 16.0f * s, h}, 10.0f * s, Rgba{0.86f, 0.89f, 0.96f, a});
            // The outlet's tag.
            const bool nine = st.outlet == Outlet::Channel9;
            const std::string tag = nine ? (st.breaking ? "WGUN 9  BREAKING" : "WGUN 9") : "TRIBULATION";
            m_hud.setFont(0);
            const float tw = m_hud.textWidth(tag, 13.0f * s) + 12.0f * s;
            roundRect(m_hud, {left, top + 8.0f * s}, {tw, 18.0f * s}, 4.0f * s, nine ? hex(0xc8102e, a) : hex(0x1c2433, a));
            m_hud.text(tag, {left + 6.0f * s, top + 22.0f * s}, 13.0f * s, Rgba::white(a));
            if (!st.read)
                m_hud.disc({left + width - 6.0f * s, top + 17.0f * s}, 5.0f * s, hex(0x2a7de1, a));
            if (st.aboutTeo && st.read)
                m_hud.text("YOU?", {left + width, top + 22.0f * s}, 13.0f * s, hex(0xc8102e, 0.8f), TextAlign::Right);
            m_hud.setFont(1);
            float ly = top + 32.0f * s;
            for (const std::string& l : head) {
                m_hud.text(l, {left, ly + 16.0f * s * big}, 18.0f * s * big, ink);
                ly += 21.0f * s * big;
            }
            m_hud.text(clip(m_hud, st.when + (st.place.empty() ? "" : "  -  " + st.place), width, 13.0f * s),
                       {left, ly + 15.0f * s}, 13.0f * s, soft);
            m_hud.setFont(0);
            y = top + h + 4.0f * s;
            m_hud.rect({left, y - 2.0f * s}, {width, 1.0f * s}, Rgba{0.8f, 0.81f, 0.84f, a});
        }
        break;
    }
    case Screen::Article: {
        const NewsStory* st = so->openStory();
        if (!st)
            break;
        const bool nine = st->outlet == Outlet::Channel9;
        masthead(nine ? "WGUN 9" : "TRIBULATION", nine ? 0xc8102e : 0x1c2433, nine ? "CHANNEL 9 NEWS  -  LIVE" : "THE SHY TOWN TRIBULATION");
        // Scrolled by the cursor: 0 shows the top, each step one paragraph further.
        if (cursor == 0) {
            if (st->breaking) {
                roundRect(m_hud, {left, y + 2.0f * s}, {96.0f * s, 20.0f * s}, 4.0f * s, hex(0xc8102e, a));
                m_hud.text("BREAKING", {left + 8.0f * s, y + 17.0f * s}, 14.0f * s, Rgba::white(a));
                y += 28.0f * s;
            }
            m_hud.setFont(0);
            lines(st->headline, 24.0f * s * big, width, ink, 5, 1.1f);
            y += 4.0f * s;
            m_hud.setFont(1);
            lines(st->dek, 16.0f * s * big, width, soft, 4);
            y += 4.0f * s;
            m_hud.text(clip(m_hud, st->byline, width, 13.0f * s), {left, y + 13.0f * s}, 13.0f * s, soft);
            y += 17.0f * s;
            m_hud.text(clip(m_hud, st->when, width, 13.0f * s), {left, y + 13.0f * s}, 13.0f * s, soft);
            y += 22.0f * s;
            m_hud.rect({left, y}, {width, 1.0f * s}, Rgba{0.8f, 0.81f, 0.84f, a});
            y += 8.0f * s;
        }
        m_hud.setFont(1);
        const int from = std::max(0, cursor - 1);
        for (size_t i = size_t(from); i < st->body.size() && y < bottom - 20.0f * s; ++i) {
            for (const std::string& l : wrap(m_hud, st->body[i], width, 16.0f * s * big)) {
                if (y > bottom - 18.0f * s)
                    break;
                m_hud.text(l, {left, y + 16.0f * s * big}, 16.0f * s * big, ink);
                y += 20.0f * s * big;
            }
            y += 9.0f * s;
        }
        m_hud.setFont(0);
        // How far down: a thin bar on the right.
        const int n = std::max(1, so->itemCount(Screen::Article) - 1);
        const float barTop = scrAt.y + 130.0f * s, barH = bottom - barTop;
        m_hud.rect({scrAt.x + scr.x - 7.0f * s, barTop + barH * float(cursor) / float(n + 1)}, {3.0f * s, barH / float(n + 1)},
                   Rgba{0.5f, 0.5f, 0.55f, 0.6f * a});
        break;
    }
    case Screen::Squawk:
    case Screen::Compose: {
        masthead("SQUAWK", 0xf5a623, "");
        if (screen == Screen::Compose) {
            m_hud.text("NEW SQUAWK", {left, y + 18.0f * s}, 22.0f * s, ink);
            y += 30.0f * s;
            m_hud.setFont(1);
            if (ctx.wanted > 0) {
                roundRect(m_hud, {left - 4.0f * s, y}, {width + 8.0f * s, 40.0f * s}, 8.0f * s, Rgba{1.0f, 0.9f, 0.88f, a});
                m_hud.text("The police are after you. A post", {left + 4.0f * s, y + 16.0f * s}, 13.0f * s, hex(0xa3201a, a));
                m_hud.text("shows them where you are.", {left + 4.0f * s, y + 32.0f * s}, 13.0f * s, hex(0xa3201a, a));
                y += 48.0f * s;
            }
            const auto& opts = so->composeOptions();
            for (size_t i = 0; i < opts.size() && y < bottom - 30.0f * s; ++i) {
                const auto ls = wrap(m_hud, opts[i], width - 20.0f * s, 16.0f * s * big);
                const float h = (16.0f + 20.0f * float(ls.size())) * s * big;
                roundRect(m_hud, {left - 4.0f * s, y}, {width + 8.0f * s, h}, 12.0f * s,
                          int(i) == cursor ? hex(0xf5a623, a) : Rgba{0.9f, 0.91f, 0.93f, a});
                float ly = y + 6.0f * s;
                for (const std::string& l : ls) {
                    m_hud.text(l, {left + 6.0f * s, ly + 16.0f * s * big}, 16.0f * s * big, int(i) == cursor ? Rgba::white(a) : ink);
                    ly += 20.0f * s * big;
                }
                y += h + 8.0f * s;
            }
            m_hud.setFont(0);
            break;
        }
        if (!so->toast().empty()) {
            roundRect(m_hud, {left - 6.0f * s, y}, {width + 12.0f * s, 26.0f * s}, 8.0f * s, Rgba{0.15f, 0.15f, 0.18f, 0.9f * a});
            m_hud.setFont(1);
            m_hud.text(clip(m_hud, so->toast(), width, 13.0f * s), {left, y + 18.0f * s}, 13.0f * s, Rgba::white(a));
            m_hud.setFont(0);
            y += 32.0f * s;
        }
        const auto feed = so->feed(Network::Squawk);
        const int first = std::max(0, cursor - 2);
        if (first == 0) {
            const float h = 40.0f * s;
            roundRect(m_hud, {left - 4.0f * s, y}, {width + 8.0f * s, h}, 20.0f * s, cursor == 0 ? hex(0xf5a623, a) : Rgba{0.9f, 0.91f, 0.93f, a});
            avatar({left + 14.0f * s, y + h * 0.5f}, 13.0f * s, 0x2f6f9f, "Teo Marisol");
            m_hud.setFont(1);
            m_hud.text("What's happening, Teo?", {left + 34.0f * s, y + 26.0f * s}, 16.0f * s, cursor == 0 ? Rgba::white(a) : soft);
            m_hud.setFont(0);
            y += h + 8.0f * s;
        }
        for (int row = std::max(1, first); row <= int(feed.size()) && y < bottom - 40.0f * s; ++row) {
            const Post& p = *feed[size_t(row - 1)];
            m_hud.setFont(1);
            const auto ls = wrap(m_hud, p.text, width - 44.0f * s, 15.0f * s * big);
            const size_t shown = std::min<size_t>(ls.size(), 5);
            const float h = (44.0f + 18.0f * float(shown) * big + 18.0f) * s + (p.teo && !p.comments.empty() ? 18.0f * s : 0.0f);
            const float top = y;
            if (row == cursor)
                roundRect(m_hud, {left - 8.0f * s, top}, {width + 16.0f * s, h}, 10.0f * s, Rgba{1.0f, 0.94f, 0.82f, a});
            else if (p.teo)
                roundRect(m_hud, {left - 8.0f * s, top}, {width + 16.0f * s, h}, 10.0f * s, Rgba{0.95f, 0.97f, 1.0f, a});
            m_hud.setFont(0);
            avatar({left + 16.0f * s, top + 24.0f * s}, 16.0f * s, p.color, p.name);
            m_hud.setFont(1);
            const float tx = left + 40.0f * s, tw = width - 44.0f * s;
            m_hud.text(clip(m_hud, p.name, tw * 0.62f, 15.0f * s), {tx, top + 20.0f * s}, 15.0f * s, ink);
            m_hud.text(p.when, {left + width, top + 20.0f * s}, 12.0f * s, soft, TextAlign::Right);
            m_hud.text(clip(m_hud, p.handle + (p.verified ? "  (verified)" : ""), tw, 12.0f * s), {tx, top + 36.0f * s}, 12.0f * s, soft);
            float ly = top + 44.0f * s;
            for (size_t i = 0; i < shown; ++i) {
                m_hud.text(i == 4 && ls.size() > 5 ? ls[i] + " ..." : ls[i], {tx, ly + 15.0f * s * big}, 15.0f * s * big, ink);
                ly += 18.0f * s * big;
            }
            const std::string counts = thousands(p.likes) + (p.liked ? " likes (you)" : " likes") +
                                       (p.reposts ? "   " + thousands(p.reposts) + " resquawks" : "") +
                                       (p.comments.empty() ? "" : "   " + std::to_string(p.comments.size()) + " replies");
            m_hud.text(clip(m_hud, counts, tw, 12.0f * s), {tx, ly + 14.0f * s}, 12.0f * s, p.liked ? hex(0xd9367a, a) : soft);
            ly += 18.0f * s;
            if (p.teo && !p.comments.empty())
                m_hud.text(clip(m_hud, p.comments.back().first + ": " + p.comments.back().second, tw, 12.0f * s), {tx, ly + 12.0f * s},
                           12.0f * s, Rgba{0.2f, 0.35f, 0.6f, a});
            m_hud.setFont(0);
            y = top + h + 2.0f * s;
            m_hud.rect({left, y - 1.0f * s}, {width, 1.0f * s}, Rgba{0.84f, 0.85f, 0.87f, a});
        }
        break;
    }
    case Screen::Flexagram:
    case Screen::Caption: {
        // The masthead: a warm gradient.
        m_hud.horizontalGradient({scrAt.x, y - 24.0f * s}, {scr.x, 62.0f * s}, hex(0xf58529, a), hex(0xc13584, a));
        m_hud.text("Flexagram", {scrAt.x + scr.x * 0.5f, y + 16.0f * s}, 32.0f * s, Rgba::white(a), TextAlign::Center);
        y += 50.0f * s;
        if (screen == Screen::Caption) {
            m_hud.text("NEW POST", {left, y + 18.0f * s}, 22.0f * s, ink);
            y += 28.0f * s;
            const Photo* ph = so->pendingPhoto();
            const float side = 120.0f * s;
            if (ph) {
                const int slot = thumbSlot(ph->file);
                if (slot < 0 || !drawThumb(slot, {left, y}, side, a))
                    m_hud.rect({left, y}, {side, side}, Rgba{0.8f, 0.8f, 0.82f, a});
                m_hud.setFont(1);
                float ty = y + 16.0f * s;
                for (const std::string& l : wrap(m_hud, districtOf(ph->place), width - side - 12.0f * s, 14.0f * s)) {
                    m_hud.text(l, {left + side + 12.0f * s, ty}, 14.0f * s, soft);
                    ty += 17.0f * s;
                }
                m_hud.text(ph->when, {left + side + 12.0f * s, ty}, 13.0f * s, soft);
                m_hud.text("Pick a caption:", {left + side + 12.0f * s, y + side - 6.0f * s}, 14.0f * s, ink);
                m_hud.setFont(0);
            }
            y += side + 12.0f * s;
            m_hud.setFont(1);
            if (ctx.wanted > 0) {
                m_hud.text("The police are after you right now.", {left, y + 12.0f * s}, 12.0f * s, hex(0xa3201a, a));
                y += 18.0f * s;
            }
            const auto& opts = so->captionOptions();
            for (size_t i = 0; i < opts.size() && y < bottom - 26.0f * s; ++i) {
                const auto ls = wrap(m_hud, opts[i], width - 16.0f * s, 15.0f * s * big);
                const float h = (12.0f + 19.0f * float(ls.size())) * s * big;
                roundRect(m_hud, {left - 4.0f * s, y}, {width + 8.0f * s, h}, 10.0f * s,
                          int(i) == cursor ? hex(0xc13584, a) : Rgba{0.92f, 0.92f, 0.94f, a});
                float ly = y + 4.0f * s;
                for (const std::string& l : ls) {
                    m_hud.text(l, {left + 4.0f * s, ly + 15.0f * s * big}, 15.0f * s * big, int(i) == cursor ? Rgba::white(a) : ink);
                    ly += 19.0f * s * big;
                }
                y += h + 6.0f * s;
            }
            m_hud.setFont(0);
            break;
        }
        if (!so->toast().empty()) {
            roundRect(m_hud, {left - 6.0f * s, y}, {width + 12.0f * s, 26.0f * s}, 8.0f * s, Rgba{0.15f, 0.15f, 0.18f, 0.9f * a});
            m_hud.setFont(1);
            m_hud.text(clip(m_hud, so->toast(), width, 13.0f * s), {left, y + 18.0f * s}, 13.0f * s, Rgba::white(a));
            m_hud.setFont(0);
            y += 32.0f * s;
        }
        const auto feed = so->feed(Network::Flexagram);
        if (cursor <= 1) {
            // Teo's profile, and the way to post.
            const float h = 64.0f * s;
            if (cursor == 0)
                roundRect(m_hud, {left - 8.0f * s, y}, {width + 16.0f * s, h}, 10.0f * s, Rgba{0.98f, 0.9f, 0.95f, a});
            m_hud.ring({left + 26.0f * s, y + h * 0.5f}, 25.0f * s, 3.0f * s, hex(0xd9367a, a));
            avatar({left + 26.0f * s, y + h * 0.5f}, 21.0f * s, 0x2f6f9f, "Teo Marisol");
            m_hud.setFont(1);
            m_hud.text(Social::kTeoHandle, {left + 58.0f * s, y + 22.0f * s}, 15.0f * s, ink);
            m_hud.text(std::to_string(so->teoPosts(Network::Flexagram)) + " posts   " + thousands(so->followers(Network::Flexagram)) + " followers",
                       {left + 58.0f * s, y + 40.0f * s}, 13.0f * s, soft);
            m_hud.text("+ Post a photo from Pix", {left + 58.0f * s, y + 57.0f * s}, 13.0f * s, hex(0xc13584, a));
            m_hud.setFont(0);
            y += h + 6.0f * s;
        }
        for (int row = std::max(1, cursor); row <= int(feed.size()) && y < bottom - 60.0f * s; ++row) {
            const Post& p = *feed[size_t(row - 1)];
            const float top = y;
            if (row == cursor)
                roundRect(m_hud, {left - 8.0f * s, top}, {width + 16.0f * s, std::min(bottom - top, width + 110.0f * s)}, 10.0f * s,
                          Rgba{0.98f, 0.9f, 0.95f, a});
            avatar({left + 14.0f * s, top + 18.0f * s}, 13.0f * s, p.color, p.name);
            m_hud.setFont(1);
            m_hud.text(clip(m_hud, p.handle.substr(p.handle[0] == '@' ? 1 : 0) + (p.verified ? "  (verified)" : ""), width - 90.0f * s, 14.0f * s),
                       {left + 34.0f * s, top + 16.0f * s}, 14.0f * s, ink);
            m_hud.text(clip(m_hud, districtOf(p.place), width - 40.0f * s, 11.0f * s), {left + 34.0f * s, top + 30.0f * s}, 11.0f * s, soft);
            m_hud.text(p.when, {left + width, top + 16.0f * s}, 11.0f * s, soft, TextAlign::Right);
            m_hud.setFont(0);
            y = top + 38.0f * s;
            const float side = width;
            const float picH = std::min(side, bottom - y - 30.0f * s);
            if (picH < 40.0f * s)
                break;
            if (p.teo) {
                const int slot = thumbSlot(p.photo);
                if (slot < 0 || !drawThumb(slot, {left, y}, side, a))
                    m_hud.rect({left, y}, {side, picH}, Rgba{0.82f, 0.82f, 0.85f, a});
            } else {
                drawArt(p.art, p.artSeed, {left, y}, {side, picH}, a);
            }
            y += std::min(side, picH) + 6.0f * s;
            m_hud.setFont(1);
            if (y < bottom - 12.0f * s) {
                m_hud.text(thousands(p.likes) + (p.liked ? " likes (you)" : " likes"), {left, y + 14.0f * s}, 14.0f * s,
                           p.liked ? hex(0xd9367a, a) : ink);
                y += 18.0f * s;
            }
            if (y < bottom - 12.0f * s) {
                m_hud.text(clip(m_hud, p.handle.substr(1) + "  " + p.text, width, 13.0f * s), {left, y + 13.0f * s}, 13.0f * s, ink);
                y += 17.0f * s;
            }
            for (size_t c = p.comments.size() > 2 ? p.comments.size() - 2 : 0; c < p.comments.size() && y < bottom - 12.0f * s; ++c) {
                m_hud.text(clip(m_hud, p.comments[c].first.substr(1) + "  " + p.comments[c].second, width, 12.0f * s), {left, y + 12.0f * s},
                           12.0f * s, soft);
                y += 15.0f * s;
            }
            m_hud.setFont(0);
            y += 10.0f * s;
        }
        break;
    }
    default: break;
    }
}

} // namespace sandbox::phone
