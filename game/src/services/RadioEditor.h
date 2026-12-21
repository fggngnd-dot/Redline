#pragma once
// The police scanner's editor (vvslov, 12-20 playtest: "the dispatcher needs to
// talk less but have more variety in what she says"). Every line the services
// queue passes through here as it comes due; the editor keeps the meaningful
// ones and drops the rest:
//   * the same words again (callsigns and numbers aside) within a couple of
//     minutes: never ("Squad 12 advises, shots fired! ... Send everybody!" came
//     four times in three minutes);
//   * routine traffic (a unit responding, en route, back in service, the
//     helicopter's every move): one now and then, not one per unit;
//   * anything that isn't urgent: a breath of air between lines, and no more
//     than a handful a minute.
// Urgent lines (shots fired at officers, officer down, foot pursuit) still go
// out at once, but not word for word again.
// Pure: tested in RedlineServicesChecks.

#include "RadioScript.h"

#include <deque>
#include <string>

namespace sandbox::radio {

enum class LineKind { Urgent, Call, Info, Routine };

// What sort of line it is, from its words (and its urgent flag).
LineKind classify(const RadioLine& line);
// The words with callsigns, numbers and punctuation taken out ("squad 12, en
// route from the 1st district." -> "unit en route from the # district"): two
// lines that only differ there say the same thing.
std::string gist(const std::string& text);

class RadioEditor {
public:
    float repeatWindow = 150.0f;   // seconds before the same words may come again
    float urgentRepeat = 60.0f;    // ... for an urgent line
    float minGap = 6.0f;           // seconds of quiet before a non-urgent line
    float routineEvery = 40.0f;    // one routine line in this long
    int maxPerMinute = 6;          // non-urgent lines in any 60 s

    // A line comes due at `time`: true = say it (and it's remembered).
    bool admit(const RadioLine& line, float time);
    void clear();
    int dropped() const { return m_dropped; }

private:
    struct Said {
        float time;
        std::string gist;
        LineKind kind;
    };
    std::deque<Said> m_said;
    float m_lastAt = -1e9f;
    float m_lastRoutine = -1e9f;
    int m_dropped = 0;
};

} // namespace sandbox::radio
