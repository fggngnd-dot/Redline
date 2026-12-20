#pragma once
// A ballgame you can watch (crowds C1): the Shy Town Grubs at Wriggly Field,
// played plate appearance by plate appearance so the crowd has something to
// cheer, groan and boo at.
//
// The living city (life/Life.h) says when there's a game (about 81 home dates,
// 1:20 PM or 7:05 PM). The game runs on the game clock: the inning follows
// how far through its three hours the clock is, so a game seen from the
// first pitch to the last out takes its whole slot, and one walked in on at
// 4 PM is already in the 7th. Plate appearances come every few real seconds
// while the clock allows; when the clock runs ahead (skipping time, a long
// drive away), the missing ones are played silently to catch up. The same
// day always plays the same game.
//
// Outcomes use real major-league rates per plate appearance (2023-24 seasons:
// strikeout ~22.7%, walk ~8.6%, hit by pitch ~1.1%, single ~14%, double ~4.4%,
// triple ~0.4%, home run ~3.1%, the rest outs in play, a share of them double
// plays with a runner on first), runners moving up as on real hits.

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::crowds {

enum class PlayKind : uint8_t {
    Strikeout, Walk, HitByPitch, Single, Double, Triple, HomeRun, GroundOut, FlyOut, DoublePlay,
    CloseCall,      // a call the crowd hates (the umpire): boos
    PitchingChange, // the visitors' manager walks out: boos and a break
    InningOver,     // three outs
    Stretch,        // the middle of the 7th: everyone up to sing
    GameOver,
    Count
};
const char* playName(PlayKind k);

struct Play {
    PlayKind kind = PlayKind::Single;
    bool homeBatting = false; // the Grubs at the plate
    int runs = 0;             // runs scored on the play
    int inning = 1;
    int homeScore = 0, awayScore = 0;
    bool walkOff = false;     // the home team won it in their last at-bat
    bool bigMoment = false;   // late, close, runners on: the crowd's on its feet before it happens
};

class Ballgame {
public:
    // A new game: `seed` (the date) picks the visitors and how good both sides are.
    void begin(uint64_t seed, float startHour, float endHour);
    bool started() const { return m_started; }
    bool over() const { return m_over; }

    // Moves the game on to the clock (hours of the day). `dt`: real seconds
    // since the last call; `live`: someone's watching (plays come at a human
    // pace and are reported), else everything due is played at once, silently.
    void step(float hour, float dt, bool live, std::vector<Play>& out);

    int inning() const { return m_inning; }
    bool bottom() const { return m_bottom; } // the Grubs batting
    int outs() const { return m_outs; }
    int homeScore() const { return m_home; }
    int awayScore() const { return m_away; }
    int bases() const { return m_bases; } // bit 0 first, 1 second, 2 third
    const std::string& visitors() const { return m_visitors; }
    // How tense it is (0 calm .. 1 bottom of the 9th, tie, bases loaded).
    float tension() const;
    // "Grubs 4, Gnashville 3, bottom 7th, 1 out"
    std::string scoreLine() const;

    // Seconds of real time between plate appearances while live.
    float paceSeconds = 4.5f;

private:
    uint64_t m_rng = 1;
    bool m_started = false, m_over = false;
    float m_start = 13.3f, m_end = 16.3f;
    int m_inning = 1;
    bool m_bottom = false;
    int m_outs = 0, m_home = 0, m_away = 0, m_bases = 0;
    float m_homeEdge = 0.0f; // the Grubs' batters vs this pitcher: shifts hit rates a little
    float m_wait = 0.0f;
    bool m_stretchDone = false, m_changeDone = false;
    std::string m_visitors;

    float progress() const; // half-innings played / 18
    void plateAppearance(bool report, std::vector<Play>& out);
    void endHalf(bool report, std::vector<Play>& out);
    double unit();
};

} // namespace sandbox::crowds
