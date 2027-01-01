// Smoke volumes (smoke round 8): blast clouds and fire columns ray-marched as
// real volumes, the Direct3D 12 pass. Joined to the post-processing source
// after kClouds (it reads the clouds' 3D noise, t12 / t13 of table T_CLOUDS,
// through sWrap). The march MUST match kSmokeFragment (gl/GLSmokeShaders.inl):
// change them together. See that file for the whole story.

namespace redline::d3d12shaders {

constexpr const char* kSmoke = R"HLSL(
static const int kMaxSmokeVolumes = 16;

// One volume's density at p (0 outside): its soft ball, torn by the noise.
float smokeVolumeAt(int i, float3 p, bool fine)
{
    float4 A = gSmokeA[i], C = gSmokeC[i];
    float edge = gSmokeD[i].x, hot = saturate(C.x);
    float3 q = (p - A.xyz) / A.w;
    q.y /= max(C.y, 0.3);
    float r2 = dot(q, q);
    if (r2 >= 1.0)
        return 0.0;
    float shape = 1.0 - r2;
    float3 w = p + float3(C.z * 37.0, -gTime * 0.9 - C.z * 11.0, C.z * 23.0);
    float tile = clamp(A.w * 2.0, 3.5, 22.0) * (1.0 + 0.5 * hot); // (lumps grow with the cloud; a fireball's folds larger still)
    float4 n = tCloudShape.SampleLevel(sWrap, w / tile, 0);
    float mixed = lerp(n.r * 0.5 + n.g * 0.3 + n.b * 0.2, n.r * 0.7 + n.g * 0.3, hot);
    float soft = max(-edge, 0.0);
    float billow = saturate((mixed - 0.42 + 0.06 * soft) * (3.0 - 1.6 * soft));
    billow = lerp(billow, 0.5 + 0.5 * billow, max(edge, 0.0) * 0.7);
    float d = saturate((billow - (1.0 - shape)) / max(shape, 0.08)) * smoothstep(0.0, 0.25, shape);
    if (fine && d > 0.0) {
        float4 dn = tCloudDetail.SampleLevel(sWrap, w / (2.4 * (1.0 + 0.8 * hot)) + float3(0.0, -gTime * 0.08, 0.0), 0);
        float detail = dn.r * 0.55 + dn.g * 0.3 + dn.b * 0.15;
        d = saturate(d - (1.0 - detail) * 0.35 * (1.0 - d));
    }
    return d * d * (3.0 - 2.0 * d);
}

float3 smokeFireColour(float T)
{
    float3 c = T < 0.5 ? lerp(float3(0.3, 0.035, 0.006), float3(0.95, 0.24, 0.03), smoothstep(0.3, 0.5, T))
                       : (T < 0.8 ? lerp(float3(0.95, 0.24, 0.03), float3(1.0, 0.52, 0.1), (T - 0.5) / 0.3)
                                  : lerp(float3(1.0, 0.52, 0.1), float3(1.0, 0.88, 0.66), smoothstep(1.0, 1.4, T)));
    return c * (0.55 + 1.6 * smoothstep(0.6, 1.2, T));
}

struct SmokeOut
{
    float4 light : SV_Target0; // rgb light toward the camera, a how much shows through
    float4 depth : SV_Target1; // x where the smoke starts (m), y where it is mostly opaque
};

// Half size, table T_CLOUDS (t1 the depth).
SmokeOut SmokePS(FullscreenOut i)
{
    SmokeOut o;
    // The farthest of the four full-size pixels this one covers.
    int2 hp = int2(i.pos.xy);
    int2 full = int2(gScreenSize);
    float sceneDist = 0.0;
    bool sky = false;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 fp = min(hp * 2 + int2(k & 1, k >> 1), full - 1);
        float dd = tSrc1.Load(int3(fp, 0)).r;
        if (dd <= 0.0) sky = true;
        else sceneDist = max(sceneDist, length(relFromDepth((float2(fp) + 0.5) * gInvScreenSize, dd)));
    }
    if (sky) sceneDist = 1.0e6;
    float3 dir = normalize(relFromDepth(i.uv, 1.0));
    float3 cam = gCameraPos;

