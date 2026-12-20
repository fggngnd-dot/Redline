// Headless checks of Teo's phone (game/src/phone/):
//
//   * in the hand: out with the phone key, the home screen, back to the pocket,
//     combat or a fall putting it away;
//   * calls: dialing a contact, the lines said in turn, hanging up; an incoming
//     call ringing with the chosen ringtone (vibrating on silent), answered,
//     declined, missed; calls waiting while Teo is busy; do not disturb; no signal;
//   * texts: badges, reading, replying and getting an answer;
//   * the world: someone texts after Teo shakes off a chase; contacts don't call
//     more than once every few game hours; contacts unlock with the story;
//   * 911 from his own phone: police really come, an ambulance comes sooner, and
//     crying wolf three times is a star;
//   * a handheld phone at the wheel is a ticket; the arrows belong to the phone
//     while it's up; settings saved before the phone still load sensibly;
//   * saving and loading the phone; every phone sound is a real recording on disk;
//   * the city's log (every crime called in, manhunts and how they end) and what
//     it turns into: witness posts, Channel 9 breaking news, the Tribulation's
//     story; Teo's own posts and photos, and the police sighting they give away
//     when he posts while wanted or from near one of his crimes.
//
// Run RedlinePhoneChecks; it returns non-zero if any check failed. A part by
// itself: hand, calls, texts, world, 911, law, keys, save, camera, log, news, posts, sounds.

#include "Simulation.h"
#include "World.h"
#include "phone/Phone.h"
#include "phone/PhoneContent.h"
#include "phone/PhoneView.h"
#include "phone/PhoneWorld.h"
#include "phone/Social.h"
#include "events/CityEvents.h"
#include "memory/Memory.h"
#include "services/TrafficLaw.h"
#include "ui/Controls.h"
#include "ui/Settings.h"

#include <redline/SoundBank.h>

#include <redline/Image.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::phone;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.1f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A phone stepped at 60 frames a second, with the story flags set here.
struct Rig {
    Phone phone;
    PhoneContext ctx;
    std::map<std::string, int> flags;
    std::vector<PhoneOutput> outs;
    std::vector<CallLine> said;
    std::vector<PhoneSound> sounds;
    int call911 = 0;
    Rig()
    {
        phone.ambientCalls = false;
        ctx.storyFlag = [this](const std::string& k) { return flags.count(k) && flags[k] != 0; };
    }
    void frame(const PhoneInput& in = {})
    {
        PhoneOutput out;
        phone.step(in, ctx, 1.0f / 60.0f, out);
        ctx.time += 1.0f / 60.0f;
        for (const CallLine& l : out.say)
            said.push_back(l);
        for (PhoneSound s : out.sounds)
            sounds.push_back(s);
        if (out.call911)
            call911 = out.call911;
    }
    void run(float seconds, const std::function<bool()>& until = {})
    {
        for (int i = 0; i < int(seconds * 60.0f); ++i) {
            frame();
            if (until && until())
                return;
        }
    }
    void press(PhoneInput in)
    {
        frame(in);
        run(0.1f);
    }
    int count(PhoneSound s) const { return int(std::count(sounds.begin(), sounds.end(), s)); }
};

PhoneInput key(bool PhoneInput::*k)
{
    PhoneInput in;
    in.*k = true;
    return in;
}

void checkHand()
{
    std::printf("In the hand:\n");
    Rig r;
    check(!r.phone.out(), "starts in the pocket");
    r.press(key(&PhoneInput::toggle));
    r.run(0.5f);
    check(r.phone.up() && r.phone.raise() >= 1.0f, "the phone key brings it up in about a third of a second", r.phone.raise());
    check(r.phone.screen() == Screen::Home, "on the home screen");
    check(r.count(PhoneSound::Pocket) >= 1, "out of the pocket with a rustle");
    r.press(key(&PhoneInput::right));
    check(r.phone.cursor() == 1, "the arrows move between apps", r.phone.cursor());
    r.press(key(&PhoneInput::select));
    check(r.phone.screen() == apps()[1].screen, "Enter opens the app");
    r.press(key(&PhoneInput::back));
    check(r.phone.screen() == Screen::Home, "Backspace goes back to the home screen");
    r.press(key(&PhoneInput::back));
    r.run(0.5f);
    check(!r.phone.out(), "Backspace on the home screen puts it away", r.phone.raise());
    r.press(key(&PhoneInput::toggle));
    r.run(0.4f);
    PhoneInput fight;
    fight.forceAway = true;
    r.press(fight);
    r.run(0.5f);
    check(!r.phone.out(), "aiming or a fight puts it straight away");
    r.press(key(&PhoneInput::toggle));
    r.ctx.canHold = false; // a fall, a swim
    r.run(0.5f);
    check(!r.phone.out(), "can't keep it in the hand while ragdolling or swimming");
}

