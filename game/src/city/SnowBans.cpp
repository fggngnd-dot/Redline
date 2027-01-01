// Snow bans and dibs (city/CityServices.h, city/CitySchedule.h; winter S4b).
//
// Two parking rules come out with the snow. The Winter Overnight Parking Ban
// keeps the mile streets clear from 3 to 7 AM all winter (December 1 to
// April 1) whether it snows or not; the 2-Inch Snow Route Ban clears the
// arterials whenever two inches lies on the street, until the plows are done.
// Cars left there are ticketed and towed to the auto pound: yours too, if
// you leave it (it's towed on the clock if you're far away).
//
// On the side streets people dig their own cars out and, while they're
// gone, keep the spot with a kitchen chair, a cone, a laundry basket... No
// law backs it, but everyone knows: take a dibs spot and you'll find a note
// under your wiper, and leave it there long enough and a tyre goes flat.

#include "CityServices.h"

#include "../weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::city {

namespace {

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

constexpr float kBanSnowOn = 0.05f;   // m of snow lying (two inches) ...
constexpr float kBanRoadOn = 4.0f;    // ... and this much (mm water) on the streets: the ban goes on
constexpr float kBanRoadOff = 1.2f;   // plowed down to this and not snowing: lifted
constexpr float kDibsOn = 0.08f;      // m lying: the chairs come out
constexpr float kDibsOff = 0.03f;     // melted down to this: they go back in
constexpr float kMyCarGrace = 90.0f;  // s your car stands on a banned street before the tow's called
constexpr float kDibsNote = 120.0f;   // s in someone's dibs spot before the note
constexpr float kDibsTyre = 600.0f;   // ... and before the tyre

} // namespace

SnowBan CityServices::banNow(const World& w, const Face& f) const
{
    const bool overnight = overnightBanSeason(m_dayOfYear) && m_hour >= kBanFrom && m_hour < kBanTo;
    if (overnight && overnightBanStreet(w, f))
        return SnowBan::Overnight;
    if (m_twoInchBan && snowRoute(w, f))
        return SnowBan::TwoInch;
    return SnowBan::None;
}

