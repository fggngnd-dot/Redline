// Volumetric clouds you can fly through (clouds C1): the Direct3D 12 cloud
// pass. Joined to the post-processing source between kCommon and kPost (so
// the composite can read the result). The density MUST match
// redline::clouds::density (engine/src/Clouds.cpp) and the OpenGL
// cloudShapeAt / cloudDetailOn (gl/GLCloudShaders.inl): change them together.

namespace redline::d3d12shaders {

// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kClouds = std::string(R"HLSL(
// The cloud pass's inputs (table T_CLOUDS): t1 depth (full size), t10 the
// weather map, t11 placement, t12 shape (3D), t13 detail (3D), t14 last
// frame's result. The composite reads this frame's at t10 / t11 of its own table.
Texture2D tCloudWeather : register(t10);
Texture2D tCloudPlace : register(t11);
Texture3D tCloudShape : register(t12);
Texture3D tCloudDetail : register(t13);
Texture2D tCloudHistory : register(t14);
SamplerState sWrap : register(s4); // linear, repeating

static const float kPlacementTile = 16000.0;
static const float kShapeTile = 1800.0;
static const float kFieldScale = 2.4; // see GLCloudShaders.inl
static const float kDetailTile = 290.0;
static const float kExtinction = 0.045;

float remapC(float v, float lo, float hi, float a, float b) { return a + (v - lo) / max(hi - lo, 1e-5) * (b - a); }
float4 cloudWeather(float2 xz)
{
    if (gCloudPass.y < 0.5) return gCloudEnv; // no map from the game: the camera's weather everywhere
    return tCloudWeather.SampleLevel(sLinear, (xz - gCloudMapInfo.xy) / gCloudMapInfo.z, 0);
}
float cloudBaseOf(float4 w) { return lerp(40.0, 2600.0, w.b); }
float cloudThickOf(float4 w)
{
    return min(lerp(200.0, 2500.0, smoothstep(0.12, 0.55, w.g)) + 10000.0 * smoothstep(0.6, 1.0, w.g), 12500.0 - cloudBaseOf(w));
}

// Thunderheads (clouds C3), from the storms the game found in the weather map (gCloudStorms:
// tower centre x/z, tower radius, floor = base height (m) + fraction = strength; gCloudAloft.xy
// the wind aloft's direction). Real ones are about as wide as they are tall, built of stacked
// heaps leaning downwind, with an overshooting dome over the core and an anvil spreading out
// downwind at the tropopause. Notes: project files redline/clouds/research/cumulonimbus-structure.md.
static const float kStormTop = 12500.0;
// The tower's rough field (before its billows) at p: > 0 inside; hs = height through it (0..1).
float cloudTowerAt(float3 p, out float hs)
{
    hs = 0.0;
    float best = -10.0;
    for (int k = 0; k < 4; ++k) {
        float4 s = gCloudStorms[k];
        if (s.w <= 0.0) continue;
        float base = floor(s.w), strength = frac(s.w);
        float hk = (p.y - base) / (kStormTop - base);
        if (hk <= 0.0 || hk >= 1.0) continue;
        float2 c = s.xy + gCloudAloft.xy * hk * 2500.0;              // it leans downwind
        float R = s.z * (0.85 + 0.35 * sin(3.1416 * min(hk * 1.3, 1.0))); // widest at mid levels
        float r = length(p.xz - c) / R;
        // Up top only the core keeps rising (the overshooting dome); the rest spreads into the anvil.
        float f = ((1.0 - r) * 2.5 - smoothstep(0.75, 1.0, hk) * r * 6.0) * lerp(0.6, 1.0, strength);
        if (f > best) { best = f; hs = hk; }
    }
    return best;
}
// The anvil: above ~9 km a sheet spreading out downwind of each tower, crisp and thick near the
// updraft, thinning to fibrous ice at its rim (where the sun shines through). 0 outside the band.
float cloudAnvilAt(float3 p, float lod)
{
    if (p.y < 9000.0 || gCloudMarch.y < 9000.0) return 0.0;
    float spread = 0.0;
    for (int k = 0; k < 4; ++k) {
        float4 s = gCloudStorms[k];
        if (s.w <= 0.0) continue;
        float2 c = s.xy + gCloudAloft.xy * (s.z * 0.5 + 2500.0);
        float reach = s.z + 9000.0;
        // Longer downwind than across, and short upwind (the wind aloft pushes it back).
        float2 d = p.xz - c;
        float along = dot(d, gCloudAloft.xy);
        d -= gCloudAloft.xy * along * (along > 0.0 ? 0.45 : -0.5);
        float own = 1.0 - smoothstep(reach * 0.2, reach, length(d));
        // Growing straight out of the tower's top (which leans ~2.5 km downwind).
        own = max(own, 1.0 - smoothstep(s.z * 0.5, s.z * 1.2, length(p.xz - s.xy - gCloudAloft.xy * 2500.0)));
        spread = max(spread, lerp(0.6, 1.0, frac(s.w)) * own);
    }
    if (spread <= 0.0) return 0.0;
    // Broad lobes round its edge, not a disc; the underside lowest near the storm.
    float4 pn = tCloudPlace.SampleLevel(sWrap, p.xz / 30000.0 + 0.71, 0);
    spread *= lerp(0.8, 1.2, smoothstep(0.3, 0.7, pn.b));
    // Fibrous ice: long thin streaks along the wind aloft (see GLCloudShaders.inl).
    float2 al = float2(dot(p.xz, gCloudAloft.xy), dot(p.xz, float2(-gCloudAloft.y, gCloudAloft.x)));
    float4 fn = tCloudShape.SampleLevel(sWrap, float3(al.x / 14000.0, p.y / 4000.0, al.y / 700.0), lod);
    float fib = fn.r * 0.6 + fn.g * 0.4;
    float bot = lerp(10800.0, 9400.0, spread) - (fn.b - 0.5) * 900.0 * smoothstep(0.3, 0.8, spread), top = lerp(11000.0, 11600.0, spread);
    float rim = smoothstep(0.0, 0.7, spread);
    float f = smoothstep(bot, bot + 300.0, p.y) * (1.0 - smoothstep(top - 250.0, top, p.y)) * rim * rim * rim * 0.85;
    return f * lerp(smoothstep(0.58, 0.72, fib), 1.0, smoothstep(0.35, 0.8, spread));
}

float cloudShapeAt(float3 p, float lod, out float h, out float4 w)
{
    w = cloudWeather(p.xz);
    h = 0.0;
    float anv = cloudAnvilAt(p, lod);
    // A storm tower here? Its billows: stacked heaps ~1 km and ~400 m across (two lookups, near storms only).
    float hs;
    float tower = cloudTowerAt(p, hs);
    if (tower > -1.2) {
        float3 tq = float3(p.x - gCloudSky.x * 0.3, p.y - gTime * 1.2, p.z - gCloudSky.y * 0.3);
        float4 ln = tCloudShape.SampleLevel(sWrap, tq / 2600.0, lod);
        float lc = tCloudShape.SampleLevel(sWrap, tq / 900.0, lod).g;
        float big = tCloudShape.SampleLevel(sWrap, tq / 5000.0, lod).r; // whole heaps bulging out or tucked in, km across
        tower = clamp(tower + (big - 0.62) * 2.4 + (ln.r * 0.6 + ln.g * 0.4 - 0.6) * 1.2 + (lc - 0.6) * 0.5, 0.0, 1.0) * smoothstep(0.0, 0.015, hs); // a flat base
    } else {
        tower = 0.0;
    }
    float cover = w.r;
    float type = w.g;
    float base = cloudBaseOf(w), thick = cloudThickOf(w);
    h = (p.y - base) / thick;
    bool inLayer = cover >= 0.01 && h > 0.0 && h < 1.0; // inside this spot's own cloud layer
    // Scud (C3): ragged low fragments a few hundred metres under a raining storm's base.
    float scud = 0.0;
    if (cover >= 0.01 && h < 0.0 && w.a > 0.5) {
        float below = base - p.y;
        float band = smoothstep(60.0, 140.0, below) * (1.0 - smoothstep(220.0, 380.0, below));
        if (band > 0.0) {
            float4 sn = tCloudPlace.SampleLevel(sWrap, (p.xz - gCloudSky.xy) / 2600.0 + 0.53, 0);
            scud = band * smoothstep(0.55, 0.85, sn.r) * smoothstep(0.5, 0.9, w.a) * 0.7;
        }
    }
    if (!inLayer) {
        if (anv <= 0.0 && scud <= 0.0 && tower <= 0.0) return 0.0;
        h = tower >= max(anv, scud) ? hs : scud > anv ? 0.02 : 0.92; // scud lit like a cloud's underside, an anvil like its top
    }
    float2 q = p.xz - gCloudSky.xy;
    float heaped = 1.0, field = max(max(anv, scud), tower);
    if (inLayer) {
        float4 pl = tCloudPlace.SampleLevel(sWrap, q / (kPlacementTile * kFieldScale), 0);
        float4 pl3 = tCloudPlace.SampleLevel(sWrap, q / (kPlacementTile * kFieldScale / 2.2) + 0.71, 0); // mid-size heaps, lumpy deck bases
        heaped = smoothstep(0.25, 0.5, type);
        float cb = smoothstep(0.7, 1.0, type);
        float pattern = lerp(pl.g, pl.r, heaped);
        float coverHere = saturate(cover + (pl.b - 0.5) * 1.2 * (1.0 - cover));
        float cov = saturate((pattern - 1.0 + coverHere) / lerp(0.85, 0.5, heaped));
        cov = max(cov, smoothstep(0.85, 1.0, cover));
        cov = max(cov, cb * smoothstep(0.3, 0.8, cover));
        float hTop = lerp(1.0, lerp(0.2, 1.0, pow(cov, 1.3) * (0.55 + 0.45 * pl.b)), heaped * (1.0 - cb));
        float rag = (smoothstep(0.3, 0.75, pl.b) * 0.6 + smoothstep(0.35, 0.8, pl3.g) * 0.6) * min(220.0 / thick, 0.2) * (1.0 - heaped * (1.0 - cb)); // ragged deck and storm bases
        float profile = smoothstep(rag, rag + lerp(0.2, 0.06, heaped), h) * (1.0 - smoothstep(hTop * 0.45, hTop, h));
        // Heaps are domes: higher up it takes more cover to still be cloud (see Clouds.cpp).
        float fill = max(smoothstep(0.85, 1.0, cover), cb * smoothstep(0.3, 0.8, cover));
        float depth = max((pattern - 1.0 + coverHere) * 3.5, fill * 1.3);
        // Natural sizes (C5): heaps at three sizes, the smaller ones more common but lower (a power law, see Clouds.cpp).
        float own = heaped * (1.0 - cb); // each heap its own height and base, rounded all round (see Clouds.cpp)
        float dMid = (pl3.r - 1.0 + cover * 0.55) * 2.6 * own;
        float4 pl2 = tCloudPlace.SampleLevel(sWrap, q / (kPlacementTile * kFieldScale / 5.0) + 0.37, 0);
        float dSmall = (pl2.r - 1.0 + cover * 0.4) * 1.6 * own;
        float dBig = depth;
        depth = max(depth, max(dMid, dSmall));
        float topH = lerp(1.0, lerp(0.5, 1.0, smoothstep(0.1, 0.8, pl3.b)), own);
        float hh = h / topH;
        // No flat bottoms: the underside is rounded like the top, thin edges curl up, and it bulges in lumps ~1 km across.
        float lift = (0.02 + pl.g * 0.04 + pl3.g * 0.09 + pl2.r * 0.03) * own;
        float belly = lift + 0.16;
        float bulge = 0.0;
        if (own > 0.0 && h < belly) {
            float4 bn = tCloudShape.SampleLevel(sWrap, float3(q.x + gCloudSky.x * 0.35, p.y * 0.2 - gTime * 0.9, q.y + gCloudSky.y * 0.35) / 1700.0, lod);
            bulge = (bn.r * 0.6 + bn.g * 0.4 - 0.6) * 0.5;
        }
        float under = max(belly - h - bulge, 0.0) / 0.16;
        // Each size its own height (about as tall as it is wide): smaller heaps stop lower, not thin spires.
        float turret = lerp(1.0, lerp(0.72, 1.12, smoothstep(0.3, 0.75, pl2.b)), own); // a big heap's crown breaks into towers (see Clouds.cpp)
        float hb = hh / turret;
        float body = max(min(dBig, lerp(dBig, 1.5, own)) - (1.0 - 0.75 * cb) * hb * hb, max(dMid - hh * hh / 0.36, dSmall - hh * hh / 0.144));
        float underside = lerp(1e3, depth - 1.3 * under * under * (1.0 + 0.5 * depth), own);
        float dome = clamp(min(body, underside) * 0.8, 0.0, 1.3) * lerp(smoothstep(rag, rag + 0.06, h), 1.0, own);
        float bank = smoothstep(0.5, 0.75, pl.b) * smoothstep(0.2, 0.5, cover) * (1.0 - smoothstep(0.06, 0.3, h)) * smoothstep(0.02 + 0.1 * pl3.g, 0.07 + 0.1 * pl3.g, h) * heaped * (1.0 - cb) * 0.7;
        // A storm's broad, flat, dark base merging into the cumulus round it (its tower is cloudTowerAt).
        float baseF = clamp(depth * 0.8, 0.0, 1.0) * (1.0 - smoothstep(250.0, 700.0, h * thick));
        dome = lerp(dome, baseF * smoothstep(rag, rag + 0.02, h), cb);
        field = max(max(lerp(cov * profile, max(dome, bank), heaped), anv), tower);
        if (tower > 0.0 && tower >= field - 1e-4 && cb > 0.0) h = hs; // the tower's own height (lighting)
    }
    if (field <= 0.0) return 0.0;
    // An anvil is a smooth sheet of ice, not billows.
    float sheet = anv > 0.0 && anv >= field - 1e-4 ? 1.0 : 0.0;
    // A thunderhead reads as a few huge joined domes: its own field shapes it, the billows only texture the surface.
    float towerShare = tower > 0.0 && tower >= field - 1e-4 ? 1.0 : 0.0;
    heaped *= 1.0 - sheet;
    w.g = max(w.g, sheet); // and only its edges fray in the detail pass
    float4 s = tCloudShape.SampleLevel(sWrap, float3(q.x + gCloudSky.x * 0.35, p.y - gTime * 0.9, q.y + gCloudSky.y * 0.35) / kShapeTile, lod);
    float billow = lerp(lerp(s.r * 0.3 + s.g * 0.3 + s.b * 0.25 + s.a * 0.15, s.r * 0.5 + s.g * 0.35 + s.b * 0.15, heaped), 0.6, sheet);
    // Cauliflower billows and soft edges: see GLCloudShaders.inl.
    if (heaped > 0.0 && lod < 3.5) { // skipped far away (under a pixel anyway)
        float4 s2 = tCloudShape.SampleLevel(sWrap, float3(q.x + gCloudSky.x * 0.35, p.y * 1.3 - gTime * 1.6, q.y + gCloudSky.y * 0.35) / (kShapeTile / 3.2), lod + 1.6);
        float cauli = s2.g * 0.7 + s2.b * 0.3;
        billow = lerp(billow, cauli, (0.22 + 0.13 * smoothstep(0.3, 0.8, h)) * heaped * (1.0 - 0.6 * towerShare) * (1.0 - smoothstep(2.5, 3.5, lod)));
    }
)HLSL") +
R"HLSL(    float edge = max((1.0 - billow) * lerp(0.9, 1.5, heaped), 0.3 * heaped) * (1.0 - 0.85 * sheet) * (1.0 - 0.5 * towerShare);
    return saturate(remapC(field, edge, edge + lerp(lerp(0.4, 0.5, heaped), 0.9, sheet), 0.0, 1.0));
}

