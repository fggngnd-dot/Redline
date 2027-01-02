#include "aircraft/FlightModel.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::aircraft {

namespace {

constexpr float kKt = 0.514444f; // m/s per knot

float approach(float v, float target, float rate)
{
    return v < target ? std::min(target, v + rate) : std::max(target, v - rate);
}

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The high-lift numbers at a flap angle between detents.
FlightSpec::Detent detentAt(const FlightSpec& spec, float degrees)
{
    const auto& d = spec.detents;
    if (d.empty())
        return {};
    if (degrees <= float(d.front().degrees))
        return d.front();
    for (size_t i = 1; i < d.size(); ++i)
        if (degrees <= float(d[i].degrees)) {
            const float t = (degrees - float(d[i - 1].degrees)) / float(std::max(1, d[i].degrees - d[i - 1].degrees));
            FlightSpec::Detent r;
            r.degrees = int(degrees);
            r.dCL = d[i - 1].dCL + (d[i].dCL - d[i - 1].dCL) * t;
            r.dCD = d[i - 1].dCD + (d[i].dCD - d[i - 1].dCD) * t;
            r.CLmax = d[i - 1].CLmax + (d[i].CLmax - d[i - 1].CLmax) * t;
            r.dCm = d[i - 1].dCm + (d[i].dCm - d[i - 1].dCm) * t;
            return r;
        }
    return d.back();
}

} // namespace

const FlightSpec& solsticeFlight()
{
    static const FlightSpec s = [] {
        FlightSpec f;
        // Detents: flap angle, lift and drag added, the wing's max lift, pitch (flaps make it pitch down), and
        // the placard speeds of the 747-400 (flaps 1: 280 kt, 5: 260, 10: 240, 20: 230, 25: 205, 30: 180).
        f.detents = {
            {0, 0.0f, 0.0f, 1.45f, 0.0f, 999.0f},
            {1, 0.10f, 0.002f, 1.65f, -0.010f, 280.0f * kKt},  // slats out with flaps 1
            {5, 0.26f, 0.006f, 1.90f, -0.025f, 260.0f * kKt},
            {10, 0.40f, 0.011f, 2.05f, -0.040f, 240.0f * kKt},
            {20, 0.60f, 0.020f, 2.25f, -0.060f, 230.0f * kKt},
            {25, 0.74f, 0.034f, 2.40f, -0.075f, 205.0f * kKt},
            {30, 0.88f, 0.050f, 2.52f, -0.090f, 180.0f * kKt},
        };
        return f;
    }();
    return s;
}

const FlightSpec& leewardFlight()
{
    // The Leeward was studied from the 737-800 class of single-aisle airliner: 124.6 m^2 of wing on a 34.3 m
    // span (3.96 m mean chord), 79,000 kg at most, two 121 kN (27,300 lbf) turbofans, flaps 1, 2, 5, 10, 15, 25,
    // 30 and 40 with their placards (250, 250, 250, 210, 200, 190, 175, 162 kt), Vref about 140 kt at a typical
    // landing weight, 10-11 deg of pitch on the runway before the tail touches. No full set of its stability and
    // control derivatives is published: these are ESTIMATES, the 747's set (Roskam, the defaults above) taken to
    // this wing's aspect ratio (9.4) and tail volumes, tuned so it handles as pilots describe the type (a
    // nimbler roll than the 747 on ailerons and flight spoilers, a quick short-period). Inertias scaled from
    // the 747's by mass and size (an estimate).
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 124.6f;
        f.span = 34.3f;
        f.chord = 3.96f;
        f.mass = 62000.0f; // a typical landing weight: 150 aboard, fuel for an hour
        f.inertia = {1.33e6f, 3.75e6f, 4.9e6f};
        f.inertiaXZ = 0.08e6f;
        f.centreOfMass = {0.0f, -0.3f, 0.25f}; // 6% of the weight on the nosewheel (a mid-range centre of gravity)
        f.CL0 = 0.24f;
        f.CLalpha = 5.5f;
        f.CLq = 6.0f;
        f.CLadot = 2.4f;
        f.CLde = 0.36f;
        f.CLmax = 1.42f;
        f.CD0 = 0.020f;
        f.inducedK = 0.042f; // aspect ratio 9.4, span efficiency 0.8
        f.Cm0 = 0.02f;
        f.Cmalpha = -1.1f;
        f.Cmq = -22.0f;
        f.Cmadot = -6.0f;
        f.Cmde = -1.6f;
        f.CYbeta = -0.85f;
        f.CYdr = 0.18f;
        f.Clbeta = -0.15f;
        f.Clp = -0.42f;
        f.Clr = 0.14f;
        f.Clda = 0.045f;
        f.rollSpoilerCl = 0.022f;
        f.Cldr = 0.012f;
        f.Cnbeta = 0.16f;
        f.Cnp = -0.03f;
        f.Cnr = -0.26f;
        f.Cnda = 0.002f;
        f.Cndr = -0.10f;
        f.elevatorMax = 0.35f; // 20 deg
        f.aileronMax = 0.35f;  // 20 deg
        f.rudderMax = 0.45f;   // 26 deg
        f.detents = {
            {0, 0.0f, 0.0f, 1.42f, 0.0f, 999.0f},
            {1, 0.14f, 0.002f, 1.62f, -0.010f, 250.0f * kKt}, // slats out with flaps 1
            {2, 0.20f, 0.003f, 1.68f, -0.014f, 250.0f * kKt},
            {5, 0.34f, 0.006f, 1.82f, -0.024f, 250.0f * kKt},
            {10, 0.44f, 0.011f, 1.95f, -0.036f, 210.0f * kKt},
            {15, 0.52f, 0.016f, 2.05f, -0.046f, 200.0f * kKt},
            {25, 0.62f, 0.030f, 2.18f, -0.062f, 190.0f * kKt},
            {30, 0.72f, 0.042f, 2.26f, -0.072f, 175.0f * kKt},
            {40, 0.84f, 0.062f, 2.36f, -0.086f, 162.0f * kKt},
        };
        f.gearCD = 0.016f;
        f.gearMaxSpeed = 270.0f * kKt;
        f.spoilerCL = -0.55f;
        f.spoilerCD = 0.08f;
        f.engines = 2;
        f.thrust = 121400.0f;
        f.idleShare = 0.05f;
        f.reverseShare = 0.32f;
        f.spoolUp = 5.0f;
        f.spoolDown = 3.5f;
        f.brakeMu = 0.42f;
        f.rollingMu = 0.015f;
        f.tillerMax = 1.36f;      // 78 deg
        f.pedalSteerMax = 0.12f;  // 7 deg
        f.cruiseSpeed = 120.0f;
        f.tourHeight = 700.0f;
        return f;
    }();
    return s;
}

