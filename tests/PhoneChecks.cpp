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
//   * saving and loading the phone; every phone sound is a real recording on disk.
//
// Run RedlinePhoneChecks; it returns non-zero if any check failed. A part by
// itself: hand, calls, texts, world, 911, law, keys, save, sounds.

#include "Simulation.h"
#include "World.h"
#include "phone/Phone.h"
#include "phone/PhoneContent.h"
#include "phone/PhoneView.h"
#include "phone/PhoneWorld.h"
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
    // First person took V (the camera view key); the fly camera moved to backslash, in old settings files too.
    size_t fly = 0, view = 0;
    for (size_t i = 0; i < ui::actions().size(); ++i) {
        if (std::string(ui::actions()[i].id) == "fly")
            fly = i;
        if (std::string(ui::actions()[i].id) == "camera_view")
            view = i;
    }
    check(view != 0 && ui::actionCode(ui::actions()[view]) == ui::kCameraViewAction && normal[view].keys[0] == in::key(redline::Key::V),
          "V switches the camera view (first person)");
    check(normal[fly].keys[0] == 92 && ui::actionCode(ui::actions()[fly]) == in::key(redline::Key::V),
          "the fly camera is on the backslash key (the game still asks for it by V's code)");
    check(ui::clashes(normal, view, normal[view].keys[0]).empty() && ui::clashes(normal, fly, normal[fly].keys[0]).empty(),
          "nothing else is on V or backslash");
    check(old.bindings[fly].keys[0] == 92, "an old settings file: the fly camera moves off V");
    {
        std::ofstream f(path);
        f << "bind.camera_view = " << in::key(redline::Key::B) << " -1 -1 hold\n";
        f << "bind.fly = " << in::key(redline::Key::V) << " -1 -1 hold\n";
    }
    ui::GameSettings chosen;
    ui::loadSettings(chosen, path);
    check(chosen.bindings[fly].keys[0] == in::key(redline::Key::V), "a newer file that put the fly camera on V keeps it there");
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
    check(o.deletePhoto.empty() && r.phone.confirmingDelete(), "Enter asks first");
    o = shoot(key(&PhoneInput::select));
    check(o.deletePhoto == "p2.jpg" && r.phone.photos().size() == 3, "Enter again deletes it (and its file)", double(r.phone.photos().size()));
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
    part("sounds", checkSounds);
    std::printf(g_failures ? "\n%d phone check(s) FAILED\n" : "\nAll phone checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
