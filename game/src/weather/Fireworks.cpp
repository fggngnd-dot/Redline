#include "Fireworks.h"
#include "Holidays.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {
constexpr float kG = 9.81f;
constexpr float kPi = 3.14159265f;

// Linear colours of the stars (strontium red, barium green, copper blue,
// charcoal/iron gold, magnesium white, violet, calcium orange).
const glm::vec3 kStarColour[7] = {{1.0f, 0.12f, 0.06f}, {0.15f, 1.0f, 0.25f}, {0.2f, 0.35f, 1.0f}, {1.0f, 0.6f, 0.18f},
                                  {1.0f, 0.95f, 0.9f}, {0.7f, 0.2f, 1.0f},  {1.0f, 0.4f, 0.05f}};

bool between(int day, int a, int b) { return day >= a && day <= b; }
} // namespace

float Fireworks::rand01()
{
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return float(m_rng & 0xffffff) / float(0x1000000);
}

bool Fireworks::showOn(float dayOfYear, float hour, int year, float* progress, float* minutes)
{
    const int day = int(std::floor(dayOfYear));
    auto window = [&](float from, float len) {
        if (hour >= from && hour < from + len) {
            if (progress)
                *progress = (hour - from) / len;
            if (minutes)
                *minutes = len * 60.0f;
            return true;
        }
        return false;
    };
    // The Fourth: the big one, twenty minutes from half past nine.
    if (day == dayOfYearOf({year, 7, 4}) && window(21.5f, 20.0f / 60.0f))
        return true;
    // New Year's: midnight, twelve minutes.
    if (day == 0 && window(0.0f, 12.0f / 60.0f))
        return true;
    // Summer: Wednesdays at 21:30 and Saturdays at 22:15, ten minutes, Memorial Day to Labor Day.
    if (between(day, dayOfYearOf(memorialDay(year)), dayOfYearOf(laborDay(year)))) {
        const int w = weekdayOf(dateOf(year, day));
        if (w == 2 && window(21.5f, 10.0f / 60.0f))
            return true;
        if (w == 5 && window(22.25f, 10.0f / 60.0f))
            return true;
    }
    return false;
}

float Fireworks::neighbourhoodBusy(float dayOfYear, float hour, int year)
{
    // Nights round the Fourth (counting the small hours as the night before),
    // and New Year's Eve into the first hour of the year.
    int day = int(std::floor(dayOfYear));
    float h = hour;
    if (h < 6.0f) {
        day -= 1;
        h += 24.0f;
    }
    const int july4 = dayOfYearOf({year, 7, 4});
    float night = 0.0f;
    if (day == july4)
        night = 1.0f;
    else if (day == july4 - 1 || day == july4 + 1)
        night = 0.45f;
    else if (day == july4 - 2 || day == july4 - 3 || day == july4 + 2)
        night = 0.15f;
    // From dusk (~20:45 in July) to half past midnight, the peak 21:30-23:30.
    float busy = night * std::clamp((h - 20.6f) / 0.6f, 0.0f, 1.0f) * std::clamp((24.6f - h) / 1.0f, 0.0f, 1.0f);
    // New Year's Eve: a scatter before, everyone at midnight.
    const int lastDay = leapYear(year) ? 365 : 364;
    if (day == lastDay || day == -1) {
        const float m = h - 24.0f; // hours from midnight
        busy = std::max(busy, 0.15f * std::clamp((h - 22.0f) / 1.0f, 0.0f, 1.0f) * (m < 0.0f ? 1.0f : 0.0f) +
                                  (m >= -0.05f && m < 0.75f ? 0.8f * (1.0f - m / 0.75f) + 0.2f : 0.0f));
    }
    return std::clamp(busy, 0.0f, 1.0f);
}

void Fireworks::startShow(float seconds)
{
    m_forced = true;
    m_showLeft = m_showLength = seconds;
    m_nextShell = 0.0f;
}

void Fireworks::clear()
{
    m_stars.clear();
    m_shells.clear();
    m_flashes.clear();
    m_smoke.clear();
    m_showLeft = 0.0f;
    m_forced = false;
}

void Fireworks::bang(glm::vec3 at, BangKind kind, float loud)
{
    m_bangs.push_back({at, kind, loud, ++m_serial});
    if (m_bangs.size() > 96)
        m_bangs.erase(m_bangs.begin(), m_bangs.begin() + 32);
}