const FlightSpec& flurryFlight()
{
    // The Flurry was studied from the 76-seat regional jet class (the Embraer 175's size): 72.7 m^2 of wing on
    // 26 m of span (28.7 m over the winglets, 2.9 m mean chord), 38,800 kg at most, two 63 kN (14,200 lbf)
    // turbofans, flaps 1-5 and full with placards from 230 down to 165 kt, Vref about 125 kt at a typical
    // landing weight. As for the Leeward no full set of derivatives is published: these are ESTIMATES, the
    // Leeward's taken to this wing (aspect ratio 9.3) and its low tail; inertias scaled from the Leeward's by
    // mass and size (an estimate). Its detents carry the regional jets' degrees (7, 10, 20, 20, 20, 37: the
    // slats run further out at 4 and 5), drawn here as 7, 10, 15, 20, 25, 37.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 72.7f;
        f.span = 26.0f;
        f.chord = 2.9f;
        f.mass = 32000.0f; // a typical landing weight: 76 aboard, fuel for an hour
        f.inertia = {0.45e6f, 1.28e6f, 1.67e6f};
        f.inertiaXZ = 0.03e6f;
        f.centreOfMass = {0.0f, -0.3f, 1.2f}; // 7% of the weight on the nosewheel
        f.CL0 = 0.24f;
        f.CLalpha = 5.4f;
        f.CLq = 6.0f;
        f.CLadot = 2.4f;
        f.CLde = 0.38f;
        f.CLmax = 1.50f;
        f.CD0 = 0.021f;
        f.inducedK = 0.043f; // aspect ratio 9.3, span efficiency 0.8
        f.Cm0 = 0.02f;
        f.Cmalpha = -1.1f;
        f.Cmq = -22.0f;
        f.Cmadot = -6.0f;
        f.Cmde = -1.6f;
        f.CYbeta = -0.85f;
        f.CYdr = 0.18f;
        f.Clbeta = -0.15f;
        f.Clp = -0.44f;
        f.Clr = 0.14f;
        f.Clda = 0.050f;
        f.rollSpoilerCl = 0.022f;
        f.Cldr = 0.012f;
        f.Cnbeta = 0.16f;
        f.Cnp = -0.03f;
        f.Cnr = -0.26f;
        f.Cnda = 0.002f;
        f.Cndr = -0.10f;
        f.elevatorMax = 0.35f;
        f.aileronMax = 0.35f;
        f.rudderMax = 0.45f;
        f.detents = {
            {0, 0.0f, 0.0f, 1.50f, 0.0f, 999.0f},
            {7, 0.20f, 0.003f, 1.78f, -0.012f, 230.0f * kKt}, // flaps 1: slats out
            {10, 0.30f, 0.005f, 1.90f, -0.018f, 215.0f * kKt},
            {15, 0.42f, 0.008f, 2.02f, -0.026f, 200.0f * kKt},
            {20, 0.52f, 0.012f, 2.14f, -0.034f, 180.0f * kKt},
            {25, 0.60f, 0.020f, 2.26f, -0.044f, 180.0f * kKt},
            {37, 0.80f, 0.045f, 2.45f, -0.070f, 165.0f * kKt},
        };
        f.gearCD = 0.017f;
        f.gearMaxSpeed = 250.0f * kKt;
        f.spoilerCL = -0.55f;
        f.spoilerCD = 0.08f;
        f.engines = 2;
        f.thrust = 63200.0f;
        f.idleShare = 0.05f;
        f.reverseShare = 0.30f;
        f.spoolUp = 4.5f;
        f.spoolDown = 3.0f;
        f.brakeMu = 0.42f;
        f.rollingMu = 0.015f;
        f.tillerMax = 1.22f;      // 70 deg
        f.pedalSteerMax = 0.12f;  // 7 deg
        f.cruiseSpeed = 115.0f;
        f.tourHeight = 650.0f;
        return f;
    }();
    return s;
}

const FlightSpec& cloudbreakFlight()
{
    // The Cloudbreak was studied from the wide-body twin freighter class (the 767-300F's size, Boeing's airport
    // planning document D6-58328): 283.3 m^2 of wing on 47.6 m of span (6.98 m mean chord, aspect ratio 8),
    // 186,900 kg at most and 147,900 landing, two 273 kN (61,500 lbf) turbofans, flaps 1, 5, 15, 20, 25 and 30
    // (placards 250, 230, 200, 190, 180, 170 kt), Vref about 145 kt at a typical landing weight. As for the
    // Leeward no full set of derivatives is published: ESTIMATES, the Leeward's taken to this wing and tail;
    // inertias scaled from the Leeward's by mass and size (an estimate).
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 283.3f;
        f.span = 47.6f;
        f.chord = 6.98f;
        f.mass = 140000.0f; // a typical landing weight: 40 t of freight aboard, fuel for an hour
        f.inertia = {5.8e6f, 16.4e6f, 21.4e6f};
        f.inertiaXZ = 0.35e6f;
        f.centreOfMass = {0.0f, -0.5f, 1.9f}; // 7% of the weight on the nosewheel
        f.CL0 = 0.24f;
        f.CLalpha = 5.3f;
        f.CLq = 6.0f;
        f.CLadot = 2.4f;
        f.CLde = 0.35f;
        f.CLmax = 1.42f;
        f.CD0 = 0.020f;
        f.inducedK = 0.049f; // aspect ratio 8, span efficiency 0.8
        f.Cm0 = 0.02f;
        f.Cmalpha = -1.1f;
        f.Cmq = -22.0f;
        f.Cmadot = -6.0f;
        f.Cmde = -1.5f;
        f.CYbeta = -0.85f;
        f.CYdr = 0.18f;
        f.Clbeta = -0.16f;
        f.Clp = -0.38f;
        f.Clr = 0.14f;
        f.Clda = 0.058f;
        f.rollSpoilerCl = 0.022f;
        f.Cldr = 0.012f;
        f.Cnbeta = 0.16f;
        f.Cnp = -0.03f;
        f.Cnr = -0.26f;
        f.Cnda = 0.002f;
        f.Cndr = -0.10f;
        f.elevatorMax = 0.35f;
        f.aileronMax = 0.35f;
        f.rudderMax = 0.45f;
        f.detents = {
            {0, 0.0f, 0.0f, 1.42f, 0.0f, 999.0f},
            {1, 0.14f, 0.002f, 1.62f, -0.010f, 250.0f * kKt}, // slats out with flaps 1
            {5, 0.32f, 0.006f, 1.82f, -0.024f, 230.0f * kKt},
            {15, 0.50f, 0.014f, 2.02f, -0.044f, 200.0f * kKt},
            {20, 0.58f, 0.022f, 2.12f, -0.054f, 190.0f * kKt},
            {25, 0.68f, 0.034f, 2.22f, -0.066f, 180.0f * kKt},
            {30, 0.80f, 0.050f, 2.32f, -0.080f, 170.0f * kKt},
        };
        f.gearCD = 0.016f;
        f.gearMaxSpeed = 270.0f * kKt;
        f.spoilerCL = -0.55f;
        f.spoilerCD = 0.08f;
        f.engines = 2;
        f.thrust = 273000.0f;
        f.idleShare = 0.05f;
        f.reverseShare = 0.30f;
        f.spoolUp = 6.0f;
        f.spoolDown = 4.0f;
        f.brakeMu = 0.42f;
        f.rollingMu = 0.015f;
        f.tillerMax = 1.13f;      // 65 deg
        f.pedalSteerMax = 0.12f;  // 7 deg
        f.cruiseSpeed = 130.0f;
        f.tourHeight = 800.0f;
        return f;
    }();
    return s;
}

