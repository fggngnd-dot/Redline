#pragma once
// Whose face is on the money, and when it was printed. The game has one
// wallet (PlaceSystem::cash); this remembers which year each dollar in it
// comes from. A bill is good from its own year on: 1955's still spends today,
// but nobody in 1955 takes one that says 2026 on it. Those stay in his pocket,
// out of the wallet, until he's back in a year that will have them.
//
// Spending uses the newest bills first, so old money is kept for the past.

#include <map>

namespace sandbox::story {
class StoryState;
}

namespace sandbox::timetravel {

class Purse {
public:
    // What he starts a game with, in bills of that year: a night out's worth, not a fortune.
    static int pocketMoney(int year);

    // A new game in `year`. Returns what's in the wallet.
    int begin(int year);
    // The wallet now holds `cash`: whatever was earned since is in this year's bills, whatever was spent is gone.
    void settle(int cash);
    // Off to `year`. Returns what the wallet holds there.
    int travel(int year);

    int year() const { return m_year; }
    int good() const;       // what can be spent in this year
    int fromLater() const;  // and what can't: printed after it

    void save(story::StoryState& flags) const;
    void restore(const story::StoryState& flags, int year);

private:
    int m_year = 0;
    std::map<int, int> m_bills; // the year they're from -> dollars
};

} // namespace sandbox::timetravel