void checkCalls()
{
    std::printf("Calls:\n");
    Rig r;
    // Dial Ma.
    r.press(key(&PhoneInput::toggle));
    r.run(0.4f);
    r.press(key(&PhoneInput::select)); // Phone app (first)
    check(r.phone.screen() == Screen::Contacts, "the Phone app shows the contacts");
    const auto known = r.phone.knownContacts(r.ctx);
    check(!known.empty() && known.front()->id == "ma", "Ma is the first contact", double(known.size()));
    check(std::none_of(known.begin(), known.end(), [](const Contact* c) { return c->id == "roz"; }), "Roz isn't there before the story meets her");
    r.flags["done.out"] = 1;
    check(r.phone.knownContacts(r.ctx).size() == known.size() + 1, "Roz is added once Teo has met her");
    r.flags.clear();
    r.press(key(&PhoneInput::select));
    check(r.phone.call().state == CallState::Dialing, "Enter calls them");
    r.run(30.0f, [&] { return r.phone.call().state == CallState::Ended; });
    check(r.said.size() >= 3, "a conversation was said", double(r.said.size()));
    bool alternates = true;
    for (size_t i = 1; i < r.said.size(); ++i)
        alternates = alternates && r.said[i].who != r.said[i - 1].who;
    check(alternates, "Teo and Ma take turns");
    check(!r.said.empty() && r.said.front().who == "ma", "Ma answers first on a call Teo makes");
    r.run(3.0f);
    check(r.phone.call().state == CallState::None && r.phone.screen() == Screen::Home, "after the call: back to the home screen");

    // Hanging up mid-call.
    r.said.clear();
    r.press(key(&PhoneInput::select));
    r.press(key(&PhoneInput::select));
    r.run(5.0f, [&] { return !r.said.empty(); });
    PhoneInput hang;
    hang.back = true;
    PhoneOutput out;
    r.phone.step(hang, r.ctx, 1.0f / 60.0f, out);
    check(r.phone.call().state == CallState::Ended, "Backspace hangs up");
    check(out.stopVoice, "hanging up cuts off whoever was talking");
    r.run(3.0f);

    // Incoming: rings with the ringtone, answered with the phone key.
    Rig in;
    in.phone.incomingCall("ma", content::incomingCall("ma", 0u, 12.0f));
    in.run(13.0f);
    check(in.phone.ringing(), "an incoming call rings");
    const int rings = in.count(PhoneSound::Ring);
    check(rings >= 2 && rings <= 4, "the ringtone repeats once per ring cycle (13 s of the 6 s bell)", rings);
    in.press(key(&PhoneInput::toggle));
    check(in.phone.onCall() && in.phone.up(), "the phone key answers and brings it to his ear");
    in.run(30.0f, [&] { return in.phone.call().state == CallState::Ended; });
    check(!in.said.empty() && in.said.front().who == "teo", "Teo says hello on a call he picks up");

    // Declined.
    Rig dec;
    dec.phone.incomingCall("ma", content::incomingCall("ma", 1u, 12.0f));
    dec.run(1.0f);
    dec.press(key(&PhoneInput::toggle)); // answer...
    Rig dec2;
    dec2.phone.incomingCall("ma", content::incomingCall("ma", 1u, 12.0f));
    dec2.run(1.0f);
    // ...or bring it up without answering? Up answers; decline is Backspace with it in hand.
    dec2.phone.showForTest("home");
    dec2.press(key(&PhoneInput::back));
    check(!dec2.phone.ringing() && dec2.phone.missedCalls() == 0, "Backspace declines (not counted as missed)");
    dec2.run(10.0f);
    check(dec2.phone.thread("ma") && !dec2.phone.thread("ma")->messages.empty(), "Ma texts after being declined",
          dec2.phone.thread("ma") ? double(dec2.phone.thread("ma")->messages.size()) : 0.0);

    // Missed.
    Rig miss;
    miss.phone.incomingCall("ma", content::incomingCall("ma", 2u, 12.0f));
    miss.run(30.0f);
    check(!miss.phone.ringing() && miss.phone.missedCalls() == 1, "unanswered for 22 s: a missed call", miss.phone.missedCalls());
    check(!miss.phone.notifications().empty() && miss.phone.notifications().back().title == "Missed call" ||
              (miss.phone.notifications().size() >= 2),
          "a banner says so");

    // Busy: waits.
    Rig busy;
    busy.ctx.busy = true;
    busy.phone.incomingCall("ma", content::incomingCall("ma", 3u, 12.0f));
    busy.run(30.0f);
    check(!busy.phone.ringing() && busy.count(PhoneSound::Ring) == 0, "never rings during a cutscene or mission talk");
    busy.ctx.busy = false;
    busy.ctx.danger = true;
    busy.run(10.0f);
    check(!busy.phone.ringing(), "nor during a chase or a fight");
    busy.ctx.danger = false;
    busy.run(1.0f);
    check(busy.phone.ringing(), "rings once Teo is free");

    // Silent and do not disturb.
    Rig quiet;
    quiet.phone.settings.silent = true;
    quiet.phone.incomingCall("ma", content::incomingCall("ma", 4u, 12.0f));
    quiet.run(4.0f);
    check(quiet.count(PhoneSound::Vibrate) >= 2 && quiet.count(PhoneSound::Ring) == 0, "silent: it buzzes instead", quiet.count(PhoneSound::Vibrate));
    Rig dnd;
    dnd.phone.settings.doNotDisturb = true;
    dnd.phone.incomingCall("ma", content::incomingCall("ma", 4u, 12.0f));
    dnd.run(1.0f);
    check(!dnd.phone.ringing() && dnd.phone.missedCalls() == 1, "do not disturb: straight to a missed call");

    // No signal.
    Rig none;
    none.ctx.signal = 0;
    none.phone.showForTest("contacts");
    none.press(key(&PhoneInput::select));
    check(none.phone.call().state == CallState::Ended && none.phone.call().endText == "No signal", "no bars: the call won't go through");
    Rig drop;
    drop.phone.showForTest("contacts");
    drop.press(key(&PhoneInput::select));
    drop.run(6.0f, [&] { return drop.phone.call().state == CallState::Talking; });
    drop.ctx.signal = 0;
    drop.run(0.2f);
    check(drop.phone.call().state == CallState::Ended && drop.phone.call().endText.find("dropped") != std::string::npos,
          "driving into a tunnel drops the call");
}

void checkTexts()
{
    std::printf("Texts:\n");
    Rig r;
    r.phone.receiveText("ma", "Did you eat", {"Yes Ma", "Define eat"});
    check(r.phone.unreadTexts() == 1, "a text arrives unread", r.phone.unreadTexts());
    check(r.count(PhoneSound::Notify) == 0 && !r.phone.notifications().empty(), "with a banner");
    r.frame();
    r.phone.showForTest("yapp");
    r.press(key(&PhoneInput::select));
    check(r.phone.screen() == Screen::Thread && r.phone.unreadTexts() == 0, "opening the thread reads it");
    r.press(key(&PhoneInput::down));
    r.press(key(&PhoneInput::select)); // "Define eat"
    const Thread* t = r.phone.thread("ma");
    check(t && t->messages.back().fromTeo && t->messages.back().text == "Define eat", "Teo's reply is sent");
    r.run(12.0f);
    t = r.phone.thread("ma");
    check(t && !t->messages.back().fromTeo && t->messages.size() == 3, "Ma answers a few seconds later", t ? double(t->messages.size()) : 0.0);
    check(t && !t->replies.empty(), "with something new to answer", t ? double(t->replies.size()) : 0.0);
}

