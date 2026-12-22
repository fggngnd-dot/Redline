// Headless checks for the player's body (game/src/body/Body.h): cores drain
// and refill, habits form and break, injuries heal, sickness comes and goes,
// the experimental vial is a fair coin with three sides, and saving works.
// Prints a line per check; exits non-zero if any fail.

#include "body/Body.h"
#include "body/Ink.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>

using namespace sandbox::body;

namespace {

int g_failed = 0;

void check(bool ok, const char* what, const std::string& detail = {})
{
    std::printf("[%s] %s%s%s\n", ok ? " ok " : "FAIL", what, detail.empty() ? "" : ": ", detail.c_str());
    if (!ok)
        ++g_failed;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

// Game hours awake, standing about.
void idle(Body& b, float hours)
{
    Activity a;
    const float dt = 1.0f / 60.0f;
    for (int i = 0, n = int(hours * kSecondsPerGameHour / dt); i < n; ++i)
        b.step(a, dt);
}

// Anyone but Teo: no extra toughness (the realistic baseline).
Resilience anyone()
{
    Resilience r;
    r.injuryChance = r.injurySeverity = r.bleedRate = r.intoxication = 1.0f;
    return r;
}

// Days of ordinary life: fed and rested each day, so only the thing under test changes.
void live(Body& b, int days)
{
    for (int d = 0; d < days; ++d) {
        b.passTime(24.0f, false);
        b.devCommand("cores 100 100 100");
    }
}

float drainHealth(Body& b)
{
    return b.takeHealthChange();
}

} // namespace

int main()
{
    // The item table is in ItemId order.
    {
        bool ordered = true;
        for (int i = 0; i < kItemCount; ++i)
            ordered &= int(itemInfo(ItemId(i)).id) == i;
        check(ordered, "item table matches ItemId order");
    }

    // Cores drain while awake, eating and sleeping refill them.
    {
        Body b;
        const float h0 = b.core(Core::Health), f0 = b.core(Core::Focus);
        b.passTime(10.0f, false);
        const float h1 = b.core(Core::Health), f1 = b.core(Core::Focus);
        check(h1 < h0 - 35.0f && f1 < f0 - 30.0f, "cores drain over 10 game hours awake", fmt("health %.0f -> %.0f, focus %.0f", h0, h1, f1));
        b.use(ItemId::ItalianBeef);
        check(b.core(Core::Health) > h1 + 40.0f, "an Italian beef fills the health core", fmt("%.0f", b.core(Core::Health)));
        const double before = b.clock();
        const std::string line = b.sleep(8.0f);
        check(b.core(Core::Focus) > 95.0f && std::abs(b.clock() - before - 8.0) < 0.01, "8 hours of sleep restores focus", line);
        check(b.hoursAwake() < 0.01f, "sleeping resets hours awake");
    }

    // Stamina: sprinting drains the bar; an empty bar means no sprinting for a bit.
    {
        Body b;
        Activity run;
        run.sprinting = true;
        run.speed = 6.8f;
        int steps = 0;
        while (b.effects().canSprint && steps < 60 * 60) {
            b.step(run, 1.0f / 60.0f);
            ++steps;
        }
        check(!b.effects().canSprint && steps > 60 * 5, "sprinting runs out of breath", fmt("after %.1f s", steps / 60.0));
        Activity rest;
        for (int i = 0; i < 60 * 4; ++i)
            b.step(rest, 1.0f / 60.0f);
        check(b.effects().canSprint, "a few seconds' rest and you can sprint again", fmt("stamina %.0f", b.stamina()));
    }

    // Nicotine: a habit forms, withdrawal follows, the patch helps, and it fades.
    {
        Body b;
        b.stock(ItemId::Cigarettes, 40);
        for (int i = 0; i < 24; ++i) {
            b.usePocket(ItemId::Cigarettes);
            b.passTime(1.0f, false);
        }
        const float dep = b.dependence(Substance::Nicotine);
        check(dep > 0.4f, "a pack a day gets you hooked on nicotine", fmt("dependence %.2f", dep));
        b.passTime(16.0f, false);
        const float w = b.withdrawal(Substance::Nicotine);
        check(w > 0.25f, "16 hours without: withdrawal", fmt("withdrawal %.2f, shake %.2f deg", w, b.effects().shake));
        check(b.effects().shake > 0.3f, "withdrawal shakes your aim");
        b.stock(ItemId::NicotinePatch, 1);
        b.usePocket(ItemId::NicotinePatch);
        check(b.withdrawal(Substance::Nicotine) < w * 0.5f, "a patch takes the edge off", fmt("%.2f", b.withdrawal(Substance::Nicotine)));
        for (int d = 0; d < 10; ++d)
            b.passTime(24.0f, false), b.use(ItemId::BeefCombo), b.use(ItemId::BeefCombo);
        check(b.dependence(Substance::Nicotine) < 0.12f, "ten clean days break the habit", fmt("dependence %.2f", b.dependence(Substance::Nicotine)));
    }

    // Alcohol: drunk effects, then a hangover; too much is poisoning (for
    // anyone; Teo holds his drink better, checked further down).
    {
        Body b;
        b.resilience = anyone();
        for (int i = 0; i < 6; ++i)
            b.use(ItemId::Beer);
        const Effects e = b.effects();
        check(e.doubleVision > 0.05f && e.stagger > 0.1f && e.blur > 0.2f, "six beers: double vision and weaving",
              fmt("double %.2f stagger %.2f blur %.2f", e.doubleVision, e.stagger, e.blur));
        b.passTime(8.0f, false);
        check(b.sickness(SicknessKind::Hangover) > 0.1f, "the morning after: a hangover", fmt("%.2f", b.sickness(SicknessKind::Hangover)));
        Body c;
        c.resilience = anyone();
        std::string what;
        for (int i = 0; i < 12 && what.empty(); ++i) {
            c.use(ItemId::Whiskey);
            what = c.takeCollapse();
        }
        check(!what.empty(), "eight whiskeys in a row: alcohol poisoning", what);
    }

    // Rush: a boost, then a crash; too much stops your heart.
    {
        Body b;
        b.stock(ItemId::Rush, 4);
        b.usePocket(ItemId::Rush);
        const float speed = b.effects().moveSpeed;
        b.passTime(4.0f, false);
        check(speed > b.effects().moveSpeed, "Rush makes you faster while it lasts");
        bool crashed = false;
        for (const std::string& m : b.takeMessages())
            crashed |= m.find("crashes") != std::string::npos;
        check(crashed, "then the crash");
        b.usePocket(ItemId::Rush);
        b.usePocket(ItemId::Rush);
        b.usePocket(ItemId::Rush);
        check(!b.takeCollapse().empty(), "three bumps at once: overdose");
    }

    // Injuries: a broken leg limps and heals; the hospital is faster.
    {
        Body b;
        b.resilience = anyone();
        b.devCommand("break leg");
        const Effects e = b.effects();
        check(e.limp > 0.6f && !e.canSprint && e.moveSpeed < 0.8f, "broken leg: limp, no sprinting",
              fmt("limp %.2f speed %.2f", e.limp, e.moveSpeed));
        Body h = b;
        int days = 0;
        while (b.has(InjuryKind::BrokenLeg) && days < 20) {
            for (int i = 0; i < 3; ++i)
                b.use(ItemId::BeefCombo);
            b.passTime(16.0f, false);
            b.sleep(8.0f);
            ++days;
        }
        check(days >= 2 && days <= 6, "an untreated break heals on its own in a few days", fmt("%.0f days", days));
        h.treat(true);
        int hdays = 0;
        while (h.has(InjuryKind::BrokenLeg) && hdays < 20) {
            for (int i = 0; i < 3; ++i)
                h.use(ItemId::BeefCombo);
            h.passTime(16.0f, false);
            h.sleep(8.0f);
            ++hdays;
        }
        check(hdays < days, "a cast at the hospital heals it faster", fmt("%.0f vs %.0f days", hdays, days));
        check(!h.grooming().scars.empty(), "surgery leaves a scar");
    }

    // Bleeding drains health until bandaged.
    {
        Body b;
        b.resilience = anyone();
        b.hurt(Body::Cause::Gunshot, 40.0f);
        idle(b, 0.05f);
        const float lost = -drainHealth(b);
        check(lost > 1.0f, "a gunshot wound bleeds", fmt("%.1f health in 6 s", lost));
        b.stock(ItemId::Bandage, 3);
        b.usePocket(ItemId::Bandage);
        idle(b, 0.05f);
        check(-drainHealth(b) < 0.01f, "a bandage stops it");
        check(!b.grooming().scars.empty(), "bullet wounds scar");
    }

    // Shady street food: a fair chance of food poisoning, which makes you retch.
    {
        int sick = 0;
        for (int i = 0; i < 400; ++i) {
            Body b(1000 + uint64_t(i));
            b.use(ItemId::MysteryGyro);
            sick += b.sickness(SicknessKind::FoodPoisoning) > 0.0f;
        }
        check(sick > 100 && sick < 180, "mystery-meat gyro: about 1 in 3 get food poisoning", fmt("%.0f of 400", sick));
        Body b;
        b.devCommand("sick food");
        bool retched = false;
        Activity a;
        for (int i = 0; i < 60 * 120 && !retched; ++i) {
            b.step(a, 1.0f / 60.0f);
            retched = b.effects().frozen;
        }
        check(retched, "food poisoning: you throw up");
    }

    // Fitness and weight.
    {
        Body b;
        const float speed0 = b.effects().moveSpeed, stamina0 = b.effects().staminaMax;
        for (int i = 0; i < 30; ++i) {
            b.use(ItemId::ProteinShake);
            b.use(ItemId::Salad);
            b.use(ItemId::Workout);
            b.passTime(6.0f, false);
            b.sleep(8.0f);
            b.use(ItemId::ItalianBeef);
        }
        check(b.fitness() > 0.7f && b.effects().moveSpeed > speed0 && b.effects().staminaMax > stamina0 + 15.0f,
              "a month at the gym: fitter, faster, more stamina",
              fmt("fitness %.2f, speed x%.2f, stamina %.0f", b.fitness(), b.effects().moveSpeed, b.effects().staminaMax));
        Body f;
        for (int d = 0; d < 14; ++d) {
            for (int i = 0; i < 4; ++i)
                f.use(ItemId::BeefCombo);
            f.passTime(16.0f, false);
            f.sleep(8.0f);
        }
        check(f.weightKg() > 95.0f, "two weeks of four combos a day puts on weight", fmt("%.0f kg", f.weightKg()));
        check(f.effects().moveSpeed < 1.0f, "and slows you down", fmt("x%.2f", f.effects().moveSpeed));
    }

    // Vial No. 9: three outcomes, about a third each.
    {
        int counts[3] = {0, 0, 0};
        for (int i = 0; i < 600; ++i) {
            Body b(7000 + uint64_t(i));
            const std::string r = b.vial();
            counts[r.find("healed") != std::string::npos ? 0 : r.find("fortified") != std::string::npos ? 1 : 2]++;
        }
        check(counts[0] > 150 && counts[1] > 150 && counts[2] > 150, "Vial No. 9: heal / boost / worse about a third each",
              fmt("%.0f / %.0f / %.0f", counts[0], counts[1], counts[2]));
        Body b;
        b.devCommand("break leg");
        b.vial(0);
        check(b.injuries().empty(), "the good batch heals a broken leg instantly");
        b.vial(1);
        check(b.boostedHours() > 20.0f && b.effects().staminaMax > 120.0f, "the boost: stamina through the roof");
    }

    // Rehab and meetings.
    {
        Body b;
        b.devCommand("hooked alcohol");
        b.devCommand("hooked rush");
        b.use(ItemId::Rehab);
        check(b.dependence(Substance::Alcohol) < 0.2f && b.dependence(Substance::Rush) < 0.2f, "rehab: three days and you walk out clean",
              fmt("alcohol %.2f rush %.2f", b.dependence(Substance::Alcohol), b.dependence(Substance::Rush)));
        Body m;
        m.devCommand("withdrawal alcohol");
        const float w = m.withdrawal(Substance::Alcohol);
        m.use(ItemId::Meeting);
        check(m.withdrawal(Substance::Alcohol) < w * 0.8f, "a meeting eases withdrawal", fmt("%.2f -> %.2f", w, m.withdrawal(Substance::Alcohol)));
    }

    // Stress.
    {
        Body b;
        Activity a;
        a.wantedStars = 3;
        for (int i = 0; i < 60 * 60; ++i)
            b.step(a, 1.0f / 60.0f);
        const float s = b.stress();
        check(s > 40.0f, "a minute with 3 stars: stressed", fmt("%.0f", s));
        b.use(ItemId::Therapy);
        check(b.stress() < s - 30.0f, "therapy helps", fmt("%.0f", b.stress()));
        b.devCommand("stress 90");
        check(b.effects().shake > 0.4f && std::string(b.mood()) == "Panicking", "panic shakes your aim");
        b.use(ItemId::CatCafe);
        check(b.stress() < 70.0f, "the cats help too", fmt("%.0f", b.stress()));
    }

    // Grooming.
    {
        Body b;
        b.use(ItemId::Shave);
        b.passTime(24.0f * 6.0f, false);
        check(b.grooming().beardMm() > 12.0f, "six days without a shave: a beard", fmt("%.0f mm", b.grooming().beardMm()));
        const std::string r = b.use(ItemId::BeardTrim, 3);
        check(b.grooming().beardStyle == 3, "trimmed into a short boxed beard", r);
        b.use(ItemId::Tattoo, 0);
        b.use(ItemId::Tattoo, 4);
        check(b.grooming().tattoos.size() == 2, "two tattoos");
    }

    // Saving and loading.
    {
        Body b;
        b.devCommand("break arm");
        b.devCommand("hooked nicotine");
        b.devCommand("tattoo");
        b.devCommand("weight 101");
        b.stock(ItemId::Bandage, 3);
        b.hurt(Body::Cause::Gunshot, 30.0f);
        b.profile.age = 44.0f;
        std::ostringstream out;
        b.save(out);
        Body c;
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line))
            c.loadLine(line);
        std::ostringstream again;
        c.save(again);
        check(out.str() == again.str(), "save -> load -> save gives the same file");
        check(c.has(InjuryKind::BrokenArm) && c.pocketCount(ItemId::Bandage) == 3 && c.profile.age == 44.0f,
              "the loaded body has the broken arm, the bandages and the age");
    }

    // Hair and beard by region (LB1): it grows everywhere, a barber only takes it off.
    {
        Body b;
        const Grooming start = b.grooming();
        check(std::string(hairStyleTable()[size_t(start.hairStyle)].name) == "Textured crop", "Teo starts with his textured crop");
        b.passTime(24.0f * 10.0f, false);
        const Grooming& g = b.grooming();
        check(std::fabs(g.hair[size_t(HairRegion::SideLow)] - start.hair[size_t(HairRegion::SideLow)] - 6.0f) < 0.3f,
              "ten days: every region grew about 6 cm", fmt("%.1f cm", g.hair[size_t(HairRegion::SideLow)]));
        check(grownOut(g.hair, hairStyleTable()[size_t(g.hairStyle)]) > 0.9f, "the taper is gone after ten days");
        const std::string fade = b.use(ItemId::Haircut, findHairStyle("High fade"));
        check(std::string(hairStyleTable()[size_t(b.grooming().hairStyle)].name) == "High fade" &&
                  b.grooming().hair[size_t(HairRegion::SideLow)] < 0.06f,
              "a high fade takes the sides to the skin", fade);
        const std::string braids = b.use(ItemId::Haircut, findHairStyle("Box braids"));
        check(braids.find("Not enough") != std::string::npos && std::string(hairStyleTable()[size_t(b.grooming().hairStyle)].name) == "High fade",
              "box braids need hair you don't have", braids);
        check(hairWords(b.grooming().hair, b.grooming().hairStyle).find("high fade") != std::string::npos, "a fresh fade is described as one",
              hairWords(b.grooming().hair, b.grooming().hairStyle));
        b.use(ItemId::Shave);
        check(beardWords(b.grooming().beard, b.grooming().beardStyle) == "clean-shaven", "shaved: clean-shaven");
        b.passTime(24.0f * 7.0f, false);
        const std::string goatee = b.use(ItemId::BeardTrim, findBeardStyle("Goatee"));
        check(beardWords(b.grooming().beard, b.grooming().beardStyle) == "a goatee" && b.grooming().beard[size_t(BeardRegion::Chops)] == 0.0f,
              "a week's growth trimmed to a goatee (cheeks shaved)", goatee);
        check(b.use(ItemId::BeardTrim, findBeardStyle("Full beard")).find("Not enough") != std::string::npos, "a full beard needs weeks");
    }

    // Withdrawal follows a curve: up to its worst, then easing to a tail.
    {
        Body b;
        b.devCommand("hooked alcohol");
        float peak = 0.0f, peakAt = 0.0f, last = 0.0f;
        for (int hour = 1; hour <= 90; ++hour) {
            b.passTime(1.0f, false);
            const float w = b.withdrawal(Substance::Alcohol);
            if (w > peak)
                peak = w, peakAt = float(hour);
            last = w;
        }
        check(peakAt >= 20.0f && peakAt <= 30.0f, "alcohol withdrawal is worst about a day in", fmt("hour %.0f", peakAt));
        check(last < peak * 0.7f && last > 0.0f, "then it eases but lingers", fmt("%.2f of %.2f", last, peak));
    }

    // Muscle follows strength training; muscle memory keeps some of it.
    {
        Body b;
        const float before = b.muscle();
        b.workouts().setLevel(WorkoutKind::Strength, 10);
        for (int d = 0; d < 8; ++d) {
            b.workouts().setLevel(WorkoutKind::Strength, 10); // keeping it up
            live(b, 1);
        }
        check(b.muscle() > before + 0.2f, "level 10 strength: real muscle in a week", fmt("%.2f -> %.2f", before, b.muscle()));
        const float built = b.muscle();
        b.workouts().setLevel(WorkoutKind::Strength, 0);
        live(b, 60);
        check(b.muscle() < built && b.muscle() > 0.5f, "two months off: some lost, muscle memory keeps the rest", fmt("%.2f", b.muscle()));
        Body heavy;
        heavy.devCommand("weight 130");
        heavy.devCommand("muscle 0.2");
        check(heavy.buildWords() == "heavyset", "130 kg and soft: heavyset", heavy.buildWords());
        Body ripped;
        ripped.devCommand("weight 88");
        ripped.devCommand("muscle 0.9");
        check(ripped.buildWords().find("muscular") != std::string::npos, "88 kg and strong: muscular", ripped.buildWords());
    }

    // Hygiene: sweat and time make a smell; a shower takes it away.
    {
        Body b;
        check(b.smell() < 0.2f, "fresh: no smell", fmt("%.2f", b.smell()));
        b.devCommand("unwashed 120");
        check(b.smell() > 0.6f, "five days unwashed and sweaty: he reeks", fmt("%.2f", b.smell()));
        b.use(ItemId::Shower);
        check(b.smell() < 0.15f && b.takeWashed(), "a shower fixes it");
    }

    // A break left to heal on its own sets crooked and aches in the cold.
    {
        Body b;
        b.devCommand("oldbreak leg");
        Activity warm;
        warm.temperature = 24.0f;
        Activity cold;
        cold.temperature = -8.0f;
        cold.wet = true;
        auto soak = [&](const Activity& a) {
            for (int i = 0; i < int(2.0f * kSecondsPerGameHour * 60.0f); ++i)
                b.step(a, 1.0f / 60.0f);
            return b.oldInjuryAche();
        };
        const float w = soak(warm), c = soak(cold);
        check(c > w + 0.3f && b.effects().limp > 0.2f, "the old break aches and limps in cold rain", fmt("warm %.2f, cold %.2f", w, c));
        const std::string s = b.use(ItemId::Surgery);
        check(b.oldInjuries().empty() && !b.grooming().scars.empty(), "surgery fixes it (and leaves a scar)", s);
        int crooked = 0;
        for (int k = 0; k < 20; ++k) {
            Body u(uint64_t(k + 7));
            u.devCommand("break leg"); // never set
            live(u, 16);
            crooked += u.oldInjuries().empty() ? 0 : 1;
        }
        check(crooked >= 8 && crooked <= 20, "most untreated breaks heal badly", fmt("%.0f of 20", crooked));
        int setWell = 0;
        for (int k = 0; k < 20; ++k) {
            Body u(uint64_t(k + 7));
            u.devCommand("break leg");
            u.treat(true);
            live(u, 16);
            setWell += u.oldInjuries().empty() ? 1 : 0;
        }
        check(setWell == 20, "breaks set at the hospital heal straight");
    }

    // A black eye goes through a bruise's colours.
    {
        Body b;
        b.devCommand("blackeye");
        const Injury* eye = nullptr;
        for (const Injury& i : b.injuries())
            if (i.spot == BodySpot::Face)
                eye = &i;
        check(eye && bruiseStage(*eye) == BruiseStage::Fresh, "a fresh black eye is red");
        b.passTime(24.0f * 2.0f, false);
        for (const Injury& i : b.injuries())
            if (i.spot == BodySpot::Face)
                eye = &i;
        check(eye && bruiseStage(*eye) == BruiseStage::Purple, "two days on: purple");
    }

    // Saving keeps the new parts too.
    {
        Body b;
        b.use(ItemId::Haircut, findHairStyle("Buzz cut"));
        b.devCommand("oldbreak arm");
        b.devCommand("muscle 0.7");
        b.devCommand("unwashed 30");
        b.devCommand("blackeye");
        std::ostringstream out;
        b.save(out);
        Body c;
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line))
            c.loadLine(line);
        std::ostringstream again;
        c.save(again);
        check(out.str() == again.str() && c.oldInjuries().size() == 1 && std::fabs(c.muscle() - 0.7f) < 1e-3f &&
                  std::string(hairStyleTable()[size_t(c.grooming().hairStyle)].name) == "Buzz cut",
              "hair regions, old breaks, muscle and hygiene survive a save");
        Body old;
        old.loadLine("body groom 9 14 3 2");
        check(old.grooming().topCm() > 10.0f && old.grooming().beardMm() == 14.0f, "an old one-length save still loads");
    }

    // Dev menu cheats.
    {
        Body b;
        b.cheats.noInjuries = true;
        b.hurt(Body::Cause::Gunshot, 60.0f);
        b.hurt(Body::Cause::Fall, 30.0f);
        check(b.injuries().empty(), "no-injuries cheat: shots and falls leave nothing");
        Body c;
        c.cheats.infiniteStamina = c.cheats.maxCores = c.cheats.noSubstances = true;
        for (int i = 0; i < 4; ++i)
            c.use(ItemId::Beer);
        Activity run;
        run.sprinting = true;
        run.speed = 6.0f;
        for (int i = 0; i < 60 * 20; ++i) {
            c.step(run, 1.0f / 60.0f);
            c.applyCheats();
        }
        check(c.effects().canSprint && c.stamina() > 50.0f, "infinite stamina: 20 s of sprinting and still fresh", fmt("stamina %.0f", c.stamina()));
        check(c.core(Core::Health) >= 99.0f && c.level(Substance::Alcohol) == 0.0f, "max cores and no substances hold", fmt("health core %.0f", c.core(Core::Health)));
    }

    // Teo is tougher than anyone else (Resilience): no one-shot headshots,
    // fewer and milder broken bones, slower bleeding, drinks hit softer.
    {
        Body teo;
        const Resilience& r = teo.resilience;
        check(r.hitDamage(HitZone::Head, 17.0f) < 100.0f && r.hitDamage(HitZone::Head, 500.0f) <= r.maxSingleHit,
              "a headshot never kills Teo from full health", fmt("worst police headshot %.0f, cap %.0f", r.hitDamage(HitZone::Head, 17.0f), r.maxSingleHit));
        check(r.hitDamage(HitZone::Leg, 15.0f) < r.hitDamage(HitZone::Torso, 15.0f), "limb hits cost less than centre mass");
        const Resilience fragile = anyone();
        int teoBreaks = 0, anyBreaks = 0;
        float teoSev = 0.0f, anySev = 0.0f;
        for (int i = 0; i < 200; ++i) {
            Body a(uint64_t(1000 + i)), b(uint64_t(1000 + i));
            b.resilience = fragile;
            a.hurt(Body::Cause::Fall, 13.0f);
            b.hurt(Body::Cause::Fall, 13.0f);
            for (const Injury& j : a.injuries())
                if (j.kind == InjuryKind::BrokenLeg)
                    ++teoBreaks, teoSev += j.severity;
            for (const Injury& j : b.injuries())
                if (j.kind == InjuryKind::BrokenLeg)
                    ++anyBreaks, anySev += j.severity;
        }
        check(teoBreaks < anyBreaks * 0.7f, "a hard landing breaks Teo's leg less often", fmt("%.0f vs %.0f of 200", teoBreaks, anyBreaks));
        check(teoBreaks == 0 || teoSev / float(teoBreaks) < anySev / float(std::max(1, anyBreaks)), "and less badly");
        Body a(7), b(7);
        b.resilience = fragile;
        a.hurt(Body::Cause::Gunshot, 15.0f, HitZone::Torso);
        b.hurt(Body::Cause::Gunshot, 15.0f, HitZone::Torso);
        drainHealth(a), drainHealth(b);
        idle(a, 0.1f), idle(b, 0.1f);
        const float la = -drainHealth(a), lb = -drainHealth(b);
        check(la < lb * 0.7f, "Teo bleeds slower", fmt("%.1f vs %.1f health in 12 s", la, lb));
        Body c(9), d(9);
        d.resilience = fragile;
        for (int i = 0; i < 4; ++i)
            c.use(ItemId::Beer), d.use(ItemId::Beer);
        check(c.level(Substance::Alcohol) < d.level(Substance::Alcohol) * 0.75f, "four beers hit Teo softer",
              fmt("%.2f vs %.2f", c.level(Substance::Alcohol), d.level(Substance::Alcohol)));
        check(std::abs(c.dependence(Substance::Alcohol) - d.dependence(Substance::Alcohol)) < 1e-4f, "but are just as habit-forming");
        Body e(11);
        e.hurt(Body::Cause::Gunshot, 15.0f, HitZone::Head);
        check(e.has(InjuryKind::Concussion), "a headshot leaves him concussed, not dead");
    }

    // Tattoos come off instantly, and a full body swaps the oldest one.
    {
        Body b;
        b.use(ItemId::Tattoo, 0);
        b.use(ItemId::Tattoo, 1);
        const BodySpot first = b.grooming().tattoos.front().spot;
        b.use(ItemId::TattooRemoval, int(first));
        check(b.grooming().tattoos.size() == 1 && b.grooming().tattoos.front().spot != first, "tattoo removal: gone in one visit");
        for (int i = 0; i < 40; ++i)
            b.use(ItemId::Tattoo, i % 36);
        const size_t full = b.grooming().tattoos.size();
        const std::string said = b.use(ItemId::Tattoo, 2);
        check(b.grooming().tattoos.size() == full && b.grooming().tattoos.back().design == 2, "out of skin: the oldest is swapped for the new one", said);
    }

    // LB3 parlours: a spot and a size by order, fresh ink heals (and a swim can infect it), flash sets, saves.
    {
        const TattooOrder o = decodeTattooOption(tattooOption(findTattoo("Koi fish"), BodySpot::Back, InkSize::Large, 15));
        check(o.design == findTattoo("Koi fish") && o.spot == BodySpot::Back && o.size == InkSize::Large && o.tilt == 15.0f,
              "a parlour order packs design, spot, size and angle");
        const TattooOrder old = decodeTattooOption(3);
        check(old.design == 3 && old.spot == BodySpot::Count && old.size == InkSize::Medium, "old menu options still mean the next free spot");
        check(tattooTable().size() >= 49, "40+ designs on the flash wall", fmt("%.0f", double(tattooTable().size())));
        bool namesOk = true;
        for (size_t i = 0; i < tattooTable().size(); ++i)
            namesOk = namesOk && tattooDesigns()[i] == std::string(tattooTable()[i].name);
        check(namesOk && std::string(tattooDesigns()[6]) == "Barbed wire band", "the first nine keep their ids (old saves)");
        Body b;
        std::string said = b.use(ItemId::Tattoo, tattooOption(findTattoo("Teardrop"), BodySpot::Back, InkSize::Small));
        check(b.grooming().tattoos.empty() && said.find("won't sit right") != std::string::npos, "a teardrop only goes under the eye", said);
        said = b.use(ItemId::Tattoo, tattooOption(findTattoo("HOLD"), BodySpot::LeftKnuckles, InkSize::Medium));
        check(b.grooming().tattoos.size() == 1 && b.grooming().tattoos[0].spot == BodySpot::LeftKnuckles &&
                  b.grooming().tattoos[0].fresh(), "knuckle letters go on the knuckles, fresh", said);
        bool status = false;
        for (const Status& st : b.statuses())
            status = status || st.text.find("Fresh ink") != std::string::npos;
        check(status, "fresh ink shows on the status list");
        live(b, 4);
        check(!b.grooming().tattoos[0].fresh(), "fresh ink heals in three days");
        // A swim with fresh ink.
        Body w(21);
        w.use(ItemId::Tattoo, tattooOption(findTattoo("Swallow"), BodySpot::RightForearm, InkSize::Medium));
        Activity swim;
        swim.swimming = true;
        swim.speed = 1.0f;
        swim.wet = true;
        for (int i = 0, n = int(3.0f * kSecondsPerGameHour * 30.0f); i < n; ++i)
            w.step(swim, 1.0f / 30.0f);
        check(w.sickness(SicknessKind::Infection) > 0.05f, "a long swim with fresh ink infects it",
              fmt("%.2f", w.sickness(SicknessKind::Infection)));
        // A flash set's pieces land where it says.
        const FlashSet& sailor = flashSets()[0];
        Body f;
        for (const FlashSet::Piece& pc : sailor.pieces)
            f.use(ItemId::Tattoo, tattooOption(findTattoo(pc.design), pc.spot, pc.size));
        check(f.grooming().tattoos.size() == sailor.pieces.size() && flashSetPrice(sailor) > 0, "a flash set inks every piece",
              fmt("%.0f pieces, $%.0f", double(f.grooming().tattoos.size()), double(flashSetPrice(sailor))));
        bool fits = true;
        for (const FlashSet& set : flashSets())
            for (const FlashSet::Piece& pc : set.pieces)
                fits = fits && findTattoo(pc.design) >= 0 && tattooFits(findTattoo(pc.design), pc.spot);
        check(fits, "every flash set's pieces exist and fit their spots");
        // Save round trip keeps size, angle and age.
        Body s1;
        s1.use(ItemId::Tattoo, tattooOption(findTattoo("Peony"), BodySpot::Ribs, InkSize::Large, -15));
        std::ostringstream out;
        s1.save(out);
        Body s2;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);)
            s2.loadLine(line);
        const auto& t2 = s2.grooming().tattoos;
        check(t2.size() == 1 && t2[0].spot == BodySpot::Ribs && t2[0].size == 2 && t2[0].tilt == -15.0f && t2[0].fresh(),
              "saved ink comes back the same size, angle and freshness");
        Body s3;
        s3.loadLine("body tattoo 5 3");
        check(s3.grooming().tattoos.size() == 1 && !s3.grooming().tattoos[0].fresh() && s3.grooming().tattoos[0].size == 1,
              "an old save's tattoo loads healed and medium");
    }

    // LB4: piercings at the parlour, jewelry at the counter, healing, swaps, saves.
    {
        Body b;
        std::string said = b.use(ItemId::Jewel, jewelOption(JewelPiece::Septum, JewelMetal::Gold));
        check(b.grooming().jewels.empty() && said.find("goes through skin") != std::string::npos, "the jeweler won't pierce you", said);
        said = b.use(ItemId::Piercing, jewelOption(JewelPiece::Septum, JewelMetal::Silver));
        check(b.grooming().jewels.size() == 1 && b.grooming().jewels[0].fresh(), "a fresh septum piercing", said);
        bool status = false;
        for (const Status& st : b.statuses())
            status = status || st.text.find("Fresh piercing") != std::string::npos;
        check(status, "a fresh piercing shows on the status list");
        live(b, 3);
        check(!b.grooming().jewels[0].fresh(), "a piercing heals in two days");
        said = b.use(ItemId::Piercing, jewelOption(JewelPiece::Septum, JewelMetal::Gold));
        check(b.grooming().jewels.size() == 1 && b.grooming().jewels[0].metal == JewelMetal::Gold && !b.grooming().jewels[0].fresh() &&
                  said.find("no needle") != std::string::npos,
              "a healed hole takes new jewelry, no needle", said);
        b.use(ItemId::Jewel, jewelOption(JewelPiece::Watch, JewelMetal::Silver));
        said = b.use(ItemId::TakeOff, jewelOption(JewelPiece::Watch, JewelMetal::Silver));
        check(b.grooming().jewels.size() == 1 && b.grooming().stowed.size() == 1 && said.find("pocket") != std::string::npos,
              "taking off a watch pockets it", said);
        b.use(ItemId::Jewel, jewelOption(JewelPiece::CubanChain, JewelMetal::Gold));
        std::ostringstream out;
        b.save(out);
        Body c;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);)
            c.loadLine(line);
        check(c.grooming().jewels.size() == 2 && c.grooming().stowed.size() == 1 && c.grooming().stowed[0].piece == JewelPiece::Watch,
              "jewelry worn and pocketed comes back from a save", out.str().find("body jewelbox") != std::string::npos ? "ok" : "no line");
        // A swim with a fresh piercing.
        Body w(22);
        w.use(ItemId::Piercing, jewelOption(JewelPiece::LipRing, JewelMetal::Black));
        Activity swim;
        swim.swimming = true;
        swim.speed = 1.0f;
        swim.wet = true;
        for (int i = 0, n = int(3.0f * kSecondsPerGameHour * 30.0f); i < n; ++i)
            w.step(swim, 1.0f / 30.0f);
        check(w.sickness(SicknessKind::Infection) > 0.05f, "a long swim with a fresh piercing infects it",
              fmt("%.2f", w.sickness(SicknessKind::Infection)));
        bool prices = true;
        for (int p = 0; p < kJewelPieces; ++p)
            prices = prices && jewelPrice(JewelPiece(p), JewelMetal::Gold) > jewelPrice(JewelPiece(p), JewelMetal::Silver) &&
                     jewelPrice(JewelPiece(p), JewelMetal::Silver) > jewelPrice(JewelPiece(p), JewelMetal::Black);
        check(prices, "gold costs more than silver, silver more than black steel");
    }

    // LB2 barbers: hair colour from a bottle grows out from the roots and gets cut off; saves.
    {
        Body b;
        b.grooming().hair.fill(8.0f);
        std::string said = b.use(ItemId::HairDye, 2); // bleached blond
        check(b.grooming().dye == 2 && b.grooming().dyeGrownCm == 0.0f, "bleached blond at the barber", said);
        live(b, 3);
        check(b.grooming().dyeGrownCm > 1.5f && b.grooming().dyeGrownCm < 2.2f, "his own colour grows in at the roots, about 0.6 cm a day",
              fmt("%.2f", b.grooming().dyeGrownCm));
        std::ostringstream out;
        b.save(out);
        Body c;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);)
            c.loadLine(line);
        check(c.grooming().dye == 2 && std::fabs(c.grooming().dyeGrownCm - b.grooming().dyeGrownCm) < 0.01f, "the dye and its roots come back from a save");
        said = b.use(ItemId::Haircut, findHairStyle("Buzz cut"));
        check(b.grooming().dye == 0, "a buzz cut takes the dyed ends off", said);
        Body d;
        d.grooming().hair.fill(0.1f);
        said = d.use(ItemId::HairDye, 7);
        check(d.grooming().dye == 0 && said.find("Nothing up there") != std::string::npos, "no colouring a shaved head", said);
        check(hairDyeTable().size() >= 8 && hairDyeTable()[0].word[0] == 0, "eight or more colours, and his own");
    }

    // Every dev command is understood.
    {
        bool all = true;
        std::string bad;
        for (const char* cmd : Body::devCommandList()) {
            Body b;
            if (!b.devCommand(cmd)) {
                all = false;
                bad = cmd;
            }
        }
        check(all, "every listed dev command works", bad);
    }

    std::printf("%s (%d failed)\n", g_failed ? "SOME CHECKS FAILED" : "All body checks passed", g_failed);
    return g_failed ? 1 : 0;
}
