// Headless: no ball is lost by the sums or stuck for good, a machine is worth what its
// nails say, a skilled thumb does better, and a full field costs next to nothing.
#include "../src/Pachinko.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using deck::Pachinko;
namespace {
int g_failed = 0;
void check(bool ok, const char* what, double value)
{
    std::printf("  %s %s (%.3f)\n", ok ? "ok  " : "FAIL", what, value);
    g_failed += !ok;
}
struct Run { int shot = 0, back = 0, in = 0, lost = 0, left = 0; std::vector<int> by; double paid() const { return shot > back ? double(in * Pachinko::kPays) / double(shot - back) : 0.0; } };
Run play(uint64_t seed, float loose, float power, int balls)
{
    Pachinko p(seed, loose);
    Run r;
    r.by.resize(p.pockets().size());
    std::vector<Pachinko::Event> ev;
    float rest = 0.0f;
    while (r.shot < balls || (!p.balls().empty() && rest < 60.0f)) {
        if (r.shot < balls)
            r.shot += p.shoot(power);
        else
            rest += 1.0f / 60.0f;
        p.step(1.0f / 60.0f);
        ev.clear();
        p.drain(ev);
        for (const auto& e : ev) {
            r.back += e.what == Pachinko::What::Back;
            r.lost += e.what == Pachinko::What::Lost;
            if (e.what == Pachinko::What::Pocket)
                ++r.in, ++r.by[size_t(e.pocket)];
        }
    }
    r.left = int(p.balls().size());
    for (const auto& b : p.balls())
        std::printf("    stuck at %.4f, %.4f\n", double(b.at.x), double(b.at.y));
    return r;
}
} // namespace

int main(int argc, char**)
{
    std::printf("%zu nails\n", Pachinko(1).nails().size());
    if (argc > 1)
        for (float power = 0.0f; power <= 1.001f; power += 0.05f) {
            const Run r = play(5, 0.0f, power, 600);
            std::printf("power %.2f: back %d, pays %.0f%%, pockets", double(power), r.back, r.paid() * 100.0);
            for (int n : r.by)
                std::printf(" %d", n);
            std::printf("\n");
        }
    double best = 0.0, at = 0.0;
    for (float power = 0.30f; power <= 1.001f; power += 0.05f) {
        double sum = 0.0;
        for (uint64_t s = 1; s <= 6; ++s) {
            const Run r = play(s, 0.0f, power, 400);
            sum += r.paid() / 6.0;
            if (r.shot != r.back + r.in + r.lost + r.left || r.left)
                check(false, "every ball is accounted for", r.left);
        }
        if (sum > best)
            best = sum, at = double(power);
    }
    check(best > 0.80 && best < 1.05, "an even machine, played well, about gives your balls back", best);
    double tight = 0.0, loose = 0.0, wild = 0.0;
    for (uint64_t s = 11; s <= 20; ++s) {
        tight += play(s, -1.0f, float(at), 500).paid() / 10.0;
        loose += play(s, 1.0f, float(at), 500).paid() / 10.0;
        wild += play(s, 0.0f, 1.0f, 500).paid() / 10.0;
    }
    check(tight < best * 0.8, "a tight machine eats them", tight);
    check(loose > 1.1, "a loose one pays", loose);
    check(wild < best * 0.9, "flat out is no way to play", wild);
    check(play(3, 0.0f, 0.0f, 50).back == 50, "too soft and it comes back to you", 0);
    Pachinko p(9, 0.0f);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 3600; ++i) {
        p.shoot(float(at));
        p.step(1.0f / 60.0f);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 3600.0;
    check(ms < 0.3, "ms a frame at full speed", ms);
    std::printf(g_failed ? "%d failed\n" : "all checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
