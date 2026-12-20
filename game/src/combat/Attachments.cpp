#include "Attachments.h"

#include <algorithm>
#include <array>

namespace sandbox::combat {

namespace {

const std::array<AttachmentInfo, kAttachmentCount> kInfo = {{
    {"Suppressor", "Quieter, not quiet. Hides the flash", Mount::Muzzle, 0.30f},
    {"Compensator", "Ports the gas up: the muzzle stays down", Mount::Muzzle, 0.08f},
    {"Red dot", "Both eyes open, on target sooner", Mount::TopRail, 0.12f},
    {"4x scope", "Reach out. Slower up, steadier on", Mount::TopRail, 0.45f},
    {"Weapon light", "1,000 lumens. See it, blind it", Mount::UnderRail, 0.12f},
    {"Laser", "A red dot where the bullet goes, from the hip", Mount::SideRail, 0.06f},
    {"Fore grip", "Pull it into the shoulder: less climb", Mount::UnderRail, 0.10f},
    {"Extended magazine", "More rounds. A tired spring", Mount::Magazine, 0.15f},
}};

} // namespace

const AttachmentInfo& attachmentInfo(Attachment a) { return kInfo[size_t(std::min(a, Attachment::ExtendedMag))]; }

bool attachmentFits(GunModel m, Attachment a)
{
    if (m == GunModel::None)
        return false;
    const GunSpec& g = gunSpec(m);
    const ActionKind act = g.action;
    const bool longGun = g.slot == WeaponId::Rifle || g.slot == WeaponId::HuntingRifle || g.slot == WeaponId::Shotgun ||
                         g.slot == WeaponId::Smg;
    if (m == GunModel::Tazzer || g.lessLethal)
        return a == Attachment::Light || a == Attachment::Laser; // (real stun guns carry both built in or bolted on)
    switch (a) {
    case Attachment::Suppressor:
        // A revolver's cylinder gap blows gas sideways; a break-open double has nowhere to thread one.
        return act != ActionKind::Revolver && act != ActionKind::Break;
    case Attachment::Compensator:
        return act != ActionKind::Break && act != ActionKind::Revolver && g.slot != WeaponId::Shotgun &&
               m != GunModel::HairClip; // (the .50 has its brake)
    case Attachment::RedDot:
        // Scoped rifles already carry glass; a lever gun or a double can have a dot (on a rail or the rib).
        return m != GunModel::Wimpchester && m != GunModel::SevenHundredTac && m != GunModel::HairClip;
    case Attachment::Scope:
        return (g.slot == WeaponId::Rifle || g.slot == WeaponId::HuntingRifle) && m != GunModel::Wimpchester &&
               m != GunModel::SevenHundredTac && m != GunModel::HairClip;
    case Attachment::Light:
    case Attachment::Laser: return act != ActionKind::Break || a == Attachment::Light;
    case Attachment::ForeGrip: return longGun && act != ActionKind::Break && m != GunModel::Typewriter; // (it has one)
    case Attachment::ExtendedMag:
        return !g.byShell && act != ActionKind::Revolver && act != ActionKind::Break && act != ActionKind::Single &&
               g.capacity < 100;
    default: return false;
    }
}

uint16_t validAttachments(GunModel m, uint16_t mask)
{
    uint16_t out = 0;
    unsigned mountsUsed = 0;
    for (int i = 0; i < kAttachmentCount; ++i) {
        const Attachment a = Attachment(i);
        if (!(mask & bit(a)) || !attachmentFits(m, a))
            continue;
        const unsigned mb = 1u << unsigned(attachmentInfo(a).mount);
        if (mountsUsed & mb)
            continue;
        mountsUsed |= mb;
        out |= bit(a);
    }
    return out;
}

AttachmentEffect attachmentEffect(GunModel m, uint16_t mask)
{
    AttachmentEffect e;
    mask = validAttachments(m, mask);
    if (m == GunModel::None || !mask)
        return e;
    const GunSpec& g = gunSpec(m);
    float added = 0.0f;
    for (int i = 0; i < kAttachmentCount; ++i)
        if (mask & bit(Attachment(i)))
            added += attachmentInfo(Attachment(i)).massKg;
    if (mask & bit(Attachment::Suppressor)) {
        e.suppressed = true;
        // Blast down ~30 dB; the bullet's own sonic crack (supersonic rounds) isn't.
        // (A 9 mm at 360 m/s barely cracks; a 5.56 at 900 cracks like a whip.)
        const float crack = std::clamp((gunSpec(m).round.muzzleSpeed - 343.0f) / 300.0f, 0.0f, 1.0f);
        e.loudness *= 0.2f + 0.4f * crack;
        e.muzzleSpeed *= 1.015f;
        e.flip *= 0.9f;
        e.flash *= 0.1f;
    }
    if (mask & bit(Attachment::Compensator)) {
        e.flip *= g.slot == WeaponId::Pistol ? 0.8f : 0.7f;
        e.loudness *= 1.15f;
        e.flash *= 1.3f;
    }
    if (mask & bit(Attachment::RedDot)) {
        e.aimUp *= 0.85f;
        e.spreadAimed *= 0.85f;
    }
    if (mask & bit(Attachment::Scope)) {
        e.aimUp *= 1.25f;
        e.spreadAimed *= 0.55f;
        e.zoom = 4.0f;
        e.sway *= 1.15f; // you see every wobble at 4x
    }
    if (mask & bit(Attachment::Laser))
        e.spreadHip *= 0.75f;
    if (mask & bit(Attachment::ForeGrip)) {
        e.flip *= 0.88f;
        e.sway *= 0.9f;
    }
    if (mask & bit(Attachment::ExtendedMag)) {
        // A G19 15 -> 33, an AR 30 -> 40ish, a Mac 30 -> 50: about two thirds again.
        e.extraRounds = std::max(4, int(float(g.capacity) * 0.67f + 0.5f));
    }
    e.light = (mask & bit(Attachment::Light)) != 0;
    e.laser = (mask & bit(Attachment::Laser)) != 0;
    // Weight up front: slower onto target, steadier once there.
    const float massShare = added / std::max(g.massKg, 0.2f);
    e.aimUp *= 1.0f + 0.25f * massShare;
    e.sway *= 1.0f - 0.15f * std::min(massShare, 1.0f);
    return e;
}

} // namespace sandbox::combat