void CityServices::banDirector(const World& w, const CityInput& in, CarSystem& cars)
{
    if (in.weather && !holdPotholeSeason) {
        m_potholeSeason = in.weather->potholeSeason();
        const double hours = m_seasonClock < 0.0 ? 0.0 : std::max(0.0, m_clock - m_seasonClock);
        m_seasonClock = m_clock;
        m_patchSeason = std::max(m_potholeSeason, m_patchSeason - float(hours / (90.0 * 24.0)));
        // A new game in spring or summer: this year's patches are already down.
        if (hours == 0.0)
            m_patchSeason = std::max(m_patchSeason, in.weather->patchSeasonGuess());
    }
    // ---- The rules in force ----
    if (in.weather && !holdSnowRules) {
        m_dayOfYear = in.weather->dayOfYear();
        const weather::GroundWater& g = in.weather->groundAt(in.player);
        const float snowing = in.weather->at(in.player).snowRate;
        const bool was = m_twoInchBan;
        if (!m_twoInchBan && g.snowDepth >= kBanSnowOn && (g.roadSnow >= kBanRoadOn || snowing > 0.6f))
            m_twoInchBan = true;
        else if (m_twoInchBan && g.roadSnow < kBanRoadOff && snowing < 0.1f)
            m_twoInchBan = false;
        if (m_twoInchBan != was) {
            CityEvent e;
            e.kind = CityEvent::Kind::Message;
            e.position = in.player;
            e.text = m_twoInchBan ? "Snow Command: 2-inch parking ban on all snow routes. Move your car or it gets towed."
                                  : "Snow Command: the 2-inch parking ban is lifted";
            m_events.push_back(e);
        }
        if (!m_dibs && g.snowDepth >= kDibsOn)
            m_dibs = true;
        else if (m_dibs && g.snowDepth < kDibsOff)
            m_dibs = false;
    }
    const glm::vec2 me = flat(in.player);

    // ---- Your car ----
    bool mineOnBan = false;
    Car* mine = nullptr;
    for (const auto& car : cars.cars())
        if (car->id == m_playerCarId && m_playerCarId != 0)
            mine = car.get();
    if (mine && !mine->driven && !m_tickets.count(mine->id) && !m_towClaimed.count(mine->id)) {
        Face f;
        if (faceAt(w, flat(mine->current.position), f) && banNow(w, f) != SnowBan::None) {
            mineOnBan = true;
            m_myCarOnBan += 1.0f;
            if (m_myCarOnBan >= kMyCarGrace) {
                const SnowBan ban = banNow(w, f);
                ticket(w, *mine, true, ban == SnowBan::Overnight ? "winter overnight parking ban" : "2-inch snow route ban", kSnowBanTicket);
                m_pendingTows.push_back({mine->id, true});
                ++m_banTows;
            }
        }
    }
    if (!mineOnBan)
        m_myCarOnBan = 0.0f;

    // Dibs: your car in a spot someone dug out.
    if (m_dibs && mine && !mine->driven) {
        uint64_t spot = 0;
        Face f;
        if (faceAt(w, flat(mine->current.position), f) && !snowRoute(w, f)) {
            std::vector<ParkedSlot> slots;
            parkedCarsForBlock(w, f.bx, f.bz, slots);
            for (const ParkedSlot& s : slots)
                if (dibsItem(s.id, m_day) != 0 && glm::length(flat(s.position) - flat(mine->current.position)) < 2.5f)
                    spot = s.id;
        }
        if (spot && spot == m_dibsTaken) {
            m_myCarInDibs += 1.0f;
        } else {
            m_dibsTaken = spot;
            m_myCarInDibs = 0.0f;
            m_dibsStage = 0;
        }
        if (spot && m_dibsStage == 0 && m_myCarInDibs >= kDibsNote) {
            m_dibsStage = 1;
            ++m_dibsNotes;
            CityEvent e;
            e.kind = CityEvent::Kind::Message;
            e.position = mine->current.position;
            static const char* const notes[] = {
                "A note under your wiper: \"I SHOVELED THIS SPOT FOR 2 HOURS. MOVE IT.\"",
                "A note under your wiper: \"Dibs means dibs. Last warning.\"",
                "A note under your wiper: \"Nice chair you moved. Move your car too.\"",
                "A note under your wiper: \"You're not from around here, are you?\"",
            };
            e.text = notes[(spot >> 5) % 4u];
            m_events.push_back(e);
        } else if (spot && m_dibsStage == 1 && m_myCarInDibs >= kDibsTyre) {
            m_dibsStage = 2;
            if (mine->vehicle) // a rear tyre, let down quietly in the night
                mine->vehicle->deflate(int((spot >> 7) % 2u) + 2);
            CityEvent e;
            e.kind = CityEvent::Kind::Message;
            e.position = mine->current.position;
            e.text = "Someone let the air out of one of your tyres. Dibs is dibs.";
            m_events.push_back(e);
        }
    } else {
        m_dibsTaken = 0;
        m_myCarInDibs = 0.0f;
        m_dibsStage = 0;
    }

    // ---- Everyone else's: one at a time, ticketed and towed ----
    m_banCooldown -= 1.0f;
    if (m_banCooldown > 0.0f || m_pendingTows.size() > 2)
        return;
    for (const auto& car : cars.cars()) {
        if (car->driven || car->traffic || car->id == m_playerCarId || m_tickets.count(car->id) || m_towClaimed.count(car->id) ||
            towComing(car->id))
            continue;
        if (glm::length(flat(car->current.position) - me) > noticeRange)
            continue;
        Face f;
        if (!faceAt(w, flat(car->current.position), f))
            continue;
        const SnowBan ban = banNow(w, f);
        if (ban == SnowBan::None)
            continue;
        ticket(w, *car, false, ban == SnowBan::Overnight ? "winter overnight parking ban" : "2-inch snow route ban", kSnowBanTicket);
        m_pendingTows.push_back({car->id, false});
        ++m_banTows;
        m_banCooldown = 35.0f;
        break;
    }
}

} // namespace sandbox::city