void checkWorld()
{
    std::printf("The world:\n");
    Rig r;
    r.ctx.wanted = 3;
    r.run(60.0f);
    r.ctx.wanted = 0;
    r.run(70.0f);
    check(r.phone.unreadTexts() >= 1, "after shaking off a three-star chase, somebody texts about it", r.phone.unreadTexts());

    Rig calls;
    calls.phone.ambientCalls = true;
    calls.flags["done.out"] = 1;
    calls.flags["done.calle26"] = 1;
    int rings = 0;
    bool wasRinging = false;
    std::map<std::string, std::vector<float>> when;
    for (int i = 0; i < 60 * 60 * 40; ++i) { // 40 minutes = 20 game hours
        calls.frame();
        if (calls.phone.ringing() && !wasRinging) {
            ++rings;
            when[calls.phone.call().contact].push_back(calls.ctx.time);
        }
        wasRinging = calls.phone.ringing();
    }
    float closest = 1e9f;
    for (auto& [who, times] : when)
        for (size_t i = 1; i < times.size(); ++i)
            closest = std::min(closest, times[i] - times[i - 1]);
    check(rings >= 1, "contacts call now and then", rings);
    check(closest >= calls.phone.callCooldown, "never the same contact twice inside three game hours", closest);
    check(rings <= 12, "not a constant stream of calls (Cyberpunk's mistake)", rings);
}

void check911()
{
    std::printf("911 from Teo's phone:\n");
    Rig r;
    r.phone.dialForTest911(2, r.ctx);
    r.run(10.0f, [&] { return r.call911 != 0; });
    check(r.call911 == 2, "asking for an ambulance rings the services once Teo has said what's wrong", r.call911);
    check(r.said.size() >= 2 && r.said[0].who == "911", "the operator answers first");

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    SimInput idle;
    auto run = [&](float s) {
        for (int i = 0; i < int(s * 60.0f); ++i)
            sim.update(idle, Simulation::kStep);
    };
    run(5.0f);
    const int bars = signalBars(*world, sim.player().feet());
    check(bars >= 3, "full signal where Teo starts, in town", bars);
    check(signalBars(*world, sim.player().feet() - glm::vec3(0.0f, 30.0f, 0.0f)) == 0, "none underground");

    auto policeOut = [&] {
        int n = 0;
        for (const auto& u : sim.services().units())
            if (u->kind == UnitKind::Police && u->phase != ServiceUnit::Phase::Returning)
                ++n;
        return n;
    };
    const int before = policeOut();
    EmergencyServices::PhoneCallAnswer a = sim.phone911(1);
    check(policeOut() == before + 1, "police: a patrol car is sent", policeOut());
    check(!a.operatorLine.empty() && !a.traced, "the operator says one's coming");
    run(2.0f);
    a = sim.phone911(3);
    check(!a.traced && a.banner.find("no fire") != std::string::npos, "fire with no fire: nobody sent", 0);
    a = sim.phone911(1);
    check(a.traced, "the third call about nothing is traced back to Teo", sim.services().wanted().stars());
    check(sim.services().wanted().stars() >= 1, "and earns a star", sim.services().wanted().stars());

    // An ambulance: comes without waiting for a passer-by to call.
    Simulation sim2(world);
    for (int i = 0; i < 300; ++i)
        sim2.update(idle, Simulation::kStep);
    check(sim2.injureNearestPerson(sim2.player().feet(), 120.0f), "someone near Teo collapses");
    int downFor = 0;
    for (int i = 0; i < 60 * 6 && downFor < 30; ++i) {
        sim2.update(idle, Simulation::kStep);
        bool down = false;
        for (const auto& p : sim2.pedestrians().people())
            down = down || p->state == Pedestrian::State::Down;
        downFor = down ? downFor + 1 : 0;
    }
    a = sim2.phone911(2);
    check(!a.traced && a.banner.find("ambulance") != std::string::npos, "Teo calls them an ambulance");
    bool sent = false;
    for (int i = 0; i < 60 * 3 && !sent; ++i) {
        sim2.update(idle, Simulation::kStep);
        for (const auto& u : sim2.services().units())
            sent = sent || u->kind == UnitKind::Ambulance;
    }
    check(sent, "an ambulance is on its way within 3 s (a bystander takes 8 s and has to see it)");
}

void checkLaw()
{
    std::printf("At the wheel:\n");
    WorldSettings settings;
    World world(settings);
    law::DrivingWatch watch;
    watch.cushionMph = 1000.0f; // only the phone counts here
    law::DrivingSample s;
    s.position = glm::vec3(0.0f);
    s.velocity = glm::vec3(0.0f, 0.0f, 8.0f);
    s.onPhone = true;
    int phoneTickets = 0;
    float firstAt = -1.0f;
    for (int i = 0; i < 60 * 10; ++i) {
        s.time = float(i) / 60.0f;
        for (const law::Happened& h : watch.step(world, s))
            if (h.what == law::Offence::PhoneDriving) {
                ++phoneTickets;
                if (firstAt < 0.0f)
                    firstAt = s.time;
            }
    }
    check(phoneTickets == 1, "texting at the wheel for 10 s is one offence", phoneTickets);
    check(firstAt >= 3.0f, "a glance isn't (the first 3 s are free)", firstAt);
    check(law::moving(law::Offence::PhoneDriving) && law::info(law::Offence::PhoneDriving).fine == 75, "a moving violation, $75");
}

