#include "CharacterMeshes.h"

#include <redline/MeshBuilder.h>

#include <vector>

namespace sandbox {

using namespace redline::physics;
using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

// A cross-section for a vertical loft: height, half-width (X), half-depth
// (Z), how far forward its centre sits, and its colour. Model space for a
// 1.78 m person, X offset added separately.
struct Ring {
    float y, rx, rz, cz;
    glm::vec3 color;
};

constexpr int kSegments = 28; // smooth enough up close

void vertical(MeshBuilder& mb, float x, const std::vector<Ring>& rings, bool capBottom, bool capTop,
              int segments = kSegments)
{
    std::vector<LoftRing> lr;
    for (const Ring& r : rings)
        lr.push_back({{x, r.y, r.cz}, r.rx, r.rz, r.color});
    mb.loft(lr, {1, 0, 0}, {0, 0, -1}, segments, Material::Plain, capBottom, capTop);
}

void blob(MeshBuilder& mb, glm::vec3 c, glm::vec3 r, glm::vec3 color, int seg = 18, int rings = 12)
{
    mb.ellipsoid(c, r, color, Material::Plain, seg, rings);
}

void hand(MeshBuilder& mb, float side, float x, const CharacterLook& l)
{
    const glm::vec3 skin = l.skin;
    // Palm and fingers: flat side to side (the palm faces the leg), slightly cupped forward.
    vertical(mb, x, {{0.93f, 0.020f, 0.034f, 0.000f, skin},
                     {0.895f, 0.023f, 0.045f, 0.004f, skin},
                     {0.845f, 0.022f, 0.047f, 0.008f, skin},
                     {0.80f, 0.019f, 0.044f, 0.013f, skin},
                     {0.765f, 0.016f, 0.038f, 0.018f, skin},
                     {0.745f, 0.011f, 0.026f, 0.021f, skin}},
             false, true, 18);
    // Thumb, on the front edge, angled forward.
    std::vector<LoftRing> thumb = {
        {{x - side * 0.004f, 0.905f, 0.030f}, 0.012f, 0.013f, skin},
        {{x - side * 0.008f, 0.872f, 0.048f}, 0.011f, 0.011f, skin},
        {{x - side * 0.010f, 0.848f, 0.056f}, 0.008f, 0.008f, skin},
    };
    mb.loft(thumb, {1, 0, 0}, {0, 0, -1}, 12, Material::Plain, true, true);
}

} // namespace