    int count = min(int(gSmokeInfo.x), kMaxSmokeVolumes);
    float t0 = 1.0e9, t1 = 0.0;
    int hits[kMaxSmokeVolumes];
    int nHit = 0;
    for (int v = 0; v < kMaxSmokeVolumes; ++v) {
        if (v >= count)
            break;
        float4 A = gSmokeA[v];
        float rb = A.w * max(1.0, gSmokeC[v].y);
        float3 oc = cam - A.xyz;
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
        hits[nHit++] = v;
    }
    if (nHit == 0) {
        o.light = float4(0.0, 0.0, 0.0, 1.0);
        o.depth = float4(60000.0, 60000.0, 0.0, 0.0);
        return o;
    }

    float3 L = normalize(gSunDir);
    float sunUp = smoothstep(-0.08, 0.1, L.y);
    float3 sun = gSunColor * gSunIntensity * 0.0796 * sunUp;
    float3 skyLight = (gSkyZenith * 0.6 + gSkyHorizon * 0.4) * gAmbientIntensity * 0.8;
    // (Mostly grey: blue sky light alone tinted the inside of a thick cloud navy, PC 12-28; the light
    // scattered round and round inside smoke, which the sun march above can't follow, keeps a floor.)
    skyLight = lerp(skyLight, dot(skyLight, float3(0.2126, 0.7152, 0.0722)).xxx, 0.6);
    float mu = dot(dir, L);
    float phase = 0.8 + 1.6 * pow(saturate(mu * 0.5 + 0.5), 8.0);

    int steps = int(gSmokeInfo.y);
    float dt = (t1 - t0) / float(steps);
    // A hashed offset per pixel, turned every frame (interleaved gradient noise left a diagonal weave).
    uint2 hpx = uint2(i.pos.xy);
    uint hsh = (hpx.x * 1973u + hpx.y * 9277u + uint(gSmokeInfo.z) * 26699u) | 1u;
    hsh ^= hsh >> 15; hsh *= 0x2C1B3C6Du; hsh ^= hsh >> 12; hsh *= 0x297A2D39u; hsh ^= hsh >> 15;
    float jitter = float(hsh & 0xFFFFu) / 65536.0;
    float3 light = 0.0;
    float T = 1.0;
    float start = 1.0e6, opaque = 1.0e6;
    [loop] for (int s = 0; s < 96; ++s) {
        if (s >= steps || T < 0.02)
            break;
        float t = t0 + (float(s) + jitter) * dt;
        float3 p = cam + dir * t;
        float sigma = 0.0, heat = 0.0, glow = 0.0;
        float3 albedo = 0.0;
        float lowest = 1.0;
        [loop] for (int k = 0; k < kMaxSmokeVolumes; ++k) {
            if (k >= nHit)
                break;
            int vi = hits[k];
            float d = smokeVolumeAt(vi, p, true);
            if (d <= 0.0)
                continue;
            float e = d * gSmokeB[vi].w * 5.0;
            sigma += e;
            albedo += gSmokeB[vi].rgb * e;
            float3 q = (p - gSmokeA[vi].xyz) / gSmokeA[vi].w;
            heat += gSmokeC[vi].x * e * saturate(1.2 - length(q)) * (0.25 + 1.1 * d);
            glow += gSmokeC[vi].w * e * smoothstep(0.2, 0.9, -q.y / max(gSmokeC[vi].y, 0.3));
            lowest = min(lowest, q.y / max(gSmokeC[vi].y, 0.3) * 0.5 + 0.5);
        }
        if (sigma <= 1e-4)
            continue;
        albedo /= sigma;
        heat /= sigma;
        glow /= sigma;
        start = min(start, t);
        float sunT = 1.0;
        if (gSmokeInfo.w > 0.5 && sunUp > 0.0) {
            float od = 0.0;
            const float3 kAt = float3(0.4, 1.4, 3.4), kLen = float3(0.8, 1.2, 2.8);
            [unroll] for (int j = 0; j < 3; ++j) {
                float3 lp = p + L * kAt[j];
                [loop] for (int k2 = 0; k2 < kMaxSmokeVolumes; ++k2) {
                    if (k2 >= nHit)
                        break;
                    od += smokeVolumeAt(hits[k2], lp, false) * gSmokeB[hits[k2]].w * 5.0 * kLen[j];
                }
            }
            sunT = max(max(exp(-od), 0.3 * exp(-od * 0.25)), 0.35 * exp(-od * 0.03)); // (light scattered on through thick smoke: its lit side stays bright)
        }
        float skyShare = lerp(0.3, 1.0, saturate(lowest)) * (0.55 + 0.45 * exp(-sigma * 0.35));
        float3 col = albedo * (sun * sunT * phase + skyLight * skyShare);
        if (heat > 0.01) {
            // Hot and cooler folds through the fire (a slower, larger field), so it isn't one flat orange.
            float tn = tCloudShape.SampleLevel(sWrap, p / 6.0 + float3(0.0, -gTime * 0.6, 0.0), 0).a;
            float burnT = heat * (0.4 + 0.9 * saturate(sigma / max(sigma + 0.6, 1e-3))) * (0.35 + 1.3 * tn);
            col = lerp(col * (1.0 - 0.6 * saturate(heat * 2.0)), smokeFireColour(burnT), smoothstep(0.32, 0.52, burnT));
        }
        col += float3(1.0, 0.36, 0.08) * 0.12 * glow;
        float stepT = exp(-sigma * dt);
        light += T * col * (1.0 - stepT);
        T *= stepT;
        if (T < 0.5)
            opaque = min(opaque, t);
    }
    o.light = float4(light, T);
    start = min(start, t1);
    o.depth = float4(min(start, 60000.0), min(max(min(opaque, t1), start + 0.5), 60000.0), 0.0, 0.0);
    return o;
}