float cloudDetailOn(float d, float3 p, float h, float4 w, float lod)
{
    float2 q = p.xz - gCloudSky.xy;
    float4 dn = tCloudDetail.SampleLevel(sWrap, float3(q.x, p.y - gTime * 2.5, q.y) / kDetailTile, lod);
    float df = dn.r * 0.625 + dn.g * 0.25 + dn.b * 0.125;
    float m = lerp(df, 1.0 - df, saturate(h * 5.0));
    // The smallest bumps stay faint and near the edges: half strength on heaps, gone inside the body.
    float tear = (0.3 + 0.4 * (1.0 - smoothstep(0.0, 0.15, h))) * (1.0 - smoothstep(0.35, 0.8, d));
    return saturate(remapC(d, m * lerp(0.65, tear, smoothstep(0.25, 0.5, w.g)), 1.0, 0.0, 1.0));
}
// Up close inside a cloud (C4): 0 in a clear pocket, 1 deep in a wall (see GLCloudShaders.inl).
float cloudPocketAt(float3 p)
{
    float3 q = float3(p.x - gCloudSky.x, p.y - gTime * 1.5, p.z - gCloudSky.y);
    float n = tCloudShape.SampleLevel(sWrap, q / 900.0, 0).r * 0.72 + tCloudDetail.SampleLevel(sWrap, q / 110.0, 0).r * 0.18
            + tCloudDetail.SampleLevel(sWrap, q / 38.0, 0).g * 0.1;
    return smoothstep(0.55, 0.72, n);
}

