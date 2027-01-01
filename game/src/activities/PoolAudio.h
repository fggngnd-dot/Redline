#pragma once
// What a game of bar pool sounds like, all real recordings of real tables
// (assets/sounds/pool/, cut by tools/sounds/build_pool_sounds.py; credits in
// assets/sounds/CREDITS.md): the tip on the cue ball, ball on ball, a ball off
// the rail, the drop into a pocket and its run down the return, the break.

#include <redline/SoundBank.h>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox::activities {

class BarPool;
class BarDarts;
class BarShuffle;
class BarDice;
class BarCornhole;
class ParkChess;
class GolfRound;
class BattingCage;
class Raceway;
class SkateSession;

class PoolAudio {
public:
    explicit PoolAudio(redline::audio::AudioDevice& device);
    // Once per frame, after the game's step: plays what the table did.
    void update(BarPool& pool, const glm::vec3& listener, const glm::vec3& right, bool paused);
    void update(BarDarts& darts, const glm::vec3& listener, const glm::vec3& right, bool paused); // darts thudding in
    void update(BarShuffle& shuffle, const glm::vec3& listener, const glm::vec3& right, bool paused); // weights sliding, clacking, dropping
    void update(BarDice& dice, const glm::vec3& listener, const glm::vec3& right, bool paused);       // the cup shaken and slammed
    void update(BarCornhole& bags, const glm::vec3& listener, const glm::vec3& right, bool paused);   // bags on the boards and the grass
    void update(ParkChess& chess, const glm::vec3& listener, const glm::vec3& right, bool paused);    // pieces set down, the clock
    void update(BattingCage& cage, const glm::vec3& listener, const glm::vec3& right, bool paused);  // the crack of the bat, the net
    void update(GolfRound& golf, const glm::vec3& listener, const glm::vec3& right, bool paused);     // putts, rails, the cup, the water
    void update(Raceway& raceway, const glm::vec3& listener, const glm::vec3& right, bool paused);   // the karts' engines, the tyre walls
    void update(SkateSession& skate, const glm::vec3& listener, const glm::vec3& right, bool paused); // wheels rolling, pops, landings, grinds

private:
    void play(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, float pitch,
              const glm::vec3& listener, const glm::vec3& right);

    redline::audio::AudioDevice& m_device;
    std::vector<redline::audio::ClipPtr> m_click, m_cue, m_cushion, m_pocket, m_break, m_dart, m_slide, m_clack, m_gutter, m_cupShake, m_cupSlam, m_bagBoard, m_bagGround, m_chessPiece, m_chessCapture, m_chessClock, m_golfPutt, m_golfCup, m_golfSplash, m_bat, m_kartTyres;
    redline::audio::ClipPtr m_kartIdle, m_kartTrack, m_skateRollClip, m_skateGrindClip;
    std::vector<redline::audio::ClipPtr> m_skatePop, m_skateLand, m_skateLock;
    std::shared_ptr<redline::audio::LoopVoice> m_skateRoll, m_skateGrind;
    std::vector<std::shared_ptr<redline::audio::LoopVoice>> m_engines;
    std::shared_ptr<redline::audio::LoopVoice> m_trackBed;
    uint32_t m_seed = 0x9b411u;
};

} // namespace sandbox::activities
