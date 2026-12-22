#pragma once
// The barman's book on the sea: how far will she lean before the next bell?
//
// The bell goes every half hour. For the first quarter he takes money, then he
// turns the clinometer's drag hands back to nought, and whatever they show at
// the bell settles it. He prices each mark from what a ship like this does in
// a sea like this. He doesn't know about the pumps two decks down.
#include "../Core.h"

#include <array>
#include <future>
#include <string>
#include <vector>

namespace deck {

class WaveBook {
public:
    explicit WaveBook(uint64_t seed);

    struct Mark {
        float degrees = 0.0f;
        int pays = 1, to = 1; // "5 to 2"
        float chance = 0.0f;  // his reckoning
        int bet = 0;
    };
    enum class Stage { Taking, Counting, Shut };
    enum class News { None, Closed, Settled, Refunded };

    // Runs with the clock. hour as everywhere: 18.5 is half past six.
    News step(float hour, float sea, float roll, float ballast);
    Stage stage() const { return m_stage; }
    const std::array<Mark, 3>& marks() const { return m_marks; }
    bool ready() const { return !m_reckoned.empty(); }

    // What stops you betting now, or "" when nothing does.
    std::string refuses(int mark, int amount) const;
    void bet(int mark, int amount) { m_marks[size_t(mark)].bet += amount; } // once refuses() is empty and it's paid
    int riding() const;
    int limit() const { return m_limit; }

    // After Settled or Refunded.
    int paid() const { return m_paid; }
    int staked() const { return m_staked; }
    float reached() const { return m_reached; }     // degrees, at the last bell
    bool smelled() const { return m_smelled; }      // she leaned with nobody's wave to lean on
    float port() const { return m_port; }           // the drag hands now, degrees either side of upright
    float starboard() const { return m_starboard; }

    // The chance of her passing so many degrees in one count, in this sea.
    float chanceOf(float degrees, float sea) const;
    static constexpr int kBank = 2500;    // all he has to lose in a night
    static std::vector<float> reckon(int ships); // the worst lean per metre of sea, sorted

private:
    void open(float hour, float sea);
    std::future<std::vector<float>> m_reckoning;
    std::vector<float> m_reckoned;
    std::array<Mark, 3> m_marks{};
    Stage m_stage = Stage::Shut;
    int m_bell = -1, m_limit = 50, m_bank = kBank, m_paid = 0, m_staked = 0;
    float m_hour = -1.0f, m_shutUntil = 0.0f, m_port = 0.0f, m_starboard = 0.0f, m_reached = 0.0f, m_ballast = 0.0f, m_pumped = 0.0f;
    bool m_smelled = false;
};

} // namespace deck
