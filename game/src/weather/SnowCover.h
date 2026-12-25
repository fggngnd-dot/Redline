#pragma once
// How much of the ground the shaders show white with snow, worked out on the
// CPU the same way (GLShaders.inl / D3D12Shaders.inl: the snow cover on
// "snowable" ground). Used so prints in the snow (SnowTracks.h) land only
// where snow shows: on a shovelled, trodden pavement most of it is bare.
#include <glm/glm.hpp>
#include <cmath>

namespace sandbox::weather {

// The shaders' hash12 and valueNoise, in the same float steps.
inline float shaderFract(float x) { return x - std::floor(x); }
inline float shaderHash12(glm::vec2 p)
{
    glm::vec3 p3(shaderFract(p.x * 0.1031f), shaderFract(p.y * 0.1031f), shaderFract(p.x * 0.1031f));
    const float d = glm::dot(p3, glm::vec3(p3.y, p3.z, p3.x) + 33.33f);
    p3 += d;
    return shaderFract((p3.x + p3.y) * p3.z);
}
inline float shaderValueNoise(glm::vec2 p)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    const float a = shaderHash12(i), b = shaderHash12(i + glm::vec2(1, 0)), c = shaderHash12(i + glm::vec2(0, 1)),
                d = shaderHash12(i + glm::vec2(1, 1));
    return glm::mix(glm::mix(a, b, u.x), glm::mix(c, d, u.x), u.y);
}
inline float shaderSmoothstep(float a, float b, float x)
{
    const float t = glm::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 0..1: how white a street-level pavement (concrete, level) is drawn at `xz`
// under `depth` m of lying snow: the drifts, and the wandering shovelled strip.
inline float pavementSnowShown(glm::vec2 xz, float depth)
{
    const float n1 = shaderValueNoise(xz * 0.9f), n2 = shaderValueNoise(xz * 0.11f), n3 = shaderValueNoise(xz * 4.3f);
    const float drift = n2 * 0.6f + n1 * 0.3f + n3 * 0.1f;
    const float cover = shaderSmoothstep(drift * 0.07f - 0.005f, drift * 0.07f + 0.02f, depth);
    const float path = shaderSmoothstep(0.35f, 0.6f, shaderValueNoise(xz * 0.35f) * 0.7f + n3 * 0.3f);
    return cover * glm::mix(0.08f, 1.0f, path);
}

} // namespace sandbox::weather