void Fireworks::launchDisplay(bool finale)
{
    Shell s;
    // Mostly 3-5 inch shells, a few 6 and 8 inch; finale: fast 3-inch chains and salutes.
    const float r = rand01();
    s.size = finale ? (rand01() < 0.7f ? 3.0f : 5.0f) : (r < 0.55f ? 3.0f : r < 0.85f ? 4.0f + rand01() : r < 0.97f ? 6.0f : 8.0f);
    const float k = rand01();
    s.kind = finale && rand01() < 0.25f ? ShellKind::Salute
           : k < 0.38f ? ShellKind::Peony : k < 0.55f ? ShellKind::Willow : k < 0.68f ? ShellKind::Ring
           : k < 0.82f ? ShellKind::Crackle : k < 0.92f ? ShellKind::Palm : ShellKind::Salute;
    s.colour = int(rand01() * 7.0f) % 7;
    s.colour2 = rand01() < 0.35f ? int(rand01() * 7.0f) % 7 : -1;
    if (s.kind == ShellKind::Willow || s.kind == ShellKind::Crackle || s.kind == ShellKind::Palm)
        s.colour = 3;
    // A row of mortars along the barge, each tilted a few degrees.
    const float along = (rand01() - 0.5f) * 60.0f;
    s.position = showSite + glm::vec3(0.0f, 1.5f, along);
    const float h = 35.0f * s.size;            // burst height (m)
    const float v0 = std::sqrt(2.0f * kG * h); // (drag on the shell left out: aimed a little higher)
    const float tilt = (rand01() - 0.5f) * 0.12f, turn = rand01() * 2.0f * kPi;
    s.velocity = glm::vec3(std::sin(tilt) * std::cos(turn), std::cos(tilt), std::sin(tilt) * std::sin(turn)) * v0;
    s.fuse = v0 / kG * 0.97f;
    m_shells.push_back(s);
    bang(s.position, BangKind::Lift, 0.5f + 0.1f * s.size);
}

void Fireworks::launchConsumer(glm::vec3 at, uint32_t seed)
{
    Shell s;
    s.position = at + glm::vec3(0.0f, 0.3f, 0.0f);
    const float k = float(seed % 100) / 100.0f;
    s.colour = int(seed / 7 % 7);
    if (k < 0.3f) { // a bottle rocket
        s.kind = ShellKind::Rocket;
        s.size = 0.4f;
        const float v0 = 28.0f + 8.0f * rand01();
        s.velocity = glm::normalize(glm::vec3((rand01() - 0.5f) * 0.4f, 1.0f, (rand01() - 0.5f) * 0.4f)) * v0;
        s.fuse = v0 / kG * 0.8f;
        bang(at, BangKind::Rocket, 0.5f);
    } else if (k < 0.6f) { // a 500-gram cake: a dozen mini shells, one every ~0.6 s
        s.kind = ShellKind::Cake;
        s.size = 1.0f;
        s.count = 9 + int(rand01() * 16.0f);
        s.every = 0.45f + 0.4f * rand01();
        s.fuse = 1e9f;
    } else if (k < 0.8f) { // a roman candle: balls one after another
        s.kind = ShellKind::Candle;
        s.size = 0.5f;
        s.count = 6 + int(rand01() * 4.0f);
        s.every = 0.9f;
        s.fuse = 1e9f;
    } else { // a string of firecrackers
        s.kind = ShellKind::Firecrackers;
        s.count = 25 + int(rand01() * 60.0f);
        s.every = 0.06f;
        s.fuse = 1e9f;
        bang(at, BangKind::Firecracker, 0.35f); // (a recording is a run of a string's pops: one now, one every 30)
    }
    m_shells.push_back(s);
}

