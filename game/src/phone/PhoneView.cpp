#include "phone/PhoneView.h"

#include <redline/SoundBank.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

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

std::string clockText(float hour)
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
    if (phone.raise() > 0.0f)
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
    m_hud.text(clockText(ctx.hour), {scrAt.x + 28.0f * s, scrAt.y + 30.0f * s}, 22.0f * s, ink);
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
        m_hud.text(clockText(ctx.hour).substr(0, clockText(ctx.hour).size() - 3), {at.x + body.x * 0.5f, y + 62.0f * s}, 92.0f * s, ink,
                   TextAlign::Center);
        m_hud.text(ctx.date.empty() ? std::string("PLUMM EGO") : ctx.date, {at.x + body.x * 0.5f, y + 96.0f * s}, 20.0f * s, soft,
                   TextAlign::Center);
        const auto& list = apps();
        const auto& extra = phone.extraApps();
        const float cell = width / 4.0f;
        const size_t iconCount = list.size() + extra.size();
        const float gy = scrAt.y + scr.y - 170.0f * s - float((iconCount + 3) / 4 - 1) * 100.0f * s;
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
            if (badge > 0) {
                m_hud.disc(c + glm::vec2(27.0f * s, -27.0f * s), 12.0f * s, Rgba{0.9f, 0.15f, 0.15f, a});
                m_hud.text(std::to_string(badge), c + glm::vec2(27.0f * s, -21.0f * s), 18.0f * s, Rgba::white(a), TextAlign::Center);
            }
        }
        // The rest of the game's apps, after the built-in ones.
        for (size_t j = 0; j < extra.size(); ++j) {
            const size_t i = list.size() + j;
            const glm::vec2 c(left + cell * (float(i % 4) + 0.5f), gy + float(i / 4) * 100.0f * s);
            if (int(i) == phone.cursor())
                roundRect(m_hud, c - glm::vec2(34.0f * s), glm::vec2(68.0f * s), 18.0f * s, Rgba::white(0.85f * a));
            roundRect(m_hud, c - glm::vec2(29.0f * s), glm::vec2(58.0f * s), 15.0f * s, hex(extra[j]->color(), a));
            m_hud.text(extra[j]->glyph(), c + glm::vec2(0.0f, 10.0f * s), 30.0f * s, Rgba::white(a), TextAlign::Center);
            m_hud.text(extra[j]->name(), c + glm::vec2(0.0f, 52.0f * s), 18.0f * s, ink, TextAlign::Center);
            if (const int badge = extra[j]->badge(); badge > 0) {
                m_hud.disc(c + glm::vec2(27.0f * s, -27.0f * s), 12.0f * s, Rgba{0.9f, 0.15f, 0.15f, a});
                m_hud.text(std::to_string(badge), c + glm::vec2(27.0f * s, -21.0f * s), 18.0f * s, Rgba::white(a), TextAlign::Center);
            }
        }
        break;
    }
    case Screen::App: {
        // An app the rest of the game runs: its page as a list, scrolled to keep the cursor in view.
        const PhoneApp* app = phone.openApp();
        if (!app)
            break;
        // The app's colour as a band behind the title.
        m_hud.rect({scrAt.x, scrAt.y + 40.0f * s}, {scr.x, 70.0f * s}, hex(app->color(), a));
        m_hud.text(clip(m_hud, app->title(), width, 34.0f * s), {left, y + 18.0f * s}, 34.0f * s, Rgba::white(a));
        y += 52.0f * s;
        std::vector<AppRow> rows;
        app->rows(rows);
        const std::string foot = app->footer();
        const float bottom = scrAt.y + scr.y - (foot.empty() ? 48.0f : 92.0f) * s;
        auto rowHeight = [&](const AppRow& r) {
            return r.header ? 34.0f * s : (r.detail.empty() ? 46.0f : 64.0f) * s * big;
        };
        // First row drawn: far enough down that the cursor's row fits.
        size_t first = 0;
        {
            const int cur = std::clamp(phone.cursor(), 0, std::max(0, int(rows.size()) - 1));
            float span = 0.0f;
            for (int k = cur; k >= 0; --k) {
                span += rowHeight(rows[size_t(k)]);
                if (y + span > bottom) {
                    first = size_t(k + 1);
                    break;
                }
            }
        }
        if (first > 0)
            m_hud.text("...", {left + width * 0.5f, y + 4.0f * s}, 18.0f * s, soft, TextAlign::Center);
        for (size_t i = first; i < rows.size(); ++i) {
            const AppRow& r = rows[i];
            const float h = rowHeight(r);
            if (y + h > bottom) {
                m_hud.text("...", {left + width * 0.5f, bottom + 14.0f * s}, 18.0f * s, soft, TextAlign::Center);
                break;
            }
            if (r.header) {
                m_hud.text(clip(m_hud, r.title, width, 17.0f * s), {left, y + 26.0f * s}, 17.0f * s, soft);
                y += h;
                continue;
            }
            row(int(i), h);
            float tx = left;
            if (r.color) {
                m_hud.disc({left + 9.0f * s, y + 23.0f * s * big}, 7.0f * s, hex(r.color, a));
                tx += 24.0f * s;
            }
            const float rightW = r.right.empty() ? 0.0f : m_hud.textWidth(r.right, 20.0f * s * big) + 10.0f * s;
            m_hud.text(clip(m_hud, r.title, width - (tx - left) - rightW, 24.0f * s * big), {tx, y + 30.0f * s * big}, 24.0f * s * big, ink);
            if (!r.right.empty())
                m_hud.text(r.right, {left + width, y + 30.0f * s * big}, 20.0f * s * big, ink, TextAlign::Right);
            if (!r.detail.empty()) {
                m_hud.setFont(1);
                m_hud.text(clip(m_hud, r.detail, width - (tx - left), 16.0f * s * big), {tx, y + 52.0f * s * big}, 16.0f * s * big, soft);
                m_hud.setFont(0);
            }
            y += h;
        }
        if (!foot.empty()) {
            const float fy = scrAt.y + scr.y - 86.0f * s;
            m_hud.rect({left - 8.0f * s, fy}, {width + 16.0f * s, 1.5f * s}, soft.withAlpha(0.4f * a));
            m_hud.setFont(1);
            m_hud.text(clip(m_hud, foot, width, 17.0f * s), {left, fy + 28.0f * s}, 17.0f * s, ink);
            m_hud.setFont(0);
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
    default: break;
    }

    // What the keys do, under the phone.
    std::string hint;
    if (screen == Screen::Call)
        hint = phone.ringing() ? "ENTER ANSWER   BACKSPACE DECLINE" : phone.onCall() ? "BACKSPACE HANG UP" : "";
    else if (screen == Screen::Settings)
        hint = "ARROWS CHANGE   BACKSPACE BACK";
    else if (screen == Screen::App)
        hint = "ARROWS   ENTER SELECT   LEFT/RIGHT CHANGE   BACKSPACE BACK";
    else if (screen == Screen::Home)
        hint = "ARROWS   ENTER OPEN   BACKSPACE PUT AWAY";
    else
        hint = "ARROWS   ENTER SELECT   BACKSPACE BACK";
    if (!hint.empty() && at.y + body.y + 30.0f * s < float(size.y))
        m_hud.shadowedText(hint, {at.x + body.x * 0.5f, at.y + body.y + 30.0f * s}, 18.0f * s, Rgba::white(0.85f * a), TextAlign::Center);
}

} // namespace sandbox::phone