void checkKeys()
{
    std::printf("Keys:\n");
    const auto normal = ui::defaultBindings();
    size_t phoneIdx = 0, fwd = 0, horn = 0;
    for (size_t i = 0; i < ui::actions().size(); ++i) {
        const std::string id = ui::actions()[i].id;
        if (id == "phone") phoneIdx = i;
        if (id == "move_forward") fwd = i;
        if (id == "horn") horn = i;
    }
    namespace in = redline::input;
    check(normal[phoneIdx].keys[0] == in::key(redline::Key::Up) && normal[phoneIdx].pad == in::pad(in::PadUp), "the phone is on Up arrow / D-pad up");
    check(ui::clashes(normal, phoneIdx, normal[phoneIdx].keys[0]).empty(), "nothing else is on Up arrow");
    check(ui::clashes(normal, phoneIdx, normal[phoneIdx].pad).empty(), "nothing else is on D-pad up");
    const auto lefty = ui::leftHandedBindings();
    check(ui::clashes(lefty, phoneIdx, lefty[phoneIdx].keys[0]).empty(), "left-handed: the phone has a key of its own (Num 8)");
    const auto up = PhoneView::phoneBindings(normal);
    bool arrowsFree = true;
    for (size_t i = 0; i < up.size(); ++i)
        if (i != phoneIdx)
            for (int k : {in::key(redline::Key::Left), in::key(redline::Key::Right), in::key(redline::Key::Down), in::pad(in::PadDown)})
                arrowsFree = arrowsFree && up[i].keys[0] != k && up[i].keys[1] != k && up[i].pad != k;
    check(arrowsFree, "while it's up, the arrows and the D-pad only work the phone");
    check(up[fwd].keys[0] == in::key(redline::Key::W), "W still walks");

    // Settings saved before the phone existed.
    const std::string path = (std::filesystem::temp_directory_path() / "redline_phone_settings.ini").string();
    {
        std::ofstream f(path);
        f << "bind.move_forward = " << in::key(redline::Key::W) << ' ' << in::key(redline::Key::Up) << ' ' << in::padAxis(in::LeftY, false)
          << " hold\n";
        f << "bind.horn = " << in::key(redline::Key::H) << " -1 " << in::pad(in::PadUp) << " hold\n";
    }
    ui::GameSettings old;
    ui::loadSettings(old, path);
    check(old.bindings[fwd].keys[1] == in::kNone, "an old settings file: Up arrow leaves walking for the phone");
    check(old.bindings[horn].pad == in::pad(in::PadLS), "and the horn moves to the left stick click");
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void checkSave()
{
    std::printf("Saving:\n");
    Rig r;
    r.phone.settings.ringtone = 3;
    r.phone.settings.silent = true;
    r.phone.settings.wallpaper = 2;
    r.phone.receiveText("ma", "Wear a jacket | it's cold", {"Ok Ma", "It's July"});
    std::ostringstream out;
    r.phone.save(out);
    Phone loaded;
    std::istringstream in(out.str());
    std::string line;
    int lines = 0;
    while (std::getline(in, line))
        lines += loaded.loadLine(line) ? 1 : 0;
    check(lines >= 3, "the phone writes its own lines", lines);
    check(loaded.settings.ringtone == 3 && loaded.settings.silent && loaded.settings.wallpaper == 2, "settings come back");
    const Thread* t = loaded.thread("ma");
    check(t && t->messages.size() == 1 && t->unread == 1 && t->replies.size() == 2, "texts, unread and replies come back");
    check(!loaded.loadLine("body weight 80"), "other lines are left for the rest of the game");
}

void checkBattery()
{
    std::printf("Battery:\n");
    Rig r;
    r.ctx.canHold = true;
    const float start = r.phone.battery();
    r.run(60.0f);
    const float pocket = start - r.phone.battery();
    check(pocket > 0.0f && pocket < 0.01f, "in the pocket it barely drains (per minute)", pocket);
    r.press(key(&PhoneInput::toggle));
    const float before = r.phone.battery();
    r.run(60.0f);
    const float used = before - r.phone.battery();
    check(used > pocket * 5.0f, "the screen on drains it much faster", used);
    r.press(key(&PhoneInput::back));
    r.phone.setBatteryForTest(0.21f);
    r.run(400.0f, [&] { return r.phone.battery() < 0.2f; });
    r.run(0.2f);
    bool warned = false;
    for (const Notification& n : r.phone.notifications())
        warned = warned || n.title == "Low battery";
    check(warned, "a warning at 20%");
    r.phone.setBatteryForTest(0.05f);
    r.run(600.0f);
    check(r.phone.battery() >= 0.03f, "it never quite dies (a call for help always goes through)", r.phone.battery());
    r.ctx.driving = true;
    const float low = r.phone.battery();
    r.run(60.0f);
    check(r.phone.charging() && r.phone.battery() - low > 0.1f, "a car charger fills it", r.phone.battery() - low);
    std::ostringstream out;
    r.phone.save(out);
    Phone loaded;
    std::istringstream in(out.str());
    std::string line;
    while (std::getline(in, line))
        loaded.loadLine(line);
    check(std::abs(loaded.battery() - r.phone.battery()) < 0.001f, "the charge is saved", loaded.battery());
}

void checkCamera()
{
    std::printf("Camera and photos:\n");
    Rig r;
    r.ctx.canHold = true;
    r.press(key(&PhoneInput::toggle));
    r.run(0.4f);
    int cam = -1;
    for (size_t i = 0; i < apps().size(); ++i)
        if (apps()[i].screen == Screen::Camera)
            cam = int(i);
    check(cam >= 0, "there's a Camera app on the home screen", cam);
    for (int i = 0; i < cam; ++i)
        r.press(key(&PhoneInput::right));
    r.press(key(&PhoneInput::select));
    r.run(0.2f);
    check(r.phone.screen() == Screen::Camera && r.phone.inCamera(), "Enter opens the camera: the game looks through it");
    auto shoot = [&](PhoneInput in) {
        PhoneOutput out;
        r.phone.step(in, r.ctx, 1.0f / 60.0f, out);
        r.ctx.time += 1.0f / 60.0f;
        return out;
    };
    PhoneInput click;
    click.shutter = true;
    PhoneOutput o = shoot(click);
    check(o.takePhoto && std::count(o.sounds.begin(), o.sounds.end(), PhoneSound::Shutter) == 1, "a click takes a photo, with the shutter");
    o = shoot(click);
    check(!o.takePhoto, "not two in the same instant (two a second at most)");
    r.run(0.6f);
    o = shoot(key(&PhoneInput::select));
    check(o.takePhoto, "Enter takes one too");
    // Zoom (rear camera only).
    for (int i = 0; i < 12; ++i)
        r.press(key(&PhoneInput::up));
    check(std::abs(r.phone.camera().zoom - 4.0f) < 0.01f, "up zooms in, to 4x at most", r.phone.camera().zoom);
    PhoneInput wheel;
    wheel.zoom = -40.0f;
    shoot(wheel);
    check(std::abs(r.phone.camera().zoom - 1.0f) < 0.01f, "the wheel zooms back out to 1x", r.phone.camera().zoom);
    // Filters wrap round.
    const int filters = int(photoFilters().size());
    for (int i = 0; i < filters + 1; ++i)
        r.press(key(&PhoneInput::right));
    check(r.phone.camera().filter == 1, "left / right go through the filters and wrap", r.phone.camera().filter);
    r.press(key(&PhoneInput::left));
    // Selfie.
    r.press(key(&PhoneInput::flip));
    check(r.phone.camera().selfie, "F flips to the selfie camera");
    r.press(key(&PhoneInput::down));
    check(r.phone.camera().pose == SelfiePose::Peace, "down picks the next pose (a peace sign)", int(r.phone.camera().pose));
    // Not in a car.
    r.ctx.onFoot = false;
    r.ctx.driving = true;
    r.run(0.1f);
    check(!r.phone.inCamera() && r.phone.screen() == Screen::Home, "getting into a car closes the camera");
    r.press(key(&PhoneInput::select)); // Home cursor still on Camera
    check(r.phone.screen() == Screen::Home, "and it won't open while driving");
    r.ctx.onFoot = true;
    r.ctx.driving = false;

    // The gallery: newest first; view, browse, delete (twice to be sure).
    for (int i = 0; i < 4; ++i)
        r.phone.addPhoto({"p" + std::to_string(i) + ".jpg", "Oct 17, 9:0" + std::to_string(i) + " PM", "Lake Shore", i == 3, 0});
    r.phone.showForTest("gallery");
    check(r.phone.screen() == Screen::Gallery, "Photos opens the gallery");
    r.press(key(&PhoneInput::select));
    check(r.phone.screen() == Screen::Photo && r.phone.viewedPhoto() == 3, "the first on the grid is the newest", r.phone.viewedPhoto());
    r.press(key(&PhoneInput::right));
    check(r.phone.viewedPhoto() == 2, "right goes to an older one", r.phone.viewedPhoto());
    o = shoot(key(&PhoneInput::select));
    check(o.deletePhoto.empty() && r.phone.photoMenu() == 0, "Enter opens the photo's menu (post, delete, cancel)");
    r.press(key(&PhoneInput::down));
    check(r.phone.confirmingDelete(), "down to Delete");
    o = shoot(key(&PhoneInput::select));
    check(o.deletePhoto == "p2.jpg" && r.phone.photos().size() == 3, "Enter deletes it (and its file)", double(r.phone.photos().size()));
    r.press(key(&PhoneInput::back));
    check(r.phone.screen() == Screen::Gallery, "Backspace back to the grid");

    // Saved with the game; a path in a save is never trusted.
    std::ostringstream out;
    r.phone.save(out);
    Phone loaded;
    std::istringstream in(out.str() + "phone photo 0 0 ../../evil.jpg|x|y\n");
    std::string line;
    while (std::getline(in, line))
        loaded.loadLine(line);
    check(loaded.photos().size() == 3 && loaded.photos().back().selfie && loaded.photos().back().place == "Lake Shore",
          "photos come back with the save", double(loaded.photos().size()));
    check(loaded.camera().selfie && loaded.camera().pose == SelfiePose::Peace, "and the camera as it was left");

    // The files: a JPEG written and read back, a thumbnail cut from it.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "redline-photo-check";
    fs::create_directories(dir);
    redline::image::Rgba img;
    img.width = 320;
    img.height = 180;
    img.pixels.resize(size_t(img.width) * img.height * 4);
    for (uint32_t y = 0; y < img.height; ++y)
        for (uint32_t x = 0; x < img.width; ++x) {
            uint8_t* p = &img.pixels[(size_t(y) * img.width + x) * 4];
            p[0] = uint8_t(x * 255 / img.width);
            p[1] = uint8_t(y * 255 / img.height);
            p[2] = 90;
            p[3] = 255;
        }
    const std::string file = (dir / "check.jpg").string();
    check(redline::image::writeJpeg(file, img), "a photo writes as a JPEG");
    const redline::image::Rgba back = redline::image::read(file);
    check(back.width == 320 && back.height == 180, "and reads back the same size", back.width);
    const uint8_t* mid = back.empty() ? nullptr : &back.pixels[(size_t(90) * 320 + 160) * 4];
    check(mid && std::abs(int(mid[0]) - 127) < 12 && std::abs(int(mid[1]) - 127) < 12, "with the same colours (JPEG close)",
          mid ? mid[0] : 0);
    const redline::image::Rgba thumb = redline::image::fit(back, 160, 160);
    check(thumb.width == 160 && thumb.height == 160, "a square thumbnail from the middle", thumb.width);
    const uint8_t* left = &thumb.pixels[(size_t(80) * 160 + 0) * 4];
    check(left[0] > 40, "cropped, not squashed: the thumbnail's left edge isn't the photo's", left[0]);
    fs::remove_all(dir);
}

void checkSounds()
{
    std::printf("Sounds (real recordings, assets/sounds/phone):\n");
    redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
    int missing = 0;
    for (const SoundChoice& c : ringtones())
        missing += bank.get(c.sound) || !bank.takes(c.sound).empty() ? 0 : 1;
    for (const SoundChoice& c : notifySounds())
        missing += bank.get(c.sound) || !bank.takes(c.sound).empty() ? 0 : 1;
    for (const char* n : {"phone/vibrate", "phone/tap", "phone/pocket", "phone/lock", "phone/shutter"})
        missing += bank.get(n) || !bank.takes(n).empty() ? 0 : 1;
    check(missing == 0, "every ringtone, buzz, tap and click is on disk", missing);
    float shortest = 1e9f;
    for (const SoundChoice& c : ringtones()) {
        redline::audio::ClipPtr clip = bank.get(c.sound);
        if (clip)
            shortest = std::min(shortest, c.period - clip->seconds());
    }
    check(shortest > -0.05f, "each ring ends before the next starts", shortest);
}

} // namespace

