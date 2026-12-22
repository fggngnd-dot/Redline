#include "places/PlaceArt.h"

#include "Random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <redline/Font.h>
#include <redline/Log.h>
#include <string>
#include <vector>

namespace sandbox {

namespace {

constexpr int kSheet = 2048;
std::array<ArtRef, size_t(ArtId::Count)> g_art{};

enum Face { Bold, Wide, Script, Serif, Tall };

struct Canvas {
    std::vector<uint8_t>& img;
    const std::array<redline::Font, 5>& fonts;
    int x0, y0, w, h; // the cell

    void fill(int ax, int ay, int bx, int by, uint32_t rgb) const
    {
        ax = std::clamp(ax, 0, w); bx = std::clamp(bx, 0, w);
        ay = std::clamp(ay, 0, h); by = std::clamp(by, 0, h);
        for (int y = ay; y < by; ++y)
            for (int x = ax; x < bx; ++x) {
                uint8_t* p = &img[(size_t(y0 + y) * kSheet + size_t(x0 + x)) * 4];
                p[0] = uint8_t(rgb >> 16);
                p[1] = uint8_t(rgb >> 8);
                p[2] = uint8_t(rgb);
                p[3] = 255;
            }
    }
    void all(uint32_t rgb) const { fill(0, 0, w, h, rgb); }
    void frame(int t, uint32_t rgb) const
    {
        fill(0, 0, w, t, rgb);
        fill(0, h - t, w, h, rgb);
        fill(0, 0, t, h, rgb);
        fill(w - t, 0, w, h, rgb);
    }
    void disc(float cx, float cy, float r, uint32_t rgb) const
    {
        for (int y = int(cy - r); y <= int(cy + r); ++y)
            for (int x = int(cx - r); x <= int(cx + r); ++x)
                if ((float(x) - cx) * (float(x) - cx) + (float(y) - cy) * (float(y) - cy) <= r * r)
                    fill(x, y, x + 1, y + 1, rgb);
    }
    // Text centred on cx (or left-aligned at cx when left), baseline at by.
    void text(const std::string& s, Face f, float px, float cx, float by, uint32_t rgb, bool left = false) const
    {
        const redline::Font& font = fonts[size_t(f)];
        if (!font.loaded())
            return;
        const uint8_t c[3] = {uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb)};
        const float tw = font.measure(s, px);
        font.draw(img, kSheet, kSheet, s, float(x0) + (left ? cx : cx - tw * 0.5f), float(y0) + by, px, c);
    }
    // Text as big as fits in a box (centred).
    void fit(const std::string& s, Face f, float bx0, float by0, float bx1, float by1, uint32_t rgb) const
    {
        const redline::Font& font = fonts[size_t(f)];
        if (!font.loaded())
            return;
        float px = (by1 - by0) * 1.05f;
        const float tw = font.measure(s, px);
        if (tw > (bx1 - bx0))
            px *= (bx1 - bx0) / tw;
        const float asc = font.ascent(px), desc = font.descent(px);
        const float base = by0 + ((by1 - by0) - (asc + desc)) * 0.5f + asc;
        text(s, f, px, (bx0 + bx1) * 0.5f, base, rgb);
    }
    // Left text and a right-aligned price on one line.
    void priceLine(const std::string& item, const std::string& price, Face f, float px, float lx, float rx, float by,
                   uint32_t rgb, uint32_t priceRgb) const
    {
        text(item, f, px, lx, by, rgb, true);
        const redline::Font& font = fonts[size_t(f)];
        if (font.loaded())
            text(price, f, px, rx - font.measure(price, px), by, priceRgb, true);
    }
};

struct Item {
    ArtId id;
    int w, h;
    std::function<void(const Canvas&)> paint;
};

uint32_t mix(uint32_t a, uint32_t b, float t)
{
    auto ch = [&](int s) {
        const float x = float((a >> s) & 255), y = float((b >> s) & 255);
        return uint32_t(std::clamp(x + (y - x) * t, 0.0f, 255.0f)) << s;
    };
    return ch(16) | ch(8) | ch(0);
}

// A product label: a brand colour, its name, and a band.
std::function<void(const Canvas&)> label(const char* name, uint32_t bg, uint32_t fg, uint32_t band, Face f,
                                         const char* line2 = "")
{
    return [=](const Canvas& c) {
        c.all(bg);
        c.fill(0, c.h * 70 / 100, c.w, c.h * 84 / 100, band);
        c.fill(0, 0, c.w, c.h * 8 / 100, mix(bg, 0x000000, 0.3f));
        c.fit(name, f, 8, float(c.h) * 0.22f, float(c.w - 8), float(c.h) * 0.58f, fg);
        if (line2[0])
            c.fit(line2, Bold, 14, float(c.h) * 0.71f, float(c.w - 14), float(c.h) * 0.83f, bg);
    };
}

std::function<void(const Canvas&)> poster(const char* top, const char* big, const char* bottom, uint32_t bg, uint32_t fg,
                                          uint32_t accent)
{
    return [=](const Canvas& c) {
        c.all(bg);
        c.frame(6, accent);
        c.fit(top, Tall, 16, float(c.h) * 0.06f, float(c.w - 16), float(c.h) * 0.2f, fg);
        c.fill(16, c.h * 24 / 100, c.w - 16, c.h * 62 / 100, accent);
        c.fit(big, Bold, 24, float(c.h) * 0.3f, float(c.w - 24), float(c.h) * 0.56f, bg);
        c.fit(bottom, Tall, 16, float(c.h) * 0.68f, float(c.w - 16), float(c.h) * 0.9f, fg);
    };
}

std::function<void(const Canvas&)> painting(uint64_t seed)
{
    return [=](const Canvas& c) {
        // An abstract canvas in a gilt-ish frame: colour fields and a few strokes.
        Random rng(seed);
        const uint32_t pal[][3] = {{0x24384F, 0xD9A441, 0xE8DCC2}, {0x6B2E2A, 0xC98B5E, 0x2F3B30}, {0x3D5A4C, 0xE0C9A6, 0x8F3B2B}};
        const auto& p = pal[seed % 3];
        for (int y = 0; y < c.h; ++y)
            c.fill(0, y, c.w, y + 1, mix(p[0], p[2], float(y) / float(c.h)));
        for (int i = 0; i < 7; ++i) {
            const int x = rng.range(10, c.w - 60), y = rng.range(10, c.h - 50);
            c.fill(x, y, x + rng.range(30, 140), y + rng.range(12, 60), p[size_t(rng.range(0, 2))]);
        }
        c.disc(float(c.w) * rng.range(0.3f, 0.7f), float(c.h) * rng.range(0.3f, 0.6f), float(c.h) * 0.16f, p[1]);
        c.frame(14, 0x8C6A2F);
        c.frame(5, 0x4A3614);
    };
}

std::vector<Item> items()
{
    using A = ArtId;
    std::vector<Item> v;
    // --- Portly's Italian Beef ---
    auto menu = [](const char* title, std::vector<std::pair<const char*, const char*>> lines, const char* foot) {
        return [=](const Canvas& c) {
            c.all(0x14213F);
            c.frame(8, 0xFFE14D);
            c.fit(title, Tall, 24, 14, float(c.w - 24), 70, 0xFFE14D);
            c.fill(24, 80, c.w - 24, 84, 0xFFE14D);
            float y = 128.0f;
            for (const auto& [item, price] : lines) {
                c.priceLine(item, price, Tall, 40.0f, 30.0f, float(c.w - 30), y, 0xFFFFFF, 0xFFE14D);
                y += 44.0f;
            }
            c.fit(foot, Script, 30, float(c.h - 48), float(c.w - 30), float(c.h - 14), 0xF2A33A);
        };
    };
    v.push_back({A::MenuBeef, 640, 360,
                 menu("ITALIAN BEEF", {{"ITALIAN BEEF", "8.99"}, {"BIG BEEF", "11.49"}, {"BEEF & SAUSAGE COMBO", "12.49"},
                                       {"BEEF ON A ROLL, DIPPED", "+.50"}, {"GIARDINIERA (HOT)", "+.75"}},
                      "Dipped, hot or sweet. Just ask.")});
    v.push_back({A::MenuDogs, 640, 360,
                 menu("HOT DOGS", {{"SHY TOWN DOG", "4.99"}, {"CHAR DOG", "5.49"}, {"DEPRESSION DOG", "3.99"},
                                   {"MAXWELL ST. POLISH", "6.49"}, {"TAMALE", "2.49"}},
                      "No ketchup. We mean it.")});
    v.push_back({A::MenuSides, 640, 360,
                 menu("SIDES & DRINKS", {{"FRESH CUT FRIES", "3.49"}, {"CHEESE FRIES", "4.49"}, {"ONION RINGS", "4.29"},
                                         {"LEMON ICE", "2.99"}, {"COCA-COLADA", "1.99"}},
                      "Since 1961")});
    v.push_back({A::PortlysPoster, 512, 256, [](const Canvas& c) {
                     c.all(0xFFE14D);
                     c.frame(10, 0x1D3E8A);
                     c.fit("PORTLY'S", Bold, 30, 24, float(c.w - 30), 120, 0x1D3E8A);
                     c.fit("The juiciest beef in Shy Town", Script, 30, 134, float(c.w - 30), 186, 0xB0151E);
                     c.fit("FAMILY OWNED SINCE 1961", Tall, 60, 196, float(c.w - 60), 236, 0x1D3E8A);
                 }});
    auto pennant = [](const char* team, uint32_t bg, uint32_t fg) {
        return [=](const Canvas& c) {
            c.all(bg);
            c.fill(0, 0, c.w, 10, fg);
            c.fill(0, c.h - 10, c.w, c.h, fg);
            c.fit(team, Tall, 16, 14, float(c.w - 16), float(c.h - 14), fg);
        };
    };
    v.push_back({A::PennantGrubs, 320, 96, pennant("SHY TOWN IVIES", 0x0E3386, 0xFFFFFF)});
    v.push_back({A::PennantBores, 320, 96, pennant("GALES", 0x0B162A, 0xC83803)});
    v.push_back({A::PennantStox, 320, 96, pennant("STOKERS", 0x111111, 0xC4CED4)});
    v.push_back({A::PennantBullies, 320, 96, pennant("BLIZZARD", 0xCE1141, 0x111111)});
    // --- 7-Elevated ---
    v.push_back({A::SlurrpeePoster, 256, 384, poster("BRAIN FREEZE SEASON", "SLURRPEE", "ANY SIZE 99c", 0x1E7A3E, 0xFFFFFF, 0xF26B21)});
    v.push_back({A::LottoPoster, 256, 384, poster("KASKAW LOTTERY", "MEGA MAYBES", "JACKPOT $212 MILLION-ISH", 0x2B1B5E, 0xFFD84A, 0xE63946)});
    v.push_back({A::HotDogPoster, 256, 384, poster("ROLLER GRILL", "2 DOGS $3", "ROLLING SINCE THIS MORNING", 0xF4E3C1, 0xB0151E, 0xB0151E)});
    v.push_back({A::Open24, 384, 128, [](const Canvas& c) {
                     c.all(0x0E0E10);
                     c.fit("OPEN 24 HOURS", Tall, 16, 18, float(c.w - 16), float(c.h - 18), 0xFF4D3D);
                 }});
    v.push_back({A::NoLoitering, 256, 128, [](const Canvas& c) {
                     c.all(0xF2F2F2);
                     c.frame(6, 0xC1121F);
                     c.fit("NO LOITERING", Bold, 16, 14, float(c.w - 16), 66, 0xC1121F);
                     c.fit("VIOLATORS WILL BE STARED AT", Tall, 16, 78, float(c.w - 16), 110, 0x222222);
                 }});
    v.push_back({A::AtmSign, 256, 128, [](const Canvas& c) {
                     c.all(0x117ACA);
                     c.fit("ATM", Wide, 20, 10, float(c.w - 20), 84, 0xFFFFFF);
                     c.fit("FEES MAY APPLY. THEY WILL.", Tall, 16, 92, float(c.w - 16), 118, 0xDDEEFF);
                 }});
    v.push_back({A::CigaretteRack, 640, 320, [](const Canvas& c) {
                     // Rows of cigarette packs behind the counter.
                     const uint32_t packs[][2] = {{0xC8102E, 0xFFFFFF}, {0x1C7C54, 0xFFFFFF}, {0x0B2D6B, 0xE8D49A},
                                                  {0xF2F2F2, 0xC8102E}, {0x6E1E3A, 0xF2C230}, {0x222222, 0xC4CED4}};
                     const char* names[] = {"MARLBRO", "NEWPORK", "CAMELOT", "PARLIAMINT", "WINSTUN", "LUCKY STRIKEOUT"};
                     c.all(0x2A2A2E);
                     const int cols = 12, rows = 4, pw = c.w / cols, ph = c.h / rows;
                     for (int r = 0; r < rows; ++r)
                         for (int k = 0; k < cols; ++k) {
                             const int b = (k / 2 + r) % 6;
                             const int x = k * pw + 4, y = r * ph + 6;
                             c.fill(x, y, x + pw - 8, y + ph - 16, packs[b][0]);
                             c.fill(x, y + (ph - 16) * 2 / 3, x + pw - 8, y + ph - 16, 0xEEEEEE);
                             c.fit(names[b], Tall, float(x + 3), float(y + 10), float(x + pw - 11), float(y + ph / 2), packs[b][1]);
                             c.fill(k * pw, (r + 1) * ph - 8, (k + 1) * pw, (r + 1) * ph - 4, 0x9A9AA0);
                         }
                 }});
    // --- Product labels ---
    v.push_back({A::LabelLazys, 160, 160, label("LAZY'S", 0xFFD100, 0xD52B1E, 0xD52B1E, Bold, "CLASSIC")});
    v.push_back({A::LabelDoritnos, 160, 160, label("DORITNOS", 0xE4002B, 0xFFFFFF, 0x111111, Wide, "NACHO-ISH")});
    v.push_back({A::LabelCheatos, 160, 160, label("CHEATOS", 0xF68B1F, 0x1F4E9C, 0x1F4E9C, Bold, "FLAMIN'")});
    v.push_back({A::LabelPringgles, 160, 160, label("PRINGGLES", 0xC8102E, 0xFFFFFF, 0xF2C230, Bold, "ORIGINAL")});
    v.push_back({A::LabelSnackers, 160, 160, label("SNACKERS", 0x4B2A1A, 0x2D6BD6, 0xE8DCC2, Bold, "PEANUT")});
    v.push_back({A::LabelMMmm, 160, 160, label("M&MMM", 0x5B3A29, 0xFFD100, 0xFFD100, Bold, "CHOCOLATE")});
    v.push_back({A::LabelKitKot, 160, 160, label("KIT KOT", 0xD2102C, 0xFFFFFF, 0xFFFFFF, Script, "GIVE ME A BREAK")});
    v.push_back({A::LabelTwinkles, 160, 160, label("TWINKLES", 0xFFFFFF, 0x1D4E9C, 0xD2102C, Script, "GOLDEN CAKES")});
    v.push_back({A::LabelColada, 160, 160, label("Coca-Colada", 0xC8102E, 0xFFFFFF, 0xFFFFFF, Script, "CLASSIC")});
    v.push_back({A::LabelPepsy, 160, 160, label("PEPSY", 0x004B93, 0xFFFFFF, 0xE32934, Wide, "COLA")});
    v.push_back({A::LabelDooom, 160, 160, label("MOUNTAIN DOOOM", 0x1A7F2E, 0xD7F200, 0xD7F200, Bold, "CITRUS")});
    v.push_back({A::LabelPepperoni, 160, 160, label("DR PEPPERONI", 0x6E1E2A, 0xFFFFFF, 0xF2F2F2, Serif, "23 FLAVORS")});
    v.push_back({A::LabelRedBully, 160, 160, label("RED BULLY", 0x1C2F5C, 0xE32934, 0xC4CED4, Bold, "ENERGY")});
    v.push_back({A::LabelAquafinal, 160, 160, label("AQUAFINAL", 0x5BB8E8, 0x0B3C7D, 0xFFFFFF, Wide, "WATER")});
    v.push_back({A::LabelGatoraid, 160, 160, label("GATORAID", 0xF26B21, 0xFFFFFF, 0x111111, Bold, "THIRST")});
    v.push_back({A::LabelMonstrous, 160, 160, label("MONSTROUS", 0x111111, 0x7BD62B, 0x7BD62B, Tall, "ENERGY")});
    v.push_back({A::LabelCereal, 160, 160, label("FROSTED FLAKES-ISH", 0x1D5FBF, 0xFFFFFF, 0xF26B21, Bold, "CEREAL")});
    v.push_back({A::LabelDetergent, 160, 160, label("TYDE", 0xF26B21, 0x0B3C7D, 0xFFD100, Bold, "DETERGENT")});
    v.push_back({A::LabelMotorOil, 160, 160, label("CASTROLL", 0x0B7A3E, 0xFFFFFF, 0xC8102E, Bold, "5W-30")});
    v.push_back({A::LabelBread, 160, 160, label("GONHELLA", 0xF7F2E6, 0xB0151E, 0x2D6A30, Script, "FRENCH ROLLS")});
    // --- Union Lake Bank ---
    v.push_back({A::ChasedLogo, 768, 192, [](const Canvas& c) {
                     c.all(0xFFFFFF);
                     // An octagon-free mark: four blue squares chasing each other round a white one.
                     const int s = 150, x = 24, y = 21;
                     c.fill(x, y, x + s, y + s, 0x117ACA);
                     c.fill(x + 40, y + 40, x + s - 40, y + s - 40, 0xFFFFFF);
                     c.fill(x + 40, y, x + s - 40, y + 40, 0x0B5C99);
                     c.fill(x + s - 40, y + 40, x + s, y + s - 40, 0x0B5C99);
                     c.fit("UNION LAKE", Wide, 200, 30, float(c.w - 20), 128, 0x117ACA);
                     c.fit("WE'LL FIND YOU", Tall, 200, 136, float(c.w - 200), 176, 0x5A6B7B);
                 }});
    v.push_back({A::BankPosterLoans, 256, 384, poster("UNION LAKE HOME LOANS", "6.9% APR*", "*WE KNOW WHERE YOU LIVE", 0xFFFFFF, 0x117ACA, 0x117ACA)});
    v.push_back({A::BankPosterChecking, 256, 384, poster("NEW CHECKING", "GET $200*", "*FEES MAY OUTRUN YOU", 0x0B2D4F, 0xFFFFFF, 0x117ACA)});
    auto teller = [](const char* n) {
        return [=](const Canvas& c) {
            c.all(0x0B2D4F);
            c.frame(6, 0xC9A45C);
            c.fit(n, Tall, 20, 14, float(c.w - 20), float(c.h - 14), 0xFFFFFF);
        };
    };
    v.push_back({A::Teller1, 128, 128, teller("1")});
    v.push_back({A::Teller2, 128, 128, teller("2")});
    v.push_back({A::Teller3, 128, 128, teller("3")});
    v.push_back({A::Teller4, 128, 128, teller("4")});
    v.push_back({A::StaffOnly, 384, 128, [](const Canvas& c) {
                     c.all(0xF2F2F2);
                     c.frame(5, 0x333333);
                     c.fit("AUTHORIZED PERSONNEL ONLY", Tall, 16, 30, float(c.w - 16), 98, 0x222222);
                 }});
    v.push_back({A::VaultSign, 384, 96, [](const Canvas& c) {
                     c.all(0x1B1B1D);
                     c.fit("VAULT  ·  TIME LOCK ENGAGED", Tall, 14, 22, float(c.w - 14), 76, 0xC9A45C);
                 }});
    v.push_back({A::DepositBoxes, 384, 384, [](const Canvas& c) {
                     // A wall of safe-deposit doors: brushed steel, keyholes, numbers.
                     c.all(0x5E6166);
                     const int cols = 8, rows = 8, bw = c.w / cols, bh = c.h / rows;
                     int n = 101;
                     for (int r = 0; r < rows; ++r)
                         for (int k = 0; k < cols; ++k, ++n) {
                             const int x = k * bw, y = r * bh;
                             for (int yy = y + 3; yy < y + bh - 3; ++yy)
                                 c.fill(x + 3, yy, x + bw - 3, yy + 1, mix(0xB9BEC4, 0x8E949B, float((yy * 7 + k * 13) % 11) / 11.0f));
                             c.disc(float(x + bw / 2 - 9), float(y + bh / 2 + 6), 5.0f, 0x2A2A2C);
                             c.disc(float(x + bw / 2 + 9), float(y + bh / 2 + 6), 5.0f, 0x2A2A2C);
                             c.fit(std::to_string(n), Tall, float(x + 14), float(y + 8), float(x + bw - 14), float(y + 26), 0x2A2A2C);
                         }
                 }});
    v.push_back({A::CashBand, 256, 64, [](const Canvas& c) {
                     // The side of a brick of banknotes: thin pale edges and a paper band.
                     for (int y = 0; y < c.h; ++y)
                         c.fill(0, y, c.w, y + 1, (y % 3 == 0) ? 0x9FB59A : 0xC9D6C2);
                     c.fill(c.w * 2 / 5, 0, c.w * 3 / 5, c.h, 0xE8D9A8);
                     c.fit("$10,000", Tall, float(c.w * 2 / 5 + 3), 8, float(c.w * 3 / 5 - 3), float(c.h - 8), 0x6B4E1A);
                 }});
    v.push_back({A::CashTop, 256, 128, [](const Canvas& c) {
                     // A Kaskaw hundred: green-grey, a portrait oval, big numbers.
                     c.all(0xC7D3C0);
                     c.frame(6, 0x5C7356);
                     c.disc(128.0f, 64.0f, 36.0f, 0x8FA58A);
                     c.disc(128.0f, 58.0f, 16.0f, 0x5C7356);
                     c.fit("100", Serif, 12, 10, 72, 50, 0x3F5A3A);
                     c.fit("100", Serif, 184, 78, 244, 118, 0x3F5A3A);
                     c.fit("STATE OF KASKAW", Tall, 60, 104, 196, 122, 0x3F5A3A);
                 }});
    // --- Homes ---
    v.push_back({A::ForSale, 384, 256, [](const Canvas& c) {
                     c.all(0xFFFFFF);
                     c.fill(0, 0, c.w, 70, 0xD32F2F);
                     c.fit("FOR SALE", Bold, 20, 8, float(c.w - 20), 64, 0xFFFFFF);
                     c.fit("RE/MAXED OUT", Wide, 20, 86, float(c.w - 20), 150, 0x1D3E8A);
                     c.fit("REALTY", Tall, 20, 156, float(c.w - 20), 186, 0xD32F2F);
                     c.fit("CALL 555-0144", Tall, 20, 196, float(c.w - 20), 240, 0x222222);
                 }});
    v.push_back({A::Sold, 384, 128, [](const Canvas& c) {
                     c.all(0xD32F2F);
                     c.fit("SOLD!", Bold, 20, 12, float(c.w - 20), float(c.h - 12), 0xFFFFFF);
                 }});
    v.push_back({A::ReservedUnit2, 256, 192, [](const Canvas& c) {
                     c.all(0xFFFFFF);
                     c.frame(6, 0x1D3E8A);
                     c.fit("RESERVED", Bold, 20, 18, float(c.w - 20), 80, 0x1D3E8A);
                     c.fit("PARKING · UNIT 2", Tall, 20, 94, float(c.w - 20), 130, 0x222222);
                     c.fit("ALL OTHERS TOWED", Tall, 30, 140, float(c.w - 30), 170, 0xD32F2F);
                 }});
    v.push_back({A::HouseNumber, 256, 96, [](const Canvas& c) {
                     c.all(0x1A1A1A);
                     c.fit("4127", Serif, 30, 10, float(c.w - 30), float(c.h - 10), 0xE8D49A);
                 }});
    v.push_back({A::PaintingA, 320, 256, painting(11)});
    v.push_back({A::PaintingB, 320, 256, painting(22)});
    v.push_back({A::PaintingC, 320, 256, painting(36)});
    v.push_back({A::TvPicture, 448, 252, [](const Canvas& c) {
                     // Channel 9 Shy Town news, frozen mid-weather report.
                     for (int y = 0; y < c.h; ++y)
                         c.fill(0, y, c.w, y + 1, mix(0x2E6FB0, 0x0D2C4F, float(y) / float(c.h)));
                     c.fill(0, c.h - 70, c.w, c.h - 26, 0xC1121F);
                     c.fit("BREAKING: IVIES STILL BAD", Tall, 14, float(c.h - 66), float(c.w - 14), float(c.h - 30), 0xFFFFFF);
                     c.fill(0, c.h - 26, c.w, c.h, 0x111111);
                     c.fit("WGN-OPE 9  ·  LAKE EFFECT SNOW 6-10 IN  ·  THE EL IS LATE AGAIN", Tall, 8, float(c.h - 24),
                           float(c.w - 8), float(c.h - 4), 0xF2C230);
                     c.disc(380.0f, 90.0f, 40.0f, 0xF2C230);
                     c.fit("28\xB0", Bold, 40, 40, 220, 150, 0xFFFFFF);
                 }});
    v.push_back({A::Calendar, 192, 256, [](const Canvas& c) {
                     c.all(0xFAFAF7);
                     c.fill(0, 0, c.w, 60, 0x0E3386);
                     c.fit("DECEMBER", Tall, 10, 10, float(c.w - 10), 52, 0xFFFFFF);
                     for (int r = 0; r < 5; ++r)
                         for (int k = 0; k < 7; ++k)
                             c.fill(8 + k * 25, 72 + r * 34, 8 + k * 25 + 21, 72 + r * 34 + 28, (r * 7 + k) == 16 ? 0xF2C230 : 0xE4E4E0);
                 }});
    return v;
}

} // namespace