const FlightSpec& bramblingFlight()
{
    // The Brambling was studied from the 48-seat twin turboprop class (the ATR 42's size): 54.5 m^2 of high,
    // straight wing on 24.6 m of span (2.3 m chord, aspect ratio 11), 18,600 kg at most, two 1.8 MW (2,400 shp)
    // turboprops on six-blade propellers, flaps 15, 25 and 35 (placards 185, 170, 150 kt), Vref about 105 kt.
    // The derivatives are ESTIMATES (the Flurry's taken to a straight high wing and a T-tail); inertias scaled
    // from the Flurry's by mass and size.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 54.5f;
        f.span = 24.6f;
        f.chord = 2.3f;
        f.mass = 16000.0f; // a typical landing weight: 48 aboard, fuel for an hour
        f.inertia = {0.17e6f, 0.47e6f, 0.62e6f};
        f.inertiaXZ = 0.01e6f;
        f.centreOfMass = {0.0f, 0.0f, 1.18f}; // 8% of the weight on the nosewheel
        f.CL0 = 0.30f;
        f.CLalpha = 5.6f;
        f.CLq = 6.0f;
        f.CLadot = 2.2f;
        f.CLde = 0.40f;
        f.CLmax = 1.55f;
        f.CD0 = 0.025f;
        f.inducedK = 0.036f; // aspect ratio 11, span efficiency 0.8
        f.Cm0 = 0.02f;
        f.Cmalpha = -1.0f;
        f.Cmq = -20.0f;
        f.Cmadot = -6.0f;
        f.Cmde = -1.6f;
        f.CYbeta = -0.8f;
        f.CYdr = 0.18f;
        f.Clbeta = -0.10f; // (a high wing: more dihedral effect than its 2.5 deg of dihedral alone)
        f.Clp = -0.48f;
        f.Clr = 0.14f;
        f.Clda = 0.055f;
        f.rollSpoilerCl = 0.015f;
        f.Cldr = 0.012f;
        f.Cnbeta = 0.14f;
        f.Cnp = -0.04f;
        f.Cnr = -0.24f;
        f.Cnda = 0.002f;
        f.Cndr = -0.10f;
        f.elevatorMax = 0.40f;
        f.aileronMax = 0.30f;
        f.rudderMax = 0.45f;
        f.detents = {
            {0, 0.0f, 0.0f, 1.55f, 0.0f, 999.0f},
            {15, 0.62f, 0.010f, 2.05f, -0.030f, 185.0f * kKt},
            {25, 0.80f, 0.022f, 2.35f, -0.050f, 170.0f * kKt},
            {35, 0.95f, 0.040f, 2.55f, -0.070f, 150.0f * kKt},
        };
        f.gearCD = 0.018f;
        f.gearMaxSpeed = 170.0f * kKt;
        f.spoilerCL = -0.40f;
        f.spoilerCD = 0.05f;
        f.engines = 2;
        // Turboprops: the propeller's pull at full power standing, then what the engine's power can give.
        f.thrust = 34000.0f;
        f.propPower = 1.79e6f;
        f.propEfficiency = 0.82f;
        f.idleShare = 0.06f;
        f.reverseShare = 0.25f; // (the propellers go into reverse pitch)
        f.spoolUp = 3.0f;
        f.spoolDown = 2.0f;
        f.brakeMu = 0.42f;
        f.rollingMu = 0.015f;
        f.tillerMax = 1.05f;      // 60 deg
        f.pedalSteerMax = 0.12f;
        f.cruiseSpeed = 100.0f;
        f.tourHeight = 500.0f;
        return f;
    }();
    return s;
}