// The composite: this frame's smoke (t14 light, t6 start / opaque, its own slots
// of table T_COMPOSITE) over the picture, a nearer surface showing in front.
// What the smoke adds (rgb) and how much of what's behind still shows (a), at uv for a surface dist away
// (0 = the sky). Also read by ParticleOverPS under DLSS, which lays the smoke over the particle layer.
float4 smokeOver(float2 uv, float dist)
{
    // (t14: the smoke's light, a = what shows through; t6: x start, y mostly opaque or, where it never got
    // opaque, where the march stopped at the scene.) A 3 x 3 tent hides the march's per-pixel jitter; each tap
    // also counts less the shorter its own march stopped than this pixel's depth, when it is still mostly see-
    // through: the smoke is half the screen's size, and at a blown-out window's edge a tap marched only to the
    // wall gave the room's pixels the wall's thin smoke, drawing the opening's edges as thin dark stepped lines
    // through the dust (12-31 PC check, sharpest after DLSS).
    uint sw, shh;
    tCloudHistory.GetDimensions(sw, shh);
    float2 sh = 1.0 / float2(sw, shh);
    float margin = max(0.08 * dist, 0.5);
    float4 sum = 0.0, plain = 0.0;
    float wsum = 0.0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x) {
            float2 tuv = uv + float2(x, y) * sh;
            float tent = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0) / 16.0;
            float4 l = tCloudHistory.SampleLevel(sLinear, tuv, 0);
            float reach = tArm.SampleLevel(sPoint, float3(tuv, 0.0), 0).y;
            float w = tent;
            if (dist > 0.0 && dist > reach + margin)
                w *= lerp(1.0, exp(-(dist - reach - margin) / margin), saturate(l.a * 2.0 - 0.6));
            sum += l * w;
            wsum += w;
            plain += l * tent;
        }
    float4 sl = wsum > 0.02 ? sum / wsum : plain;
    float2 fs = tArm.SampleLevel(sPoint, float3(uv, 0.0), 0).xy; // (the composite's t6: start / opaque)
    float f = dist <= 0.0 ? 1.0 : saturate((dist - fs.x) / max(fs.y - fs.x, 0.3));
    return float4(sl.rgb * f, lerp(1.0, sl.a, f));
}

float4 applySmoke(float4 c, float2 uv, float dist)
{
    float4 s = smokeOver(uv, dist);
    c.rgb = c.rgb * s.a + s.rgb;
    return c;
}
)HLSL";

} // namespace redline::d3d12shaders
