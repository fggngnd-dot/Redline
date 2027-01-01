#include "activities/PoolAudio.h"

#include "activities/BarCornhole.h"
#include "activities/ParkChess.h"
#include "activities/GolfRound.h"
#include "activities/BattingCage.h"
#include "activities/Raceway.h"
#include "activities/SkateSession.h"
#include "activities/BarDarts.h"
#include "activities/BarDice.h"
#include "activities/BarShuffle.h"
#include "activities/Pool.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

using redline::audio::ClipPtr;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

PoolAudio::PoolAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_click = bank.takes("pool/click");
    m_cue = bank.takes("pool/cue");
    m_cushion = bank.takes("pool/cushion");
    m_pocket = bank.takes("pool/pocket");
    m_break = bank.takes("pool/break");
    m_dart = bank.takes("pool/dart");
    m_slide = bank.takes("pool/slide");
    m_clack = bank.takes("pool/clack");
    m_gutter = bank.takes("pool/gutter");
    m_cupShake = bank.takes("pool/cupshake");
    m_cupSlam = bank.takes("pool/cupslam");
    m_bagBoard = bank.takes("pool/bagboard");
    m_bagGround = bank.takes("pool/bagground");
    m_chessPiece = bank.takes("pool/chess_piece");
    m_chessCapture = bank.takes("pool/chess_capture");
    m_chessClock = bank.takes("pool/chess_clock");
    m_golfPutt = bank.takes("pool/golf_putt");
    m_golfCup = bank.takes("pool/golf_cup");
    m_golfSplash = bank.takes("pool/golf_splash");
    m_bat = bank.takes("pool/bat");
    m_kartTyres = bank.takes("pool/kart_tyres");
    m_kartIdle = bank.get("pool/kart_idle");
    m_kartTrack = bank.get("pool/kart_track");
    m_skateRollClip = bank.get("pool/skate_roll");
    m_skateGrindClip = bank.get("pool/skate_grind");
    m_skatePop = bank.takes("pool/skate_pop");
    m_skateLand = bank.takes("pool/skate_land");
    m_skateLock = bank.takes("pool/skate_lock");
}

void PoolAudio::play(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, const glm::vec3& listener,
                     const glm::vec3& right)
{
    if (takes.empty())
        return;
    auto unit = [&] {
        m_seed = m_seed * 1664525u + 1013904223u;
        return float(m_seed >> 8) / float(1u << 24);
    };
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float g = gain / (1.0f + dist * dist * 0.08f);
    if (dist > 30.0f || g < 0.003f)
        return;
    OneShotVoice::Params p;
    p.gain = g;
    p.pan = dist > 0.4f ? glm::dot(d / dist, right) * 0.7f : 0.0f;
    p.pitch = pitch * (0.96f + 0.08f * unit());
    p.cutoffHz = 16000.0f / (1.0f + dist / 40.0f);
    p.delay = dist / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[size_t(unit() * float(takes.size())) % takes.size()], p));
}

void PoolAudio::update(BarPool& pool, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<PoolSound> sounds = pool.takeSounds();
    if (paused)
        return;
    int clicks = 0;
    for (const PoolSound& s : sounds) {
        using K = PoolSound::Kind;
        const float hit = 0.12f + 0.88f * s.strength;
        switch (s.kind) {
        case K::Cue:
            play(m_cue, s.position, 0.6f * hit, 1.0f, listener, right);
            if (pool.game().breaking() || s.strength > 0.85f) // (the rack going: the break recording)
                play(m_break, s.position, 0.7f * s.strength, 1.0f, listener, right);
            break;
        case K::Balls:
            if (++clicks <= 6 && !(pool.game().breaking() && clicks > 1)) // a break's dozen knocks are in its recording
                play(m_click, s.position, 0.75f * hit, 0.9f + 0.25f * s.strength, listener, right);
            break;
        case K::Cushion: play(m_cushion, s.position, 0.45f * hit, 1.0f, listener, right); break;
        case K::Pocket: play(m_pocket, s.position, 0.6f, 1.0f, listener, right); break;
        case K::Rack: play(m_click, s.position, 0.4f, 0.8f, listener, right); break;
        }
    }
}

void PoolAudio::update(BarDarts& darts, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<glm::vec3> thuds = darts.takeThuds();
    if (paused)
        return;
    for (const glm::vec3& at : thuds)
        play(m_dart, at, 0.7f, 1.0f, listener, right);
}

