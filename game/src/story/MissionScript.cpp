#include "story/MissionScript.h"

#include "story/StoryState.h"

#include <algorithm>
#include <set>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace sandbox::story {

namespace fs = std::filesystem;

const char* kindName(MissionKind k)
{
    switch (k) {
    case MissionKind::Story: return "Story";
    case MissionKind::Side: return "Side job";
    case MissionKind::Stranger: return "Strangers & oddballs";
    case MissionKind::Bounty: return "Bounty";
    case MissionKind::Job: return "Job";
    }
    return "";
}

const CastMember* Mission::member(const std::string& id) const
{
    for (const CastMember& c : cast)
        if (c.id == id)
            return &c;
    return nullptr;
}

const Marker* Mission::marker(const std::string& id) const
{
    for (const Marker& m : markers)
        if (m.id == id)
            return &m;
    return nullptr;
}

namespace {

struct Token {
    std::string text;
    bool quoted = false;
};

// Splits a line into words; "quoted text" is one word; # starts a comment (outside quotes).
std::vector<Token> tokenize(const std::string& line)
{
    std::vector<Token> out;
    size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }
        if (c == '#')
            break;
        Token t;
        if (c == '"') {
            t.quoted = true;
            ++i;
            while (i < line.size() && line[i] != '"') {
                if (line[i] == '\\' && i + 1 < line.size())
                    ++i;
                t.text += line[i++];
            }
            ++i; // closing quote
        } else {
            while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i])))
                t.text += line[i++];
        }
        out.push_back(std::move(t));
    }
    return out;
}

bool number(const std::string& s, float& v)
{
    if (s.empty())
        return false;
    char* end = nullptr;
    v = std::strtof(s.c_str(), &end);
    return end && *end == '\0';
}

bool whole(const std::string& s, int& v)
{
    float f = 0.0f;
    if (!number(s, f))
        return false;
    v = int(std::lround(f));
    return true;
}

// The rest of the words from `from`, joined (for conditions).
std::string rest(const std::vector<Token>& t, size_t from)
{
    std::string s;
    for (size_t i = from; i < t.size(); ++i) {
        if (!s.empty())
            s += ' ';
        s += t[i].text;
    }
    return s;
}

// map::PlaceCategory's order (map/MapPlaces.h).
int categoryIndex(const std::string& name)
{
    static const char* kNames[] = {"rob", "shop", "food", "gas", "garage", "home", "activity", "landmark",
                                   "car_storage", "impound", "parking", "dive", "water", "services", "wild"};
    for (int i = 0; i < int(sizeof(kNames) / sizeof(kNames[0])); ++i)
        if (name == kNames[i])
            return i;
    return -1;
}

struct Branch {
    int pending = -1;          // the if/elif's JumpIfNot still to point past its block
    std::vector<int> toEnd;    // jumps from the ends of blocks to the end
    int line = 0;
};

} // namespace

