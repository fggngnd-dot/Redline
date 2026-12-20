#pragma once
// Lip sync for spoken lines: a track of mouth shapes (visemes) over a line's
// time, and how each shape moves the face's expression units (FaceSim.h).
//
// The shapes are the nine of hand-drawn animation (Preston Blair), the set
// Rhubarb Lip Sync writes, so a recorded take can be run through Rhubarb
// offline (tools/voice/make_lips.py) and its .lip file read here:
//
//   X  rest, lips together loosely (silence)
//   A  closed, pressed: M, B, P
//   B  barely open, teeth together: most consonants (K, S, T, EE)
//   C  open: EH, AE (and the in-between of many vowels)
//   D  wide open: AA (father)
//   E  slightly rounded: AO, ER
//   F  puckered: UW, OW, W
//   G  upper teeth on the lower lip: F, V
//   H  tongue up behind the teeth: long L
//
// Without a .lip file (a TTS line, or a take not run through Rhubarb yet)
// analyseSpeech() makes a track from the sound itself: loudness opens the
// jaw, the balance of low and high frequencies rounds or widens the lips,
// hiss reads as teeth together, and a short drop to silence between loud
// parts as a closure (the B in "about"). Rougher than Rhubarb, but the lips
// close on the pauses and move with the syllables.
//
// sampleLips() crossfades neighbouring shapes (co-articulation: the mouth
// is already heading for the next shape) and leads the sound a little,
// since lips move before the sound they make is heard.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::voice {

enum class Viseme : uint8_t { X, A, B, C, D, E, F, G, H, Count };
constexpr size_t kVisemeCount = size_t(Viseme::Count);
const char* toString(Viseme v);
// "X", "A".."H" (Rhubarb's letters); anything else is X.
Viseme visemeFromLetter(char c);

struct VisemeKey {
    float time = 0.0f; // seconds into the line this shape starts
    Viseme shape = Viseme::X;
};

struct LipTrack {
    std::vector<VisemeKey> keys; // in time order
    float length = 0.0f;         // seconds
    bool empty() const { return keys.empty(); }
};

using VisemeWeights = std::array<float, kVisemeCount>; // sums to 1 (all X when quiet)

// Makes a track from mono speech samples.
LipTrack analyseSpeech(const float* samples, size_t count, float sampleRate);
// Reads a Rhubarb Lip Sync TSV ("0.00\tX" per line). Empty on failure.
LipTrack loadLipFile(const std::string& path);
LipTrack parseLipText(const std::string& text);
// The blend of shapes at `time` seconds into the line.
VisemeWeights sampleLips(const LipTrack& track, float time);

// One face unit moved by a shape: the FACS-like unit names of the
// character pack's face rig (HumanBody.h FaceRig, FaceSim.cpp).
struct VisemeUnit {
    const char* unit;
    float weight;
};
// The units each shape sets (and how far); up to 4 per shape.
const std::array<VisemeUnit, 4>& visemeUnits(Viseme v);

} // namespace sandbox::voice