void PoolAudio::update(BarShuffle& shuffle, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<ShuffleSound> sounds = shuffle.takeSounds();
    if (paused)
        return;
    for (const ShuffleSound& s : sounds) {
        switch (s.kind) {
        // The run of the weight over the beads: a softer, lower rumble for a lag, a hiss for a knock-off.
        case ShuffleSound::Kind::Slide: play(m_slide, s.at, 0.25f + 0.4f * s.strength, 0.85f + 0.3f * s.strength, listener, right); break;
        case ShuffleSound::Kind::Clack: play(m_clack, s.at, 0.2f + 0.7f * s.strength, 1.0f, listener, right); break;
        case ShuffleSound::Kind::Gutter: play(m_gutter, s.at, 0.6f, 0.9f, listener, right); break;
        }
    }
}

void PoolAudio::update(BarDice& dice, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<DiceSound> sounds = dice.takeSounds();
    if (paused)
        return;
    for (const DiceSound& s : sounds)
        play(s.kind == DiceSound::Kind::Shake ? m_cupShake : m_cupSlam, s.at, s.kind == DiceSound::Kind::Shake ? 0.5f : 0.8f, 1.0f, listener, right);
}

void PoolAudio::update(BarCornhole& bags, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<CornholeSound> sounds = bags.takeSounds();
    if (paused)
        return;
    for (const CornholeSound& s : sounds) {
        switch (s.kind) {
        case CornholeSound::Kind::Board: play(m_bagBoard, s.at, 0.25f + 0.65f * s.strength, 1.0f, listener, right); break;
        // Through the hole: the same pellets, muffled and lower, into the box under the deck.
        case CornholeSound::Kind::Hole: play(m_bagBoard, s.at, 0.7f, 0.72f, listener, right); break;
        case CornholeSound::Kind::Ground: play(m_bagGround, s.at, 0.3f + 0.5f * s.strength, 1.0f, listener, right); break;
        }
    }
}

void PoolAudio::update(ParkChess& chess, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<ChessSound> sounds = chess.takeSounds();
    if (paused)
        return;
    for (const ChessSound& s : sounds) {
        switch (s.kind) {
        case ChessSound::Kind::Place: play(m_chessPiece, s.at, 0.55f, 1.0f, listener, right); break;
        case ChessSound::Kind::Capture: play(m_chessCapture, s.at, 0.75f, 1.0f, listener, right); break;
        case ChessSound::Kind::Clock: play(m_chessClock, s.at, 0.6f, 1.0f, listener, right); break;
        }
    }
}

void PoolAudio::update(GolfRound& golf, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<GolfSound> sounds = golf.takeSounds();
    if (paused)
        return;
    for (const GolfSound& s : sounds) {
        switch (s.kind) {
        case GolfSound::Kind::Putt: play(m_golfPutt, s.at, 0.3f + 0.6f * s.strength, 1.0f, listener, right); break;
        // A golf ball off a timber rail: a hard little knock on wood (the shuffleboard gutter takes, pitched up).
        case GolfSound::Kind::Rail: play(m_gutter, s.at, 0.15f + 0.5f * s.strength, 1.6f, listener, right); break;
        case GolfSound::Kind::Cup: play(m_golfCup, s.at, 0.85f, 1.0f, listener, right); break;
        case GolfSound::Kind::Splash: play(m_golfSplash, s.at, 0.7f, 1.0f, listener, right); break;
        }
    }
}

void PoolAudio::update(BattingCage& cage, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<CageSound> sounds = cage.takeSounds();
    if (paused)
        return;
    for (const CageSound& s : sounds) {
        switch (s.kind) {
        case CageSound::Kind::Crack: play(m_bat, s.at, 0.4f + 0.6f * s.strength, 1.0f, listener, right); break;
        case CageSound::Kind::Foul: play(m_bat, s.at, 0.35f, 0.9f, listener, right); break;
        // Into the netting or the padded backstop: a soft bag-like thump.
        case CageSound::Kind::Net: play(m_bagGround, s.at, 0.25f * s.strength, 1.3f, listener, right); break;
        case CageSound::Kind::Mitt: play(m_bagGround, s.at, 0.5f, 1.1f, listener, right); break;
        case CageSound::Kind::Machine: break; // (no clean recording of a wheel machine yet)
        }
    }
}

