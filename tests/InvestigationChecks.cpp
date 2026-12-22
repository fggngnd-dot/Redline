// Living city L5: detectives working Teo's crimes afterwards (investigation/Cases.h).
//   * a case is one per incident; the same witness gives one statement (the better one);
//   * hot for two days, warm for a month, then cold; a new lead heats it back up;
//   * camera footage nobody asks for is overwritten after 30 days;
//   * evidence adds up over the days they work it: a sketch, then his name, then a warrant;
//     a case with only a muddy camera still never gets as far as his name;
//   * a photo of him in the same clothes heats up the cases he wore them in, not others;
//   * the same gun links cases: one pinned on him helps the next;
//   * save lines read back the same;
//   * in the street: shots fired downtown in daylight open a case with casings, witnesses
//     who saw it give statements, and the save keeps it.
#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "fight/FightSystem.h"
#include "investigation/Cases.h"
#include "life/Life.h"
#include "memory/Memory.h"
#include "services/Services.h"
#include "CarModels.h"
#include "Traffic.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>

using namespace sandbox;
using namespace sandbox::investigation;

namespace {
int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

Evidence statement(uint32_t who, float q, bool named, double when, uint32_t outfit = 0)
{
    Evidence e;
    e.kind = EvidenceKind::Statement;
    e.source = who;
    e.quality = q;
    e.named = named;
    e.when = when;
    e.outfit = outfit;
    return e;
}

// Work a case every game hour for `hours`.
void workFor(Cases& cs, double from, double hours)
{
    for (double t = from; t < from + hours; t += 1.0)
        cs.work(t);
}
} // namespace

