#pragma once
// Winter S6: Teo feels the cold. A small heat balance of the body (in W per
// square metre of skin, as physiologists write it):
//
//   heat made    rest 58, walking ~140, running ~350 (and shivering adds up to 150)
//   heat lost    (34 C skin - the wind chill) through the clothes and the air
//                layer: 0.155 m^2 K/W per clo of clothing + 0.12 for the air;
//                wet clothes keep only ~30% of their insulation; in cold
//                water the loss is far greater (~7 W/m^2 per degree)
//   the balance  warms or cools the body (70 kg at 3.5 kJ/kg K over 1.9 m^2:
//                ~129 kJ per kelvin per m^2), shown as `chill`, degrees
//                below a normal 37 C core.
//
// Cold blood vessels clamp down (less loss) once chilled. Bare skin (hands
// and face) gets frostnip after the times Environment Canada gives for the
// wind chill: ~30 minutes at -28, 10 at -40, 5 at -48, 2 by -55.

namespace sandbox::weather {

struct ColdInput {
    float airC = 15.0f;      // the air
    float windMs = 0.0f;     // at head height
    float rainMmh = 0.0f, snowMmh = 0.0f;
    bool sheltered = false;  // indoors (heated)
    bool inCar = false;      // heater on
    bool swimming = false;
    float waterC = 15.0f;
    float speed = 0.0f;      // m/s on foot (how hard he's working)
    float clo = 0.9f;        // his clothes (a tee, jacket, jeans and trainers ~0.9 clo)
    bool gloves = false;
    // Summer S10: heat. How much water the air holds (0..1) and whether the
    // sun is on him (0..1: clear sky, high sun, not in the shade).
    float humidity = 0.6f;
    float sun = 0.0f;
};

struct ColdState {
    float chill = 0.0f;  // K below a normal core (0 fine, 1 cold and shivering hard, 2 hypothermic)
    float wet = 0.0f;    // 0 dry .. 1 soaked through
    float frost = 0.0f;  // bare skin: 1 = frostnip
    float shiver = 0.0f; // 0..1 how hard he shivers (for the look and his aim)
    // Summer S10: heat strain. `heat` = K above a normal core (1 = 38 C, heat
    // exhaustion; 2.5 = 39.5 C, heat stroke); `sweat` 0..1 how soaked in sweat
    // his skin is (the share of it the body needs wet to shed its heat).
    float heat = 0.0f;
    float sweat = 0.0f;
};

// Summer S10: the most heat (W/m^2) sweat can carry off the skin in this air
// (it can't evaporate into air that's already holding nearly as much water as
// the skin's film: humid heat is the dangerous kind), at `windMs`.
float maxEvaporation(float airC, float humidity, float windMs);

float windChillC(float airC, float windMs10);
// Minutes until bare skin freezes at this wind chill (very large: never).
float frostbiteMinutes(float windChill);
void stepCold(ColdState& s, const ColdInput& in, float dt);

} // namespace sandbox::weather