void PoolAudio::update(Raceway& raceway, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    using redline::audio::LoopVoice;
    const std::vector<RacewaySound> sounds = raceway.takeSounds();
    const KartRace* race = raceway.race();
    // The engines: one loop per kart, the recorded idle pitched up with its revs (a centrifugal clutch:
    // the engine's speed follows the road speed once it bites, and flares on the gas).
    if (m_kartIdle && m_engines.empty() && race) {
        for (int k = 0; k < Raceway::kKarts; ++k) {
            auto v = std::make_shared<LoopVoice>(m_kartIdle, redline::audio::Bus::Effects, 0.37f * float(k));
            m_device.add(v);
            m_engines.push_back(v);
        }
        if (m_kartTrack) {
            m_trackBed = std::make_shared<LoopVoice>(m_kartTrack, redline::audio::Bus::Effects);
            m_device.add(m_trackBed);
        }
    }
    for (size_t k = 0; k < m_engines.size(); ++k) {
        LoopVoice& v = *m_engines[k];
        if (!race || paused) {
            v.gain = 0.0f;
            continue;
        }
        const Kart& kart = race->karts()[k];
        const glm::vec3 at = raceway.toWorld(kart.pos, 0.3f), d = at - listener;
        const float dist = glm::length(d);
        const float revs = std::clamp(std::max(kart.speed, 0.0f) / race->spec().topSpeed, 0.0f, 1.0f);
        const float onGas = raceway.throttle(int(k));
        v.pitch = 0.9f + 1.35f * revs + 0.25f * onGas * (1.0f - revs);
        v.gain = (0.3f + 0.45f * onGas + 0.25f * revs) * (k == size_t(Raceway::kTeo) ? 1.0f : 0.8f) / (1.0f + dist * dist * 0.012f);
        v.pan = dist > 0.01f ? std::clamp(glm::dot(d / dist, right), -1.0f, 1.0f) * 0.8f : 0.0f;
        v.cutoffHz = 20000.0f / (1.0f + dist * 0.05f);
    }
    if (m_trackBed)
        m_trackBed->gain = (race && !paused) ? 0.12f : 0.0f; // the far side of the track, and the sparse crowd
    if (paused)
        return;
    for (const RacewaySound& s : sounds) {
        switch (s.kind) {
        case RacewaySound::Kind::Wall: play(m_kartTyres, s.at, 0.3f + 0.7f * s.strength, 0.85f, listener, right); break;
        case RacewaySound::Kind::Bump: play(m_kartTyres, s.at, 0.25f + 0.5f * s.strength, 1.35f, listener, right); break;
        case RacewaySound::Kind::Marshal: play(m_bagGround, s.at, 0.3f, 1.0f, listener, right); break;
        default: break; // the lights, the flag, the line: silent here (no beeper at Lead Foot)
        }
    }
}

void PoolAudio::update(SkateSession& skate, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    using redline::audio::LoopVoice;
    const std::vector<SkateSound> sounds = skate.takeSounds();
    const bool on = skate.riding() && !paused && !skate.frozen();
    if (on && !m_skateRoll && m_skateRollClip) {
        m_skateRoll = std::make_shared<LoopVoice>(m_skateRollClip, redline::audio::Bus::Effects);
        m_device.add(m_skateRoll);
        if (m_skateGrindClip) {
            m_skateGrind = std::make_shared<LoopVoice>(m_skateGrindClip, redline::audio::Bus::Effects);
            m_device.add(m_skateGrind);
        }
    }
    const Skateboard& b = skate.board();
    const glm::vec3 at = skate.boardPosition(), d = at - listener;
    const float dist = glm::length(d);
    const float pan = dist > 0.01f ? std::clamp(glm::dot(d / dist, right), -1.0f, 1.0f) * 0.7f : 0.0f;
    // The wheels: louder and higher the faster they turn (the recording is a slow roll), silent in the air.
    if (m_skateRoll) {
        const float v = std::abs(b.speed());
        const bool rolling = on && b.mode() == Skateboard::Mode::Rolling;
        m_skateRoll->gain = rolling ? std::clamp(v / 4.0f, 0.0f, 1.2f) * 0.55f / (1.0f + dist * dist * 0.01f) : 0.0f;
        m_skateRoll->pitch = 0.75f + 0.12f * v;
        m_skateRoll->pan = pan;
    }
    if (m_skateGrind) {
        const bool grinding = on && b.mode() == Skateboard::Mode::Grind;
        m_skateGrind->gain = grinding ? 0.6f / (1.0f + dist * dist * 0.01f) : 0.0f;
        m_skateGrind->pitch = b.sliding() ? 0.85f : 1.05f; // a boardslide is the deck's wood on the steel: lower
        m_skateGrind->pan = pan;
    }
    if (paused)
        return;
    for (const SkateSound& s : sounds) {
        switch (s.kind) {
        case SkateSound::Kind::Pop: play(m_skatePop, s.at, 0.6f * s.strength + 0.2f, 1.0f, listener, right); break;
        case SkateSound::Kind::Land: play(m_skateLand, s.at, 0.3f + 0.6f * s.strength, 1.0f, listener, right); break;
        case SkateSound::Kind::Lock: play(m_skateLock, s.at, 0.7f, 1.0f, listener, right); break;
        case SkateSound::Kind::Bail:
            play(m_bagGround, s.at, 0.5f + 0.4f * s.strength, 0.8f, listener, right); // the body on the concrete
            play(m_skateLand, s.at, 0.5f, 0.85f, listener, right);                    // the board clattering away
            break;
        case SkateSound::Kind::Push: break; // the foot on the concrete is under the roll
        }
    }
}

} // namespace sandbox::activities