std::array<redline::MeshData, BoneCount> buildCharacterMeshes(const HumanoidRig& rig, const CharacterLook& l)
{
    std::array<MeshBuilder, BoneCount> mb;
    const glm::vec3 belt(0.10f, 0.08f, 0.06f);
    const glm::vec3 tee = l.shirt, jacket = l.jacket, jeans = l.pants;

    // --- Hips (jeans and belt) ---
    vertical(mb[Pelvis], 0.0f,
             {{0.84f, 0.095f, 0.075f, 0.000f, jeans},
              {0.88f, 0.150f, 0.105f, -0.006f, jeans},
              {0.93f, 0.168f, 0.115f, -0.010f, jeans},
              {0.99f, 0.170f, 0.112f, -0.006f, jeans},
              {1.04f, 0.162f, 0.105f, 0.000f, jeans},
              {1.062f, 0.159f, 0.103f, 0.000f, jeans},
              {1.062f, 0.160f, 0.104f, 0.000f, belt},
              {1.090f, 0.158f, 0.102f, 0.000f, belt}},
             true, false);
    blob(mb[Pelvis], {0.0f, 1.076f, 0.103f}, {0.022f, 0.016f, 0.006f}, {0.62f, 0.60f, 0.55f}, 10, 6); // buckle

    // --- Belly (jacket over a tee) ---
    vertical(mb[Spine], 0.0f,
             {{1.060f, 0.164f, 0.108f, 0.002f, jacket},
              {1.080f, 0.160f, 0.106f, 0.003f, jacket},
              {1.150f, 0.154f, 0.104f, 0.006f, jacket},
              {1.230f, 0.163f, 0.109f, 0.006f, jacket},
              {1.310f, 0.173f, 0.113f, 0.004f, jacket}},
             false, false);
    blob(mb[Spine], {0.0f, 1.20f, 0.095f}, {0.055f, 0.13f, 0.02f}, tee * 0.96f, 16, 12); // tee showing through the open front

    // --- Chest and shoulders ---
    vertical(mb[Chest], 0.0f,
             {{1.280f, 0.170f, 0.111f, 0.005f, jacket},
              {1.350f, 0.183f, 0.117f, 0.009f, jacket},
              {1.420f, 0.190f, 0.115f, 0.006f, jacket},
              {1.465f, 0.186f, 0.105f, -0.004f, jacket},
              {1.500f, 0.156f, 0.090f, -0.010f, jacket},
              {1.525f, 0.100f, 0.075f, -0.010f, jacket},
              {1.540f, 0.066f, 0.060f, -0.010f, jacket}},
             false, true);
    blob(mb[Chest], {0.0f, 1.39f, 0.104f}, {0.062f, 0.12f, 0.022f}, tee, 16, 12);
    vertical(mb[Chest], 0.0f, // jacket collar
             {{1.515f, 0.078f, 0.072f, -0.010f, jacket}, {1.565f, 0.070f, 0.066f, -0.014f, jacket}}, false, false, 24);

    // --- Neck and head ---
    {
        MeshBuilder& h = mb[Head];
        const glm::vec3 skin = l.skin;
        vertical(h, 0.0f, {{1.50f, 0.056f, 0.058f, -0.008f, skin}, {1.63f, 0.050f, 0.052f, -0.010f, skin}}, false, false, 20);
        blob(h, {0.0f, 1.692f, 0.000f}, {0.077f, 0.108f, 0.097f}, skin, 28, 20);        // skull
        blob(h, {0.0f, 1.632f, 0.030f}, {0.062f, 0.052f, 0.068f}, skin, 24, 14);        // jaw and chin
        blob(h, {0.0f, 1.668f, 0.096f}, {0.013f, 0.024f, 0.020f}, skin * 0.97f, 12, 8); // nose
        for (float s : {-1.0f, 1.0f}) {
            blob(h, {s * 0.077f, 1.675f, -0.005f}, {0.013f, 0.028f, 0.019f}, skin * 0.94f, 10, 8);  // ear
            blob(h, {s * 0.031f, 1.693f, 0.083f}, {0.014f, 0.008f, 0.010f}, {0.93f, 0.92f, 0.89f}, 12, 8); // eye
            blob(h, {s * 0.031f, 1.693f, 0.091f}, {0.0068f, 0.0068f, 0.004f}, {0.16f, 0.10f, 0.06f}, 10, 6); // iris
            blob(h, {s * 0.033f, 1.713f, 0.090f}, {0.018f, 0.0045f, 0.007f}, l.hair, 10, 6); // eyebrow
            blob(h, {s * 0.050f, 1.655f, 0.075f}, {0.022f, 0.02f, 0.012f}, skin * 1.02f, 10, 6); // cheek
        }
        blob(h, {0.0f, 1.633f, 0.092f}, {0.021f, 0.006f, 0.009f}, {0.62f, 0.37f, 0.34f}, 12, 6); // lips
        blob(h, {0.0f, 1.714f, -0.012f}, {0.083f, 0.098f, 0.099f}, l.hair, 28, 18);   // short hair
    }

    // --- Arms (jacket sleeves to the wrist), mirrored ---
    for (float side : {1.0f, -1.0f}) {
        const int upper = side > 0 ? UpperArmL : UpperArmR, fore = side > 0 ? ForeArmL : ForeArmR;
        const float x = side * 0.19f;
        blob(mb[upper], {x + side * 0.008f, 1.432f, 0.0f}, {0.062f, 0.066f, 0.060f}, jacket, 20, 14); // shoulder
        vertical(mb[upper], x,
                 {{1.430f, 0.056f, 0.056f, 0.000f, jacket},
                  {1.300f, 0.051f, 0.053f, 0.000f, jacket},
                  {1.170f, 0.047f, 0.049f, 0.003f, jacket}},
                 false, false);
        blob(mb[upper], {x, 1.15f, 0.003f}, {0.046f, 0.04f, 0.048f}, jacket, 18, 10); // elbow
        vertical(mb[fore], x,
                 {{1.160f, 0.046f, 0.048f, 0.003f, jacket},
                  {1.050f, 0.043f, 0.046f, 0.004f, jacket},
                  {0.960f, 0.039f, 0.041f, 0.004f, jacket},
                  {0.950f, 0.040f, 0.042f, 0.004f, jacket * 0.8f}, // ribbed cuff
                  {0.935f, 0.037f, 0.039f, 0.003f, jacket * 0.8f}},
                 false, true);
        vertical(mb[fore], x, {{0.945f, 0.027f, 0.033f, 0.001f, l.skin}, {0.920f, 0.021f, 0.034f, 0.001f, l.skin}}, false, false, 16);
        hand(mb[fore], side, x, l);
    }

    // --- Legs, mirrored ---
    for (float side : {1.0f, -1.0f}) {
        const int thigh = side > 0 ? ThighL : ThighR, shin = side > 0 ? ShinL : ShinR, foot = side > 0 ? FootL : FootR;
        const float x = side * 0.095f;
        vertical(mb[thigh], x,
                 {{0.960f, 0.088f, 0.090f, -0.004f, jeans},
                  {0.860f, 0.083f, 0.087f, 0.000f, jeans},
                  {0.720f, 0.072f, 0.075f, 0.002f, jeans},
                  {0.560f, 0.061f, 0.063f, 0.006f, jeans},
                  {0.490f, 0.058f, 0.061f, 0.006f, jeans}},
                 false, false);
        blob(mb[thigh], {x, 0.495f, 0.012f}, {0.056f, 0.05f, 0.058f}, jeans, 18, 10); // knee
        vertical(mb[shin], x,
                 {{0.500f, 0.058f, 0.061f, 0.005f, jeans},
                  {0.420f, 0.056f, 0.060f, -0.004f, jeans},
                  {0.300f, 0.052f, 0.056f, -0.004f, jeans},
                  {0.160f, 0.050f, 0.054f, 0.000f, jeans},
                  {0.090f, 0.053f, 0.057f, 0.000f, jeans}},
                 false, true);
        // A trainer: upper and a darker sole, running heel to toe.
        std::vector<LoftRing> upperRings, soleRings;
        const float zs[] = {-0.062f, -0.048f, 0.000f, 0.060f, 0.120f, 0.168f, 0.192f};
        const float ys[] = {0.050f, 0.056f, 0.056f, 0.050f, 0.042f, 0.036f, 0.032f};
        const float rx[] = {0.026f, 0.040f, 0.046f, 0.050f, 0.048f, 0.040f, 0.022f};
        const float ry[] = {0.030f, 0.042f, 0.044f, 0.038f, 0.030f, 0.024f, 0.016f};
        for (int i = 0; i < 7; ++i) {
            upperRings.push_back({{x, ys[i], zs[i]}, rx[i], ry[i], l.shoes});
            soleRings.push_back({{x, 0.013f, zs[i] * 1.03f}, rx[i] + 0.004f, 0.013f, l.soles});
        }
        mb[foot].loft(upperRings, {1, 0, 0}, {0, 1, 0}, kSegments, Material::Plain, true, true);
        mb[foot].loft(soleRings, {1, 0, 0}, {0, 1, 0}, kSegments, Material::Plain, true, true);
    }

    // Scale to this person's height and put each part's joint at its origin.
    std::array<redline::MeshData, BoneCount> out;
    const float s = rig.scale();
    for (int b = 0; b < BoneCount; ++b) {
        const glm::vec3 joint = rig.restJoint(b);
        mb[size_t(b)].transformFrom(0, glm::mat3(s), -joint);
        out[size_t(b)] = std::move(mb[size_t(b)].data());
    }
    return out;
}

} // namespace sandbox