void Fireworks::burst(const Shell& s)
{
    ++m_bursts;
    const glm::vec3 c = kStarColour[size_t(s.colour)];
    auto star = [&](glm::vec3 dir, float speed, float life, float drag, int colour, bool glitter) {
        if (m_stars.size() >= kMaxStars)
            return;
        Star st;
        st.position = s.position;
        st.velocity = s.velocity * 0.3f + dir * speed;
        st.life = life * (0.85f + 0.3f * rand01());
        st.drag = drag;
        st.colour = colour;
        st.glitter = glitter;
        m_stars.push_back(st);
    };
    auto sphere = [&]() {
        const float z = rand01() * 2.0f - 1.0f, a = rand01() * 2.0f * kPi, r = std::sqrt(1.0f - z * z);
        return glm::vec3(r * std::cos(a), z, r * std::sin(a));
    };
    const float R = 10.0f * s.size; // burst radius (m)
    const bool display = s.kind != ShellKind::Rocket && s.size >= 2.0f;
    switch (s.kind) {
    case ShellKind::Peony: {
        const int n = int(45.0f * s.size);
        for (int i = 0; i < n; ++i)
            star(sphere(), R * 1.4f, 2.2f, 1.4f, (s.colour2 >= 0 && i % 2) ? s.colour2 : s.colour, false);
        break;
    }
    case ShellKind::Willow: {
        const int n = int(40.0f * s.size);
        for (int i = 0; i < n; ++i)
            star(sphere(), R * 1.6f, 4.8f, 2.2f, 3, false);
        break;
    }
    case ShellKind::Ring: {
        const glm::vec3 a = glm::normalize(sphere()), b = glm::normalize(glm::cross(a, sphere()));
        const int n = int(28.0f * s.size);
        for (int i = 0; i < n; ++i) {
            const float t = float(i) / float(n) * 2.0f * kPi;
            star(a * std::cos(t) + b * std::sin(t), R * 1.4f, 2.0f, 1.4f, s.colour2 >= 0 ? s.colour2 : s.colour, false);
        }
        break;
    }
    case ShellKind::Crackle: {
        const int n = int(35.0f * s.size);
        for (int i = 0; i < n; ++i)
            star(sphere(), R * 1.3f, 2.0f, 1.5f, 3, true);
        break;
    }
    case ShellKind::Palm: {
        for (int i = 0; i < 9; ++i) {
            glm::vec3 d = sphere();
            d.y = std::abs(d.y) * 0.6f + 0.2f;
            star(glm::normalize(d), R * 1.5f, 3.6f, 1.6f, 3, false);
        }
        break;
    }
    case ShellKind::Salute:
        break;
    case ShellKind::Rocket:
    case ShellKind::Cake:
    default: {
        const int n = s.kind == ShellKind::Rocket ? 18 : 30;
        for (int i = 0; i < n; ++i)
            star(sphere(), (s.kind == ShellKind::Rocket ? 4.5f : 9.0f) * 1.4f, 1.1f, 1.6f, s.colour, false);
        break;
    }
    }
    const float loud = display ? 0.45f + 0.12f * s.size : 0.35f;
    if (s.kind == ShellKind::Salute)
        bang(s.position, BangKind::Report, loud * 1.3f);
    else if (s.kind == ShellKind::Rocket)
        ; // (the rocket's recording has its pop)
    else
        bang(s.position, display ? BangKind::Shell : BangKind::Report, loud);
    // A flash that lights the water and the towers (salutes: a white flash, no stars).
    Lit f;
    f.position = s.position;
    f.colour = s.kind == ShellKind::Salute ? glm::vec3(1.0f, 0.95f, 0.9f) * 3.0f : c;
    f.radius = display ? 60.0f + 25.0f * s.size : 18.0f;
    f.age = 0.0f;
    m_flashes.push_back(f);
    // Smoke: a display shell's burst charge leaves a cloud about its spread.
    if (m_smoke.size() < 160) {
        const float sz = display ? 0.45f * R : 1.5f;
        m_smoke.push_back({s.position, sz, 0.0f, display ? 40.0f + 20.0f * rand01() : 12.0f});
    }
}

