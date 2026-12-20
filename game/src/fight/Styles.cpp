#include "fight/Styles.h"

#include <algorithm>
#include <cstring>

namespace sandbox::fight {

namespace {

using L = Limb;
using T = Target;

// name, limb, target, windup, active, recovery, reach, damage, energy, push, stamina, lunge, spin, jump, knockdown, blade, grapple
const std::array<MoveInfo, kMoveCount> kMoves = {{
    {"Jab", L::LeadHand, T::Head, 0.10f, 0.08f, 0.16f, 1.05f, 4.0f, 0.22f, 22.0f, 3.0f, 0.12f},
    {"Cross", L::RearHand, T::Head, 0.15f, 0.08f, 0.22f, 1.10f, 7.0f, 0.45f, 38.0f, 5.0f, 0.18f},
    {"Lead hook", L::LeadHand, T::Head, 0.17f, 0.08f, 0.24f, 0.90f, 9.0f, 0.62f, 42.0f, 6.0f, 0.08f},
    {"Rear hook", L::RearHand, T::Head, 0.21f, 0.08f, 0.28f, 0.90f, 10.0f, 0.70f, 48.0f, 7.0f, 0.10f},
    {"Lead uppercut", L::LeadHand, T::Head, 0.16f, 0.08f, 0.24f, 0.80f, 9.0f, 0.66f, 40.0f, 6.0f, 0.10f},
    {"Rear uppercut", L::RearHand, T::Head, 0.20f, 0.08f, 0.28f, 0.80f, 11.0f, 0.78f, 52.0f, 7.0f, 0.12f},
    {"Overhand", L::RearHand, T::Head, 0.28f, 0.10f, 0.34f, 1.10f, 13.0f, 0.88f, 60.0f, 9.0f, 0.30f},
    {"Body hook", L::LeadHand, T::Body, 0.18f, 0.08f, 0.26f, 0.85f, 8.0f, 0.55f, 46.0f, 6.0f, 0.10f},
    {"Chain punch", L::RearHand, T::Head, 0.07f, 0.06f, 0.10f, 0.95f, 3.0f, 0.16f, 16.0f, 2.0f, 0.10f},
    {"Spinning backfist", L::RearHand, T::Head, 0.34f, 0.10f, 0.34f, 1.10f, 14.0f, 0.95f, 55.0f, 10.0f, 0.25f, true},
    {"Superman punch", L::RearHand, T::Head, 0.36f, 0.10f, 0.36f, 1.25f, 15.0f, 1.00f, 70.0f, 12.0f, 1.10f, false, true},
    {"Elbow", L::RearElbow, T::Head, 0.16f, 0.07f, 0.26f, 0.70f, 11.0f, 0.80f, 40.0f, 6.0f, 0.12f},
    {"Spinning elbow", L::RearElbow, T::Head, 0.30f, 0.08f, 0.32f, 0.80f, 16.0f, 1.10f, 55.0f, 10.0f, 0.20f, true},
    {"Knee", L::RearKnee, T::Body, 0.18f, 0.08f, 0.26f, 0.70f, 10.0f, 0.75f, 70.0f, 7.0f, 0.06f},
    {"Flying knee", L::RearKnee, T::Head, 0.34f, 0.12f, 0.40f, 1.20f, 18.0f, 1.25f, 95.0f, 14.0f, 1.20f, false, true},
    {"Headbutt", L::Head, T::Head, 0.18f, 0.07f, 0.30f, 0.60f, 12.0f, 0.85f, 45.0f, 6.0f, 0.10f},
    {"Teep", L::LeadFoot, T::Body, 0.20f, 0.10f, 0.30f, 1.35f, 6.0f, 0.35f, 120.0f, 8.0f, 0.05f},
    {"Front kick", L::RearFoot, T::Body, 0.24f, 0.10f, 0.34f, 1.35f, 9.0f, 0.55f, 105.0f, 9.0f, 0.10f},
    {"Low kick", L::RearFoot, T::Legs, 0.24f, 0.10f, 0.32f, 1.10f, 8.0f, 0.70f, 60.0f, 8.0f, 0.05f},
    {"Body kick", L::RearFoot, T::Body, 0.30f, 0.10f, 0.38f, 1.25f, 12.0f, 0.85f, 90.0f, 11.0f, 0.08f},
    {"Head kick", L::RearFoot, T::Head, 0.36f, 0.10f, 0.44f, 1.30f, 18.0f, 1.30f, 95.0f, 14.0f, 0.08f, false, false, false},
    {"Spinning back kick", L::RearFoot, T::Body, 0.38f, 0.10f, 0.44f, 1.40f, 16.0f, 1.00f, 150.0f, 14.0f, 0.10f, true},
    {"Axe kick", L::LeadFoot, T::Head, 0.40f, 0.10f, 0.44f, 1.15f, 15.0f, 1.10f, 70.0f, 13.0f, 0.10f},
    {"Tornado kick", L::RearFoot, T::Head, 0.46f, 0.12f, 0.50f, 1.35f, 20.0f, 1.40f, 110.0f, 18.0f, 0.40f, true, true},
    {"Groin kick", L::RearFoot, T::Body, 0.16f, 0.08f, 0.26f, 1.05f, 10.0f, 0.60f, 40.0f, 6.0f, 0.06f},
    {"Foot sweep", L::LeadFoot, T::Legs, 0.20f, 0.10f, 0.30f, 1.00f, 3.0f, 0.15f, 80.0f, 7.0f, 0.10f, false, false, true},
    {"Meia lua", L::RearFoot, T::Head, 0.42f, 0.12f, 0.46f, 1.35f, 16.0f, 1.15f, 100.0f, 15.0f, 0.10f, true},
    {"Shove", L::Body, T::Body, 0.14f, 0.10f, 0.30f, 1.00f, 0.0f, 0.0f, 150.0f, 5.0f, 0.15f},
    {"Bat swing", L::Weapon, T::Head, 0.30f, 0.12f, 0.36f, 1.55f, 22.0f, 1.60f, 120.0f, 10.0f, 0.15f},
    {"Bat backhand", L::Weapon, T::Body, 0.28f, 0.12f, 0.34f, 1.50f, 18.0f, 1.30f, 110.0f, 10.0f, 0.10f},
    {"Bat overhead", L::Weapon, T::Head, 0.42f, 0.12f, 0.46f, 1.45f, 30.0f, 2.20f, 140.0f, 14.0f, 0.15f, false, false, true},
    {"Knife slash", L::Weapon, T::Body, 0.14f, 0.08f, 0.20f, 1.05f, 14.0f, 0.70f, 20.0f, 5.0f, 0.12f, false, false, false, true},
    {"Knife stab", L::Weapon, T::Body, 0.18f, 0.08f, 0.26f, 1.00f, 22.0f, 1.10f, 25.0f, 6.0f, 0.20f, false, false, false, true},
    {"Knife backhand", L::Weapon, T::Head, 0.16f, 0.08f, 0.22f, 1.00f, 16.0f, 0.85f, 20.0f, 5.0f, 0.10f, false, false, false, true},
    {"Pistol whip", L::Weapon, T::Head, 0.22f, 0.08f, 0.30f, 0.95f, 12.0f, 0.90f, 45.0f, 6.0f, 0.15f},
    {"Hip throw", L::Body, T::Body, 0.45f, 0.15f, 0.45f, 0.90f, 14.0f, 0.70f, 140.0f, 14.0f, 0.0f, false, false, true, false, true},
    {"Double-leg takedown", L::Body, T::Legs, 0.30f, 0.15f, 0.40f, 1.40f, 10.0f, 0.55f, 170.0f, 16.0f, 1.10f, false, false, true, false, true},
    {"Suplex", L::Body, T::Body, 0.55f, 0.15f, 0.55f, 0.90f, 22.0f, 1.40f, 160.0f, 20.0f, 0.0f, false, false, true, false, true},
    {"Trip", L::LeadFoot, T::Legs, 0.30f, 0.12f, 0.36f, 0.90f, 8.0f, 0.40f, 110.0f, 10.0f, 0.0f, false, false, true, false, true},
    {"Ground punch", L::RearHand, T::Head, 0.18f, 0.08f, 0.22f, 1.20f, 9.0f, 0.70f, 25.0f, 5.0f, 0.0f, false, false, false, false, true},
    {"Rear-naked choke", L::Body, T::Head, 2.80f, 0.20f, 0.40f, 1.20f, 30.0f, 0.0f, 0.0f, 20.0f, 0.0f, false, false, false, false, true},
    {"Armbar", L::Body, T::Body, 1.80f, 0.20f, 0.50f, 1.20f, 20.0f, 0.0f, 0.0f, 16.0f, 0.0f, false, false, false, false, true},
}};

using M = MoveId;

std::vector<StyleInfo> makeStyles()
{
    std::vector<StyleInfo> s(kStyleCount);
    // --- Street: no training, all heart. Wild swings, a kick where it hurts.
    s[size_t(StyleId::Street)] = {"Street", "No rules, no rounds. Swing first, swing big",
        {{"Jab", "L", {M::Jab}},
         {"Jab, haymaker", "LL", {M::Jab, M::Overhand}},
         {"Jab, haymaker, hook", "LLL", {M::Jab, M::Overhand, M::RearHook}},
         {"Cheap shot", "K", {M::GroinKick}},
         {"Cheap shot, headbutt", "KK", {M::GroinKick, M::Headbutt}},
         {"Bar-room special", "LLK", {M::Jab, M::Overhand, M::Headbutt}}},
        M::Overhand, M::Headbutt, M::Trip, M::GroundPunch, M::GroundPunch, 0.92f, 1.05f, 0.9f, 0.75f, 0.8f, 0.55f, true};
    // --- Boxing: the best hands there are; no kicks, so K throws power shots.
    s[size_t(StyleId::Boxing)] = {"Boxing", "Sweet science. Fast hands, slick head movement",
        {{"Jab", "L", {M::Jab}},
         {"One-two", "LL", {M::Jab, M::Cross}},
         {"One-two-hook", "LLL", {M::Jab, M::Cross, M::LeadHook}},
         {"One-two-hook-cross", "LLLL", {M::Jab, M::Cross, M::LeadHook, M::Cross}},
         {"Five-punch combo", "LLLLL", {M::Jab, M::Cross, M::LeadHook, M::Cross, M::RearUppercut}},
         {"Liver shot", "K", {M::BodyHook}},
         {"Body-head", "KK", {M::BodyHook, M::LeadHook}},
         {"Dig and come up", "KKK", {M::BodyHook, M::LeadHook, M::RearUppercut}},
         {"Double jab, overhand", "LLK", {M::Jab, M::Jab, M::Overhand}}},
        M::Overhand, M::RearUppercut, M::Shove, M::GroundPunch, M::GroundPunch, 1.18f, 1.25f, 0.6f, 1.25f, 0.7f, 0.6f, false};
    // --- Muay Thai: the art of eight limbs. Teeps, kicks, elbows and the plum clinch.
    s[size_t(StyleId::MuayThai)] = {"Muay Thai", "Eight limbs. Shins like baseball bats",
        {{"Jab", "L", {M::Jab}},
         {"Jab, cross", "LL", {M::Jab, M::Cross}},
         {"Jab, cross, elbow", "LLL", {M::Jab, M::Cross, M::Elbow}},
         {"Elbow storm", "LLLL", {M::Jab, M::Cross, M::Elbow, M::SpinningElbow}},
         {"Teep", "K", {M::Teep}},
         {"Teep, body kick", "KK", {M::Teep, M::BodyKick}},
         {"Teep, kick, kick", "KKK", {M::Teep, M::BodyKick, M::HeadKick}},
         {"Jab, cross, body kick", "LLK", {M::Jab, M::Cross, M::BodyKick}},
         {"Cross, head kick", "LK", {M::Cross, M::HeadKick}}},
        M::FlyingKnee, M::ClinchKnee, M::Trip, M::GroundPunch, M::GroundPunch, 1.0f, 1.0f, 1.3f, 1.05f, 1.0f, 0.7f, false};
    // --- Kickboxing (Dutch style): punches that set up hard round kicks.
    s[size_t(StyleId::Kickboxing)] = {"Kickboxing", "Dutch drills. Hands set up the shins",
        {{"Jab", "L", {M::Jab}},
         {"One-two", "LL", {M::Jab, M::Cross}},
         {"One-two-hook", "LLL", {M::Jab, M::Cross, M::LeadHook}},
         {"Low kick", "K", {M::LowKick}},
         {"Low kick, high kick", "KK", {M::LowKick, M::HeadKick}},
         {"Dutch drill", "LLLK", {M::Jab, M::Cross, M::LeadHook, M::LowKick}},
         {"One-two, low kick", "LLK", {M::Jab, M::Cross, M::LowKick}},
         {"Jab, body kick", "LK", {M::Jab, M::BodyKick}}},
        M::SupermanPunch, M::ClinchKnee, M::Shove, M::GroundPunch, M::GroundPunch, 1.05f, 1.05f, 1.2f, 1.0f, 0.9f, 0.65f, false};
    // --- Krav Maga: end it fast. Groin, eyes, elbows, knees, and the best disarms.
    s[size_t(StyleId::KravMaga)] = {"Krav Maga", "End it now. Groin, elbows, knees, take the gun",
        {{"Straight punch", "L", {M::Jab}},
         {"Burst", "LL", {M::Jab, M::Cross}},
         {"Burst, elbow", "LLL", {M::Jab, M::Cross, M::Elbow}},
         {"Groin kick", "K", {M::GroinKick}},
         {"Groin kick, knee", "KK", {M::GroinKick, M::ClinchKnee}},
         {"Groin, knee, elbow", "KKL", {M::GroinKick, M::ClinchKnee, M::Elbow}},
         {"Burst, groin kick", "LLK", {M::Jab, M::Cross, M::GroinKick}}},
        M::Elbow, M::ClinchKnee, M::HipThrow, M::GroundPunch, M::GroundPunch, 1.12f, 1.05f, 1.05f, 1.15f, 1.1f, 0.95f, true};
    // --- Brazilian jiu-jitsu: get it to the ground and finish it there.
    s[size_t(StyleId::Bjj)] = {"Brazilian Jiu-Jitsu", "Pull them down, choke them out",
        {{"Jab", "L", {M::Jab}},
         {"Jab, cross", "LL", {M::Jab, M::Cross}},
         {"Push kick", "K", {M::FrontKick}},
         {"Low kick, shoot", "KK", {M::LowKick, M::DoubleLeg}},
         {"Jab, shoot", "LK", {M::Jab, M::DoubleLeg}}},
        M::DoubleLeg, M::ClinchKnee, M::Trip, M::GroundPunch, M::Choke, 1.0f, 0.85f, 0.85f, 1.1f, 1.6f, 0.75f, true};
    // --- Wrestling: double legs and suplexes.
    s[size_t(StyleId::Wrestling)] = {"Wrestling", "Shoot, lift, slam. Repeat",
        {{"Jab", "L", {M::Jab}},
         {"Jab, overhand", "LL", {M::Jab, M::Overhand}},
         {"Knee", "K", {M::ClinchKnee}},
         {"Level change", "LK", {M::Jab, M::DoubleLeg}},
         {"Double-leg", "KK", {M::ClinchKnee, M::DoubleLeg}}},
        M::DoubleLeg, M::ClinchKnee, M::Suplex, M::GroundPunch, M::GroundPunch, 1.0f, 1.0f, 0.85f, 1.0f, 1.5f, 0.7f, true};
    // --- Judo: off-balance them, then the floor does the damage.
    s[size_t(StyleId::Judo)] = {"Judo", "The gentle way. The floor hits hard",
        {{"Jab", "L", {M::Jab}},
         {"Jab, cross", "LL", {M::Jab, M::Cross}},
         {"Foot sweep", "K", {M::FootSweep}},
         {"Sweep, sweep", "KK", {M::FootSweep, M::FootSweep}}},
        M::Shove, M::ClinchKnee, M::HipThrow, M::GroundPunch, M::Armbar, 1.0f, 0.85f, 0.85f, 1.1f, 1.6f, 0.75f, true};
    // --- Taekwondo: the fanciest feet on the island.
    s[size_t(StyleId::Taekwondo)] = {"Taekwondo", "Fancy feet. Spinning, jumping, head-hunting",
        {{"Jab", "L", {M::Jab}},
         {"Jab, cross", "LL", {M::Jab, M::Cross}},
         {"Front kick", "K", {M::FrontKick}},
         {"Front kick, roundhouse", "KK", {M::FrontKick, M::HeadKick}},
         {"Front, round, spin", "KKK", {M::FrontKick, M::HeadKick, M::SpinningBackKick}},
         {"Axe to the head", "KKKK", {M::FrontKick, M::HeadKick, M::SpinningBackKick, M::AxeKick}},
         {"Jab, tornado", "LK", {M::Jab, M::TornadoKick}}},
        M::TornadoKick, M::ClinchKnee, M::Shove, M::GroundPunch, M::GroundPunch, 1.05f, 0.85f, 1.35f, 0.9f, 0.7f, 0.6f, false};
    // --- Karate (full contact): straight lines, big reverse punches, round kicks.
    s[size_t(StyleId::Karate)] = {"Karate", "One strike, one finish. Kiai!",
        {{"Lunge punch", "L", {M::Jab}},
         {"Reverse punch", "LL", {M::Jab, M::Cross}},
         {"Reverse punch, uppercut", "LLL", {M::Jab, M::Cross, M::RearUppercut}},
         {"Front kick", "K", {M::FrontKick}},
         {"Front kick, round kick", "KK", {M::FrontKick, M::BodyKick}},
         {"Punch, punch, head kick", "LLK", {M::Jab, M::Cross, M::HeadKick}}},
        M::SpinningBackfist, M::ClinchKnee, M::FootSweep, M::GroundPunch, M::GroundPunch, 1.08f, 1.1f, 1.15f, 1.1f, 0.8f, 0.7f, false};
    // --- Wing Chun: centreline chain punches, close and fast.
    s[size_t(StyleId::WingChun)] = {"Wing Chun", "Own the centreline. A hundred punches a breath",
        {{"Straight blast", "L", {M::ChainPunch}},
         {"Straight blast", "LL", {M::ChainPunch, M::ChainPunch}},
         {"Straight blast", "LLL", {M::ChainPunch, M::ChainPunch, M::ChainPunch}},
         {"Straight blast", "LLLL", {M::ChainPunch, M::ChainPunch, M::ChainPunch, M::ChainPunch}},
         {"Straight blast, elbow", "LLLLL", {M::ChainPunch, M::ChainPunch, M::ChainPunch, M::ChainPunch, M::Elbow}},
         {"Low front kick", "K", {M::LowKick}},
         {"Kick, blast", "KL", {M::LowKick, M::ChainPunch}}},
        M::ChainPunch, M::Elbow, M::Shove, M::GroundPunch, M::GroundPunch, 1.25f, 0.95f, 0.85f, 1.3f, 0.8f, 0.8f, false};
    // --- Capoeira: dance, spin, and a heel from nowhere.
    s[size_t(StyleId::Capoeira)] = {"Capoeira", "Ginga. Half-moons, cartwheels, heels from nowhere",
        {{"Jab", "L", {M::Jab}},
         {"Spinning backfist", "LL", {M::Jab, M::SpinningBackfist}},
         {"Meia lua", "K", {M::MeiaLua}},
         {"Meia lua, armada", "KK", {M::MeiaLua, M::SpinningBackKick}},
         {"Roda", "KKK", {M::MeiaLua, M::SpinningBackKick, M::TornadoKick}},
         {"Rasteira", "LK", {M::Jab, M::FootSweep}}},
        M::TornadoKick, M::Headbutt, M::FootSweep, M::GroundPunch, M::GroundPunch, 0.95f, 0.8f, 1.3f, 0.8f, 0.8f, 0.55f, false};
    // --- Sambo: Russian throws and leg locks with strikes.
    s[size_t(StyleId::Sambo)] = {"Sambo", "Strikes, throws, locks. Built for the cold",
        {{"Jab", "L", {M::Jab}},
         {"One-two", "LL", {M::Jab, M::Cross}},
         {"One-two, hook", "LLL", {M::Jab, M::Cross, M::RearHook}},
         {"Low kick", "K", {M::LowKick}},
         {"Low kick, shoot", "KK", {M::LowKick, M::DoubleLeg}}},
        M::DoubleLeg, M::ClinchKnee, M::HipThrow, M::GroundPunch, M::Armbar, 1.0f, 1.0f, 1.0f, 1.0f, 1.45f, 0.75f, true};
    // --- MMA: a bit of everything (Teo's default).
    s[size_t(StyleId::Mma)] = {"MMA", "A bit of everything. Strike, shoot, ground and pound",
        {{"Jab", "L", {M::Jab}},
         {"One-two", "LL", {M::Jab, M::Cross}},
         {"One-two-hook", "LLL", {M::Jab, M::Cross, M::LeadHook}},
         {"One-two-hook-uppercut", "LLLL", {M::Jab, M::Cross, M::LeadHook, M::RearUppercut}},
         {"Low kick", "K", {M::LowKick}},
         {"Low kick, head kick", "KK", {M::LowKick, M::HeadKick}},
         {"One-two, body kick", "LLK", {M::Jab, M::Cross, M::BodyKick}},
         {"Hook, head kick", "LLLK", {M::Jab, M::Cross, M::LeadHook, M::HeadKick}},
         {"Jab, shoot", "LK", {M::Jab, M::DoubleLeg}}},
        M::SupermanPunch, M::ClinchKnee, M::DoubleLeg, M::GroundPunch, M::Choke, 1.05f, 1.05f, 1.05f, 1.05f, 1.2f, 0.75f, true};

    // Counters: what each art throws back when the other man's shot misses or is turned aside.
    auto counters = [&](StyleId id, MoveId counter, MoveId duck, MoveId caught, float sprawl, float catchKicks) {
        StyleInfo& st = s[size_t(id)];
        st.counter = counter;
        st.duckCounter = duck;
        st.catchCounter = caught;
        st.sprawl = sprawl;
        st.catchKicks = catchKicks;
    };
    counters(StyleId::Street, M::Overhand, M::RearHook, M::Shove, 0.6f, 0.3f);
    counters(StyleId::Boxing, M::Cross, M::LeadHook, M::Cross, 0.7f, 0.4f);            // pull counter, roll and hook
    counters(StyleId::MuayThai, M::Elbow, M::BodyKick, M::FootSweep, 0.9f, 1.0f);      // catch and dump is Muay Thai's
    counters(StyleId::Kickboxing, M::Cross, M::LowKick, M::LowKick, 0.8f, 0.8f);       // slip and chop the leg
    counters(StyleId::KravMaga, M::Elbow, M::GroinKick, M::GroinKick, 0.9f, 0.7f);
    counters(StyleId::Bjj, M::Jab, M::DoubleLeg, M::Trip, 1.4f, 0.8f);
    counters(StyleId::Wrestling, M::Jab, M::DoubleLeg, M::Trip, 1.7f, 0.8f);           // level change under it
    counters(StyleId::Judo, M::Jab, M::FootSweep, M::FootSweep, 1.3f, 0.8f);
    counters(StyleId::Taekwondo, M::SpinningBackKick, M::BodyKick, M::FrontKick, 0.6f, 0.4f);
    counters(StyleId::Karate, M::Cross, M::FootSweep, M::FootSweep, 0.8f, 0.6f);         // gyaku-zuki off the block
    counters(StyleId::WingChun, M::ChainPunch, M::ChainPunch, M::FrontKick, 0.7f, 0.5f);
    counters(StyleId::Capoeira, M::MeiaLua, M::FootSweep, M::FootSweep, 0.8f, 0.5f);   // rasteira from the esquiva
    counters(StyleId::Sambo, M::Cross, M::DoubleLeg, M::Trip, 1.5f, 0.9f);
    counters(StyleId::Mma, M::Cross, M::LeadHook, M::FootSweep, 1.3f, 0.9f);
    return s;
}

} // namespace

const MoveInfo& moveInfo(MoveId id) { return kMoves[size_t(std::clamp(int(id), 0, kMoveCount - 1))]; }

const StyleInfo& styleInfo(StyleId id)
{
    static const std::vector<StyleInfo> styles = makeStyles();
    return styles[size_t(std::clamp(int(id), 0, kStyleCount - 1))];
}

MoveId nextMove(StyleId style, std::string& presses, char press, bool& finisher, std::string& comboName)
{
    const StyleInfo& s = styleInfo(style);
    finisher = false;
    comboName.clear();
    for (int attempt = 0; attempt < 2; ++attempt) {
        const std::string want = (attempt == 0 ? presses : std::string()) + press;
        // The shortest combo that continues this chain decides the move (so
        // "LL" picks the one-two's cross even though "LLL" goes on to a hook).
        const Combo* best = nullptr;
        for (const Combo& c : s.combos) {
            const size_t n = std::strlen(c.presses);
            if (n < want.size() || std::strncmp(c.presses, want.c_str(), want.size()) != 0)
                continue;
            if (!best || n < std::strlen(best->presses))
                best = &c;
        }
        if (!best)
            continue;
        presses = want;
        const bool complete = std::strlen(best->presses) == want.size();
        // A named finisher: a complete combo of 3+ presses, or any 2-press combo that mixes strikes and kicks.
        finisher = complete && (want.size() >= 3 || (want.size() == 2 && want[0] != want[1]));
        if (complete)
            comboName = best->name;
        // Nothing longer continues it: the chain starts over next time.
        bool longer = false;
        for (const Combo& c : s.combos)
            if (std::strlen(c.presses) > want.size() && std::strncmp(c.presses, want.c_str(), want.size()) == 0)
                longer = true;
        const MoveId m = best->moves[want.size() - 1];
        if (!longer)
            presses.clear();
        return m;
    }
    presses.clear();
    return press == 'K' ? MoveId::FrontKick : MoveId::Jab;
}

} // namespace sandbox::fight