void registerPlaceArt(redline::TextureLibrary& library)
{
    const char* files[5] = {"fonts/anton/Anton-Regular.ttf", "fonts/archivoblack/ArchivoBlack-Regular.ttf",
                            "fonts/lobster/Lobster-Regular.ttf", "fonts/abrilfatface/AbrilFatface-Regular.ttf",
                            "fonts/bebasneue/BebasNeue-Regular.ttf"};
    std::array<redline::Font, 5> fonts;
    for (int i = 0; i < 5; ++i)
        fonts[size_t(i)].load(redline::assetPath(files[i]));
    auto pixels = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(255));
    // Shelf packing: tallest first.
    std::vector<Item> list = items();
    std::stable_sort(list.begin(), list.end(), [](const Item& a, const Item& b) { return a.h > b.h; });
    struct Shelf {
        int y, h, x;
    };
    std::vector<Shelf> shelves;
    int top = 0;
    redline::TextureLayerDesc d;
    d.name = "place_art";
    d.albedoPixels = pixels;
    d.pixelsWidth = d.pixelsHeight = kSheet;
    d.tileMetres = 1.0f;
    d.flatRoughness = 0.45f;
    d.normalStrength = 0.0f;
    const int layer = library.add(d);
    const int pad = 4;
    for (const Item& it : list) {
        // The first shelf with room (tall enough, wide enough), else a new one.
        Shelf* shelf = nullptr;
        for (Shelf& sh : shelves)
            if (sh.h >= it.h && sh.x + it.w <= kSheet) {
                shelf = &sh;
                break;
            }
        if (!shelf) {
            if (top + it.h > kSheet) {
                redline::log::warn("Place art sheet is full");
                break;
            }
            shelves.push_back({top, it.h, 0});
            top += it.h + pad;
            shelf = &shelves.back();
        }
        const int x = shelf->x, y = shelf->y;
        shelf->x += it.w + pad;
        Canvas c{*pixels, fonts, x, y, it.w, it.h};
        it.paint(c);
        ArtRef& r = g_art[size_t(int(it.id))];
        r.layer = layer;
        const float inset = 1.5f;
        r.uv0 = {(float(x) + inset) / kSheet, (float(y) + inset) / kSheet};
        r.uv1 = {(float(x + it.w) - inset) / kSheet, (float(y + it.h) - inset) / kSheet};
        r.aspect = float(it.w) / float(it.h);
    }
}

const ArtRef& placeArt(ArtId id) { return g_art[size_t(int(id))]; }

ArtId productLabel(int index)
{
    const int n = ((index % kProductLabelCount) + kProductLabelCount) % kProductLabelCount;
    return ArtId(int(ArtId::LabelLazys) + n);
}

} // namespace sandbox