float cloudScale(float4 w) { return lerp(0.55, 1.0, smoothstep(0.25, 0.5, w.g)) * (1.0 + 1.2 * w.a); }

float cloudDensityAt(float3 p, float lod, bool detail)
{
    float h; float4 w;
    float d = cloudShapeAt(p, lod, h, w);
    if (detail && d > 0.0) d = cloudDetailOn(d, p, h, w, lod + 1.0);
    return d * cloudScale(w);
}

float hgPhase(float c, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5);
}

// Cirrus (clouds C3): thin ice streaks at ~9 km, far above the cumulus, drawn as one
// layer over the sky. The streaks stretch along the wind aloft (west to east), with
// fibres across them; the sun's 22-degree halo shows in it.
static const float kCirrusHeight = 9000.0;
float4 cirrusLayer(float3 cam, float3 dir, float3 sun, float3 skyTop, float cosA)
{
    float amount = gCloudGlow.w;
    if (amount <= 0.0 || dir.y < 0.015 || cam.y > kCirrusHeight - 200.0) return 0.0;
    float tc = (kCirrusHeight - cam.y) / dir.y;
    float2 xz = cam.xz + dir.xz * tc - gCloudSky.xy * 1.6; // faster aloft
    // Patches: whole regions of streaks with blue sky between (cirrus is never an even sheet).
    float patchy = tCloudShape.SampleLevel(sWrap, float3(xz.x / 60000.0, 0.13, xz.y / 42000.0), 0.0).r;
    // The streaks curve (hooked "mares' tails"), on two scales so no two look alike.
    float bend = tCloudShape.SampleLevel(sWrap, float3(xz.x / 34000.0, 0.81, xz.y / 34000.0), 0.0).g;
    float bend2 = tCloudShape.SampleLevel(sWrap, float3(xz.x / 9000.0, 0.27, xz.y / 9000.0), 0.0).r;
    xz.y += (bend - 0.5) * 5200.0 + (bend2 - 0.5) * 900.0;
    // Two families of long, soft streaks at different angles and sizes, mixed patch by patch.
    float2 r2 = float2(xz.x * 0.91 + xz.y * 0.42, xz.y * 0.91 - xz.x * 0.42);
    float streakA = tCloudShape.SampleLevel(sWrap, float3(xz.x / 42000.0, 0.63, xz.y / 3400.0), 1.0).r;
    float streakB = tCloudShape.SampleLevel(sWrap, float3(r2.x / 26000.0, 0.37, r2.y / 2100.0), 1.0).r;
    float streak = lerp(streakA, streakB, smoothstep(0.3, 0.7, bend2));
    float fibre = tCloudDetail.SampleLevel(sWrap, float3(xz.x / 5200.0, 0.5, xz.y / 300.0), 0.5).r;
    float mask = smoothstep(0.66 - amount * 0.3, 0.9 - amount * 0.22, patchy);
    float d = max(smoothstep(0.45, 1.0, streak * 0.85 + fibre * 0.15), 0.25 * smoothstep(0.3, 1.0, streak)) * mask * smoothstep(0.015, 0.12, dir.y);
    float a = d * 0.42;
    float ang = acos(clamp(cosA, -1.0, 1.0));
    // 22-degree halo: reddish inner edge, white outward.
    float3 halo = float3(1.0, 0.8, 0.65) * exp(-pow((ang - 0.384) / 0.010, 2.0)) + float3(0.8, 0.85, 1.0) * exp(-pow((ang - 0.40) / 0.02, 2.0)) * 0.5;
    float3 col = sun * (0.3 + 0.08 * hgPhase(cosA, 0.6) + 0.35 * halo) + skyTop * 0.75;
    return float4(col * a, a);
}