// ---- P3: the city's log ------------------------------------------------------------

void checkLog()
{
    std::printf("The city's log:\n");
    namespace ev = sandbox::events;
    ev::CityEventLog log;
    ev::CityEvent e;
    e.kind = ev::Kind::Shooting;
    e.incident = 7;
    e.position = {100.0f, 0.0f, 50.0f};
    e.time = 10.0f;
    e.place = "Halsted near Madcap Street, Pilsner";
    e.what = "shots fired";
    e.player = true;
    e.severity = 3;
    const uint32_t id = log.record(e);
    e.time = 20.0f;
    const uint32_t again = log.record(e);
    check(id == again && log.events().size() == 1 && log.events()[0].callers == 2, "more calls about one incident fold into its event",
          double(log.events()[0].callers));
    e.kind = ev::Kind::Manhunt;
    e.stars = 2;
    log.record(e);
    check(log.events().size() == 2, "a manhunt about it is its own event");
    check(log.playerCrimeNear({120.0f, 0.0f, 60.0f}, 100.0f, 200.0f, 600.0f) != nullptr, "Teo's crime is found near where it happened");
    check(log.playerCrimeNear({900.0f, 0.0f, 60.0f}, 100.0f, 200.0f, 600.0f) == nullptr, "not far away");
    check(log.playerCrimeNear({120.0f, 0.0f, 60.0f}, 100.0f, 2000.0f, 600.0f) == nullptr, "nor long after");
    std::ostringstream out;
    log.save(out);
    ev::CityEventLog back;
    back.loadLine("cityevent 99 0 shooting 0 0 0 0 0 0 0 0 1 0 1 0 0 stale||"); // this session's: replaced by the save
    std::istringstream in(out.str());
    std::string line;
    while (std::getline(in, line))
        back.loadLine(line);
    check(back.events().size() == 2 && back.events()[0].place == e.place && back.events()[0].callers == 2 &&
              back.events()[1].kind == ev::Kind::Manhunt,
          "the log comes back with the save", double(back.events().size()));
    check(back.record(ev::CityEvent{}) > again, "and new events get new numbers");
    for (int i = 0; i < 500; ++i) {
        ev::CityEvent x;
        x.time = float(i);
        log.record(x);
    }
    check(log.events().size() == ev::CityEventLog::kEventsKept, "it keeps the newest few hundred", double(log.events().size()));

    // The clothes as a number: the same outfit gives the same, a different top doesn't.
    SuspectDescription a, b;
    a.set(Trait::Top, "red hoodie", 1.0f, 0.0f);
    a.set(Trait::Bottoms, "jeans", 1.0f, 0.0f);
    b = a;
    b.set(Trait::Sex, "man", 1.0f, 5.0f); // not clothes
    check(memory::outfitHash(a) != 0 && memory::outfitHash(a) == memory::outfitHash(b), "the same clothes hash the same");
    b.set(Trait::Top, "black leather jacket", 1.0f, 5.0f);
    check(memory::outfitHash(a) != memory::outfitHash(b), "a change of jacket changes it");

    // The real thing: the game's police calls and manhunts go in.
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    SimInput idle;
    auto run = [&](float sec) {
        for (int i = 0; i < int(sec * 60.0f); ++i)
            sim.update(idle, Simulation::kStep);
    };
    run(2.0f);
    const glm::vec3 feet = sim.player().feet();
    const uint32_t incident = sim.openIncident();
    sim.reportCrime(incident, feet + glm::vec3(10.0f, 0.0f, 0.0f), "silent alarm: armed robbery at Chased Bank");
    const auto& events = sim.cityEvents().events();
    const ev::CityEvent* rob = events.empty() ? nullptr : &events.back();
    check(rob && rob->kind == ev::Kind::Robbery && rob->player && !rob->place.empty() && rob->severity >= 4,
          "a hold-up's silent alarm is logged as Teo's armed robbery, with the street", rob ? double(rob->severity) : 0.0);
    check(rob && !rob->suspect.empty() && rob->outfitHash != 0 && rob->look.find(" in a") != std::string::npos,
          "with what he looked like: " + (rob ? rob->look : std::string()));
    sim.services().crime(3, feet, sim.time(), sim.describePlayer(), true);
    run(1.0f);
    const ev::CityEvent* hunt = nullptr;
    for (const ev::CityEvent& x : sim.cityEvents().events())
        if (x.kind == ev::Kind::Manhunt)
            hunt = &x;
    check(hunt && hunt->stars >= 2 && hunt->player, "a manhunt starts in the log", hunt ? double(hunt->stars) : 0.0);
    sim.services().wanted().clear();
    run(1.0f);
    bool escaped = false;
    for (const ev::CityEvent& x : sim.cityEvents().events())
        escaped = escaped || x.kind == ev::Kind::Escape;
    check(escaped, "and when the stars go, that he got away");
    sim.logSighting(feet, "a Squawk post");
    check(sim.cityEvents().events().back().kind == ev::Kind::Sighting, "a post's sighting is logged");
}