const FlightSpec& zephyrineFlight()
{
    // The Zephyrine was studied from the Learjet 45: 28.95 m^2 of wing on a 14.58 m span, 9,752 kg at most,
    // two 3,500 lbf (15.6 kN) TFE731-20 turbofans. Its stability and control derivatives are the Learjet 24's
    // (Roskam, "Airplane Flight Dynamics", as the UIUC/FlightGear linear model quotes them), the nearest
    // published set for this shape of aeroplane; the inertias are the 24's scaled to the 45's size and
    // weight (an estimate). Flaps 8, 20 and 40 with their placards (250, 200, 150 kt); Vref about 125 kt.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 28.95f;
        f.span = 14.58f;
        f.chord = 2.1f;
        f.mass = 8500.0f; // a light landing weight with four aboard
        f.inertia = {62.0e3f, 105.0e3f, 160.0e3f};
        f.inertiaXZ = 4.0e3f;
        f.centreOfMass = {0.0f, 0.0f, -0.88f}; // 8% of the weight on the nosewheel
        f.CL0 = 0.13f;
        f.CLalpha = 5.84f;
        f.CLq = 4.7f;
        f.CLadot = 2.2f;
        f.CLde = 0.46f;
        f.CLmax = 1.25f;
        f.CD0 = 0.0216f;
        f.inducedK = 0.054f; // aspect ratio 7.3, span efficiency 0.8
        f.Cm0 = 0.05f;
        f.Cmalpha = -0.64f;
        f.Cmq = -15.5f;
        f.Cmadot = -6.7f;
        f.Cmde = -1.24f;
        f.CYbeta = -0.73f;
        f.CYdr = 0.14f;
        f.Clbeta = -0.11f;
        f.Clp = -0.45f;
        f.Clr = 0.16f;
        f.Clda = 0.12f; // (the 24's 0.178 rolled it at 110 deg/s here; 0.12 gives the 45's ~70 deg/s, an estimate)
        f.Cldr = 0.019f;
        f.rollSpoilerCl = 0.0f; // ailerons only in roll (its spoilers are speed brakes and lift dumpers)
        f.Cnbeta = 0.127f;
        f.Cnp = -0.008f;
        f.Cnr = -0.2f;
        f.Cnda = 0.0f;
        f.Cndr = -0.074f;
        f.elevatorMax = 0.26f; // 15 deg
        f.aileronMax = 0.35f;  // 20 deg
        f.rudderMax = 0.44f;   // 25 deg
        f.detents = {
            {0, 0.0f, 0.0f, 1.25f, 0.0f, 999.0f},
            {8, 0.20f, 0.006f, 1.45f, -0.020f, 250.0f * kKt},
            {20, 0.42f, 0.020f, 1.65f, -0.045f, 200.0f * kKt},
            {40, 0.68f, 0.060f, 1.92f, -0.080f, 150.0f * kKt},
        };
        f.gearCD = 0.020f;
        f.gearMaxSpeed = 200.0f * kKt;
        f.spoilerCL = -0.50f;
        f.spoilerCD = 0.080f;
        f.engines = 2;
        f.thrust = 15570.0f;
        f.idleShare = 0.05f;
        f.reverseShare = 0.35f;
        f.spoolUp = 5.0f;
        f.spoolDown = 3.0f;
        f.brakeMu = 0.42f;
        f.rollingMu = 0.015f;
        f.tillerMax = 1.05f; // 60 deg
        f.pedalSteerMax = 0.14f;
        return f;
    }();
    return s;
}

const FlightSpec& whinchatFlight()
{
    // The Whinchat was studied from the Cessna 172S: 16.2 m^2 of wing on an 11.0 m span, 1,157 kg at most, a
    // 180 hp IO-360 on a 1.93 m fixed-pitch propeller, flaps 10, 20 and 30 (placards 110 and 85 kt), 124 kt flat
    // out, a 48 kt clean stall. Its stability and control derivatives and inertias are the Cessna 172's (Roskam,
    // "Airplane Flight Dynamics", as the UIUC/FlightGear linear model quotes them); the static thrust (2.4 kN)
    // is the usual figure for this engine and propeller.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 16.2f;
        f.span = 11.0f;
        f.chord = 1.49f;
        f.mass = 1050.0f; // two aboard, tanks half full
        f.inertia = {1285.0f, 1825.0f, 2667.0f};
        f.inertiaXZ = 0.0f;
        f.centreOfMass = {0.0f, -0.05f, 0.03f}; // near the thrust line, 15% of the weight on the nosewheel
        f.CL0 = 0.31f;
        f.CLalpha = 5.143f;
        f.CLq = 3.9f;
        f.CLadot = 1.7f;
        f.CLde = 0.43f;
        f.CLmax = 1.55f;
        f.CD0 = 0.031f;
        f.inducedK = 0.054f;
        f.Cm0 = -0.015f;
        f.Cmalpha = -0.89f;
        f.Cmq = -12.4f;
        f.Cmadot = -5.2f;
        f.Cmde = -1.28f;
        f.CYbeta = -0.31f;
        f.CYdr = 0.187f;
        f.Clbeta = -0.089f;
        f.Clp = -0.47f;
        f.Clr = 0.096f;
        f.Clda = 0.178f;
        f.Cldr = 0.0147f;
        f.rollSpoilerCl = 0.0f;
        f.Cnbeta = 0.065f;
        f.Cnp = -0.03f;
        f.Cnr = -0.099f;
        f.Cnda = 0.022f; // + is adverse yaw here (the old -0.053 had it yawing into the roll); 0.022 = Napolitano's flight-test 172 figure, Roskam's 0.053 slid it 28 deg
        f.Cndr = -0.0657f;
        f.elevatorMax = 0.45f; // 28 up, 23 down
        f.aileronMax = 0.31f;  // 20 up, 15 down
        f.rudderMax = 0.31f;   // 17.7 deg
        f.detents = {
            {0, 0.0f, 0.0f, 1.55f, 0.0f, 999.0f},
            {10, 0.25f, 0.010f, 1.75f, -0.030f, 110.0f * kKt},
            {20, 0.50f, 0.030f, 1.95f, -0.060f, 85.0f * kKt},
            {30, 0.70f, 0.060f, 2.10f, -0.090f, 85.0f * kKt},
        };
        f.fixedGear = true;
        f.gearCD = 0.0f;       // (in CD0: its wheels never go)
        f.gearMaxSpeed = 999.0f;
        f.spoilerCL = 0.0f;
        f.spoilerCD = 0.0f;
        f.engines = 1;
        f.thrust = 2400.0f;
        f.propPower = 134.0e3f;
        f.propEfficiency = 0.8f;
        f.idleShare = 0.12f;   // ~290 N at 700-800 rpm: it creeps on the level
        f.reverseShare = 0.0f;
        f.spoolUp = 1.5f;      // a piston engine: the throttle is the power
        f.spoolDown = 1.2f;
        f.brakeMu = 0.4f;
        f.rollingMu = 0.02f;
        f.tillerMax = 0.5f;    // (the nosewheel's 30 deg, with the toe brakes' help, on the A/D keys)
        f.pedalSteerMax = 0.17f;
        f.cruiseSpeed = 55.0f; // 107 kt
        f.tourHeight = 450.0f;
        return f;
    }();
    return s;
}