// How much of the column over xz the clouds cover (before the height profile): the shadow map's g.
float cloudColumnCover(float2 xz, out float4 w)
{
    w = cloudWeather(xz);
    if (w.r < 0.01) return 0.0;
    float4 pl = tCloudPlace.SampleLevel(sWrap, (xz - gCloudSky.xy) / (kPlacementTile * kFieldScale), 0);
    float heaped = smoothstep(0.25, 0.5, w.g);
    float cb = smoothstep(0.7, 1.0, w.g);
    float coverHere = saturate(w.r + (pl.b - 0.5) * 1.2 * (1.0 - w.r));
    float cov = saturate((lerp(pl.g, pl.r, heaped) - 1.0 + coverHere) / lerp(0.85, 0.5, heaped));
    cov = max(cov, smoothstep(0.85, 1.0, w.r));
    return max(cov, cb * smoothstep(0.3, 0.8, w.r));
}

// The cloud shadow map (clouds C2), 512 x 512 round the camera (gCloudShadowInfo):
// the sun's transmittance from the lowest base up through the layer, and the
// coverage, base and top there (cloudShadow / cloudDensity in kCommon).
float4 CloudShadowPS(FullscreenOut i) : SV_Target
{
    float2 xz = gCloudShadowInfo.xy + i.uv * gCloudShadowInfo.z;
    float3 sd = cloudShadowSun();
    float lo = gCloudShadowInfo.w, hi = gCloudMarch.y; // from the lowest base (the march itself may start at the ground, for rain)
    // At most 14 km along a low sun's ray, in steps of under ~450 m: longer strides through a
    // thunderhead's tower dithered its shadow into rows of dots.
    float len = min((hi - lo) / sd.y, 14000.0);
    const int kSteps = 32;
    float dt = len / float(kSteps);
    float jitter = 0.5; // even steps (see GLCloudShaders.inl)
    float od = 0.0;
    [loop] for (int k = 0; k < kSteps; ++k)
        od += cloudDensityAt(float3(xz.x, lo, xz.y) + sd * ((float(k) + jitter) * dt), 1.5, false) * dt;
    float4 w;
    float cov = cloudColumnCover(xz, w);
    float base = cloudBaseOf(w);
    return float4(exp(-od * kExtinction), cov * cloudScale(w), base, base + cloudThickOf(w));
}