// ---- P3: the news and the feeds --------------------------------------------------------

struct SocialRig {
    Rig r;
    Social social;
    sandbox::events::CityEventLog log;
    SocialContext sc;
    std::vector<Sighting> sightings;
    SocialRig()
    {
        r.phone.social = &social;
        sc.place = "Halsted near Madcap Street, Pilsner";
        sc.date = "Oct 17";
        sc.hour = 21.0f;
        sc.weather = "clear";
    }
    void step(float seconds)
    {
        for (int i = 0; i < int(seconds); ++i) {
            sc.time += 1.0f;
            sc.hour += 1.0f / 120.0f;
            r.ctx.time = sc.time;
            SocialOutput out;
            social.step(log, sc, r.phone, out);
            for (const Sighting& s : out.sightings)
                sightings.push_back(s);
            r.frame();
        }
    }
    sandbox::events::CityEvent& add(sandbox::events::Kind k, int severity, int stars = 0)
    {
        sandbox::events::CityEvent e;
        e.kind = k;
        e.incident = 40u + uint32_t(k);
        e.position = {0.0f, 0.0f, 0.0f};
        e.time = sc.time;
        e.hour = sc.hour;
        e.place = sc.place;
        e.what = k == sandbox::events::Kind::Shooting ? "shots fired" : "a manhunt";
        e.suspect = "a man, 30s, slim, dark hair, red hoodie, jeans";
        e.look = "man in a red hoodie";
        e.outfitHash = 1234;
        e.severity = severity;
        e.stars = stars;
        e.callers = 4;
        e.player = true;
        const uint32_t id = log.record(e);
        return *log.find(id);
    }
};