bool parseMission(const std::string& text, const std::string& file, Mission& m, std::vector<std::string>& errors)
{
    m = Mission();
    m.file = file;
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    std::vector<Branch> branches;
    std::vector<std::pair<std::string, int>> jumps; // (label, step)
    const size_t errorsBefore = errors.size();
    auto error = [&](const std::string& what) { errors.push_back(file + ":" + std::to_string(lineNo) + ": " + what); };
    Step* lastChoice = nullptr;

    while (std::getline(in, line)) {
        ++lineNo;
        const std::vector<Token> t = tokenize(line);
        if (t.empty())
            continue;
        const std::string& w = t[0].text;
        auto arg = [&](size_t i) -> const std::string& {
            static const std::string none;
            return i < t.size() ? t[i].text : none;
        };
        auto need = [&](size_t n) {
            if (t.size() < n) {
                error("\"" + w + "\" needs more words");
                return false;
            }
            return true;
        };
        Step s;
        s.line = lineNo;
        bool isStep = true;
        if (w != "option")
            lastChoice = nullptr;

        // --- Header ---
        if (w == "mission") { isStep = false; if (need(2)) m.id = arg(1); }
        else if (w == "title") { isStep = false; if (need(2)) m.title = arg(1); }
        else if (w == "giver") { isStep = false; if (need(2)) m.giver = arg(1); }
        else if (w == "blurb") { isStep = false; if (need(2)) m.blurb = arg(1); }
        else if (w == "act") { isStep = false; if (need(2)) whole(arg(1), m.act); }
        else if (w == "repeatable") { isStep = false; m.repeatable = true; }
        else if (w == "app") { isStep = false; if (need(2)) m.app = arg(1); }
        else if (w == "board") { isStep = false; if (need(2)) m.board = arg(1); }
        else if (w == "word") { isStep = false; if (need(3)) m.words[arg(1)] = arg(2); }
        else if (w == "weight") {
            isStep = false;
            if (need(2)) {
                char* end = nullptr;
                const float v = std::strtof(arg(1).c_str(), &end);
                if (end == arg(1).c_str() || v <= 0.0f)
                    error("weight needs a number above 0");
                else
                    m.weight = v;
            }
        }
        else if (w == "variant_of") { isStep = false; if (need(2)) m.variantOf = arg(1); }
        else if (w == "requires") {
            isStep = false;
            m.condition = rest(t, 1);
            std::string why;
            if (!StoryState::valid(m.condition, &why))
                error("requires: " + why);
        } else if (w == "kind") {
            isStep = false;
            const std::string& k = arg(1);
            if (k == "story") m.kind = MissionKind::Story;
            else if (k == "side") m.kind = MissionKind::Side;
            else if (k == "stranger") m.kind = MissionKind::Stranger;
            else if (k == "bounty") m.kind = MissionKind::Bounty;
            else if (k == "job") m.kind = MissionKind::Job;
            else error("unknown kind \"" + k + "\"");
        } else if (w == "start") {
            isStep = false;
            if (need(2)) {
                m.startMarker = arg(1);
                if (t.size() > 2)
                    number(arg(2), m.startRadius);
            }
        } else if (w == "cast") {
            isStep = false;
            if (need(3)) {
                CastMember c;
                c.id = arg(1);
                c.name = arg(2);
                c.randomName = c.name == "random" && !t[2].quoted;
                if (arg(3) == "voice") {
                    if (arg(4) == "random")
                        c.voice = -1;
                    else
                        whole(arg(4), c.voice);
                }
                m.cast.push_back(c);
            }
        } else if (w == "marker") {
            isStep = false;
            if (need(4)) {
                Marker k;
                k.id = arg(1);
                const std::string& how = arg(2);
                if (how == "place") {
                    k.place = arg(3);
                    size_t i = 4;
                    if (arg(i) == "building") {
                        if (!number(arg(i + 1), k.building) || k.building <= 0.0f)
                            error("marker ... building needs a distance in metres");
                        i += 2;
                    }
                    if (arg(i) == "kerb") {
                        k.kerb = true;
                        ++i;
                    }
                    if (t.size() >= i + 2 && !(number(arg(i), k.offset.x) && number(arg(i + 1), k.offset.y)))
                        error("marker offset should be two numbers");
                    if (arg(t.size() - 1) == "kerb")
                        k.kerb = true;
                } else if (how == "at") {
                    if (!need(5) || !number(arg(3), k.at.x) || !number(arg(4), k.at.y))
                        error("marker ... at needs x and z");
                    k.resolved = true;
                } else if (how == "near") {
                    k.near = arg(3);
                    if (t.size() >= 6 && !(number(arg(4), k.offset.x) && number(arg(5), k.offset.y)))
                        error("marker ... near needs an x and z offset");
                    if (arg(t.size() - 1) == "kerb")
                        k.kerb = true;
                } else if (how == "random") {
                    // marker <id> random <category> [type "X"] [from teo|<marker>] [within MIN MAX] [kerb]
                    k.category = categoryIndex(arg(3));
                    if (k.category < 0)
                        error("marker ... random: no place category \"" + arg(3) + "\"");
                    k.from = "teo";
                    for (size_t i = 4; i < t.size(); ++i) {
                        const std::string& v = arg(i);
                        if (v == "type") k.type = arg(++i);
                        else if (v == "from") k.from = arg(++i);
                        else if (v == "within") {
                            if (!number(arg(i + 1), k.minDist) || !number(arg(i + 2), k.maxDist))
                                error("marker ... within needs two distances");
                            i += 2;
                        } else if (v == "kerb") k.kerb = k.wantKerb = true;
                        else error("marker ... random: don't know \"" + v + "\"");
                    }
                } else {
                    error("marker: \"place\", \"at\", \"near\" or \"random\"");
                }
                k.wantKerb = k.kerb;
                m.markers.push_back(k);
            }
        }
        // --- Steps ---
        else if (w == "objective") { s.op = Op::Objective; if (need(2)) s.text = arg(1); }
        else if (w == "say") {
            s.op = Op::Say;
            if (need(3)) {
                s.a = arg(1);
                size_t i = 2;
                if (arg(2) == "phone" && t.size() > 3) {
                    s.flag = true;
                    i = 3;
                }
                s.text = arg(i);
            }
        } else if (w == "wait_talk") { s.op = Op::WaitTalk; }
        else if (w == "wait") { s.op = Op::Wait; if (need(2) && !number(arg(1), s.x)) error("wait: seconds"); }
        else if (w == "cutscene") {
            if (arg(1) == "end") {
                s.op = Op::CutsceneEnd;
            } else {
                s.op = Op::Cutscene;
                s.text = arg(1);
            }
        } else if (w == "fade") { s.op = arg(1) == "in" ? Op::FadeIn : Op::FadeOut; }
        else if (w == "time") { s.op = Op::Time; if (need(2)) whole(arg(1), s.n); }
        else if (w == "teleport") { s.op = Op::Teleport; if (need(2)) { s.a = arg(1); number(arg(2), s.x); } }
        else if (w == "car") {
            // car <name> <model> at <marker> [heading] [paint P]
            s.op = Op::Car;
            if (need(5)) {
                s.a = arg(1);
                if (arg(2) == "tow")
                    s.n = -2; // the rollback (Livery::TowTruck), found when it's spawned
                else if (arg(2) == "icecream")
                    s.n = -5; // a Mister Melty truck (Livery::IceCream)
                else if (arg(2) == "plow")
                    s.n = -4; // Snow Command's plow-spreader (Livery::SnowPlow)
                else if (arg(2) == "sports")
                    s.n = -3; // the quickest everyday car (found when it's spawned)
                else if (!arg(2).empty() && arg(2)[0] == '$')
                    s.c = arg(2).substr(1); // the model in a story flag (a repo order's car)
                else
                    whole(arg(2), s.n);
                s.b = arg(4);
                s.x = 1e9f; // no heading: along the kerb
                for (size_t i = 5; i < t.size(); ++i) {
                    if (arg(i) == "paint" && i + 1 < t.size() && !arg(i + 1).empty() && arg(i + 1)[0] == '$')
                        s.d = arg(++i).substr(1);
                    else if (arg(i) == "paint")
                        whole(arg(++i), s.m);
                    else
                        number(arg(i), s.x);
                }
            }
        } else if (w == "put_in") { s.op = Op::PutIn; if (need(2)) s.a = arg(1); }
        else if (w == "enter") { s.op = Op::Enter; if (need(2)) s.a = arg(1); }
        else if (w == "reach") {
            // reach <marker> [on_foot|in_car|any|in <car>] [radius] [stop]
            s.op = Op::Reach;
            s.x = 6.0f;
            s.b = "any";
            if (need(2)) {
                s.a = arg(1);
                for (size_t i = 2; i < t.size(); ++i) {
                    const std::string& v = arg(i);
                    float r = 0.0f;
                    if (v == "on_foot" || v == "in_car" || v == "any") s.b = v;
                    else if (v == "in") { s.b = "in"; s.c = arg(++i); }
                    else if (v == "stop") s.flag = true;
                    else if (number(v, r)) s.x = r;
                    else error("reach: don't know \"" + v + "\"");
                }
            }
        } else if (w == "actor") {
            // actor <cast> <look> at <marker> [heading]
            s.op = Op::Actor;
            if (need(5)) {
                s.a = arg(1);
                if (arg(2) == "random")
                    s.n = -1; // a different look each run
                else
                    whole(arg(2), s.n);
                s.b = arg(4);
                number(arg(5), s.x);
            }
        } else if (w == "pickup") { s.op = Op::Pickup; if (need(3)) { s.a = arg(1); s.b = arg(2); } }
        else if (w == "drop") {
            s.op = Op::Drop;
            if (need(3)) {
                s.a = arg(1);
                s.b = arg(2);
                if (arg(3) == "at")
                    s.c = arg(4);
            }
        } else if (w == "board") { s.op = Op::Board; if (need(2)) s.a = arg(1); }
        else if (w == "timer") {
            s.op = Op::Timer;
            if (need(2)) {
                if (arg(1) == "stop") {
                    s.a = "stop";
                } else if (arg(1) == "route") {
                    // timer route <marker> <pace> "label": enough time to drive there (pace 1 = fair, less = tight)
                    s.a = "route";
                    s.b = arg(2);
                    if (!number(arg(3), s.x))
                        error("timer route <marker> <pace> \"label\"");
                    s.text = arg(4);
                } else {
                    if (!number(arg(1), s.x))
                        error("timer: seconds (or stop, or route)");
                    s.text = arg(2);
                }
            }
        } else if (w == "cash_left") { s.op = Op::CashLeft; if (need(2)) number(arg(1), s.x); }
        else if (w == "roll") {
            s.op = Op::Roll;
            if (need(3)) {
                s.a = arg(1);
                if (!whole(arg(2), s.n) || s.n < 1)
                    error("roll: how many sides (2 or more)");
            }
        } else if (w == "scrap") { s.op = Op::Scrap; if (need(2)) s.a = arg(1); }
        else if (w == "vanish") { s.op = Op::Vanish; if (need(2)) s.a = arg(1); }
        else if (w == "escort") { s.op = Op::Escort; if (need(2)) s.a = arg(1); }
        else if (w == "sell") {
            s.op = Op::Sell;
            if (need(3)) {
                s.a = arg(1);
                number(arg(2), s.x);
            }
        }
        else if (w == "plow") {
            s.op = Op::Plow;
            if (need(3)) {
                s.a = arg(1);
                number(arg(2), s.x);
            }
        }
        else if (w == "hit") {
            s.op = Op::Hit;
            s.x = 600.0f;
            if (need(2)) {
                s.a = arg(1);
                if (t.size() > 2)
                    number(arg(2), s.x);
            }
        }
        else if (w == "damage") { s.op = Op::Damage; if (need(3)) { s.a = arg(1); s.b = arg(2); } }
        else if (w == "winch") { s.op = Op::Winch; if (need(3)) { s.a = arg(1); s.b = arg(2); } }
        else if (w == "unload") {
            // unload <truck> at <marker> [heading]
            s.op = Op::Unload;
            if (need(4)) {
                s.a = arg(1);
                s.b = arg(3);
                s.x = 1e9f;
                if (t.size() > 4)
                    number(arg(4), s.x);
            }
        }
        else if (w == "shoot") {
            s.op = Op::Shoot;
            if (need(2))
                s.a = arg(1);
            if (arg(2) == "by")
                s.b = arg(3);
            else if (!arg(2).empty())
                error("shoot: shoot <cast> [by <cast>]");
        } else if (w == "blast" || w == "collapse" || w == "pump_fire" || w == "car_fire") {
            s.op = w == "blast" ? Op::Blast : w == "collapse" ? Op::Collapse : w == "pump_fire" ? Op::PumpFire : Op::CarFire;
            s.x = w == "blast" ? 10.0f : w == "collapse" ? 30.0f : w == "car_fire" ? 25.0f : 80.0f;
            if (need(2))
                s.a = arg(1);
            if (!arg(2).empty() && !number(arg(2), s.x))
                error(w + ": a distance in metres");
        } else if (w == "tail") {
            // tail sedan 3 at lot [paint 2]
            s.op = Op::Tail;
            if (need(5)) {
                s.a = arg(1);
                if (!whole(arg(2), s.n))
                    error("tail: a car model number");
                if (arg(3) != "at")
                    error("tail: tail <name> <model> at <marker>");
                s.b = arg(4);
                if (arg(5) == "paint" && !whole(arg(6), s.m))
                    error("tail: paint number");
            }
        } else if (w == "ram") { s.op = Op::Ram; if (need(2)) s.a = arg(1); }
        else if (w == "shot") {
            // shot <kind> [rig] [lens mm] [on A [B]] [over B] [at|from M] [look X] [focus X] [rise N] [push N] [pull N]
            //      [side left|right] [blend S] [hold S] [f/N] [late]   (kind mount: shot mount hood|door|bumper ...)
            using namespace sandbox::cam;
            s.op = Op::Shot;
            ShotSpec& sp = s.shot;
            const std::string kind = arg(1);
            static const std::pair<const char*, ShotKind> kKinds[] = {
                {"wide", ShotKind::Wide}, {"single", ShotKind::Single}, {"two", ShotKind::Two}, {"follow", ShotKind::Follow},
                {"mount", ShotKind::Mount}, {"long", ShotKind::Long}, {"pov", ShotKind::Pov}, {"play", ShotKind::Play}};
            bool known = false;
            for (const auto& [name, k] : kKinds)
                if (kind == name) {
                    sp.kind = k;
                    known = true;
                }
            if (!known)
                error("shot: wide, single, two, follow, mount, long, pov or play");
            // Each kind's usual rig and lens.
            switch (sp.kind) {
            case ShotKind::Wide: sp.rig = Rig::Crane; sp.mm = 24.0f; break;
            case ShotKind::Single: sp.rig = Rig::Handheld; sp.mm = 50.0f; break;
            case ShotKind::Two: sp.rig = Rig::Handheld; sp.mm = 35.0f; break;
            case ShotKind::Follow: sp.rig = Rig::Steadicam; sp.mm = 25.0f; break;
            case ShotKind::Mount: sp.rig = Rig::Mount; sp.mm = 24.0f; break;
            case ShotKind::Long: sp.rig = Rig::Tripod; sp.mm = 135.0f; break;
            case ShotKind::Pov: sp.rig = Rig::Handheld; sp.mm = 28.0f; break;
            case ShotKind::Play: break;
            }
            auto who = [&](size_t i) -> std::string {
                if (arg(i).empty())
                    error("shot: a name after \"" + arg(i - 1) + "\"");
                return arg(i);
            };
            for (size_t i = 2; i < t.size(); ++i) {
                const std::string& k = arg(i);
                float v = 0.0f;
                if (k == "handheld") sp.rig = Rig::Handheld;
                else if (k == "steadicam") sp.rig = Rig::Steadicam;
                else if (k == "dolly") sp.rig = Rig::Dolly;
                else if (k == "crane" || k == "drone") sp.rig = Rig::Crane;
                else if (k == "tripod") sp.rig = Rig::Tripod;
                else if (k == "hood" && sp.kind == ShotKind::Mount) sp.mount = MountPoint::Hood;
                else if (k == "door" && sp.kind == ShotKind::Mount) sp.mount = MountPoint::Door;
                else if (k == "bumper" && sp.kind == ShotKind::Mount) sp.mount = MountPoint::Bumper;
                else if (k == "late") sp.late = true;
                else if (k == "on") {
                    s.a = who(++i);
                    if (sp.kind == ShotKind::Two && i + 1 < t.size())
                        s.b = who(++i);
                } else if (k == "over") s.b = who(++i);
                else if (k == "at" || k == "from") s.c = who(++i);
                else if (k == "look") s.text = who(++i);
                else if (k == "focus") s.d = who(++i);
                else if (k == "side") {
                    const std::string& side = arg(++i);
                    if (side != "left" && side != "right")
                        error("shot: side left or right");
                    sp.side = side == "left" ? -1.0f : 1.0f;
                } else if (k == "rise" || k == "push" || k == "pull" || k == "blend" || k == "hold") {
                    if (!number(arg(++i), v))
                        error("shot: a number after \"" + k + "\"");
                    if (k == "rise") sp.rise = v;
                    else if (k == "push") sp.push = v;
                    else if (k == "pull") sp.push = -v;
                    else if (k == "blend") sp.blend = std::max(v, 0.0f);
                    else sp.length = std::max(v, 0.1f);
                } else if (k.size() > 2 && k.compare(0, 2, "f/") == 0) {
                    if (!number(k.substr(2), sp.fstop) || sp.fstop < 0.7f)
                        error("shot: f/ and a stop, e.g. f/2.8");
                } else {
                    std::string lens = k;
                    if (lens.size() > 2 && lens.compare(lens.size() - 2, 2, "mm") == 0)
                        lens.resize(lens.size() - 2);
                    if (!number(lens, v) || v < 8.0f || v > 600.0f)
                        error("shot: unknown word \"" + k + "\" (a lens is 8-600 mm)");
                    sp.mm = v;
                }
            }
            if (sp.kind == ShotKind::Two && s.b.empty())
                error("shot two: on <cast> <cast>");
            if (sp.kind != ShotKind::Play && sp.kind != ShotKind::Wide && s.a.empty())
                error("shot: on <cast or car>");
            if (sp.kind == ShotKind::Wide && s.a.empty() && s.text.empty())
                error("shot wide: on or look at someone");
        }
        else if (w == "burn") {
            s.op = Op::Burn;
            s.x = 40.0f;
            if (need(2))
                s.a = arg(1);
            if (!arg(2).empty() && !number(arg(2), s.x))
                error("burn: a reach in metres");
        }
        else if (w == "flee" || w == "fight" || w == "catch") {
            s.op = w == "flee" ? Op::Flee : w == "fight" ? Op::Fight : Op::Catch;
            if (need(2))
                s.a = arg(1);
        }
        else if (w == "wanted") { s.op = Op::Wanted; if (need(2)) whole(arg(1), s.n); }
        else if (w == "lose_cops") { s.op = Op::LoseCops; }
        else if (w == "choice") {
            // choice <name> "prompt" <seconds> <default option>
            s.op = Op::Choice;
            if (need(3)) {
                s.a = arg(1);
                s.text = arg(2);
                s.x = 10.0f;
                s.n = 0;
                if (t.size() > 3)
                    number(arg(3), s.x);
                if (t.size() > 4)
                    whole(arg(4), s.n);
            }
        } else if (w == "option") {
            isStep = false;
            if (!lastChoice && !m.steps.empty() && m.steps.back().op == Op::Choice)
                lastChoice = &m.steps.back();
            if (!lastChoice)
                error("option outside a choice");
            else if (need(3))
                lastChoice->options.push_back({arg(1), arg(2)});
        } else if (w == "set" || w == "add") {
            s.op = w == "set" ? Op::Set : Op::Add;
            if (need(3)) {
                s.a = arg(1);
                if (!whole(arg(2), s.n))
                    error(w + ": a whole number");
            }
        } else if (w == "cash") {
            s.op = Op::Cash;
            if (need(2)) {
                const std::string& v = arg(1);
                if (!v.empty() && (std::isalpha(static_cast<unsigned char>(v[0])) || v[0] == '_'))
                    s.a = v; // a story flag holds the amount
                else
                    whole(v, s.n);
            }
        }
        else if (w == "log") { s.op = Op::Log; if (need(2)) s.text = arg(1); }
        else if (w == "checkpoint") { s.op = Op::Checkpoint; s.a = arg(1); }
        else if (w == "fail_if" || w == "clear_fail") {
            s.op = w == "fail_if" ? Op::FailIf : Op::ClearFail;
            const std::string& k = arg(1);
            if (k == "dead") s.fail = FailKind::Dead;
            else if (k == "busted") s.fail = FailKind::Busted;
            else if (k == "wrecked") s.fail = FailKind::Wrecked;
            else if (k == "far") s.fail = FailKind::Far;
            else if (k == "actor_dead") s.fail = FailKind::ActorDead;
            else if (k == "late") s.fail = FailKind::Late;
            else error(w + ": dead, busted, wrecked, far, actor_dead or late");
            if (s.op == Op::FailIf) {
                size_t i = 2;
                if (s.fail == FailKind::Wrecked || s.fail == FailKind::Far || s.fail == FailKind::ActorDead)
                    s.a = arg(i++);
                if (s.fail == FailKind::Far)
                    number(arg(i++), s.x);
                s.text = arg(i);
            } else {
                s.a = arg(2);
            }
        } else if (w == "if" || w == "elif") {
            const std::string cond = rest(t, 1);
            if (w == "elif") {
                if (branches.empty()) {
                    error("elif without if");
                    continue;
                }
                Step j;
                j.op = Op::Jump;
                j.line = lineNo;
                branches.back().toEnd.push_back(int(m.steps.size()));
                m.steps.push_back(j);
                if (branches.back().pending >= 0)
                    m.steps[size_t(branches.back().pending)].target = int(m.steps.size());
            } else {
                branches.push_back({-1, {}, lineNo});
            }
            s.op = Op::JumpIfNot;
            s.text = cond;
            branches.back().pending = int(m.steps.size());
        } else if (w == "else") {
            isStep = false;
            if (branches.empty()) {
                error("else without if");
                continue;
            }
            Step j;
            j.op = Op::Jump;
            j.line = lineNo;
            branches.back().toEnd.push_back(int(m.steps.size()));
            m.steps.push_back(j);
            if (branches.back().pending >= 0)
                m.steps[size_t(branches.back().pending)].target = int(m.steps.size());
            branches.back().pending = -1;
        } else if (w == "end") {
            isStep = false;
            if (branches.empty()) {
                error("end without if");
                continue;
            }
            const int here = int(m.steps.size());
            if (branches.back().pending >= 0)
                m.steps[size_t(branches.back().pending)].target = here;
            for (int j : branches.back().toEnd)
                m.steps[size_t(j)].target = here;
            branches.pop_back();
        } else if (w == "label") {
            isStep = false;
            if (need(2))
                m.labels[arg(1)] = int(m.steps.size());
        } else if (w == "jump") {
            s.op = Op::Jump;
            if (need(2))
                jumps.push_back({arg(1), int(m.steps.size())});
        } else if (w == "pass") { s.op = Op::Pass; }
        else if (w == "fail") { s.op = Op::Fail; s.text = arg(1); }
        else {
            error("unknown step \"" + w + "\"");
            continue;
        }
        if (isStep) {
            m.steps.push_back(s);
            if (s.op == Op::Choice)
                lastChoice = &m.steps.back();
        }
    }
    for (const Branch& b : branches)
        errors.push_back(file + ":" + std::to_string(b.line) + ": if without end");
    for (const auto& [label, at] : jumps) {
        const auto it = m.labels.find(label);
        if (it == m.labels.end())
            errors.push_back(file + ": no label \"" + label + "\"");
        else
            m.steps[size_t(at)].target = it->second;
    }

    // Conditions can name this mission's dice rolls, catches and tails: roll.mood -> roll.<id>.mood, caught.skip == dead -> caught.<id>.skip == 2
    static const std::regex kScoped(R"(\b(roll|caught|spotted|rammed|hit)\.([A-Za-z0-9_]+)(\s*(==|!=)\s*(alive|dead))?)");
    for (Step& s : m.steps) {
        if (s.op != Op::JumpIfNot)
            continue;
        std::string out;
        std::sregex_iterator it(s.text.begin(), s.text.end(), kScoped), endIt;
        size_t last = 0;
        for (; it != endIt; ++it) {
            const std::smatch& mt = *it;
            out += s.text.substr(last, size_t(mt.position(0)) - last);
            last = size_t(mt.position(0) + mt.length(0));
            out += mt[1].str() + "." + m.id + "." + mt[2].str();
            if (mt[3].matched)
                out += " " + mt[4].str() + " " + (mt[5].str() == "dead" ? "2" : "1");
        }
        out += s.text.substr(last);
        s.text = out;
    }
    // Conditions can name this mission's choices and their options:
    //   choice.teller == hostage   ->   choice.out.teller == 2
    std::map<std::string, std::vector<std::string>> choices;
    for (const Step& s : m.steps)
        if (s.op == Op::Choice) {
            std::vector<std::string>& names = choices[s.a];
            for (const auto& o : s.options)
                names.push_back(o.first);
        }
    static const std::regex kChoice(R"(choice\.([A-Za-z0-9_]+)(\s*(==|!=)\s*([A-Za-z_][A-Za-z0-9_]*))?)");
    auto rewrite = [&](std::string cond) {
        std::string out;
        std::sregex_iterator it(cond.begin(), cond.end(), kChoice), endIt;
        size_t last = 0;
        for (; it != endIt; ++it) {
            const std::smatch& mt = *it;
            const auto found = choices.find(mt[1].str());
            out += cond.substr(last, size_t(mt.position(0)) - last);
            last = size_t(mt.position(0) + mt.length(0));
            if (found == choices.end()) {
                out += mt.str(0);
                continue;
            }
            out += "choice." + m.id + "." + mt[1].str();
            if (mt[2].matched) {
                std::string rhs = mt[4].str();
                const auto& names = found->second;
                const auto n = std::find(names.begin(), names.end(), rhs);
                if (n != names.end())
                    rhs = std::to_string(int(n - names.begin()) + 1);
                out += " " + mt[3].str() + " " + rhs;
            }
        }
        out += cond.substr(last);
        return out;
    };
    for (Step& s : m.steps) {
        if (s.op != Op::JumpIfNot)
            continue;
        s.text = rewrite(s.text);
        std::string why;
        if (!StoryState::valid(s.text, &why))
            errors.push_back(file + ":" + std::to_string(s.line) + ": " + why);
    }
    m.condition = m.condition.empty() ? m.condition : rewrite(m.condition);

    // Names used by steps must exist.
    std::set<std::string> carNames;
    for (const Step& s : m.steps)
        if (s.op == Op::Car || s.op == Op::Tail)
            carNames.insert(s.a);
    for (const Step& s : m.steps) {
        auto where = file + ":" + std::to_string(s.line) + ": ";
        auto needMarker = [&](const std::string& id) {
            if (!id.empty() && !m.marker(id))
                errors.push_back(where + "no marker \"" + id + "\"");
        };
        auto needCast = [&](const std::string& id) {
            if (!m.member(id))
                errors.push_back(where + "no cast member \"" + id + "\"");
        };
        switch (s.op) {
        case Op::Say: needCast(s.a); break;
        case Op::Teleport: needMarker(s.a); break;
        case Op::Car: needMarker(s.b); break;
        case Op::Reach: needMarker(s.a); break;
        case Op::Timer: if (s.a == "route") needMarker(s.b); break;
        case Op::Actor: needCast(s.a); needMarker(s.b); break;
        case Op::Pickup: case Op::Board: case Op::Flee: case Op::Fight: case Op::Catch: needCast(s.a); break;
        case Op::Shoot: needCast(s.a); if (!s.b.empty()) needCast(s.b); break;
        case Op::Burn: case Op::Blast: case Op::Collapse: case Op::PumpFire: case Op::CarFire: needMarker(s.a); break;
        case Op::Tail: needMarker(s.b); break;
        case Op::Shot:
            for (const std::string* id : {&s.a, &s.b, &s.text, &s.d})
                if (!id->empty() && !m.member(*id) && !m.marker(*id) && !carNames.count(*id))
                    errors.push_back(where + "shot: no cast member, car or marker \"" + *id + "\"");
            needMarker(s.c);
            break;
        case Op::Drop: needCast(s.a); needMarker(s.c); break;
        case Op::Choice:
            if (s.options.size() < 2)
                errors.push_back(where + "a choice needs at least two options");
            break;
        default: break;
        }
    }
    for (const Marker& k : m.markers)
        if (k.category >= 0 && k.from != "teo" && !m.marker(k.from))
            errors.push_back(file + ": marker \"" + k.id + "\" is measured from \"" + k.from + "\", which isn't a marker");
    for (const Marker& k : m.markers)
        if (!k.near.empty() && !m.marker(k.near))
            errors.push_back(file + ": marker \"" + k.id + "\" is near \"" + k.near + "\", which isn't a marker");
    if (!m.startMarker.empty() && !m.marker(m.startMarker))
        errors.push_back(file + ": start marker \"" + m.startMarker + "\" isn't a marker");
    if (m.id.empty())
        errors.push_back(file + ": no \"mission <id>\" line");
    if (m.title.empty())
        m.title = m.id;
    (void)errorsBefore;
    return !m.id.empty() && !m.steps.empty();
}

std::vector<Mission> loadMissions(const std::string& folder, std::vector<std::string>& errors)
{
    std::vector<Mission> out;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(fs::path(folder), ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".mission")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& p : files) {
        std::ifstream f(p);
        std::stringstream ss;
        ss << f.rdbuf();
        Mission m;
        if (parseMission(ss.str(), p.filename().string(), m, errors))
            out.push_back(std::move(m));
    }
    return out;
}

} // namespace sandbox::story