struct CloudOut
{
    float4 light : SV_Target0; // rgb light toward the camera, a how much shows through
    float4 depth : SV_Target1; // x where the cloud starts (m), y where it is mostly opaque
};

// Half size. See GLCloudShaders.inl for the whole story.
CloudOut CloudPS(FullscreenOut i)
{
    int2 hp = int2(i.pos.xy);
    int2 full = int2(gScreenSize);
    float limit = 0.0;
    bool sky = false;
    [unroll] for (int k = 0; k < 4; ++k) {
        int2 fp = min(hp * 2 + int2(k & 1, k >> 1), full - 1);
        float dd = tSrc1.Load(int3(fp, 0)).r;
        if (dd <= 0.0) sky = true;
        else limit = max(limit, length(relFromDepth((float2(fp) + 0.5) * gInvScreenSize, dd)));
    }
    if (sky) limit = 1.0e9;

    float3 dir = normalize(relFromDepth(i.uv, 1.0));
    float3 cam = gCameraPos;
    float lo = gCloudMarch.x, hi = gCloudMarch.y;
    float t0 = 0.0, t1 = 1.0e9;
    if (cam.y < lo) {
        if (dir.y > 1e-4) { t0 = (lo - cam.y) / dir.y; t1 = (hi - cam.y) / dir.y; } else t0 = 2.0e9;
    } else if (cam.y > hi) {
        if (dir.y < -1e-4) { t0 = (hi - cam.y) / dir.y; t1 = (lo - cam.y) / dir.y; } else t0 = 2.0e9;
    } else {
        t1 = dir.y > 1e-4 ? (hi - cam.y) / dir.y : (dir.y < -1e-4 ? (lo - cam.y) / dir.y : 1.0e9);
    }
    t1 = min(min(t1, limit), t0 + 60000.0);

    float ign = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))));
    float jitter = frac(ign + gCloudSky.w * 0.61803399);

    float3 sunDir = normalize(gSunDir);
    float cosA = dot(dir, sunDir);
    float camH; float4 camW; // the camera in cloud: lit all round by the cloud itself (see GLCloudShaders.inl)
    float camIn = smoothstep(0.0, 0.15, cloudShapeAt(cam, 0.0, camH, camW));
    float3 sun = gSunColor * gCloudSky.z * smoothstep(-0.1, 0.08, sunDir.y);
    sun = lerp(sun, dot(sun, float3(0.2126, 0.7152, 0.0722)).xxx, smoothstep(0.25, 0.6, sunDir.y) * 0.75); // white at midday
    float3 skyTop = gSkyZenith * 0.65 + gSkyHorizon * 0.55;
    float3 skyLow = gSkyHorizon * 0.55 + gGroundBounce * 0.35;

    float T = 1.0;
    float3 lastS = float3(0.0, 0.0, 0.0); // the last lit sample (to close off a ray whose budget ran out in cloud)
    bool lastWasCloud = false;
    float3 L = 0.0;
    float front = -1.0, back = -1.0;
    if (t1 > t0) {
        float seg = t1 - t0;
        float steps = gCloudMarch.z;
        float baseDt = seg / steps;
        float t = t0;
        // The segment's share sets the stride only far out: near the camera (inside or beside a cloud,
        // looking along the layer) strides follow distance, or a long level ray gets coarse steps right
        // at the camera and shows a band of stripes at eye level.
        float farShare = min(t / 6000.0, 1.0);
        float dtAir = clamp(max(baseDt * farShare, 10.0 + 0.012 * t), 10.0, 450.0);
        t += dtAir * jitter;
        int fine = 0;
        float pixelAngle = 2.0 * gCloudMapInfo.w;
        float budget = steps * 2.0;
        [loop] for (int n = 0; n < 480; ++n) {
            if (budget <= 0.0 || t > t1 || T < 0.02) break; // 2% left shows as nothing
            farShare = min(t / 6000.0, 1.0);
            dtAir = clamp(max(baseDt * farShare, 10.0 + 0.012 * t), 10.0, 450.0);
            float dt = clamp(max(baseDt * 0.35 * farShare, 3.0 + 0.006 * t), 3.0, 200.0);
            float3 p = cam + dir * t;
            float lod = max(log2(max(t * pixelAngle, 1.0) / 14.0), 0.0);
            float h; float4 w;
            float d = cloudShapeAt(p, lod, h, w);
            if (d <= 0.0) {
                // Rain shafts (C3): grey curtains under a raining storm's base (see GLCloudShaders.inl).
                if (h < 0.0 && w.a > 0.3 && w.r > 0.5) {
                    // Slanting with the wind, soft ragged sides, streaks and bands (see GLCloudShaders.inl).
                    float fall = max(cloudBaseOf(w) - p.y, 0.0);
                    float2 src = p.xz - gCloudAloft.xy * fall * 0.35;
                    float4 wr = cloudWeather(src);
                    float2 rq = src - gCloudSky.xy * 0.5;
                    float4 rn = tCloudPlace.SampleLevel(sWrap, rq / 9000.0 + 0.23, 0);
                    float core = smoothstep(0.7, 0.9, wr.a);
                    float edge = smoothstep(0.35, 0.8, wr.a + (rn.b - 0.5) * 0.5);
                    float streaks = smoothstep(lerp(0.35, 0.05, core), 0.75, rn.g);
                    float bands = lerp(0.45, 1.0, smoothstep(0.3, 0.7, tCloudPlace.SampleLevel(sWrap, rq / 2500.0 + 0.61, 0).r));
                    float rain = edge * streaks * bands * smoothstep(0.0, 0.01, -h);
                    if (rain > 0.0) {
                        float tr = exp(-rain * lerp(0.003, 0.012, core) * (fine > 0 ? dt : dtAir));
                        L += T * (skyLow * lerp(0.32, 0.2, core) + sun * 0.02) * (1.0 - tr);
                        T *= tr;
                        if (front < 0.0 && T < 0.97) front = t;
                    }
                }
                budget -= 0.35;
                lastWasCloud = false;
                t += fine > 0 ? dt : dtAir;
                fine -= 1;
                continue;
            }
            if (fine <= 0 && n > 0) {
                fine = 10;
                t = max(t - dtAir * 0.8, t0);
                continue;
            }
            fine = 10;
            budget -= 1.0;
            d = cloudDetailOn(d, p, h, w, max(log2(max(t * pixelAngle, 1.0) / 9.0), 0.0)) * cloudScale(w);
            // Flying through (clouds C4): denser walls and clear pockets up close (see GLCloudShaders.inl).
            float closeBy = 1.0 - smoothstep(400.0, 1400.0, t);
            float nearSun = 1.0, nearSky = 1.0; // walls shade themselves (see GLCloudShaders.inl)
            if (closeBy > 0.0 && d > 0.0) {
                float pocket = cloudPocketAt(p);
                // Rooms open only in a cloud's outer part: deep in its heart it stays a white-out.
                float skin = closeBy * (1.0 - smoothstep(0.3, 0.6, d));
                d *= lerp(1.0, pocket * 2.0, skin);
)HLSL" +
R"HLSL(                float shade = cloudPocketAt(p + sunDir * 60.0);
                nearSun = lerp(1.0, 1.0 - 0.55 * shade, skin);
                nearSky = lerp(1.0, 1.0 - 0.35 * smoothstep(0.5, 1.0, pocket), skin);
            }
            if (d > 0.002) {
                float sigma = d * kExtinction;
                // Once the pixel is mostly hidden already (deep in a storm deck), 3 longer light steps do.
                int lightSteps = T < 0.3 ? 3 : 6;
                // Up in a thunderhead the shade comes from kilometres of cloud, not the first one: reach ~3 km toward the sun there.
                float od = 0.0, s = 0.0, len = (T < 0.3 ? 66.0 : 22.0) * lerp(1.0, 2.0, smoothstep(2500.0, 6000.0, p.y));
                [loop] for (int j = 0; j < lightSteps; ++j) {
                    float at = s + len * (0.5 + 0.35 * (jitter - 0.5));
                    od += cloudDensityAt(p + sunDir * at, lod + 1.5 + float(j) * 0.7, false) * len; // smoothed: shade falls over whole lobes, no speckles
                    s += len;
                    len *= 2.0;
                }
                od *= kExtinction;
                // Lobes: a lump's top sees the sky and the cloud's glow round it, the crease under the
                // next lump doesn't. One look 80 m up (heaps only, within ~20 km) shades every
                // cauliflower lobe over the whole face, not just its rim: it dims the sky light and the
                // bounced light (the second and third scattering octaves), not the direct sun.
                float lobe = 1.0;
                if (w.g > 0.25 && w.g < 0.7 && t < 20000.0) {
                    float up = cloudDensityAt(p + float3(0.0, 80.0, 0.0), lod + 0.5, false) * 80.0 * kExtinction;
                    lobe = lerp(0.45, 1.0, exp(-up * 0.8));
                }
                // Fair-weather cumulus (no rain in it, not a storm) is thin and bright: light gets through
                // it, its shade takes the sky's blue and the sunlit ground's light. Storms keep their charcoal.
                float fairCu = (1.0 - smoothstep(0.1, 0.5, w.a)) * (1.0 - smoothstep(0.6, 0.9, w.g));
                for (int k = 0; k < 4; ++k) // and nowhere near a thunderhead's tower (it leans ~2.5 km downwind)
                    if (gCloudStorms[k].z > 0.0) fairCu *= smoothstep(1.2, 2.0, length(p.xz - gCloudStorms[k].xy) / gCloudStorms[k].z);
                float deeper = lerp(0.55, 0.42, fairCu);
                float lum = 0.0, a = 1.0, b = 1.0, c = 1.0;
                [unroll] for (int o = 0; o < 3; ++o) {
                    float ph = lerp(hgPhase(cosA, 0.8 * c), hgPhase(cosA, -0.3 * c), 0.25);
                    lum += a * exp(-od * b) * ph * (o == 0 ? 1.0 : lobe);
                    a *= 0.5; b *= deeper; c *= 0.5; // less light deep inside: darker cores
                }
                float powder = 1.0 - 0.6 * exp(-sigma * 60.0 - od * 0.5);
                // Looking toward the sun the thin edges glow instead (the silver lining), so powder fades out.
                powder = lerp(powder, 1.0, max(cosA, 0.0));
                float3 albedo = lerp(float3(1.0, 1.0, 1.0), float3(0.55, 0.59, 0.66), saturate(w.a * 1.2) * (1.0 - 0.5 * h));
                float3 amb = lerp(skyLow, skyTop, saturate(h * 1.3)) * lerp(0.3, 1.0, h) * (1.0 - 0.5 * w.a) * 0.5;
                amb *= lerp(0.45, 1.0, exp(-od * 0.35)); // deep inside: grey-blue heart
                amb *= lobe;
                amb *= lerp(1.0, 1.8, fairCu);
                // A cloud's shade is lit by the sky and by light bounced off the cloud round it: a neutral
                // grey, not the sky's own blue (that made a storm's shaded side look see-through).
                amb = lerp(amb, dot(amb, float3(0.2126, 0.7152, 0.0722)).xxx, lerp(0.55, 0.2, fairCu)); // (scalar.xxx: DXC and FXC refuse float3(scalar))
                amb += sun * 0.05 * (1.0 - h) * (1.0 - h) * fairCu; // light off the sunlit ground below
                // Glory rings and fogbow opposite the sun (seen from above), city glow on the base at night: see GLCloudShaders.inl.
                float anti = acos(clamp(-cosA, -1.0, 1.0));
                float3 glory = (0.5 + 0.5 * cos(6.2832 * (anti / 0.075 + float3(0.0, 0.33, 0.67)))) * exp(-anti / 0.09) * 1.2
                             + float3(1.0, 0.95, 0.9) * exp(-pow((anti - 0.70) / 0.035, 2.0)) * 0.35;
                glory *= exp(-od * 1.5) * (1.0 - w.a);
                float3 glow = gCloudGlow.rgb * (1.0 - h) * (1.0 - h);
                float3 inner = (sun * 0.45 + skyTop * 0.6) * (0.8 + 0.2 * cosA + 0.15 * dir.y) * (1.0 - 0.8 * w.a) * camIn * closeBy; // in-cloud light all round
                float3 S = albedo * (sun * (lum + glory) * powder * 0.9 * nearSun + amb * nearSky + glow + inner);
                S += float3(0.75, 0.8, 1.0) * gStorm.w * 5.0 * w.a;
                float stepT = exp(-sigma * dt);
                L += T * S * (1.0 - stepT);
                T *= stepT;
                lastS = S;
                lastWasCloud = true;
                if (front < 0.0 && T < 0.97) front = t;
                if (back < 0.0 && T < 0.35) back = t;
            }
            t += dt;
        }
        // A long ray through a far bank can run out of samples inside cloud: rather than leave that
        // cloud see-through, close it off with the last light found there.
        if (budget <= 0.0 && t < t1 && T >= 0.01 && (lastWasCloud ? T < 0.9 : T < 0.5)) { L += T * lastS; T = 0.0; }
    }
    bool found = front >= 0.0;
    if (front < 0.0) front = min(limit, t1 > t0 ? t1 : limit);
    if (back < 0.0) back = max(front + 1.0, t1 > t0 ? min(t1, limit) : front + 1.0);

    // The haze thins with height (scale height ~1.6 km): a storm's top 10 km up seen from 20 km
    // away keeps its contrast, while low cloud on the horizon fades.
    float hz0 = exp(-max(cam.y, 0.0) / 1600.0), hz1 = exp(-max(cam.y + dir.y * front, 0.0) / 1600.0);
    float hazeDepth = abs(dir.y) < 0.002 ? front * hz0 : 1600.0 * (hz0 - hz1) / dir.y;
    float haze = exp(-(hazeDepth * 0.00005 + front * rainSigma()));
    L = lerp((1.0 - T) * skyColor(dir), L, haze);
    float cloudT = T;
    if (sky) {
        float4 ci = cirrusLayer(cam, dir, sun, skyTop, cosA);
        L += T * ci.rgb;
        T *= 1.0 - ci.a;
    }

    float4 current = float4(L, T);
    float4 result = current;
    if (gCloudMarch.w > 0.5) {
        float rep = cloudT < 0.98 ? lerp(front, back, 0.3) : (sky ? (T < 0.99 ? kCirrusHeight / max(dir.y, 0.02) : 1.0e6) : limit);
        float4 prev = mul(gPrevViewProj, float4(dir * min(rep, 1.0e6), 1.0));
        if (prev.w > 0.0) {
            float2 puv = prev.xy / prev.w * float2(0.5, -0.5) + 0.5;
            if (all(puv >= 0.0) && all(puv <= 1.0))
                result = lerp(tCloudHistory.SampleLevel(sLinear, puv, 0), current, 0.2);
        }
    }
    CloudOut o;
    o.light = result;
    // No cloud (or rain) found in front of the surface: say so with a far start instead of the
    // surface's own distance. The depth target is 16-bit float, so a start written at the surface
    // came back rounded (1 m steps past 1 km, 2 m past 2 km) and the composite's share
    // (distance - start) / 1 m ran 0..1 over and over across a far wall: curved bands on towers.
    o.depth = found ? float4(front, back, 0.0, 1.0) : float4(65000.0, 65000.0, 0.0, 1.0);
    return o;
}