void checkNews()
{
    std::printf("The news and the feeds:\n");
    namespace ev = sandbox::events;
    SocialRig t;
    t.step(5.0f);
    t.add(ev::Kind::Shooting, 3);
    t.step(200.0f);
    int witnesses = 0;
    for (const Post* p : t.social.feed(Network::Squawk))
        if (p->event && p->text.find("Halsted") != std::string::npos)
            ++witnesses;
    check(witnesses >= 1, "witnesses post about the shots, on the right street, within minutes", witnesses);
    bool breaking = false, banner = false;
    for (const NewsStory& s : t.social.news())
        breaking = breaking || (s.outlet == Outlet::Channel9 && s.breaking && s.headline.find("Pilsner") != std::string::npos);
    for (const Notification& n : t.r.phone.notifications())
        banner = banner || n.title == "WGUN CHANNEL 9";
    check(breaking, "Channel 9 breaks the news");
    check(banner, "with a banner on the phone");
    check(t.social.unreadNews() >= 1, "the News icon gets a badge", t.social.unreadNews());
    t.step(800.0f);
    const NewsStory* paper = nullptr;
    for (const NewsStory& s : t.social.news())
        if (s.outlet == Outlet::Tribulation)
            paper = &s;
    check(paper != nullptr, "the Tribulation runs the story hours later");
    if (paper) {
        bool described = false, tips = false;
        for (const std::string& b : paper->body) {
            described = described || b.find("red hoodie") != std::string::npos;
            tips = tips || b.find("Crime Stoppers") != std::string::npos;
        }
        check(described && tips, "with the suspect's description and the tip line");
        check(paper->headline.find("man in a red hoodie") != std::string::npos && paper->headline.find("Pilsner") != std::string::npos,
              "and a headline that says who they're looking for, and where: " + paper->headline);
    }

    // A manhunt: the scanners at once, Channel 9 live at three stars and again as it grows.
    ev::CityEvent& hunt = t.add(ev::Kind::Manhunt, 2, 3);
    const uint32_t huntId = hunt.id;
    t.step(120.0f);
    int scanner = 0, live = 0;
    for (const Post* p : t.social.feed(Network::Squawk))
        scanner += p->handle == "@CrookScanner" && p->text.find("[3 STARS]") != std::string::npos;
    for (const NewsStory& s : t.social.news())
        live += s.event == huntId;
    check(scanner >= 1, "the scanner accounts relay the manhunt", scanner);
    check(live == 1, "Channel 9 goes live", live);
    ev::CityEvent bigger = *t.log.find(huntId);
    bigger.stars = 5;
    bigger.time = t.sc.time;
    t.log.record(bigger);
    t.step(160.0f);
    live = 0;
    for (const NewsStory& s : t.social.news())
        live += s.event == huntId;
    check(live == 2, "and again when it grows to five stars", live);

    // Opening the news: the newest story, its body scrolled with the arrows, Back to the list.
    t.r.phone.showForTest("news");
    t.r.press(key(&PhoneInput::select));
    check(t.r.phone.screen() == Screen::Article && t.social.openStory() == &t.social.news().back(), "Enter opens the newest story");
    check(t.social.openStory() && t.social.openStory()->read, "which is then read");
    t.r.press(key(&PhoneInput::down));
    check(t.r.phone.cursor() == 1, "down scrolls the story");
    t.r.press(key(&PhoneInput::back));
    check(t.r.phone.screen() == Screen::News, "Backspace goes back to the list");

    // The rest of the city keeps talking.
    const size_t before = t.social.feed(Network::Squawk).size();
    t.step(1200.0f);
    check(t.social.feed(Network::Squawk).size() >= before + 3, "the city's chatter keeps coming",
          double(t.social.feed(Network::Squawk).size() - before));
    check(!t.social.feed(Network::Flexagram).empty(), "influencers post their pictures");
}

