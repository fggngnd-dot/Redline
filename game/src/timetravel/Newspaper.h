#pragma once
// The Queen City Courier: Springfield's paper on any morning from 1900 to
// 2099 (our own; the town's real ones had other names). Its front page reports
// what really happened there, and writes itself round what Teo changed: take
// today's paper back to 1955, plant a tree, and the page in your pocket is a
// different page.
//
//   frontPage()   what's in it: chosen from NewsStories.cpp by the date and the
//                 record of deeds. Text only, so the checks can read it.
//   setPage()     sets it in type: columns, headlines, halftones, ink on paper.
//   NewspaperView the one in his hands: the page on screen, the old one
//                 dissolving into the new.

#include "timetravel/TownRecord.h"

#include <redline/Font.h>
#include <redline/Image.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <functional>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::timetravel {

struct Article {
    std::string topic;   // one story a topic: "shop", "tree", "heers"...
    std::string headline, deck, body;
    std::string photo, caption; // photo: assets/newspaper/<photo>.jpg ("": none)
    float weight = 0.0f;
};

struct Advert {
    std::string name;               // in big type
    std::vector<std::string> lines; // under it
};

struct FrontPage {
    Date date;
    std::string price, edition; // "FIVE CENTS", "VOL. 56, NO. 309"
    std::string weather;        // "FAIR AND COOL"
    std::vector<Article> articles; // the lead first
    std::vector<Advert> adverts;
    std::vector<std::string> briefs; // a line or two each, for a column that comes up short
    uint64_t mark = 0; // the same for the same words
};

using FlagLookup = std::function<int(const std::string&)>;
FrontPage frontPage(const Date& printed, const TownRecord& done, const FlagLookup& flags);
// Every story and advert as written: for the checks (lengths, dates, leftover {marks}).
std::vector<std::string> newsProblems();

class Typesetter {
public:
    static constexpr int kWidth = 2040, kHeight = 1500; // above the fold
    bool load();
    // The page as a picture. Safe on another thread (one at a time).
    redline::image::Rgba setPage(const FrontPage& page) const;

private:
    redline::Font m_black, m_text, m_bold, m_italic, m_ptText, m_ptBold, m_ptItalic, m_fat, m_poster, m_sans, m_condensed;
    bool m_ready = false;
};

class NewspaperView {
public:
    NewspaperView();
    ~NewspaperView(); // waits for a page being set
    void load();

    // The papers he carries. The first is the one he left home with.
    void take(const Date& printed);
    void clear();
    const std::vector<Date>& papers() const { return m_papers; }
    bool has(const Date& printed) const;
    void turnTo(size_t paper);

    // Looks again at what every paper he carries says. True if one just changed (its words, while he carried it).
    bool refresh(const TownRecord& done, const FlagLookup& flags);
    // One of them has changed since he last looked.
    bool news() const { return m_changed != size_t(-1); }

    bool open() const { return m_open; }
    bool inHand() const { return m_open || m_raise > 0.0f; } // on screen, or on its way up or down
    void setOpen(bool open);
    void turn(int by); // to another paper
    // Once a frame. Returns true when it has put its own picture in the renderer (the phone's has to go back).
    bool update(redline::Renderer& renderer, float dt);
    void draw(redline::OverlayCanvas& c, glm::ivec2 screen) const;
    float raised() const { return m_raise; }
    // Waits for the page: for screenshots.
    void finish();

    void save(story::StoryState& flags) const;
    void restore(const story::StoryState& flags);

private:
    void set(size_t slot, const FrontPage& page);

    Typesetter m_type;
    std::vector<Date> m_papers;
    std::vector<FrontPage> m_pages; // as they read now, one a paper
    std::vector<FrontPage> m_seen;  // as they read when he last looked
    size_t m_at = 0, m_changed = size_t(-1);
    bool m_open = false;
    float m_raise = 0.0f; // 0 in the pocket .. 1 held up
    float m_rewrite = 1.0f; // how much of the page has turned into the new one
    bool m_wantPage = false; // what's open isn't what's set
    std::future<std::pair<redline::image::Rgba, redline::image::Rgba>> m_setting;
    uint64_t m_shownMark = 0, m_settingMark = 0;
    bool m_two = false, m_settingTwo = false; // an old page to dissolve from
    bool m_shown = false;
    redline::image::Rgba m_atlas;
};

} // namespace sandbox::timetravel