// The composite lays this over the scene (CompositePS): what stands nearer than
// the cloud shows in front, a surface inside it gets its share.
float4 applyClouds(float4 c, float2 uv, float dist)
{
    // The composite's t10: this frame's light, at half size; a small tent filter hides the march's dither.
    uint cw, chh;
    tCloudWeather.GetDimensions(cw, chh);
    float2 ch = 1.0 / float2(cw, chh);
    float4 cl = tCloudWeather.SampleLevel(sLinear, uv, 0) * 0.4
              + (tCloudWeather.SampleLevel(sLinear, uv + float2(0.7, 0.7) * ch, 0) + tCloudWeather.SampleLevel(sLinear, uv + float2(-0.7, 0.7) * ch, 0)
               + tCloudWeather.SampleLevel(sLinear, uv + float2(0.7, -0.7) * ch, 0) + tCloudWeather.SampleLevel(sLinear, uv + float2(-0.7, -0.7) * ch, 0)) * 0.15;
    float2 fb = tCloudPlace.SampleLevel(sLinear, uv, 0).xy;  // the composite's t11: start / opaque
    float f = dist <= 0.0 ? 1.0 : saturate((dist - fb.x) / max(fb.y - fb.x, 1.0));
    float T = lerp(1.0, cl.a, f);
    if (T < 0.995) {
        // Little comes straight through cloud: a lamp under a deck blooms into a soft glow and
        // fades out under thick cloud (see GLShaders.inl). The spread is from the lit scene (t0).
        uint w, h;
        tSrc0.GetDimensions(w, h);
        float r = lerp(3.0, 28.0, 1.0 - T);
        float3 spread = 0.0;
        float wsum = 0.0;
        float2 pix = uv * float2(w, h);
        float spin = 6.2832 * frac(sin(dot(floor(pix) + frac(gTime * 7.13) * 97.0, float2(12.9898, 78.233))) * 43758.5453);
        [unroll] for (int k = 0; k < 16; ++k) {
            float a = float(k) * 2.39996 + spin, rr = r * sqrt((float(k) + frac(spin * 7.31)) / 16.0);
            int2 q = clamp(int2(pix + float2(cos(a), sin(a)) * rr), int2(0, 0), int2(w - 1, h - 1));
            float3 tap = tSrc0.Load(int3(q, 0)).rgb;
            float wt = 1.0 / (1.0 + dot(tap, float3(0.2126, 0.7152, 0.0722)) * 0.08);
            spread += tap * wt;
            wsum += wt;
        }
        c.rgb = c.rgb * T * T + spread / wsum * (T - T * T) * 2.2;
    } else {
        c.rgb *= T;
    }
    c.rgb += cl.rgb * f;
    return c;
}
)HLSL";

} // namespace redline::d3d12shaders
