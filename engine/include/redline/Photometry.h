#pragma once
// Real light fixtures in the engine's light units (Unreal 5.9 study, U6
// "calibrated look"; GTA 6 reference: every street, sign and window lit by a
// believable fixture, so a night street mixes sodium orange, LED white and
// the odd green-tinged mercury lamp the way a real city does).
//
// A fixture is what a lighting catalogue lists: the lumens that leave the
// luminaire (not the bare lamp), and the light's colour as CIE 1931 xy
// chromaticity (from its correlated colour temperature, or measured for
// sources far off the blackbody line such as sodium and mercury).
//
// Colours are linear sRGB with luminance 1, white balanced like a camera set
// to kNightWhiteKelvin (between the tungsten and fluorescent settings
// photographers use for night streets): a 4,000 K LED reads white with a
// hint of cool, high-pressure sodium amber, low-pressure sodium deep
// yellow, mercury vapour green-blue.
//
// Brightness: a downward fixture's mean intensity below it is about
// lumens / (2 pi) candela; LocalLight::color is candela x
// kEngineUnitsPerCandela. The constant is set so a 70 W sodium post top
// (the city's old lantern lamps) gives the brightness the game has always
// used for them, so day and night exposure stay where the look was tuned.
// Sources: Lighting Research Center NLPIP street lighting reports, IES RP-8
// (local road ~4 lux average), lamp makers' data sheets (Philips, GE, Acuity).

#include <glm/vec3.hpp>

namespace redline::photometry {

constexpr float kNightWhiteKelvin = 3800.0f;
// Lamp colours are this saturated (1 = as a camera records them): at street
// lighting levels the eye is in mesopic vision and sees colour more weakly,
// so sodium reads amber rather than the pure yellow of a photo.
constexpr float kNightSaturation = 0.78f;
constexpr float kEngineUnitsPerCandela = 26.0f / 700.0f; // 70 W HPS post top: 4,400 lm out -> ~700 cd -> 26

// CIE 1931 xy of a blackbody (Planckian locus, Kim et al. 2002 cubic fits),
// 1667 K .. 25000 K (clamped).
glm::vec3 blackbodyXyY(float kelvin); // (x, y, 1)

// Linear sRGB, luminance 1, white balanced to kNightWhiteKelvin (or `white`).
glm::vec3 chromaticityToRgb(float x, float y, float whiteKelvin = kNightWhiteKelvin);
glm::vec3 kelvinToRgb(float kelvin, float whiteKelvin = kNightWhiteKelvin);

enum class Fixture {
    HpsPostTop70W,        // high-pressure sodium lantern, 2,000 K amber: the classic night street
    HpsCobra150W,         // high-pressure sodium cobra head on main roads
    LedPostTop3000K,      // warm LED retrofit in a lantern
    LedPostTop4000K,      // neutral LED: downtown's crisp white
    LedCobra4000K,        // LED cobra head (highway, arterial)
    CeramicMetalHalide,   // 3,000 K ceramic metal halide: plazas, downtown fronts
    MercuryVapour175W,    // old clear mercury: blue-green white, industrial back streets
    LowPressureSodium90W, // 589 nm near-monochrome yellow: yards and docks
    Incandescent60W,      // porch / bare bulb, 2,700 K
    FluorescentT8,        // shop and office tubes, 4,100 K cool white
    IncandescentPostTop,  // the street lamp before mercury: a 4,000-lumen series bulb in an opal globe
    GasFlatFlame,         // before electric street light (to the 1880s): a coal-gas flat flame in a glazed lantern
    Count
};

struct FixtureInfo {
    const char* name;
    float lumens;      // out of the luminaire
    float x, y;        // CIE 1931 chromaticity
    float kelvin;      // its correlated colour temperature (for labels)
    float watts;       // input power (for the city's light budget)
};

const FixtureInfo& fixtureInfo(Fixture f);
// Colour x brightness for LocalLight::color (engine units), at kNightSaturation.
glm::vec3 fixtureColor(Fixture f);
// Mean downward intensity (candela).
float fixtureCandela(Fixture f);
// How far the light should reach: where it falls to `minLux` straight on
// (no further than the light grid can afford), metres.
float fixtureRadius(Fixture f, float minLux = 1.5f, float maxRadius = 30.0f);

// Sodium lamps at the end of their life "cycle": they light, warm up from a
// dim pink to amber over a minute, overheat, go out, cool and start again.
// 0..1 brightness and its colour (linear, luminance 1: use in place of the
// fixture's colour) at `seconds`; each lamp its own `seed` so neighbours
// don't pulse together.
struct Cycling { float brightness; glm::vec3 color; };
Cycling sodiumCycling(float seconds, unsigned seed);

} // namespace redline::photometry
