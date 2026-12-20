#include "phone/Phone.h"
#include "phone/Social.h"

#include "phone/PhoneContent.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstddef>
#include <ostream>
#include <sstream>

namespace sandbox::phone {

namespace {
constexpr float kRaiseSeconds = 0.32f;
constexpr float kRingTimeout = 22.0f;   // seconds before an unanswered call goes to missed
constexpr float kDialSeconds = 3.2f;    // rings on the other end before they pick up
constexpr float kEndedSeconds = 1.6f;   // "Call ended" stays up this long
constexpr size_t kMaxNotes = 6;
constexpr size_t kMaxMessages = 60;     // per thread (old ones scroll away)

uint32_t nextRandom(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

std::string escape(const std::string& s)
{
    std::string o;
    for (char c : s)
        o += c == '\n' ? ' ' : c == '|' ? '/' : c;
    return o;
}

std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}
} // namespace

const std::vector<AppInfo>& apps()
{
    static const std::vector<AppInfo> list = {
        {"Phone", Screen::Contacts, 0x2fb35a, "Ph"},
        {"Yapp", Screen::Messages, 0x25a7e8, "Y"},
        {"Camera", Screen::Camera, 0x3a3d45, "Cam"},
        {"Photos", Screen::Gallery, 0xf2a93b, "Pix"},
        {"911", Screen::Emergency, 0xd8262c, "911"},
        {"Settings", Screen::Settings, 0x6d7480, "S"},
        {"News", Screen::News, 0x1c2433, "T"},       // Tribulation: the Shy Town Tribulation + WGUN Channel 9
        {"Squawk", Screen::Squawk, 0xf5a623, "Sq"},
        {"Flexagram", Screen::Flexagram, 0xd9367a, "Fx"},
    };
    return list;
}

const std::vector<PhotoFilter>& photoFilters()
{
    static const std::vector<PhotoFilter> list = {
        {"Natural", 0.0f, 0xffffff, 0.0f, 0.0f},
        {"Golden", 0.0f, 0xffb36b, 0.16f, 0.15f},   // warm late-afternoon light
        {"Lake", 0.15f, 0x7fb6ff, 0.14f, 0.1f},     // cold blue off the water
        {"Faded", 0.45f, 0xe8dcc4, 0.18f, 0.0f},    // an old print
        {"Mono", 1.0f, 0xffffff, 0.0f, 0.25f},
        {"Noir", 1.0f, 0xffffff, 0.0f, 0.75f},      // black and white, heavy corners
    };
    return list;
}

const char* selfiePoseName(SelfiePose p)
{
    static const char* names[int(SelfiePose::Count)] = {"Smile", "Peace", "Thumbs up", "Point", "Tough", "Wave"};
    return names[std::clamp(int(p), 0, int(SelfiePose::Count) - 1)];
}

const std::vector<SoundChoice>& ringtones()
{
    static const std::vector<SoundChoice> list = {
        {"Brass bells (1950s desk phone)", "phone/ring_bell", 6.0f},
        {"Old German desk phone", "phone/ring_w48", 5.6f},
        {"Double ring", "phone/ring_double", 3.9f},
        {"Music box", "phone/ring_musicbox", 6.2f},
        {"Wine glass", "phone/ring_glass", 2.6f},
    };
    return list;
}

const std::vector<SoundChoice>& notifySounds()
{
    static const std::vector<SoundChoice> list = {
        {"Glass tap", "phone/notify_glass", 0.0f},
        {"Small bell", "phone/notify_bell", 0.0f},
        {"Ding", "phone/notify_ding", 0.0f},
    };
    return list;
}

const std::vector<Wallpaper>& wallpapers()
{
    static const std::vector<Wallpaper> list = {
        {"Lake at dusk", 0x1c2a4a, 0xc8643c}, {"Redline", 0x3a0608, 0x0c0c10}, {"Ironback snow", 0xa9b9c9, 0x3d4b5a},
        {"Night drive", 0x07070f, 0x2b1660}, {"Prairie", 0x6d8f3a, 0xd8b45a}, {"Plain black", 0x050505, 0x111111},
    };
    return list;
}

float lineSeconds(const std::string& text)
{
    int words = 1;
    for (char c : text)
        words += c == ' ' ? 1 : 0;
    return 0.7f + float(words) / 2.7f;
}

Phone::Phone() : m_contacts(content::contacts()) {}

std::vector<const Contact*> Phone::knownContacts(const PhoneContext& ctx) const
{
    std::vector<const Contact*> out;
    for (const Contact& c : m_contacts)
        if (c.unlock.empty() || (ctx.storyFlag && ctx.storyFlag(c.unlock)))
            out.push_back(&c);
    return out;
}

const Contact* Phone::contact(const std::string& id) const
{
    for (const Contact& c : m_contacts)
        if (c.id == id)
            return &c;
    return nullptr;
}

const Thread* Phone::thread(const std::string& contact) const
{
    for (const Thread& t : m_threads)
        if (t.contact == contact)
            return &t;
    return nullptr;
}

Thread& Phone::threadFor(const std::string& contact)
{
    for (Thread& t : m_threads)
        if (t.contact == contact)
            return t;
    m_threads.push_back(Thread{contact, {}, {}, 0});
    return m_threads.back();
}

int Phone::unreadTexts() const
{
    int n = 0;
    for (const Thread& t : m_threads)
        n += t.unread;
    return n;
}

void Phone::notify(const std::string& title, const std::string& text, bool quiet)
{
    m_notes.push_back({title, text, quiet ? -m_clock - 1.0f : m_clock});
    if (m_notes.size() > kMaxNotes)
        m_notes.erase(m_notes.begin());
}

void Phone::receiveText(const std::string& contact, const std::string& text, const std::vector<std::string>& replies)
{
    Thread& t = threadFor(contact);
    t.messages.push_back({false, text, m_lastTime < 0.0f ? 0.0f : m_lastTime});
    if (t.messages.size() > kMaxMessages)
        t.messages.erase(t.messages.begin());
    t.replies = replies;
    const bool reading = m_up && m_screen == Screen::Thread && m_thread == contact;
    if (!reading)
        ++t.unread;
    // Thread to the top of the list.
    std::stable_partition(m_threads.begin(), m_threads.end(), [&](const Thread& x) { return x.contact == contact; });
    const Contact* c = this->contact(contact);
    notify(c ? c->name : contact, text, reading);
}

bool Phone::incomingCall(const std::string& contact, const std::vector<CallLine>& lines)
{
    if (m_heldWaiting || m_call.state == CallState::Ringing)
        return false;
    m_held = Call{};
    m_held.state = CallState::Ringing;
    m_held.incoming = true;
    m_held.contact = contact;
    m_held.lines = lines;
    m_heldWaiting = true;
    return true;
}

void Phone::emergencyAnswer(const std::string& text)
{
    if (m_call.emergency == 0)
        return;
    m_call.lines.push_back({"911", text});
}

void Phone::open(Screen s)
{
    m_backCursor.push_back(m_cursor);
    m_screen = s;
    m_cursor = 0;
}

void Phone::putAway(PhoneOutput& out)
{
    if (!m_up)
        return;
    m_up = false;
    out.sounds.push_back(PhoneSound::Lock);
    out.sounds.push_back(PhoneSound::Pocket);
}

void Phone::endCall(const std::string& text, PhoneOutput& out)
{
    if (m_call.state == CallState::Talking || m_call.state == CallState::Dialing)
        out.stopVoice = m_call.next < m_call.lines.size() || m_call.state == CallState::Dialing;
    m_call.state = CallState::Ended;
    m_call.endText = text;
    m_call.timer = 0.0f;
}

void Phone::dial(const Contact& c, const PhoneContext& ctx, PhoneOutput& out)
{
    m_call = Call{};
    m_call.contact = c.id;
    m_call.incoming = false;
    if (ctx.signal <= 0) {
        m_call.state = CallState::Ended;
        m_call.endText = "No signal";
        return;
    }
    m_call.state = CallState::Dialing;
    m_call.lines = content::outgoingCall(c.id, m_seed, ctx.hour);
    nextRandom(m_seed);
    m_screen = Screen::Call;
    (void)out;
}

void Phone::dial911(int kind, const PhoneContext& ctx, PhoneOutput& out)
{
    const Contact* op = contact("911");
    if (!op)
        return;
    dial(*op, ctx, out);
    if (m_call.state != CallState::Dialing)
        return;
    m_call.emergency = kind;
    m_call.timer = 0.0f;
    m_call.lines = content::emergencyCall(kind, m_seed);
    nextRandom(m_seed);
}

int Phone::itemCount(const PhoneContext& ctx) const
{
    switch (m_screen) {
    case Screen::Home: return int(apps().size());
    case Screen::Contacts: return int(knownContacts(ctx).size());
    case Screen::Emergency: return 3;
    case Screen::Messages: return int(m_threads.size());
    case Screen::Thread: {
        const Thread* t = thread(m_thread);
        return t ? int(t->replies.size()) : 0;
    }
    case Screen::Settings: return 6;
    case Screen::Gallery: return int(m_photos.size());
    default: return social && socialApp(m_screen) ? social->itemCount(m_screen) : 0;
    }
}

void Phone::stepScreens(const PhoneInput& in, const PhoneContext& ctx, PhoneOutput& out)
{
    const int count = itemCount(ctx);
    if (m_screen == Screen::Camera) {
        stepCamera(in, out);
        return;
    }
    if (m_screen == Screen::Photo) {
        // One photo full size: left / right browse, Enter twice deletes, Backspace back.
        const int n = int(m_photos.size());
        if (n == 0) {
            m_screen = Screen::Gallery;
            return;
        }
        m_viewed = std::clamp(m_viewed, 0, n - 1);
        if (m_photoMenu >= 0) {
            // The menu: post it, delete it, or never mind.
            const int rows = int(photoMenuRows().size());
            if (in.up || in.down) {
                m_photoMenu = std::clamp(m_photoMenu + (in.down ? 1 : -1), 0, rows - 1);
                out.sounds.push_back(PhoneSound::Tap);
            }
            if (in.select) {
                out.sounds.push_back(PhoneSound::Tap);
                const int pick = m_photoMenu;
                m_photoMenu = -1;
                if (pick == 0) {
                    if (social) {
                        m_backCursor.push_back(m_cursor);
                        social->beginPhotoPost(*this, m_photos[size_t(m_viewed)]);
                    }
                } else if (pick == 1) {
                    out.deletePhoto = m_photos[size_t(m_viewed)].file;
                    m_photos.erase(m_photos.begin() + m_viewed);
                    ++m_photosVersion;
                    if (m_photos.empty()) {
                        m_screen = Screen::Gallery;
                        m_cursor = 0;
                    } else {
                        m_viewed = std::min(m_viewed, int(m_photos.size()) - 1);
                    }
                }
            } else if (in.back) {
                out.sounds.push_back(PhoneSound::Tap);
                m_photoMenu = -1;
            }
            return;
        }
        if (in.left || in.right) {
            // The gallery shows the newest first, so "right" is older.
            m_viewed = std::clamp(m_viewed + (in.right ? -1 : 1), 0, n - 1);
            out.sounds.push_back(PhoneSound::Tap);
        }
        if (in.select) {
            out.sounds.push_back(PhoneSound::Tap);
            m_photoMenu = 0;
        }
        if (in.back) {
            out.sounds.push_back(PhoneSound::Tap);
            m_screen = Screen::Gallery;
            m_cursor = std::clamp(int(m_photos.size()) - 1 - m_viewed, 0, std::max(0, int(m_photos.size()) - 1));
        }
        return;
    }
    const int columns = m_screen == Screen::Home ? 4 : m_screen == Screen::Gallery ? 3 : 1;
    const int before = m_cursor;
    if (count > 0) {
        if (in.down)
            m_cursor = std::min(count - 1, m_cursor + columns);
        if (in.up)
            m_cursor = std::max(0, m_cursor - columns);
        if (columns > 1 && in.right)
            m_cursor = std::min(count - 1, m_cursor + 1);
        if (columns > 1 && in.left)
            m_cursor = std::max(0, m_cursor - 1);
        m_cursor = std::clamp(m_cursor, 0, count - 1);
    } else {
        m_cursor = 0;
    }
    if (m_cursor != before)
        out.sounds.push_back(PhoneSound::Tap);

    // Settings: left / right change the value on the row.
    if (m_screen == Screen::Settings && (in.left || in.right || in.select)) {
        const int d = in.left ? -1 : 1;
        auto wrap = [](int v, int n) { return (v % n + n) % n; };
        switch (m_cursor) {
        case 0:
            settings.ringtone = wrap(settings.ringtone + d, int(ringtones().size()));
            out.sounds.push_back(PhoneSound::Ring); // a taste of it
            break;
        case 1:
            settings.notifySound = wrap(settings.notifySound + d, int(notifySounds().size()));
            out.sounds.push_back(PhoneSound::Notify);
            break;
        case 2:
            settings.silent = !settings.silent;
            out.sounds.push_back(settings.silent ? PhoneSound::Vibrate : PhoneSound::Tap);
            break;
        case 3: settings.wallpaper = wrap(settings.wallpaper + d, int(wallpapers().size())); out.sounds.push_back(PhoneSound::Tap); break;
        case 4: settings.textSize = 1 - settings.textSize; out.sounds.push_back(PhoneSound::Tap); break;
        case 5: settings.doNotDisturb = !settings.doNotDisturb; out.sounds.push_back(PhoneSound::Tap); break;
        default: break;
        }
    }

    if (in.select && m_screen != Screen::Settings) {
        switch (m_screen) {
        case Screen::Home:
            if (m_cursor < int(apps().size())) {
                out.sounds.push_back(PhoneSound::Tap);
                const Screen s = apps()[size_t(m_cursor)].screen;
                if (s == Screen::Camera && !ctx.onFoot) {
                    notify("Camera", "Not while driving. Pull over first.", true);
                    break;
                }
                open(s);
                if (s == Screen::Contacts)
                    m_missed = 0;
            }
            break;
        case Screen::Contacts: {
            const auto list = knownContacts(ctx);
            if (m_cursor < int(list.size())) {
                out.sounds.push_back(PhoneSound::Tap);
                if (list[size_t(m_cursor)]->id == "911") {
                    open(Screen::Emergency);
                } else {
                    m_backCursor.push_back(m_cursor);
                    dial(*list[size_t(m_cursor)], ctx, out);
                    m_screen = Screen::Call;
                }
            }
            break;
        }
        case Screen::Emergency:
            out.sounds.push_back(PhoneSound::Tap);
            m_backCursor.push_back(m_cursor);
            dial911(m_cursor + 1, ctx, out);
            m_screen = Screen::Call;
            break;
        case Screen::Gallery:
            if (m_cursor < int(m_photos.size())) {
                out.sounds.push_back(PhoneSound::Tap);
                m_viewed = int(m_photos.size()) - 1 - m_cursor; // newest first on the grid
                m_photoMenu = -1;
                m_backCursor.push_back(m_cursor);
                m_screen = Screen::Photo;
            }
            break;
        case Screen::Messages:
            if (m_cursor < int(m_threads.size())) {
                out.sounds.push_back(PhoneSound::Tap);
                m_thread = m_threads[size_t(m_cursor)].contact;
                open(Screen::Thread);
                threadFor(m_thread).unread = 0;
            }
            break;
        case Screen::Thread: {
            Thread& t = threadFor(m_thread);
            if (m_cursor < int(t.replies.size())) {
                const std::string said = t.replies[size_t(m_cursor)];
                t.messages.push_back({true, said, ctx.time});
                const content::TextReply answer = content::replyTo(m_thread, said, m_seed);
                nextRandom(m_seed);
                t.replies.clear();
                m_cursor = 0;
                out.sounds.push_back(PhoneSound::Tap);
                if (!answer.text.empty())
                    queueText(m_thread, answer.text, answer.replies, ctx.time + 4.0f + float(nextRandom(m_seed) % 5u));
            }
            break;
        }
        default:
            if (social && socialApp(m_screen))
                social->select(*this, m_screen, m_cursor, ctx, out);
            break;
        }
    }

    if (in.back) {
        out.sounds.push_back(PhoneSound::Tap);
        if (m_screen == Screen::Home) {
            putAway(out);
        } else if (m_screen == Screen::Call) {
            if (m_call.state == CallState::Ended || m_call.state == CallState::None) {
                m_screen = Screen::Home;
                m_cursor = 0;
                m_backCursor.clear();
            }
            // (on a call, Back hangs up: stepCall)
        } else {
            switch (m_screen) {
            case Screen::Thread: m_screen = Screen::Messages; break;
            case Screen::Article: m_screen = Screen::News; break;
            case Screen::Compose: m_screen = Screen::Squawk; break;
            case Screen::Caption: m_screen = Screen::Photo; break;
            default: m_screen = Screen::Home; break;
            }
            m_cursor = m_backCursor.empty() ? 0 : m_backCursor.back();
            if (!m_backCursor.empty())
                m_backCursor.pop_back();
        }
    }
}

void Phone::stepCamera(const PhoneInput& in, PhoneOutput& out)
{
    CameraState& c = m_camera;
    const int filters = int(photoFilters().size());
    if (in.left || in.right) {
        c.filter = ((c.filter + (in.right ? 1 : -1)) % filters + filters) % filters;
        out.sounds.push_back(PhoneSound::Tap);
    }
    if (c.selfie) {
        // Up / down: the pose.
        if (in.up || in.down) {
            const int n = int(SelfiePose::Count);
            c.pose = SelfiePose(((int(c.pose) + (in.down ? 1 : -1)) % n + n) % n);
            out.sounds.push_back(PhoneSound::Tap);
        }
    } else {
        // Up / down and the wheel: zoom (a phone's digital zoom, 1x to 4x).
        float z = c.zoom;
        if (in.up)
            z *= 1.25f;
        if (in.down)
            z /= 1.25f;
        if (in.zoom != 0.0f)
            z *= std::pow(1.12f, in.zoom);
        c.zoom = std::clamp(z, 1.0f, 4.0f);
    }
    if (in.flip) {
        c.selfie = !c.selfie;
        c.zoom = 1.0f;
        out.sounds.push_back(PhoneSound::Tap);
    }
    // The shutter: at most two a second.
    if ((in.shutter || in.select) && c.sinceShot > 0.5f) {
        out.takePhoto = true;
        out.sounds.push_back(PhoneSound::Shutter);
        c.sinceShot = 0.0f;
    }
    if (in.back) {
        out.sounds.push_back(PhoneSound::Tap);
        m_screen = Screen::Home;
        m_cursor = m_backCursor.empty() ? 0 : m_backCursor.back();
        if (!m_backCursor.empty())
            m_backCursor.pop_back();
    }
}

void Phone::addPhoto(const Photo& p)
{
    m_photos.push_back(p);
    if (m_photos.size() > kMaxPhotos)
        m_photos.erase(m_photos.begin()); // (the file stays on disk)
    ++m_photosVersion;
}

void Phone::stepCall(const PhoneInput& in, const PhoneContext& ctx, float dt, PhoneOutput& out)
{
    // A held call starts ringing once Teo is free.
    if (m_heldWaiting && m_call.state == CallState::None && !ctx.busy && !ctx.danger) {
        m_call = m_held;
        m_heldWaiting = false;
        m_call.timer = 0.0f;
        m_nextRing = 0.0f;
        if (settings.doNotDisturb || ctx.signal <= 0) {
            // Straight to voicemail.
            const Contact* c = contact(m_call.contact);
            ++m_missed;
            notify("Missed call", c ? c->name : m_call.contact, settings.doNotDisturb);
            m_call = Call{};
        }
    }
    switch (m_call.state) {
    case CallState::None: break;
    case CallState::Ringing: {
        m_call.timer += dt;
        m_nextRing -= dt;
        if (m_nextRing <= 0.0f) {
            out.sounds.push_back(settings.silent ? PhoneSound::Vibrate : PhoneSound::Ring);
            m_nextRing = settings.silent ? 1.6f : ringtones()[size_t(std::clamp(settings.ringtone, 0, int(ringtones().size()) - 1))].period;
        }
        const bool answer = in.toggle || (m_up && in.select);
        if (answer) {
            // Answered: the phone comes up to his ear.
            m_up = true;
            m_screen = Screen::Call;
            m_call.state = CallState::Talking;
            m_call.timer = 0.6f;
            m_call.next = 0;
            out.sounds.push_back(PhoneSound::Tap);
            break;
        }
        const bool declined = m_up && in.back;
        if (declined || m_call.timer > kRingTimeout || ctx.busy) {
            const Contact* c = contact(m_call.contact);
            if (!declined) {
                ++m_missed;
                notify("Missed call", c ? c->name : m_call.contact);
            }
            const std::string text = content::missedCallText(m_call.contact, declined);
            if (!text.empty())
                queueText(m_call.contact, text, {"Sorry, busy", "Call you later"}, ctx.time + 6.0f);
            m_call = Call{};
            if (declined)
                m_screen = Screen::Home;
        }
        break;
    }
    case CallState::Dialing:
        m_call.timer += dt;
        if (m_up && in.back) {
            endCall("Call cancelled", out);
            break;
        }
        if (m_call.emergency != 0 || m_call.timer > kDialSeconds) {
            if (m_call.lines.empty()) {
                endCall("No answer", out);
                const Contact* c = contact(m_call.contact);
                notify(c ? c->name : m_call.contact, "Didn't pick up", true);
                break;
            }
            m_call.state = CallState::Talking;
            m_call.timer = 0.3f;
            m_call.next = 0;
        }
        break;
    case CallState::Talking:
        if (m_up && in.back) {
            endCall("Call ended", out);
            break;
        }
        if (ctx.signal <= 0) {
            endCall("Call dropped: no signal", out);
            break;
        }
        m_call.timer -= dt;
        if (m_call.timer <= 0.0f && !ctx.voiceBusy) {
            if (m_call.next < m_call.lines.size()) {
                const CallLine& l = m_call.lines[m_call.next++];
                out.say.push_back(l);
                m_call.timer = lineSeconds(l.text) + 0.25f;
                // 911: once the caller has said what's wrong, the units are sent.
                if (m_call.emergency != 0 && l.who == "teo")
                    out.call911 = m_call.emergency;
            } else {
                endCall("Call ended", out);
            }
        }
        break;
    case CallState::Ended:
        m_call.timer += dt;
        if (m_call.timer > kEndedSeconds) {
            for (auto& lc : m_lastCalled)
                if (lc.first == m_call.contact)
                    lc.second = ctx.time;
            m_call = Call{};
            if (m_screen == Screen::Call) {
                m_screen = Screen::Home;
                m_cursor = 0;
                m_backCursor.clear();
            }
        }
        break;
    }
}

void Phone::stepAmbient(const PhoneContext& ctx, PhoneOutput& out)
{
    (void)out;
    // Texts the content scheduled ("I'll text you back in a sec").
    for (size_t i = 0; i < m_queued.size();) {
        if (m_queued[i].at <= ctx.time) {
            const QueuedText q = m_queued[i];
            m_queued.erase(m_queued.begin() + std::ptrdiff_t(i));
            receiveText(q.contact, q.text, q.replies);
        } else {
            ++i;
        }
    }

    if (!ambientCalls || ctx.busy || ctx.danger || m_call.state != CallState::None || m_heldWaiting)
        return;
    if (ctx.time < m_nextAmbient)
        return;
    m_nextAmbient = ctx.time + 240.0f + float(nextRandom(m_seed) % 360u);
    // Someone who hasn't called lately: a call, or (half the time) a text.
    const auto known = knownContacts(ctx);
    std::vector<const Contact*> pick;
    for (const Contact* c : known) {
        if (c->service)
            continue;
        float last = -1e9f;
        for (const auto& lc : m_lastCalled)
            if (lc.first == c->id)
                last = lc.second;
        if (ctx.time - last >= callCooldown)
            pick.push_back(c);
    }
    if (pick.empty())
        return;
    const Contact* who = pick[nextRandom(m_seed) % pick.size()];
    bool found = false;
    for (auto& lc : m_lastCalled)
        if (lc.first == who->id) {
            lc.second = ctx.time;
            found = true;
        }
    if (!found)
        m_lastCalled.push_back({who->id, ctx.time});
    if (nextRandom(m_seed) % 2u == 0u) {
        const content::TextReply t = content::ambientText(who->id, m_seed, ctx.hour);
        nextRandom(m_seed);
        if (!t.text.empty())
            receiveText(who->id, t.text, t.replies);
    } else {
        const auto lines = content::incomingCall(who->id, m_seed, ctx.hour);
        nextRandom(m_seed);
        if (!lines.empty())
            incomingCall(who->id, lines);
    }
}

void Phone::watchWorld(const PhoneContext& ctx)
{
    // Teo got away after a real chase: someone saw it on the news.
    if (ctx.wanted > 0 && m_lastWanted == 0)
        m_wantedSince = ctx.time;
    if (ctx.wanted == 0 && m_lastWanted >= 2 && ctx.time - m_wantedSince > 30.0f) {
        const QueuedText t = content::afterChaseText(m_lastWanted, m_seed, ctx.storyFlag);
        nextRandom(m_seed);
        if (!t.contact.empty())
            queueText(t.contact, t.text, t.replies, ctx.time + 20.0f + float(nextRandom(m_seed) % 40u));
    }
    m_lastWanted = ctx.wanted;
}

void Phone::step(const PhoneInput& input, const PhoneContext& ctx, float dt, PhoneOutput& out)
{
    m_clock += dt;
    m_camera.sinceShot += dt;
    m_lastTime = ctx.time;
    PhoneInput in = input;

    // Taking it out and putting it away.
    if (input.forceAway || !ctx.canHold) {
        if (m_up) {
            m_up = false;
            out.sounds.push_back(PhoneSound::Pocket);
        }
        if (onCall())
            endCall("Call ended", out);
        in = PhoneInput{};
        if (m_call.state == CallState::Ringing)
            in.toggle = false;
    } else if (input.toggle && !m_up && m_call.state != CallState::Ringing) {
        m_up = true;
        out.sounds.push_back(PhoneSound::Pocket);
        out.sounds.push_back(PhoneSound::Lock);
        if (m_call.state == CallState::None) {
            m_screen = Screen::Home;
            m_cursor = 0;
            m_backCursor.clear();
        } else {
            m_screen = Screen::Call;
        }
        in.toggle = false;
        in.select = in.back = false;
    }
    m_raise = std::clamp(m_raise + (m_up ? dt : -dt) / kRaiseSeconds, 0.0f, 1.0f);

    // A ringing call: answer with the phone key or Enter, decline with Backspace.
    const bool wasRinging = m_call.state == CallState::Ringing;
    stepCall(in, ctx, dt, out);
    if (m_up && !(wasRinging && (in.select || in.back)) && m_raise > 0.6f && m_call.state != CallState::Ringing)
        stepScreens(in, ctx, out);
    else if (m_up && in.back && m_call.state == CallState::None && !wasRinging)
        putAway(out);

    if (m_screen == Screen::Camera && !ctx.onFoot) {
        m_screen = Screen::Home; // got into a car with the camera open
        m_cursor = m_backCursor.empty() ? 0 : m_backCursor.back();
        if (!m_backCursor.empty())
            m_backCursor.pop_back();
    }
    stepBattery(ctx, dt);
    watchWorld(ctx);
    stepAmbient(ctx, out);
}

void Phone::stepBattery(const PhoneContext& ctx, float dt)
{
    // Per real second: about 3% a minute with the screen on or on a call, a quarter
    // of a percent a minute in the pocket, and a car charger adds 15% a minute.
    m_charging = ctx.driving;
    const float use = (m_raise > 0.0f || onCall()) ? 0.0005f : 0.00004f;
    m_battery += (m_charging ? 0.0025f - use : -use) * dt;
    m_battery = std::clamp(m_battery, 0.03f, 1.0f);
    if (m_battery < 0.2f && !m_charging && !m_warnedLow) {
        m_warnedLow = true;
        notify("Low battery", "20% left. Plug it in: any car has a charger.");
    }
    if (m_battery > 0.3f)
        m_warnedLow = false;
}

void Phone::showForTest(const std::string& name)
{
    m_up = true;
    m_raise = 1.0f;
    m_backCursor.clear();
    m_cursor = 0;
    if (name == "contacts")
        m_screen = Screen::Contacts;
    else if (name == "911")
        m_screen = Screen::Emergency;
    else if (name == "yapp")
        m_screen = Screen::Messages;
    else if (name == "settings")
        m_screen = Screen::Settings;
    else if (name == "camera" || name == "selfie") {
        m_screen = Screen::Camera;
        m_camera.selfie = name == "selfie";
    } else if (name == "gallery")
        m_screen = Screen::Gallery;
    else if (name == "photo") {
        m_screen = m_photos.empty() ? Screen::Gallery : Screen::Photo;
        m_viewed = int(m_photos.size()) - 1;
    }
    else if (name == "thread") {
        if (m_threads.empty()) {
            receiveText("ma", "Did you eat", {"Yes Ma", "Define eat"});
            Thread& t = threadFor("ma");
            t.messages.insert(t.messages.begin(), {{false, "Teo call your aunt Lupe, it's her birthday", 0.0f},
                                                   {true, "Already did Ma", 0.0f}});
        }
        m_thread = m_threads.front().contact;
        threadFor(m_thread).unread = 0;
        m_screen = Screen::Thread;
    } else if (name == "news")
        m_screen = Screen::News;
    else if (name == "article") {
        m_screen = Screen::News;
        if (social && social->itemCount(Screen::News) > 0) {
            PhoneOutput ignored;
            social->select(*this, Screen::News, 0, PhoneContext{}, ignored);
        }
    } else if (name == "squawk")
        m_screen = Screen::Squawk;
    else if (name == "compose") {
        m_screen = Screen::Squawk;
        if (social) {
            PhoneOutput ignored;
            social->select(*this, Screen::Squawk, 0, PhoneContext{}, ignored);
        }
    } else if (name == "flexagram")
        m_screen = Screen::Flexagram;
    else if (name == "caption") {
        if (social && !m_photos.empty()) {
            m_viewed = int(m_photos.size()) - 1;
            m_screen = Screen::Photo;
            social->beginPhotoPost(*this, m_photos.back());
        } else {
            m_screen = Screen::Gallery;
        }
    } else
        m_screen = Screen::Home;
}

void Phone::markPosted(const std::string& file)
{
    for (Photo& p : m_photos)
        if (p.file == file)
            p.posted = true;
}

void Phone::dialForTest911(int kind, const PhoneContext& ctx)
{
    PhoneOutput ignored;
    m_up = true;
    dial911(std::clamp(kind, 1, 3), ctx, ignored);
    m_screen = Screen::Call;
}

// ---- Saving -----------------------------------------------------------------------------

void Phone::save(std::ostream& out) const
{
    out << "phone settings " << settings.ringtone << ' ' << settings.notifySound << ' ' << int(settings.silent) << ' '
        << settings.wallpaper << ' ' << settings.textSize << ' ' << int(settings.doNotDisturb) << ' ' << m_missed << '\n';
    out << "phone battery " << m_battery << '\n';
    for (const Thread& t : m_threads) {
        out << "phone thread " << t.contact << ' ' << t.unread << '|';
        for (size_t i = 0; i < t.replies.size(); ++i)
            out << (i ? "|" : "") << escape(t.replies[i]);
        out << '\n';
        for (const Message& m : t.messages)
            out << "phone msg " << t.contact << ' ' << int(m.fromTeo) << ' ' << m.time << ' ' << escape(m.text) << '\n';
    }
    for (const auto& lc : m_lastCalled)
        out << "phone called " << lc.first << ' ' << lc.second << '\n';
    out << "phone camera " << int(m_camera.selfie) << ' ' << m_camera.filter << ' ' << int(m_camera.pose) << '\n';
    for (const Photo& p : m_photos)
        out << "phone photo " << int(p.selfie) << ' ' << p.filter << ' ' << escape(p.file) << '|' << escape(p.when) << '|'
            << escape(p.place) << '|' << int(p.located) << '|' << p.x << '|' << p.z << '|' << p.takenAt << '|' << int(p.posted)
            << '\n';
}

bool Phone::loadLine(const std::string& line)
{
    if (line.rfind("phone ", 0) != 0)
        return false;
    std::istringstream in(line.substr(6));
    std::string what;
    in >> what;
    if (what == "settings") {
        int silent = 0, dnd = 0;
        in >> settings.ringtone >> settings.notifySound >> silent >> settings.wallpaper >> settings.textSize >> dnd >> m_missed;
        settings.silent = silent != 0;
        settings.doNotDisturb = dnd != 0;
        settings.ringtone = std::clamp(settings.ringtone, 0, int(ringtones().size()) - 1);
        settings.notifySound = std::clamp(settings.notifySound, 0, int(notifySounds().size()) - 1);
        settings.wallpaper = std::clamp(settings.wallpaper, 0, int(wallpapers().size()) - 1);
        settings.textSize = std::clamp(settings.textSize, 0, 1);
    } else if (what == "thread") {
        std::string contact, rest;
        int unread = 0;
        in >> contact >> unread;
        std::getline(in, rest);
        Thread& t = threadFor(contact);
        t.unread = std::max(0, unread);
        t.replies.clear();
        const size_t bar = rest.find('|');
        if (bar != std::string::npos && bar + 1 < rest.size())
            for (const std::string& r : split(rest.substr(bar + 1), '|'))
                if (!r.empty())
                    t.replies.push_back(r);
    } else if (what == "msg") {
        std::string contact, text;
        int fromTeo = 0;
        float time = 0.0f;
        in >> contact >> fromTeo >> time;
        std::getline(in, text);
        if (!text.empty() && text[0] == ' ')
            text.erase(0, 1);
        threadFor(contact).messages.push_back({fromTeo != 0, text, time});
    } else if (what == "battery") {
        float b = m_battery;
        if (in >> b)
            m_battery = std::clamp(b, 0.03f, 1.0f);
    } else if (what == "camera") {
        int selfie = 0, filter = 0, pose = 0;
        in >> selfie >> filter >> pose;
        m_camera.selfie = selfie != 0;
        m_camera.filter = std::clamp(filter, 0, int(photoFilters().size()) - 1);
        m_camera.pose = SelfiePose(std::clamp(pose, 0, int(SelfiePose::Count) - 1));
    } else if (what == "photo") {
        Photo p;
        int selfie = 0;
        std::string rest;
        in >> selfie >> p.filter;
        std::getline(in, rest);
        if (!rest.empty() && rest[0] == ' ')
            rest.erase(0, 1);
        const std::vector<std::string> parts = split(rest, '|');
        p.file = parts.empty() ? "" : parts[0];
        p.when = parts.size() > 1 ? parts[1] : "";
        p.place = parts.size() > 2 ? parts[2] : "";
        if (parts.size() > 7) { // where and when (saves from before P3 have none)
            p.located = parts[3] == "1";
            p.x = std::strtof(parts[4].c_str(), nullptr);
            p.z = std::strtof(parts[5].c_str(), nullptr);
            p.takenAt = std::strtof(parts[6].c_str(), nullptr);
            p.posted = parts[7] == "1";
        }
        p.selfie = selfie != 0;
        p.filter = std::clamp(p.filter, 0, int(photoFilters().size()) - 1);
        if (!p.file.empty() && p.file.find_first_of("/\\") == std::string::npos) // a plain name: never a path
            addPhoto(p);
    } else if (what == "called") {
        std::string contact;
        float time = 0.0f;
        in >> contact >> time;
        m_lastCalled.push_back({contact, time});
    }
    return true;
}

} // namespace sandbox::phone