const FlightSpec& goldcrestFlight()
{
    // The Goldcrest was studied from the Extra 300L: 10.7 m^2 of symmetrical-section wing on an 8.0 m span, ~670 kg
    // empty and 870 kg with two aboard, a 300 hp AEIO-540 flat-six on a 2.0 m three-blade constant-speed propeller,
    // ailerons 30 deg each way, elevator 25, rudder 30, no flaps, a steerable tail wheel, +-10 g. Nobody publishes
    // its stability derivatives, so these are estimates: the lift slope from the wing's aspect ratio (6.0, with the
    // tail's share), inertias from Roskam's radii of gyration for a single, the roll damping and aileron power set
    // so full aileron rolls it ~350 deg/s at 135 kt (it is quoted at 400 deg/s), and near-neutral pitch stability
    // as aerobatic aircraft fly. The static thrust (4 kN) is the momentum figure for 224 kW on a 2 m disc at a
    // figure of merit of 0.55; top speed and climb come out at the published ~185 kt and ~3,000 ft/min.
    static const FlightSpec s = [] {
        FlightSpec f;
        f.wingArea = 10.7f;
        f.span = 8.0f;
        f.chord = 1.38f;
        f.mass = 870.0f;
        f.inertia = {860.0f, 1200.0f, 1880.0f};
        f.inertiaXZ = 0.0f;
        f.centreOfMass = {0.0f, -0.1f, 0.5f}; // behind the main wheels: 10% of the weight on the tail wheel
        f.CL0 = 0.2f;          // (a symmetrical section, a degree or two of incidence)
        f.CLalpha = 5.2f;
        f.CLq = 4.0f;
        f.CLadot = 1.5f;
        f.CLde = 0.42f;
        f.CLmax = 1.45f;
        f.CD0 = 0.028f;
        f.inducedK = 0.066f;
        f.Cm0 = 0.0f;
        f.Cmalpha = -0.55f;
        f.Cmq = -11.0f;
        f.Cmadot = -4.5f;
        f.Cmde = -1.35f;
        f.CYbeta = -0.4f;
        f.CYdr = 0.2f;
        f.Clbeta = -0.02f;     // no dihedral
        f.Clp = -0.48f;
        f.Clr = 0.06f;
        f.Clda = 0.45f;        // ailerons nearly the whole span, with spades
        f.Cldr = 0.01f;
        f.rollSpoilerCl = 0.0f;
        f.Cnbeta = 0.07f;
        f.Cnp = -0.02f;
        f.Cnr = -0.1f;
        f.Cnda = 0.003f;       // (the spades all but take out the adverse yaw: + is adverse here, the old -0.01 made it proverse)
        f.Cndr = -0.08f;
        f.elevatorMax = 0.436f; // 25 deg
        f.aileronMax = 0.52f;   // 30 deg
        f.rudderMax = 0.52f;    // 30 deg
        f.surfaceRate = 3.5f;   // a stick and cables: full aileron in a sixth of a second
        f.detents = {{0, 0.0f, 0.0f, 1.45f, 0.0f, 999.0f}}; // (no flaps)
        f.fixedGear = true;
        f.tailwheel = true;
        f.restPitch = 0.147f;   // 8.4 deg nose up on its three wheels
        f.gearCD = 0.0f;
        f.gearMaxSpeed = 999.0f;
        f.spoilerCL = 0.0f;
        f.spoilerCD = 0.0f;
        f.engines = 1;
        f.thrust = 4000.0f;
        f.propPower = 224.0e3f;
        f.propEfficiency = 0.8f;
        f.idleShare = 0.1f;
        f.reverseShare = 0.0f;
        f.spoolUp = 1.6f;
        f.spoolDown = 1.3f;
        f.brakeMu = 0.3f;       // (hard braking on a taildragger stands it on its nose)
        f.rollingMu = 0.02f;
        f.tillerMax = 0.61f;    // the tail wheel's 35 deg on the A/D keys
        f.pedalSteerMax = 0.25f;
        f.cruiseSpeed = 75.0f;  // 146 kt
        f.tourHeight = 500.0f;
        return f;
    }();
    return s;
}

float airDensity(float altitude)
{
    const float h = std::clamp(altitude, -500.0f, 20000.0f);
    if (h <= 11000.0f)
        return 1.225f * std::pow(1.0f - 2.25577e-5f * h, 4.25588f);
    return 0.36392f * std::exp(-(h - 11000.0f) / 6341.6f);
}

float speedOfSound(float altitude)
{
    const float t = 288.15f - 0.0065f * std::clamp(altitude, -500.0f, 11000.0f);
    return std::sqrt(1.4f * 287.05f * t);
}

