#pragma once
// The city talking about itself on Teo's phone (P3). All of it reads the
// city's log (events/CityEvents.h), so what people post and what the papers
// print is what really happened, as the people who saw it understood it.
//
//   * Tribulation: the news. The Shy Town Tribulation's stories (a few game
//     hours after something big, with quotes, the suspect's description, the
//     alderman) and WGUN Channel 9's breaking news (minutes after, a banner on
//     the phone). Manhunts get live updates, and their end (cuffed, got away,
//     killed) gets a story of its own.
//   * Squawk: short posts. Witnesses post within a minute or two of anything
//     loud ("six shots on Halsted, everybody get inside"), the scanner accounts
//     relay the police radio during manhunts, and the rest of the city goes on
//     about the weather, the Constantly Tardy Authority, the Grubs and Pemberton.
//     Teo can post too (lines that fit where he is and what he's up to)...
//   * Flexagram: photos. Teo posts from Pix with a caption; likes, comments and
//     followers come in over the next game hours, more for a selfie, a good
//     filter, a famous spot, and far more for something people are talking about.
//     The city's influencers post their own pictures.
//
// ...and that's the catch: a post made while the police are after him, or a
// photo taken near one of his crimes, gives the police a sighting
// (SocialOutput::sightings: the game logs it, and the manhunt and the
// detectives get a fresh fix on him in the clothes he's wearing).
//
// Saved with the game ("social ..." lines).

#include "events/CityEvents.h"
#include "phone/Phone.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::phone {

enum class Outlet : uint8_t { Tribulation, Channel9 };
const char* outletName(Outlet o); // "SHY TOWN TRIBULATION", "WGUN CHANNEL 9"

struct NewsStory {
    uint32_t id = 0;
    uint32_t event = 0;     // the city event it's about (0: none)
    Outlet outlet = Outlet::Tribulation;
    bool breaking = false;  // Channel 9's live banner
    std::string headline;
    std::string dek;        // the line under the headline
    std::vector<std::string> body; // paragraphs
    std::string byline;     // "By Marisa Okonkwo, Tribulation staff"
    std::string when;       // "Oct 17, 9:05 PM"
    std::string place;      // the district
    float time = 0.0f;      // game seconds it was published
    int severity = 1;
    bool aboutTeo = false;
    bool read = false;
};

enum class Network : uint8_t { Squawk, Flexagram };

// A picture in an NPC's Flexagram post: drawn by PhoneView from these (no image files).
enum class Art : uint8_t { Skyline, Lakefront, Food, Car, Neon, Gym, Coffee, Street, Count };

struct Post {
    uint32_t id = 0;
    Network net = Network::Squawk;
    std::string handle;    // "@pilsnerpaula" (Teo: "@teomarisol")
    std::string name;      // "Paula Mendez"
    uint32_t color = 0x808080; // avatar
    bool verified = false;
    std::string text;
    std::string when;      // "9:05 PM"
    float time = 0.0f;     // game seconds
    uint32_t event = 0;    // the city event it's about (0: chatter)
    bool teo = false;
    // Flexagram:
    std::string photo;     // Teo's: the photo's file (Pix)
    Art art = Art::Count;  // an NPC's picture
    uint32_t artSeed = 0;
    std::string place;
    int likes = 0, reposts = 0;
    float likesTarget = 0.0f; // where a post of Teo's is heading (they come in over game hours)
    bool liked = false;       // Teo liked it
    std::vector<std::pair<std::string, std::string>> comments; // handle, text
};

// Where Teo is and what's going on, for the posts he can make and the city's chatter.
struct SocialContext {
    float time = 0.0f;       // game seconds
    float hour = 12.0f;
    std::string date;        // "Oct 17"
    int month = 10;          // 1..12
    glm::vec3 teo{0.0f};
    std::string place;       // radioPlace of where Teo is
    int wanted = 0;
    bool driving = false;
    std::string weather;     // "rain", "snow", "storm", "fog", "clear", "overcast", "lake effect", "blizzard"
    float temperature = 15.0f; // C
    std::string outfitText;  // Teo's look, as a witness would say it (for comments that recognise him)
};

struct Sighting {
    glm::vec3 where{0.0f};
    std::string source;      // "a Squawk post", "a Flexagram photo"
};

struct SocialOutput {
    std::vector<Sighting> sightings;
};

class Social {
public:
    Social();

    // Reads what's new in the log, publishes what's due, grows likes. Banners go
    // through phone.notify.
    void step(const events::CityEventLog& log, const SocialContext& ctx, Phone& phone, SocialOutput& out);