void Fireworks::step(float dt, float dayOfYear, float hour, int year, glm::vec3 player)
{
    if (dt <= 0.0f)
        return;
    // The lakefront show.
    float progress = 0.0f, minutes = 0.0f;
    const bool scheduled = showOn(dayOfYear, hour, year, &progress, &minutes);
    if (scheduled && !m_forced) {
        m_showLength = minutes * 60.0f;
        m_showLeft = (1.0f - progress) * m_showLength;
    } else if (!m_forced) {
        m_showLeft = 0.0f;
    } else {
        m_showLeft -= dt;
        if (m_showLeft <= 0.0f)
            m_forced = false;
    }
    if (m_showLeft > 0.0f) {
        // About a shell a second, bursts of several, then the finale's last minute at
        // six or seven a second.
        const bool finale = m_showLeft < std::min(60.0f, m_showLength * 0.12f);
        m_nextShell -= dt;
        while (m_nextShell <= 0.0f) {
            launchDisplay(finale);
            const float gap = finale ? 0.15f : (rand01() < 0.25f ? 0.15f : 0.6f + 1.4f * rand01());
            m_nextShell += gap;
        }
    }
    // The neighbourhoods.
    const float busy = neighbourhoodBusy(dayOfYear, hour, year);
    if (busy > 0.0f && neighbourhood) {
        m_nextHome -= dt;
        if (m_nextHome <= 0.0f) {
            m_nextHome = -std::log(std::max(1e-4f, rand01())) / (0.05f + 1.6f * busy); // Poisson
            glm::vec3 at;
            const uint32_t seed = uint32_t(rand01() * 1e6f);
            if (neighbourhood({player.x, player.z}, seed, at))
                launchConsumer(at, seed);
        }
    }
    // Shells in flight, cakes and candles firing.
    std::vector<Shell> burstNow;
    for (Shell& s : m_shells) {
        if (s.kind == ShellKind::Cake || s.kind == ShellKind::Candle || s.kind == ShellKind::Firecrackers) {
            s.next -= dt;
            if (s.next <= 0.0f && s.count > 0) {
                s.next = s.every * (0.8f + 0.4f * rand01());
                --s.count;
                if (s.kind == ShellKind::Firecrackers) {
                    if (s.count % 30 == 0 && s.count > 0)
                        bang(s.position, BangKind::Firecracker, 0.35f);
                    m_flashes.push_back({s.position + glm::vec3(0, 0.2f, 0), glm::vec3(1.0f, 0.85f, 0.6f) * 2.0f, 0.0f, 4.0f});
                } else {
                    Shell m;
                    m.kind = s.kind == ShellKind::Cake ? ShellKind::Cake : ShellKind::Candle;
                    m.size = 1.0f;
                    m.colour = (s.colour + int(rand01() * 3.0f)) % 7;
                    m.position = s.position;
                    const float v0 = s.kind == ShellKind::Cake ? 26.0f + 6.0f * rand01() : 20.0f;
                    m.velocity = glm::normalize(glm::vec3((rand01() - 0.5f) * 0.3f, 1.0f, (rand01() - 0.5f) * 0.3f)) * v0;
                    m.fuse = s.kind == ShellKind::Cake ? v0 / kG * 0.9f : 1e9f;
                    m.count = 0;
                    bang(s.position, BangKind::Lift, 0.25f);
                    if (s.kind == ShellKind::Candle) {
                        // A candle's ball is one big star climbing and burning out.
                        Star st;
                        st.position = s.position;
                        st.velocity = m.velocity;
                        st.life = 1.6f;
                        st.drag = 0.4f;
                        st.colour = m.colour;
                        if (m_stars.size() < kMaxStars)
                            m_stars.push_back(st);
                    } else {
                        burstNow.push_back(m); // (in flight: added below)
                        burstNow.back().fuse = m.fuse;
                    }
                }
            }
            continue;
        }
        s.velocity.y -= kG * dt;
        s.velocity -= s.velocity * (0.02f * dt);
        s.position += s.velocity * dt;
        s.fuse -= dt;
    }
    // New mini shells from the cakes join the ones in flight.
    for (Shell& m : burstNow)
        m_shells.push_back(m);
    for (const Shell& s : m_shells)
        if (s.fuse <= 0.0f)
            burst(s);
    m_shells.erase(std::remove_if(m_shells.begin(), m_shells.end(),
                                  [](const Shell& s) {
                                      return s.fuse <= 0.0f || ((s.kind == ShellKind::Cake || s.kind == ShellKind::Candle ||
                                                                 s.kind == ShellKind::Firecrackers) && s.fuse > 1e8f && s.count <= 0 && s.next <= 0.0f);
                                  }),
                   m_shells.end());
    // Stars: drag, gravity (light stars fall slowly: drag does the rest), burn out.
    bool crackled = false;
    glm::vec3 crackleAt{0.0f};
    for (Star& st : m_stars) {
        st.velocity.y -= kG * dt;
        st.velocity -= st.velocity * std::min(1.0f, st.drag * dt);
        st.position += (st.velocity + glm::vec3(wind.x, 0.0f, wind.y)) * dt;
        const float before = st.age;
        st.age += dt;
        if (st.glitter && before < st.life * 0.85f && st.age >= st.life * 0.85f && !crackled) {
            crackled = true;
            crackleAt = st.position;
        }
    }
    if (crackled)
        bang(crackleAt, BangKind::Crackle, 0.4f);
    m_stars.erase(std::remove_if(m_stars.begin(), m_stars.end(), [](const Star& s) { return s.age >= s.life; }), m_stars.end());
    for (Puff& p : m_smoke) {
        p.age += dt;
        p.position += glm::vec3(wind.x, 0.15f, wind.y) * dt;
        p.size += dt * (0.6f + 0.05f * p.size); // spreading
    }
    m_smoke.erase(std::remove_if(m_smoke.begin(), m_smoke.end(), [](const Puff& p) { return p.age >= p.life; }), m_smoke.end());
    for (Lit& f : m_flashes)
        f.age += dt;
    m_flashes.erase(std::remove_if(m_flashes.begin(), m_flashes.end(), [](const Lit& f) { return f.age > 0.6f; }), m_flashes.end());
}

std::vector<Fireworks::Flash> Fireworks::flashes() const
{
    std::vector<Flash> out;
    for (const Lit& f : m_flashes) {
        const float k = std::exp(-f.age * 6.0f);
        out.push_back({f.position, f.colour * (4.0f * k), f.radius});
    }
    return out;
}

} // namespace sandbox::weather