void stepControls(const FlightSpec& spec, const FlightInput& in, FlightState& s, float dt)
{
    // Thrust levers: held keys move them (a full sweep in about 2.5 s), or straight to idle / take-off.
    s.throttleLever = std::clamp(s.throttleLever + in.throttle * dt * 0.4f, 0.0f, 1.0f);
    if (in.throttleIdle)
        s.throttleLever = 0.0f;
    if (in.throttleFull)
        s.throttleLever = 1.0f;
    // Reverse: only on the ground, levers at idle; the sleeves take about 2 s to travel.
    const bool wantReverse = in.reverse && s.onGround && s.throttleLever < 0.05f && spec.reverseShare > 0.0f; // (none on a piston single)
    s.reverse = approach(s.reverse, wantReverse ? 1.0f : 0.0f, dt / 2.0f);
    // Engines spool toward the lever (slower in reverse while the sleeves move).
    for (int e = 0; e < spec.engines && e < 4; ++e) {
        const float target = s.reverse > 0.9f && in.reverse ? 0.85f : s.reverse > 0.05f ? 0.0f : s.throttleLever;
        const float rate = dt / (target > s.n1[size_t(e)] ? spec.spoolUp : spec.spoolDown);
        // A jet's spool is slow off idle and quick near the top: an S-shaped run, here as a rate that grows.
        s.n1[size_t(e)] = approach(s.n1[size_t(e)], target, rate * (0.55f + 0.9f * s.n1[size_t(e)]));
        // (A fan: about 3,000 rpm flat out; a propeller: 700 rpm idling to 2,700.)
        const float spin = spec.propPower > 0.0f ? 73.0f + 210.0f * s.n1[size_t(e)] : 22.0f + 300.0f * s.n1[size_t(e)];
        s.fanAngle[size_t(e)] = std::fmod(s.fanAngle[size_t(e)] + dt * spin, 6.2831853f);
    }
    // A rocket burns its fuel as fast as its throttle asks.
    if (spec.rocketBurn > 0.0f && s.rocketUsed < spec.rocketBurn)
        s.rocketUsed = std::min(spec.rocketBurn, s.rocketUsed + dt * s.n1[0]);
    // Flaps: a detent per press; the flaps run at about 1.5 deg/s (flaps 0-30 in 20-odd s, as a 747's do).
    if (in.flaps != 0 && !spec.detents.empty())
        s.flapLever = std::clamp(s.flapLever + in.flaps, 0, int(spec.detents.size()) - 1);
    int lever = s.flapLever;
    // Load relief: too fast for the setting, the flaps come up a notch until it slows.
    s.overspeedFlaps = false;
    while (lever > 0 && s.airspeed > spec.detents[size_t(lever)].maxSpeed) {
        --lever;
        s.overspeedFlaps = true;
    }
    const float flapTarget = spec.detents.empty() ? 0.0f : float(spec.detents[size_t(lever)].degrees);
    s.flapDegrees = approach(s.flapDegrees, flapTarget, dt * 1.5f);
    s.slats = approach(s.slats, lever > 0 ? 1.0f : 0.0f, dt / 8.0f);
    // Gear: not up on the ground (the squat switch); doors open, legs travel ~10 s, doors close.
    if (in.gear && !(s.onGround && s.gearLeverDown) && !spec.fixedGear && !(spec.dropsGear && !s.gearLeverDown))
        s.gearLeverDown = !s.gearLeverDown;
    if (spec.dropsGear) {
        // Let go, the trolley falls away at once (no doors, no legs to fold); stopped on the ground a while, the
        // crew puts it back under.
        if (!s.gearLeverDown)
            s.gear = 0.0f;
        s.refit = !s.gearLeverDown && s.onGround && s.airspeed < 0.3f ? s.refit + dt : 0.0f;
        if (s.refit > 8.0f) {
            s.gearLeverDown = true;
            s.gear = 1.0f;
            s.refit = 0.0f;
        }
    }
    s.overspeedGear = s.airspeed > spec.gearMaxSpeed && s.gear > 0.01f;
    const float want = s.gearLeverDown ? 1.0f : 0.0f;
    if (std::abs(s.gear - want) > 1e-4f) {
        s.gearDoors = approach(s.gearDoors, 1.0f, dt / 2.0f);
        if (s.gearDoors >= 1.0f)
            s.gear = approach(s.gear, want, dt / 9.0f);
    } else {
        s.gearDoors = approach(s.gearDoors, 0.0f, dt / 2.0f); // shut behind the legs, up or down
    }
    // Speed brake / ground spoilers.
    if (in.spoilers) {
        if (s.onGround)
            s.groundSpoilersArmed = !s.groundSpoilersArmed;
        else
            s.speedBrake = !s.speedBrake;
    }
    float spoilerTarget = s.speedBrake ? 0.5f : 0.0f; // in flight the lever's flight detent: about half travel
    if (s.onGround && s.groundSpoilersArmed && s.throttleLever < 0.1f && s.airspeed > 20.0f)
        spoilerTarget = 1.0f; // touchdown with the levers back: all of them up
    s.spoilers = approach(s.spoilers, spoilerTarget, dt / 1.2f);
    // Primary controls: hydraulics move the surfaces at about 40 deg/s (a light aircraft's stick, quicker).
    const float rate = dt * spec.surfaceRate;
    // (Stored the usual way: trailing edge down positive, so pulling back is negative.)
    // (Less travel nose down than up, as on nearly every aircraft: the Goldcrest's 28 up, 23 down. With the same
    // both ways, W out of a spin shoved it to -60 deg of angle of attack: 01-01 PC check.)
    const float pitchIn = std::clamp(in.pitch, -1.0f, 1.0f);
    s.elevator = approach(s.elevator, -pitchIn * spec.elevatorMax * (pitchIn < 0.0f ? 0.8f : 1.0f), rate);
    const float roll = std::clamp(in.roll, -1.0f, 1.0f);
    s.aileronL = approach(s.aileronL, roll * spec.aileronMax, rate);
    s.aileronR = approach(s.aileronR, -roll * spec.aileronMax, rate);
    s.spoilerRollL = approach(s.spoilerRollL, std::max(0.0f, -roll - 0.1f) / 0.9f, rate * 2.0f);
    s.spoilerRollR = approach(s.spoilerRollR, std::max(0.0f, roll - 0.1f) / 0.9f, rate * 2.0f);
    s.rudder = approach(s.rudder, std::clamp(in.yaw, -1.0f, 1.0f) * spec.rudderMax, rate);
    // Nosewheel: the tiller at taxi speeds, the pedals' few degrees faster than that.
    const float tillerShare = 1.0f - smooth(8.0f, 30.0f, s.airspeed);
    const float steer = in.tiller * spec.tillerMax * tillerShare + std::clamp(in.yaw, -1.0f, 1.0f) * spec.pedalSteerMax;
    s.nosewheel = approach(s.nosewheel, s.gear > 0.99f ? steer : 0.0f, dt * 0.8f);
    if (in.parkingBrake)
        s.parkingBrake = !s.parkingBrake;
    s.brakes = std::max(std::clamp(in.brakes, 0.0f, 1.0f), s.parkingBrake ? 1.0f : 0.0f);
}