    // ---- The screens (Phone calls these for its social screens) ----
    int itemCount(Screen s) const;
    // Enter on row `row` of screen `s` (may open another screen through phone).
    void select(Phone& phone, Screen s, int row, const PhoneContext& ctx, PhoneOutput& out);
    // From the Pix photo screen: post this photo (opens the caption screen).
    void beginPhotoPost(Phone& phone, const Photo& photo);

    const std::vector<NewsStory>& news() const { return m_news; } // oldest first
    std::vector<const Post*> feed(Network n) const;               // newest first
    const NewsStory* openStory() const;
    // What Teo could post on Squawk now / caption choices for the pending photo.
    const std::vector<std::string>& composeOptions() const { return m_compose; }
    const std::vector<std::string>& captionOptions() const { return m_captions; }
    const Photo* pendingPhoto() const { return m_pendingPhoto.file.empty() ? nullptr : &m_pendingPhoto; }
    int unreadNews() const;
    int newPosts(Network n) const { return n == Network::Squawk ? m_newSquawks : m_newFlex; }
    int followers(Network n) const { return n == Network::Squawk ? m_squawkFollowers : m_flexFollowers; }
    int teoPosts(Network n) const;
    // A short note shown once on a feed screen ("Your post got noticed..."): "" none.
    const std::string& toast() const { return m_toast; }

    // Squawk handles and names are our own; Teo's accounts:
    static constexpr const char* kTeoHandle = "@teomarisol";

    // ---- Saving ----
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

    // ---- Checks and screenshots ----
    // Publishes everything due now (no waiting for the delays).
    void publishAllForTest(const events::CityEventLog& log, const SocialContext& ctx, Phone& phone);
    // Fills the feeds with an evening's worth of chatter (screenshot runs).
    void seedForTest(const SocialContext& ctx, int posts);
    float nextChatter() const { return m_nextChatter; }

private:
    struct Pending {
        float at = 0.0f;        // game seconds it goes out
        uint32_t event = 0;
        int what = 0;           // 0 witness post, 1 Channel 9 breaking, 2 Tribulation story, 3 scanner post, 4 Flexagram from the scene
        int variant = 0;
    };
    void readLog(const events::CityEventLog& log, const SocialContext& ctx);
    void publish(const Pending& p, const events::CityEventLog& log, const SocialContext& ctx, Phone& phone);
    void chatter(const SocialContext& ctx, Phone& phone);
    void influencer(const SocialContext& ctx);
    void growTeoPosts(const SocialContext& ctx, Phone& phone, float dt);
    void refreshCompose(const SocialContext& ctx, const events::CityEventLog& log);
    void postTeo(Network net, const std::string& text, const SocialContext& ctx, const events::CityEventLog& log, SocialOutput& out);
    Post& addPost(Post p);
    void addStory(NewsStory s, Phone& phone, const SocialContext& ctx);
    uint32_t rnd();
    float rndf() { return float(rnd() % 10000u) / 10000.0f; }

    std::vector<NewsStory> m_news;
    std::vector<Post> m_posts;
    std::vector<Pending> m_pending;
    uint32_t m_seenVersion = 0;
    std::vector<std::pair<uint32_t, int>> m_covered; // event id -> highest stars/severity already covered
    uint32_t m_nextId = 1;
    uint32_t m_seed = 0x5eed1u;
    int m_open = -1;                 // the story open on the Article screen
    std::vector<std::string> m_compose, m_captions;
    Photo m_pendingPhoto;
    int m_newSquawks = 0, m_newFlex = 0;
    int m_squawkFollowers = 112, m_flexFollowers = 38;
    float m_nextChatter = 30.0f, m_nextInfluencer = 90.0f;
    float m_lastTime = -1.0f;
    float m_lastBanner = -1e9f;
    std::string m_toast;
    float m_toastUntil = 0.0f;
    // Sightings waiting for a post to be made (postTeo -> step's out).
    std::vector<Sighting> m_sightings;
    float m_composeAt = -1e9f;
    bool m_quiet = false;
    const events::CityEventLog* m_log = nullptr; // the log of the last step (select() builds posts from it)
    SocialContext m_ctx;                          // the last step's context
};

// The district part of a radioPlace ("Halsted near Madcap Street, Pilsner" -> "Pilsner").
std::string districtOf(const std::string& place);
// The street part ("Halsted near Madcap Street").
std::string streetOf(const std::string& place);

} // namespace sandbox::phone
