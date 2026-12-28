// Smoke volumes: blast clouds and fire columns ray-marched as real volumes
// (smoke round 8), the OpenGL pass. Included by GLRenderer.cpp after
// GLShaders.inl (it uses kCommon's sun, sky and noise). D3D12's SmokePS
// (D3D12SmokeShaders.inl) is the same march: change them together.

namespace redline::shaders {

// Marched at half the picture's size, like the clouds. Each pixel tests its ray
// against the frame's smoke volumes (Renderer::smokeVolumes, at most
// kMaxSmokeVolumes), marches the stretch where it passes through any of them
// up to whatever the scene shows there, and writes the light the smoke sends
// toward the camera (premultiplied) and how much of what's behind shows
// through, plus where the smoke starts and where it turns mostly opaque (the
// resolve lets a nearer surface show in front, as it does for clouds).
//
// Each volume is a soft ball (stretched upright for a column's segment) whose
// outline and inside are cut from the clouds' own 3D noise (Perlin-Worley
// billows and Worley detail) in world space, scrolling upward as smoke rises,
// so overlapping volumes merge into one torn mass with no card or outline of
// its own. Lit by the sun through the smoke itself (a short march toward it),
// by the sky from above, and from inside by its heat (a fireball) or from
// under it by the flames (glow).
constexpr const char* kSmokeFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uSurface;       // full size: w = distance to the surface (0 = sky)
uniform sampler3D uCloudShape;    // Perlin-Worley billows (repeats)
uniform sampler3D uCloudDetail;   // Worley wisps (repeats)
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform float uTime;
uniform float uAmbientIntensity;
uniform vec2 uFullSize;
uniform vec4 uSmokeInfo;          // x: volumes, y: steps, z: frame number, w: sun light march on (1)
uniform vec4 uSmokeA[16];         // centre (world), radius (m)
uniform vec4 uSmokeB[16];         // albedo (linear), density (extinction per metre at its core)
uniform vec4 uSmokeC[16];         // heat (0 .. 1.2), stretch (height / width), seed, glow from flames under it
uniform vec4 uSmokeD[16];         // x: edge (-1 soft, aged smoke .. 0 .. 1 firm and unbroken, a column's body)
layout(location = 0) out vec4 outLight; // rgb: light toward the camera, a: how much shows through
layout(location = 1) out vec4 outDepth; // x: where the smoke starts (m), y: where it is mostly opaque

const int kMaxVolumes = 16;

// One volume's density at p (0 outside): its soft ball, torn by the noise.
// `fine` adds the detail octave (the light march leaves it out).
float smokeVolumeAt(int i, vec3 p, bool fine)
{
    vec4 A = uSmokeA[i], C = uSmokeC[i];
    float edge = uSmokeD[i].x, hot = clamp(C.x, 0.0, 1.0);
    vec3 q = (p - A.xyz) / A.w;
    q.y /= max(C.y, 0.3);
    float r2 = dot(q, q);
    if (r2 >= 1.0)
        return 0.0;
    float shape = 1.0 - r2; // (a smooth bell, no slope at the centre)
    // The field rises through the volume (smoke climbs and rolls over) and each
    // volume reads its own part of it (seed), so neighbours don't repeat.
    vec3 w = p + vec3(C.z * 37.0, -uTime * 0.9 - C.z * 11.0, C.z * 23.0);
    // (lumps grow with the cloud: a big blast cloud rolls in billows metres across, a small puff in fine ones;
    // a fireball in larger folds still, of mixed sizes, not even popcorn)
    float tile = clamp(A.w * 2.0, 3.5, 22.0) * (1.0 + 0.5 * hot);
    vec4 n = textureLod(uCloudShape, w / tile, 0.0);
    // Round, cauliflower lumps (Perlin-Worley + Worley octaves), stretched in contrast so they tear the
    // ball's outline instead of only shading it. Aged smoke: gentler lumps; a column's body: few holes.
    float mixed = mix(n.r * 0.5 + n.g * 0.3 + n.b * 0.2, n.r * 0.7 + n.g * 0.3, hot);
    float soft = max(-edge, 0.0);
    float billow = clamp((mixed - 0.42 + 0.06 * soft) * (3.0 - 1.6 * soft), 0.0, 1.0);
    billow = mix(billow, 0.5 + 0.5 * billow, max(edge, 0.0) * 0.7);
    // Eroded from the outside in: at its core the lumps alone, at its rim only their tops survive.
    float d = clamp((billow - (1.0 - shape)) / max(shape, 0.08), 0.0, 1.0) * smoothstep(0.0, 0.25, shape);
    if (fine && d > 0.0) {
        vec4 dn = textureLod(uCloudDetail, w / (2.4 * (1.0 + 0.8 * hot)) + vec3(0.0, -uTime * 0.08, 0.0), 0.0);
        float detail = dn.r * 0.55 + dn.g * 0.3 + dn.b * 0.15;
        d = clamp(d - (1.0 - detail) * 0.35 * (1.0 - d), 0.0, 1.0); // torn wisps at its edges, solid inside
    }
    return d * d * (3.0 - 2.0 * d);
}

vec3 smokeFireColour(float T)
{
    // Soot burning from dull red through orange to a near-white core (as the fireball puffs did).
    vec3 c = T < 0.5 ? mix(vec3(0.3, 0.035, 0.006), vec3(0.95, 0.24, 0.03), smoothstep(0.3, 0.5, T))
                     : (T < 0.8 ? mix(vec3(0.95, 0.24, 0.03), vec3(1.0, 0.52, 0.1), (T - 0.5) / 0.3)
                                : mix(vec3(1.0, 0.52, 0.1), vec3(1.0, 0.88, 0.66), smoothstep(1.0, 1.4, T)));
    return c * (0.55 + 1.6 * smoothstep(0.6, 1.2, T));
}

void main()
{
    // The farthest of the four full-size pixels this one covers: smoke is cut off by what stands behind it.
    vec2 px = 1.0 / uFullSize;
    float d00 = texture(uSurface, vUv + vec2(-0.5, -0.5) * px).w, d10 = texture(uSurface, vUv + vec2(0.5, -0.5) * px).w;
    float d01 = texture(uSurface, vUv + vec2(-0.5, 0.5) * px).w, d11 = texture(uSurface, vUv + vec2(0.5, 0.5) * px).w;
    float sceneDist = (d00 <= 0.0 || d10 <= 0.0 || d01 <= 0.0 || d11 <= 0.0) ? 1e6 : max(max(d00, d10), max(d01, d11));
    vec4 farPoint = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(farPoint.xyz / farPoint.w - uCameraPos);

    // Which volumes this ray passes through, and over what stretch.
    int count = min(int(uSmokeInfo.x), kMaxVolumes);
    float t0 = 1e9, t1 = 0.0;
    int hits[kMaxVolumes];
    int nHit = 0;
    for (int i = 0; i < kMaxVolumes; ++i) {
        if (i >= count)
            break;
        vec4 A = uSmokeA[i];
        float rb = A.w * max(1.0, uSmokeC[i].y);
        vec3 oc = uCameraPos - A.xyz;
        float b = dot(oc, dir), c = dot(oc, oc) - rb * rb;
        float h = b * b - c;
        if (h <= 0.0)
            continue;
        h = sqrt(h);
        float a0 = max(-b - h, 0.0), a1 = min(-b + h, sceneDist);
        if (a1 <= a0)
            continue;
        t0 = min(t0, a0);
        t1 = max(t1, a1);
        hits[nHit++] = i;
    }
    if (nHit == 0) {
        outLight = vec4(0.0, 0.0, 0.0, 1.0);
        outDepth = vec4(60000.0, 60000.0, 0.0, 0.0);
        return;
    }

    vec3 L = normalize(uSunDir);
    float sunUp = smoothstep(-0.08, 0.1, L.y);
    // Scattered light, against the lit surfaces' Lambert (albedo x light x cos / pi): the sun's through an
    // isotropic phase (1 / 4 pi) a little stronger looking toward it, the sky as a surface's hemisphere light.
    vec3 sun = uSunColor * uSunIntensity * 0.0796 * sunUp;
    vec3 sky = (uSkyZenith * 0.6 + uSkyHorizon * 0.4) * uAmbientIntensity * 0.8;
    // (Mostly grey: blue sky light alone tinted the inside of a thick cloud navy, PC 12-28; the light
    // scattered round and round inside smoke, which the sun march below can't follow, keeps a floor.)
    sky = mix(sky, vec3(dot(sky, vec3(0.2126, 0.7152, 0.0722))), 0.6);
    float mu = dot(dir, L);
    float phase = 0.8 + 1.6 * pow(clamp(mu * 0.5 + 0.5, 0.0, 1.0), 8.0); // (brighter looking toward the sun: silver edges)

    int steps = int(uSmokeInfo.y);
    float dt = (t1 - t0) / float(steps);
    // Interleaved gradient noise, turned every frame: the frames' blending smooths the steps.
    // A hashed offset per pixel, turned every frame: the frames' blending smooths the steps (interleaved
    // gradient noise left a fine diagonal weave in the smoke).
    uvec2 hp = uvec2(gl_FragCoord.xy);
    uint hsh = (hp.x * 1973u + hp.y * 9277u + uint(uSmokeInfo.z) * 26699u) | 1u;
    hsh ^= hsh >> 15; hsh *= 0x2C1B3C6Du; hsh ^= hsh >> 12; hsh *= 0x297A2D39u; hsh ^= hsh >> 15;
    float jitter = float(hsh & 0xFFFFu) / 65536.0;
    vec3 light = vec3(0.0);
    float T = 1.0;
    float start = 1e6, opaque = 1e6;
    for (int s = 0; s < 96; ++s) {
        if (s >= steps || T < 0.02)
            break;
        float t = t0 + (float(s) + jitter) * dt;
        vec3 p = uCameraPos + dir * t;
        float sigma = 0.0, heat = 0.0, glow = 0.0;
        vec3 albedo = vec3(0.0);
        float lowest = 1.0;
        for (int k = 0; k < kMaxVolumes; ++k) {
            if (k >= nHit)
                break;
            int i = hits[k];
            float d = smokeVolumeAt(i, p, true);
            if (d <= 0.0)
                continue;
            float e = d * uSmokeB[i].w * 5.0; // (density 1 = about one metre of sight through its core)
            sigma += e;
            albedo += uSmokeB[i].rgb * e;
            vec3 q = (p - uSmokeA[i].xyz) / uSmokeA[i].w;
            heat += uSmokeC[i].x * e * clamp(1.2 - length(q), 0.0, 1.0) * (0.25 + 1.1 * d); // (hottest in its dense folds)
            glow += uSmokeC[i].w * e * smoothstep(0.2, 0.9, -q.y / max(uSmokeC[i].y, 0.3));
            lowest = min(lowest, q.y / max(uSmokeC[i].y, 0.3) * 0.5 + 0.5);
        }
        if (sigma <= 1e-4)
            continue;
        albedo /= sigma;
        heat /= sigma;
        glow /= sigma;
        start = min(start, t);
        // The sun through the smoke between here and it: three steps, coarse noise only.
        float sunT = 1.0;
        if (uSmokeInfo.w > 0.5 && sunUp > 0.0) {
            float od = 0.0;
            const vec3 kAt = vec3(0.4, 1.4, 3.4), kLen = vec3(0.8, 1.2, 2.8); // (metres toward the sun, and each step's share)
            for (int j = 0; j < 3; ++j) {
                vec3 lp = p + L * kAt[j];
                for (int k = 0; k < kMaxVolumes; ++k) {
                    if (k >= nHit)
                        break;
                    od += smokeVolumeAt(hits[k], lp, false) * uSmokeB[hits[k]].w * 5.0 * kLen[j];
                }
            }
            sunT = max(max(exp(-od), 0.3 * exp(-od * 0.25)), 0.35 * exp(-od * 0.03)); // (light scattered on through thick smoke: its lit side stays bright)
        }
        // The sky from above: its tops lit, its belly in its own shade.
        float skyShare = mix(0.3, 1.0, clamp(lowest, 0.0, 1.0)) * (0.55 + 0.45 * exp(-sigma * 0.35)); // (deep inside, less sky gets in)
        vec3 col = albedo * (sun * sunT * phase + sky * skyShare);
        // Burning from inside (a fireball): hot where it is dense, folded by the same lumps.
        if (heat > 0.01) {
            // Hot and cooler folds through the fire (a slower, larger field), so it isn't one flat orange.
            float tn = textureLod(uCloudShape, p / 6.0 + vec3(0.0, -uTime * 0.6, 0.0), 0.0).a;
            float burnT = heat * (0.4 + 0.9 * clamp(sigma / max(sigma + 0.6, 1e-3), 0.0, 1.0)) * (0.35 + 1.3 * tn); // (cool soot pockets already folded through it)
            col = mix(col * (1.0 - 0.6 * clamp(heat * 2.0, 0.0, 1.0)), smokeFireColour(burnT), smoothstep(0.32, 0.52, burnT));
        }
        col += vec3(1.0, 0.36, 0.08) * 0.12 * glow; // the flames under it light its belly
        float stepT = exp(-sigma * dt);
        light += T * col * (1.0 - stepT);
        T *= stepT;
        if (T < 0.5)
            opaque = min(opaque, t);
    }
    outLight = vec4(light, T);
    // (Half floats: nothing past 60 km. Smoke that never turns half opaque counts as reaching its far end.)
    start = min(start, t1);
    outDepth = vec4(min(start, 60000.0), min(max(min(opaque, t1), start + 0.5), 60000.0), 0.0, 0.0);
}
)GLSL";

} // namespace redline::shaders