int main()
{
    std::printf("Case files:\n");
    {
        Cases cs;
        CaseFile& a = cs.open(11, CrimeKind::Shooting, "shots fired", {10, 10}, 3, 100.0, 77);
        CaseFile& again = cs.open(11, CrimeKind::Homicide, "a body", {10, 10}, 3, 100.5, 77);
        check(&a == &again && cs.all().size() == 1, "one case per incident", double(cs.all().size()));
        check(a.kind == CrimeKind::Homicide, "a shooting that became a killing is a homicide", int(a.kind));
        cs.add(a, statement(5, 0.3f, false, 100.0));
        cs.add(a, statement(5, 0.6f, false, 100.2));
        check(a.evidence.size() == 1 && a.evidence[0].quality > 0.5f, "the same witness gives one statement, the better one",
              double(a.evidence.size()));
        check(a.heat(110.0) == Heat::Hot && a.heat(100.5 + 24 * 10) == Heat::Warm && a.heat(100.5 + 24 * 40) == Heat::Cold,
              "hot for two days, warm for a month, then cold", 0);
        std::printf("    headline: %s\n", a.headline().c_str());
        check(!a.headline().empty(), "a headline for the news", 1);
    }

    std::printf("Footage:\n");
    {
        Cases cs;
        CaseFile& c = cs.open(20, CrimeKind::Vandalism, "a window smashed", {0, 0}, 1, 0.0, 1);
        Evidence cam;
        cam.kind = EvidenceKind::Camera;
        cam.quality = 0.7f;
        cam.pulled = false;
        cam.source = 9;
        cs.add(c, cam);
        cs.work(24.0 * 31.0); // nobody worked it: a cold vandalism, then a month gone
        check(cs.byId(c.id)->evidence[0].quality == 0.0f || cs.byId(c.id)->evidence[0].pulled, "unpulled footage is overwritten after 30 days",
              double(cs.byId(c.id)->evidence[0].quality));
        // A homicide: the detectives go and get it.
        CaseFile& h = cs.open(21, CrimeKind::Homicide, "a body", {0, 0}, 1, 1000.0, 1);
        cam.when = 1000.0;
        cs.add(h, cam);
        workFor(cs, 1000.0, 24.0);
        check(cs.byId(h.id)->evidence[0].pulled, "a hot homicide's footage is pulled within the day", 1);
    }

    std::printf("Building a case:\n");
    {
        Cases cs;
        CaseFile& c = cs.open(30, CrimeKind::Robbery, "silent alarm: armed robbery", {0, 0}, 2, 0.0, 5);
        c.solvable = 0.8f;
        cs.add(c, statement(1, 0.7f, false, 0.0, 5));
        cs.add(c, statement(2, 0.5f, false, 0.0, 5));
        Evidence cam;
        cam.kind = EvidenceKind::Camera;
        cam.quality = 0.75f;
        cs.add(c, cam);
        bool sketched = false, named = false, warrant = false;
        int sketchHour = -1;
        for (int t = 0; t < 48; ++t) {
            const auto s = cs.work(double(t));
            if (!s.sketched.empty() && sketchHour < 0)
                sketchHour = t;
            sketched |= !s.sketched.empty();
            named |= !s.named.empty();
            warrant |= !s.warrants.empty();
        }
        const CaseFile& r = *cs.byId(c.id);
        std::printf("    two witnesses and a camera: %.0f%% sure after two days, sketch at hour %d, named %d\n",
                    double(r.confidence * 100.0f), sketchHour, int(r.named));
        check(sketched && sketchHour > 0, "a sketch, after they've worked it a while", sketchHour);
        check(!named, "strangers' statements and a camera don't name him", r.confidence);
        // Someone who knows him by name.
        cs.add(*cs.byId(c.id), statement(3, 0.8f, true, 30.0, 5));
        for (int t = 48; t < 96; ++t) {
            const auto s = cs.work(double(t));
            named |= !s.named.empty();
            warrant |= !s.warrants.empty();
        }
        std::printf("    plus a witness who knows his name: %.0f%% sure, named %d, warrant %d\n", double(cs.byId(c.id)->confidence * 100.0f),
                    int(named), int(warrant));
        check(named, "a witness who knows his name: he's named", cs.byId(c.id)->confidence);
        check(warrant && cs.warrant(), "and a warrant", warrant);

        Cases weak;
        CaseFile& w = weak.open(31, CrimeKind::Assault, "a fight", {0, 0}, 2, 0.0, 5);
        Evidence dark;
        dark.kind = EvidenceKind::Camera;
        dark.quality = 0.3f;
        weak.add(w, dark);
        workFor(weak, 0.0, 24.0 * 40.0);
        check(!weak.byId(w.id)->named, "a muddy camera alone never names him", weak.byId(w.id)->confidence);
    }

    std::printf("Sightings and guns:\n");
    {
        Cases cs;
        CaseFile& a = cs.open(40, CrimeKind::Shooting, "shots fired", {100, 100}, 2, 0.0, 0xAAAA);
        CaseFile& b = cs.open(41, CrimeKind::Assault, "a fight", {100, 100}, 2, 0.0, 0xBBBB);
        const uint32_t ida = a.id, idb = b.id;
        const int touched = cs.reportSighting({150, 120}, 60.0, 0xAAAA, "Flexagram");
        check(touched == 1, "a selfie in the same clothes: that case, not the other", touched);
        check(cs.byId(ida)->heat(61.0) == Heat::Hot && cs.byId(idb)->heat(61.0) == Heat::Warm, "and it heats that case back up", 0);
        // The same gun as a case pinned on him.
        Cases g;
        CaseFile& solved = g.open(50, CrimeKind::Homicide, "a body", {0, 0}, 1, 0.0, 1);
        solved.named = true;
        solved.weapon = 4;
        CaseFile& linked = g.open(51, CrimeKind::Shooting, "shots", {0, 0}, 1, 0.0, 2);
        const uint32_t lid = linked.id;
        Evidence casing;
        casing.kind = EvidenceKind::Casing;
        casing.source = 4;
        g.add(*g.byId(lid), casing);
        g.add(*g.byId(lid), statement(9, 0.4f, false, 0.0));
        Cases ng;
        CaseFile& alone = ng.open(51, CrimeKind::Shooting, "shots", {0, 0}, 1, 0.0, 2);
        alone.solvable = g.byId(lid)->solvable;
        Evidence c2 = casing;
        c2.source = 7;
        ng.add(alone, c2);
        ng.add(alone, statement(9, 0.4f, false, 0.0));
        workFor(g, 0.0, 30.0);
        workFor(ng, 0.0, 30.0);
        std::printf("    same gun as a solved case %.2f vs a gun never seen %.2f\n", double(g.byId(lid)->confidence),
                    double(ng.all()[0].confidence));
        check(g.byId(lid)->confidence > ng.all()[0].confidence + 0.05f, "the same gun links the cases", g.byId(lid)->confidence);
    }

    std::printf("Saving:\n");
    {
        Cases cs;
        CaseFile& c = cs.open(60, CrimeKind::Robbery, "robbery | at the bodega", {1.5f, -2.5f}, 4, 12.0, 99);
        c.sketched = true;
        cs.add(c, statement(3, 0.6f, true, 12.5, 99));
        Evidence cam;
        cam.kind = EvidenceKind::Camera;
        cam.pulled = false;
        cam.note = "a camera on the block";
        cs.add(c, cam);
        std::ostringstream out;
        cs.save(out);
        Cases back;
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line))
            back.loadLine(line);
        const CaseFile* r = back.byIncident(60);
        check(r && r->kind == CrimeKind::Robbery && r->sketched && !r->named && r->evidence.size() == 2 && r->evidence[0].named &&
                  !r->evidence[1].pulled && std::abs(r->where.y + 2.5f) < 0.01f && r->outfit == 99,
              "case and evidence lines read back the same", r ? double(r->evidence.size()) : 0.0);
        check(back.open(61, CrimeKind::Other, "x", {0, 0}, 0, 0.0, 0).id > c.id, "new cases after a load get new ids", 0);
    }

    std::printf("In the street:\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation sim(world);
        sim.body().setClock(3.0 * 24.0 + 12.5);
        sim.pedestrians().hour = 12.5f;
        sim.setHourOfDay(12.5f);
        SimInput idle;
        for (int i = 0; i < 60 * 3; ++i)
            sim.update(idle, Simulation::kStep);
        int near = 0;
        for (const auto& p : sim.pedestrians().people())
            near += p->resident && glm::length(p->position - sim.player().feet()) < 30.0f;
        SimInput draw;
        draw.combat.select = int(sandbox::combat::WeaponId::Pistol);
        sim.update(draw, Simulation::kStep);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        SimInput fire;
        fire.combat.aim = true;
        fire.combat.fire = true;
        fire.combat.firePressed = true;
        fire.combat.cameraPos = sim.player().focus() + glm::vec3(0.0f, 0.3f, 0.0f);
        fire.combat.cameraDir = glm::normalize(glm::vec3(std::sin(sim.player().yaw()), 0.8f, std::cos(sim.player().yaw())));
        for (int i = 0; i < 21; ++i)
            sim.update(fire, Simulation::kStep);
        // Someone calls it in (dialling takes a while), then statements while it's hot.
        for (int i = 0; i < 60 * 45 && sim.cases().openCases().empty(); ++i)
            sim.update(idle, Simulation::kStep);
        for (int i = 0; i < 60 * 5; ++i)
            sim.update(idle, Simulation::kStep);
        for (const PoliceCall& c : sim.policeLog())
            std::printf("    call: incident %u '%s' kind %d crime %d callers %d\n", c.incident, c.what.c_str(), int(c.kind), int(c.crime), c.callers);
        std::printf("    pistol magazine %d, stars %d\n", sim.combat().magazine(sandbox::combat::WeaponId::Pistol), sim.services().wanted().stars());
        const auto open = sim.cases().openCases();
        const CaseFile* shot = nullptr;
        for (const CaseFile* c : open)
            if (c->kind == CrimeKind::Shooting)
                shot = c;
        int statements = 0, casings = 0, cameras = 0;
        if (shot)
            for (const Evidence& e : shot->evidence) {
                statements += e.kind == EvidenceKind::Statement;
                casings += e.kind == EvidenceKind::Casing;
                cameras += e.kind == EvidenceKind::Camera;
            }
        std::printf("    %d residents within 30 m; %zu open cases; the shooting: %d statements, %d casings, %d cameras\n", near, open.size(),
                    statements, casings, cameras);
        if (shot)
            std::printf("    headline: %s\n", shot->headline().c_str());
        check(shot != nullptr, "shots fired in the street open a case", double(open.size()));
        check(casings == 1, "with the casings he left", casings);
        check(statements >= 1, "and statements from residents who saw it", statements);
        check(statements <= Cases::kMaxStatements, "a dozen at most", statements);
        const int touched = sim.reportSighting(sim.player().feet(), "Squawk");
        check(touched >= 1, "a post from the scene in the same clothes is a lead", touched);
        std::ostringstream out;
        sim.cases().save(out);
        check(out.str().find("case ") == 0, "the save has the case", double(out.str().size()));
    }

    std::printf("A crime scene:\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation sim(world);
        sim.body().setClock(4.0 * 24.0 + 14.0);
        sim.pedestrians().hour = 14.0f;
        sim.setHourOfDay(14.0f);
        SimInput idle;
        for (int i = 0; i < 60 * 3; ++i)
            sim.update(idle, Simulation::kStep);
        const float yaw = sim.player().yaw();
        const glm::vec3 at = sim.player().feet() + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 8.0f;
        // A street fight breaking out on the way would pull the scene's
        // attention (and the traffic) elsewhere: not what this checks.
        sim.fight().ambient = false;
        const uint32_t id = sim.stageCrimeScene(at);
        for (int i = 0; i < 60 * 2; ++i)
            sim.update(idle, Simulation::kStep);
        const CrimeScene* sc = nullptr;
        for (const CrimeScene& s : sim.crimeScenes())
            if (s.caseId == id)
                sc = &s;
        check(sc != nullptr, "the scene is taped off", double(sim.crimeScenes().size()));
        if (sc) {
            float spread = 0.0f;
            for (const glm::vec3& p : sc->posts)
                spread = std::max(spread, glm::length(p - sc->centre));
            std::printf("    %zu posts (out to %.1f m), %zu evidence tents, detectives unit %u\n", sc->posts.size(), double(spread),
                        sc->markers.size(), sc->unit);
            check(sc->posts.size() == 8 && spread < 13.5f, "tape round it on eight posts", double(sc->posts.size()));
            check(sc->markers.size() >= 2, "evidence tents where the casings fell", double(sc->markers.size()));
            check(sc->unit != 0, "detectives on their way", sc->unit);
        }
        // Wait for them to get there and work it.
        const ServiceUnit* det = nullptr;
        int asked = 0;
        bool plain = true, unmarked = true;
        for (int i = 0; i < 60 * 240; ++i) {
            sim.update(idle, Simulation::kStep);
            det = nullptr;
            for (const auto& u : sim.services().units())
                if (u->detective)
                    det = u.get();
            if (det && det->crewOut) {
                asked = std::max(asked, int(det->canvassed.size()));
                for (uint32_t c : det->crew)
                    if (const Pedestrian* p = sim.pedestrians().find(c))
                        plain &= p->look < kCivilianLooks;
                if (const TrafficAgent* a = sim.traffic().findAgent(det->agent))
                    unmarked &= carCatalogue()[size_t(a->model)].livery == Livery::None;
                if (asked >= 3)
                    break;
            }
        }
        std::printf("    detectives %s, canvassed %d people\n", det ? (det->crewOut ? "out on the scene" : "on the way") : "gone", asked);
        if (det && !det->crewOut)
            if (const TrafficAgent* a = sim.traffic().findAgent(det->agent))
                std::printf("    (their car: %.0f m from the scene, %.1f m/s, still for %.0f s, phase %d)\n",
                            double(glm::length(glm::vec2(a->position.x - at.x, a->position.z - at.z))), double(a->speed),
                            double(det->stoppedFor), int(det->phase));
        check(det && det->crewOut, "two detectives get out at the scene", det ? int(det->crew.size()) : 0);
        check(plain, "in plain clothes", plain);
        check(unmarked, "from an unmarked car", unmarked);
        check(asked >= 2, "and go round asking people what they saw", asked);
    }

    std::printf("A warrant:\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation sim(world);
        SimInput idle;
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        CaseFile& c = sim.cases().open(999, CrimeKind::Robbery, "robbery", {0, 0}, 1, sim.body().clock(), 1);
        c.named = c.warrant = true;
        sim.homeDoors = {sim.player().feet() + glm::vec3(60.0f, 0.0f, 0.0f)};
        bool sent = false;
        for (int i = 0; i < 60 * 3 && !sent; ++i) {
            sim.update(idle, Simulation::kStep);
            for (const auto& u : sim.services().units())
                sent |= u->detective;
        }
        check(sent, "detectives go and wait at his place", sent);
    }

    std::printf(g_failures ? "\n%d FAILED\n" : "\nall investigation checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