void checkPosts()
{
    std::printf("Teo's posts:\n");
    namespace ev = sandbox::events;
    SocialRig t;
    t.step(5.0f);
    // Far from anything, not wanted: a post is just a post.
    t.sc.teo = {5000.0f, 0.0f, 5000.0f};
    t.r.phone.showForTest("squawk");
    t.r.press(key(&PhoneInput::select));
    check(t.r.phone.screen() == Screen::Compose && t.social.composeOptions().size() >= 3, "Squawk's top row writes a post: a few lines to pick",
          double(t.social.composeOptions().size()));
    t.r.press(key(&PhoneInput::select));
    t.step(2.0f);
    check(t.r.phone.screen() == Screen::Squawk && t.social.teoPosts(Network::Squawk) == 1, "Enter posts it, back on the feed");
    check(t.sightings.empty(), "nobody's looking for him: no sighting");
    // Wanted: the police read Squawk too.
    t.sc.wanted = 2;
    t.step(1.0f);
    t.r.phone.showForTest("compose");
    {
        const std::string first = t.social.composeOptions().empty() ? "" : t.social.composeOptions()[0];
        const bool cheeky = first.find("cops") != std::string::npos || first.find("lay low") != std::string::npos ||
                            first.find("Channel 9") != std::string::npos || first.find("helicopter") != std::string::npos;
        check(cheeky, "while he's wanted, the cheeky lines come first");
    }
    t.r.press(key(&PhoneInput::select));
    t.step(2.0f);
    check(t.sightings.size() == 1 && glm::length(t.sightings[0].where - t.sc.teo) < 1.0f, "posting while wanted tells the police where he is",
          double(t.sightings.size()));
    check(!t.social.toast().empty(), "and the feed says his post got noticed");
    t.sc.wanted = 0;

    // Near one of his crimes, minutes after: the same.
    t.sightings.clear();
    t.sc.teo = {30.0f, 0.0f, 20.0f};
    t.add(ev::Kind::Shooting, 3);
    t.step(60.0f);
    t.r.phone.showForTest("compose");
    t.r.press(key(&PhoneInput::select));
    t.step(2.0f);
    check(t.sightings.size() == 1, "a post from near the scene of his shooting gives him away", double(t.sightings.size()));

    // Flexagram: a photo from the scene.
    t.sightings.clear();
    Photo ph;
    ph.file = "scene.jpg";
    ph.when = "Oct 17, 9:10 PM";
    ph.place = t.sc.place;
    ph.selfie = true;
    ph.filter = 1;
    ph.located = true;
    ph.x = 25.0f;
    ph.z = 15.0f;
    ph.takenAt = t.sc.time - 30.0f;
    t.r.phone.addPhoto(ph);
    Photo far = ph;
    far.file = "lake.jpg";
    far.x = 4000.0f;
    t.r.phone.addPhoto(far);
    t.sc.teo = {6000.0f, 0.0f, 6000.0f}; // he's long gone by the time he posts
    t.r.phone.showForTest("gallery");
    t.r.press(key(&PhoneInput::right)); // the older one: the scene
    t.r.press(key(&PhoneInput::select));
    check(t.r.phone.screen() == Screen::Photo && t.r.phone.photos()[size_t(t.r.phone.viewedPhoto())].file == "scene.jpg", "the scene photo opens");
    t.r.press(key(&PhoneInput::select));
    t.r.press(key(&PhoneInput::select)); // Post to Flexagram
    check(t.r.phone.screen() == Screen::Caption && t.social.pendingPhoto() && t.social.pendingPhoto()->file == "scene.jpg",
          "Post to Flexagram asks for a caption");
    check(!t.social.captionOptions().empty() && t.social.captionOptions()[0].find("wild night") != std::string::npos,
          "the captions know where it was taken");
    t.r.press(key(&PhoneInput::select));
    t.step(2.0f);
    check(t.r.phone.screen() == Screen::Flexagram && t.social.teoPosts(Network::Flexagram) == 1, "posted, on his feed");
    check(t.r.phone.photos()[0].posted, "and Pix marks it posted");
    check(t.sightings.size() == 1 && glm::length(t.sightings[0].where - glm::vec3(25.0f, 0.0f, 15.0f)) < 1.0f,
          "a photo taken at the scene puts him there, wherever he posts from", double(t.sightings.size()));
    // The lake photo: harmless.
    t.sightings.clear();
    t.r.phone.showForTest("gallery");
    t.r.press(key(&PhoneInput::select)); // newest: the lake
    t.r.press(key(&PhoneInput::select));
    t.r.press(key(&PhoneInput::select));
    t.r.press(key(&PhoneInput::select));
    t.step(2.0f);
    check(t.social.teoPosts(Network::Flexagram) == 2 && t.sightings.empty(), "a photo from far away gives nothing away");

    // Likes and followers come in over the next game hours, far more for the scene photo.
    const int followers = t.social.followers(Network::Flexagram);
    t.step(900.0f);
    const Post* scene = nullptr;
    const Post* lake = nullptr;
    for (const Post* p : t.social.feed(Network::Flexagram))
        if (p->teo)
            (p->photo == "scene.jpg" ? scene : lake) = p;
    check(scene && lake && scene->likes > 0 && lake->likes > 0, "likes come in", scene ? double(scene->likes) : 0.0);
    check(scene && lake && scene->likes > lake->likes, "the crime-scene selfie gets more (everyone's talking about it)",
          scene ? double(scene->likes - (lake ? lake->likes : 0)) : 0.0);
    check(t.social.followers(Network::Flexagram) > followers, "followers grow", double(t.social.followers(Network::Flexagram) - followers));

    // Saved with the game.
    std::ostringstream out;
    t.social.save(out);
    Social back;
    std::istringstream in(out.str());
    std::string line;
    while (std::getline(in, line))
        back.loadLine(line);
    check(back.news().size() == t.social.news().size() && back.teoPosts(Network::Flexagram) == 2 &&
              back.followers(Network::Flexagram) == t.social.followers(Network::Flexagram),
          "the news and the feeds come back with the save", double(back.news().size()));
    // A photo saved before P3 (no place on the map) still loads.
    Phone old;
    old.loadLine("phone photo 1 2 old.jpg|Oct 1, 1:00 PM|Lake Shore");
    check(old.photos().size() == 1 && !old.photos()[0].located, "a photo from an older save loads, just without a location");
    std::ostringstream po;
    t.r.phone.save(po);
    Phone again;
    std::istringstream pin(po.str());
    while (std::getline(pin, line))
        again.loadLine(line);
    bool kept = false;
    for (const Photo& p : again.photos())
        kept = kept || (p.file == "scene.jpg" && p.located && p.posted && std::abs(p.x - 25.0f) < 0.01f);
    check(kept, "and new photos keep where they were taken");
}

int main(int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    auto part = [&](const char* name, void (*fn)()) {
        if (only.empty() || only == name)
            fn();
    };
    part("hand", checkHand);
    part("calls", checkCalls);
    part("texts", checkTexts);
    part("world", checkWorld);
    part("911", check911);
    part("law", checkLaw);
    part("keys", checkKeys);
    part("save", checkSave);
    part("battery", checkBattery);
    part("camera", checkCamera);
    part("log", checkLog);
    part("news", checkNews);
    part("posts", checkPosts);
    part("sounds", checkSounds);
    std::printf(g_failures ? "\n%d phone check(s) FAILED\n" : "\nAll phone checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
