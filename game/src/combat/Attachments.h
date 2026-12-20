#pragma once
// Gun attachments (gunplay G4d): what bolts onto a gun and what it does, from
// how the real parts work. Each one fits some guns, takes a mount (two can't
// share one), and changes the gun's sound, kick, aim or magazine.
//
//   Suppressor   a baffle stack takes ~30 dB off the muzzle blast: a pistol drops
//                from ~160 dB to a nail gun's ~130, heard from about a fifth of
//                the distance over a city's background; a supersonic bullet's
//                crack is untouched, so a rifle is still heard far off (subsonic
//                ammunition fixes that); tiny flash; a touch faster (the gas pushes
//                a little longer) and a touch less flip; 300 g on the muzzle.
//   Compensator  ports turn gas up and sideways: much less flip, louder beside.
//   Red dot      no front-sight alignment: on target faster, a little tighter.
//   Scope        4x: aimed fire much tighter, slower to bring up; sway shows.
//   Light        a weapon light (night: lights the way, dazzles the one it's on).
//   Laser        the dot shows where the bore points: hip fire tighter.
//   Fore grip    the support hand pulls back on a vertical grip: less flip.
//   Extended mag a longer magazine: more rounds, a weaker spring, more feed jams.

#include "GunRoster.h"

#include <cstdint>

namespace sandbox::combat {

// Saved by number: add before Count, never reorder.
enum class Attachment : uint8_t { Suppressor, Compensator, RedDot, Scope, Light, Laser, ForeGrip, ExtendedMag, Count };
constexpr int kAttachmentCount = int(Attachment::Count);
constexpr uint16_t bit(Attachment a) { return uint16_t(1u << unsigned(a)); }

enum class Mount : uint8_t { Muzzle, TopRail, UnderRail, SideRail, Magazine };

struct AttachmentInfo {
    const char* name;
    const char* blurb;
    Mount mount;
    float massKg;
};
const AttachmentInfo& attachmentInfo(Attachment a);

// Can it go on this gun at all (a revolver leaks gas at the cylinder gap; a
// double has no rail; a stun gun takes nothing; a scoped rifle already has its glass)?
bool attachmentFits(GunModel m, Attachment a);
// What the set does together.
struct AttachmentEffect {
    float loudness = 1.0f;     // metres people hear the shot
    float muzzleSpeed = 1.0f;
    float flip = 1.0f;         // muzzle flip and climb
    float aimUp = 1.0f;        // time to the sights
    float spreadAimed = 1.0f;
    float spreadHip = 1.0f;
    float sway = 1.0f;
    float flash = 1.0f;        // muzzle flash size
    int extraRounds = 0;       // in the magazine (GunState::magExtra; Firearm adds the feed jams)
    float zoom = 1.0f;         // aimed field of view divided by this
    bool suppressed = false;
    bool light = false, laser = false;
};
// `mask`: bit(Attachment) set; only fitting ones count, and of two on one mount the first wins.
AttachmentEffect attachmentEffect(GunModel m, uint16_t mask);
// The mask with anything that doesn't fit, or clashes over a mount, taken off.
uint16_t validAttachments(GunModel m, uint16_t mask);

} // namespace sandbox::combat