float totalThrust(const FlightSpec& spec, const FlightState& s, float airspeed, float altitude)
{
    const float rho = airDensity(altitude);
    const float mach = airspeed / speedOfSound(altitude);
    // Lapse with density and speed for a high-bypass turbofan: a common fit, T/T0 = sigma^0.7 (1 - 0.45 M + 0.2 M^2)
    // ... roughly 0.25 of take-off thrust at a Mach 0.85 cruise at 35,000 ft, as the real engines give.
    const float lapse = std::pow(rho / 1.225f, 0.7f) * std::max(0.2f, 1.0f - 0.45f * mach + 0.2f * mach * mach);
    float total = 0.0f;
    if (spec.propPower > 0.0f) {
        // A propeller: its static pull, a little less as it speeds up, and never more than the engine's power
        // through the propeller's efficiency can give (a normally aspirated engine loses power with the air).
        const float sigma = rho / 1.225f;
        for (int e = 0; e < spec.engines && e < 4; ++e) {
            // (At idle the propeller hardly pulls once there's air coming at it: its blades meet the oncoming
            // air at next to no angle, and from about 35 m/s it only windmills. With the static idle pull kept up
            // to any speed, a light aircraft at idle on a 3 deg approach gained speed all the way down.)
            const float idle = spec.idleShare * std::clamp(1.0f - airspeed / 35.0f, 0.0f, 1.0f);
            const float power = idle + (1.0f - idle) * s.n1[size_t(e)];
            const float pull = spec.thrust * power * sigma * std::max(0.3f, 1.0f - 0.25f * airspeed / 60.0f);
            const float most = spec.propEfficiency * spec.propPower * power * std::pow(sigma, 1.1f) / std::max(airspeed, 5.0f);
            float t = std::min(pull, most);
            // A turboprop's reverse: the blades go past flat into negative pitch and push the air forward (about
            // a quarter of the static pull at the reverse power the engines spool up to).
            if (s.reverse > 0.05f)
                t = -spec.thrust * spec.reverseShare * s.reverse * s.n1[size_t(e)] * sigma + t * (1.0f - s.reverse) * spec.idleShare;
            total += t;
        }
        return total;
    }
    if (spec.rocketBurn > 0.0f) // (its chamber's thrust: no air to breathe, nor any lapse)
        return s.rocketUsed < spec.rocketBurn ? spec.thrust * s.n1[0] * float(spec.engines) : 0.0f;
    for (int e = 0; e < spec.engines && e < 4; ++e) {
        const float n = s.n1[size_t(e)];
        const float share = spec.idleShare + (1.0f - spec.idleShare) * n * n * (0.6f + 0.4f * n) / 1.0f;
        float t = spec.thrust * lapse * share;
        if (s.reverse > 0.05f)
            t = -spec.thrust * spec.reverseShare * s.reverse * n * lapse + spec.thrust * spec.idleShare * (1.0f - s.reverse);
        total += t;
    }
    return total;
}

AeroForces aeroForces(const FlightSpec& spec, FlightState& s, const glm::quat& rot, const glm::vec3& velocity,
                      const glm::vec3& angularVelocity, const glm::vec3& wind, float altitude, float dt)
{
    AeroForces out;
    const glm::quat inv = glm::inverse(rot);
    const glm::vec3 va = inv * (velocity - wind);
    const glm::vec3 wa = inv * angularVelocity;
    // Body axes: x forward, y right, z down.
    const float u = va.z, vR = -va.x, wD = -va.y;
    const float p = wa.z, q = -wa.x, r = -wa.y;
    const float V = std::sqrt(u * u + vR * vR + wD * wD);
    const float rho = airDensity(altitude);
    s.airspeed = V;
    s.mach = V / speedOfSound(altitude);
    const float thrust = totalThrust(spec, s, V, altitude) * s.thrustLeft; // (a propeller torn off: its pull gone)
    glm::vec3 fBody(thrust, 0.0f, 0.0f), mBody(0.0f);
    if (V > 1.0f) {
        const float alpha = std::atan2(wD, std::max(std::abs(u), 1e-3f) * (u < 0.0f ? -1.0f : 1.0f));
        const float beta = std::asin(std::clamp(vR / V, -1.0f, 1.0f));
        float alphaDot = dt > 0.0f ? (alpha - s.alphaPrev) / dt : 0.0f;
        alphaDot = std::clamp(alphaDot, -1.0f, 1.0f);
        s.alphaPrev = alpha;
        s.alpha = alpha;
        s.beta = beta;
        const float qbar = 0.5f * rho * V * V;
        const float S = spec.wingArea, b = spec.span, c = spec.chord;
        const float cV = c / (2.0f * V), bV = b / (2.0f * V);
        // The rate damping is worked out a step at a time: on a big, light wing going slowly (the 1903 flyer's
        // 47 m2 and 338 kg at 10 m/s) one step's damping can more than stop a turn and flip it the other way,
        // every step after. Each axis's damping is held to what stops its turn in about one step.
        const float step = dt > 0.0f ? dt : 1.0f / 60.0f;
        const auto tame = [step](float damping, float inertia) {
            const float k = damping * step / std::max(inertia, 1.0f);
            return k > 0.7f ? 0.7f / k : 1.0f;
        };
        const float kPitch = tame(-(spec.Cmq + spec.Cmadot) * cV * qbar * S * c, spec.inertia.y);
        const float kRoll = tame(-spec.Clp * bV * qbar * S * b, spec.inertia.x);
        const float kYaw = tame(-spec.Cnr * bV * qbar * S * b, spec.inertia.z);
        // Ground effect: within a span of the ground the wingtip vortices are squashed and the induced drag falls,
        // by (16h/b)^2 / (1 + (16h/b)^2) (McCormick): about a fifth less a tenth of a span up. (How the 1903 flyer
        // flew at all: at ten feet.)
        const float hb = 16.0f * std::max(s.wingAgl, 0.1f) / std::max(b, 1.0f);
        const float groundEffect = hb * hb / (1.0f + hb * hb);
        const FlightSpec::Detent hl = detentAt(spec, s.flapDegrees);
        const float base = spec.CL0 + hl.dCL;
        const float clMax = hl.CLmax, clMin = -0.9f;
        // Lift from the angle of attack, with the stall: past max lift it falls off over ~10 deg, and far past
        // it the wing is a flat plate (lift 1.1 sin 2a).
        const float aStall = (clMax - base) / spec.CLalpha, aNeg = (clMin - base) / spec.CLalpha;
        float clA = base + spec.CLalpha * alpha;
        s.stalled = alpha > aStall;
        if (alpha > aStall)
            clA = clMax * (1.0f - 0.45f * smooth(0.0f, 0.18f, alpha - aStall));
        else if (alpha < aNeg)
            clA = clMin * (1.0f - 0.45f * smooth(0.0f, 0.18f, aNeg - alpha));
        const float plate = 1.1f * std::sin(2.0f * alpha);
        const float far = smooth(0.45f, 0.75f, std::abs(alpha));
        clA = clA * (1.0f - far) + plate * far;
        const float elev = s.elevator + s.pitchTrim;
        float CL = clA + spec.CLde * elev + (spec.CLq * q + spec.CLadot * alphaDot) * cV + spec.spoilerCL * s.spoilers;
        // Drag: parasite + induced + the high lift, gear and spoilers, sideslip, the stalled wing, and the
        // transonic rise past Mach 0.84.
        const float stallDrag = 1.7f * std::sin(alpha) * std::sin(alpha) * smooth(0.0f, 0.3f, std::abs(alpha) - aStall * 0.8f);
        const float machDrag = s.mach > 0.84f ? 1.5f * (s.mach - 0.84f) * (s.mach - 0.84f) * 10.0f : 0.0f;
        float CD = spec.CD0 + hl.dCD + spec.gearCD * s.gear + spec.gearCD * 0.4f * s.gearDoors + spec.spoilerCD * s.spoilers +
                   spec.inducedK * groundEffect * CL * CL + 0.35f * beta * beta + stallDrag + machDrag;
        const float CY = spec.CYbeta * beta - spec.CYdr * s.rudder;
        const float aileron = (s.aileronL - s.aileronR) * 0.5f; // + roll right
        // Past the stall the roll damping turns round: the wing going down meets the air at a still higher angle
        // and loses lift, the one coming up at a lower one and gains it, so a roll feeds itself (autorotation,
        // the root of a spin), and the yaw damping goes with the dead airflow. Deep past it, a flat plate
        // falling, it damps again.
        // It holds only while the roll is slow next to the airspeed: once the tips swing through the air at about
        // a fifth of the speed (p b / 2V), the going-down wing is in the dead air for good and the damping is back,
        // which is what holds a real spin to its steady turn a second or two.
        const float deep = smooth(0.0f, 0.06f, alpha - aStall) * (1.0f - smooth(0.35f, 0.6f, alpha - aStall)) *
                           (1.0f - smooth(0.1f, 0.25f, std::abs(p) * bV)) *
                           // (and only once it yaws round, 10-30 deg/s, as rudder yaws it: held straight with the
                           // stick back, a stall rocks the wings a little, it doesn't roll them 70 deg each way)
                           smooth(0.15f, 0.5f, std::abs(r));
        const float rollDamp = 1.0f - 1.6f * deep, yawDamp = 1.0f - 0.7f * deep;
        float Cl = spec.Clbeta * beta + (spec.Clp * kRoll * rollDamp * p + spec.Clr * r) * bV + spec.Clda * aileron / spec.aileronMax * 0.35f -
                   spec.Cldr * s.rudder + spec.rollSpoilerCl * (s.spoilerRollR - s.spoilerRollL);
        // A stalled wing loses its roll damping (one wing drops).
        if (s.stalled)
            Cl += (0.008f + 0.012f * std::clamp((spec.mass - 5000.0f) / 30000.0f, 0.0f, 1.0f)) * std::sin(alpha * 37.0f + beta * 11.0f); // (light: gentler)
        float Cm = spec.Cm0 + hl.dCm + spec.Cmalpha * alpha + spec.Cmde * elev + (spec.Cmq * q + spec.Cmadot * alphaDot) * cV * kPitch +
                   0.04f * s.spoilers;
        if (alpha > aStall) {
            Cm -= 0.6f * (alpha - aStall); // a swept wing's stall: the tail is still flying, the nose drops
            // And the tail in the stalled wing's wake: the elevator's pull fades, so full back stick holds the nose a
            // few degrees past the stall instead of hauling it to 45 deg (the Goldcrest pitched 50 up, then 50 down,
            // tumbling before any rudder: 12-31 PC check).
            // (Light aircraft: a heavy swept wing's stall is its own, the nose-drop above, and it breaks.)
            const float light = 1.0f - std::clamp((spec.mass - 5000.0f) / 30000.0f, 0.0f, 1.0f);
            Cm -= light * (spec.Cmde * std::min(elev, 0.0f) * 0.3f * smooth(0.0f, 0.12f, alpha - aStall) +
                           0.8f * smooth(0.0f, 0.2f, alpha - aStall) * (alpha - aStall));
        }
        else if (alpha < aNeg) {
            // The same the other way: past the wing's negative stall the nose comes back up and forward stick loses
            // its push, so W held out of a spin dives it out instead of tucking it under to -90 deg of angle of
            // attack (the Goldcrest did: -60 to -94, a second stall, out only 250 m up; 01-01 PC check).
            const float light = 1.0f - std::clamp((spec.mass - 5000.0f) / 30000.0f, 0.0f, 1.0f);
            Cm += 0.6f * (aNeg - alpha);
            Cm -= light * (spec.Cmde * std::max(elev, 0.0f) * 0.5f * smooth(0.0f, 0.12f, aNeg - alpha) -
                           0.8f * smooth(0.0f, 0.2f, aNeg - alpha) * (aNeg - alpha));
        }
        const float Cn = spec.Cnbeta * beta + (spec.Cnp * p + spec.Cnr * kYaw * yawDamp * r) * bV - spec.Cnda * aileron / spec.aileronMax * 0.35f +
                         (-spec.Cndr) * s.rudder;
        const float L = qbar * S * CL, D = qbar * S * CD;
        s.lift = L;
        const float ca = std::cos(alpha), sa = std::sin(alpha), cb = std::cos(beta);
        // Wind axes to body: drag against the airflow, lift square to it in the plane of symmetry.
        fBody.x += -D * ca * cb + L * sa;
        fBody.y += qbar * S * CY - D * std::sin(beta);
        fBody.z += -D * sa * cb - L * ca;
        mBody = {qbar * S * b * Cl, qbar * S * c * Cm, qbar * S * b * Cn};
    } else {
        s.alpha = s.beta = 0.0f;
        s.lift = 0.0f;
        s.stalled = false;
    }
    // The thrust line runs below the centre of mass: thrust pitches the nose up a little.
    mBody.y += thrust * spec.centreOfMass.y;
    // Body axes back to the aircraft frame (x left, y up, z forward), then to the world.
    const glm::vec3 fA(-fBody.y, -fBody.z, fBody.x);
    const glm::vec3 mA(-mBody.y, -mBody.z, mBody.x);
    out.force = rot * fA;
    out.torque = rot * mA;
    return out;
}

} // namespace sandbox::aircraft
