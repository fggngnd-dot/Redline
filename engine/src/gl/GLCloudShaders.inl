// Volumetric clouds you can fly through (clouds C1): the OpenGL cloud pass.
// Included by GLRenderer.cpp after GLShaders.inl (it uses kCommon's sky,
// noise and fog helpers). The density MUST match redline::clouds::density
// (engine/src/Clouds.cpp) and D3D12's cloudDensityAt: change them together.

namespace redline::shaders {

// Ray-marched at half the picture's size. Each pixel marches from the camera
// (or where its ray enters the cloud layer) to whatever the scene shows there
// (the farthest of the four full-size pixels it covers), so clouds stand in
// front of mountains, swallow the view when the camera is inside one, and are
// cut off by a mountain behind them. Writes the light the clouds send toward
// the camera and how much of what's behind shows through (premultiplied),
// plus where the cloud starts and ends along the ray (for the composite, which
// lets nearer things show in front). Then blends with last frame's result,
// moved to where it is now (the march is jittered, so this smooths it).
// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kCloudFragment = std::string(R"GLSL(
in vec2 vUv;
uniform sampler2D uSurface;       // full size: w = distance to the surface (0 = sky)
uniform sampler2D uCloudWeather;  // the weather map: cover, type, base, water
uniform sampler2D uCloudPlace;    // where heaps and cells stand (repeats every 16 km)
uniform sampler3D uCloudShape;    // Perlin-Worley billows (3.6 km)
uniform sampler3D uCloudDetail;   // Worley wisps (290 m)
uniform sampler2D uCloudHistory;  // last frame's result (half size)
uniform mat4 uInvViewProj;
uniform mat4 uPrevViewProj;
uniform vec3 uCameraPos;
uniform float uTime;
uniform vec4 uCloudMapInfo; // xy: the map's corner (world X/Z), z: its size (m), w: 1 / half-res width
uniform vec4 uCloudSky;     // xy: drift (m), z: the sun above the clouds, w: frame number
uniform vec4 uCloudMarch;   // x: lowest base, y: highest top, z: steps, w: 1 = last frame's result can be used
uniform vec2 uFullSize;     // the full-size picture (pixels)
uniform vec4 uCloudStorms[4]; // thunderheads: tower centre x/z, radius, base (m) + strength (Environment::cloudStorms)
uniform vec4 uCloudAloft;     // xy: the wind aloft's direction (anvils stream out along it)
uniform vec4 uCloudGlow;    // rgb: the city's light on the cloud base at night (Environment::cloudCityGlow), a: cirrus amount
layout(location = 0) out vec4 outLight; // rgb: light toward the camera, a: how much shows through
layout(location = 1) out vec4 outDepth; // x: where the cloud starts (m), y: where it is mostly opaque

const float kFieldScale = 2.4; // cloud fields 2.4x the placement noise: big masses that merge (Clouds.h)
const float kPlacementTile = 16000.0, kShapeTile = 1800.0, kDetailTile = 290.0, kExtinction = 0.045;

float remapC(float v, float lo, float hi, float a, float b) { return a + (v - lo) / max(hi - lo, 1e-5) * (b - a); }
vec4 cloudWeather(vec2 xz) { return textureLod(uCloudWeather, (xz - uCloudMapInfo.xy) / uCloudMapInfo.z, 0.0); }
float cloudBaseOf(vec4 w) { return mix(40.0, 2600.0, w.b); }
float cloudThickOf(vec4 w)
{
    return min(mix(200.0, 2500.0, smoothstep(0.12, 0.55, w.g)) + 10000.0 * smoothstep(0.6, 1.0, w.g), 12500.0 - cloudBaseOf(w));
}

// The cloud's big shape at p, before the detail noise frays it: density, and
// h = height through the cloud (0 base .. 1 top), w = the weather there.
// Thunderheads (clouds C3), from the storms the game found in the weather map (uCloudStorms:
// tower centre x/z, tower radius, floor = base height (m) + fraction = strength; uCloudAloft.xy
// the wind aloft's direction). Real ones are about as wide as they are tall, built of stacked
// heaps leaning downwind, with an overshooting dome over the core and an anvil spreading out
// downwind at the tropopause. Notes: project files redline/clouds/research/cumulonimbus-structure.md.
const float kStormTop = 12500.0;
// The tower's rough field (before its billows) at p: > 0 inside; hs = height through it (0..1).
float cloudTowerAt(vec3 p, out float hs)
{
    hs = 0.0;
    float best = -10.0;
    for (int k = 0; k < 4; ++k) {
        vec4 s = uCloudStorms[k];
        if (s.w <= 0.0) continue;
        float base = floor(s.w), strength = fract(s.w);
        float hk = (p.y - base) / (kStormTop - base);
        if (hk <= 0.0 || hk >= 1.0) continue;
        vec2 c = s.xy + uCloudAloft.xy * hk * 2500.0;              // it leans downwind
        float R = s.z * (0.85 + 0.35 * sin(3.1416 * min(hk * 1.3, 1.0))); // widest at mid levels
        float r = length(p.xz - c) / R;
        // Up top only the core keeps rising (the overshooting dome); the rest spreads into the anvil.
        float f = ((1.0 - r) * 2.5 - smoothstep(0.75, 1.0, hk) * r * 6.0) * mix(0.6, 1.0, strength);
        if (f > best) { best = f; hs = hk; }
    }
    return best;
}
// The anvil: above ~9 km a sheet spreading out downwind of each tower, crisp and thick near the
// updraft, thinning to fibrous ice at its rim (where the sun shines through). 0 outside the band.
float cloudAnvilAt(vec3 p, float lod)
{
    if (p.y < 9000.0 || uCloudMarch.y < 9000.0) return 0.0;
    float spread = 0.0;
    for (int k = 0; k < 4; ++k) {
        vec4 s = uCloudStorms[k];
        if (s.w <= 0.0) continue;
        vec2 c = s.xy + uCloudAloft.xy * (s.z * 0.5 + 2500.0);
        float reach = s.z + 9000.0;
        // Longer downwind than across, and short upwind (the wind aloft pushes it back).
        vec2 d = p.xz - c;
        float along = dot(d, uCloudAloft.xy);
        d -= uCloudAloft.xy * along * (along > 0.0 ? 0.45 : -0.5);
        float own = 1.0 - smoothstep(reach * 0.2, reach, length(d));
        // Growing straight out of the tower's top (which leans ~2.5 km downwind).
        own = max(own, 1.0 - smoothstep(s.z * 0.5, s.z * 1.2, length(p.xz - s.xy - uCloudAloft.xy * 2500.0)));
        spread = max(spread, mix(0.6, 1.0, fract(s.w)) * own);
    }
    if (spread <= 0.0) return 0.0;
    // Broad lobes round its edge, not a disc; the underside lowest near the storm.
    vec4 pn = textureLod(uCloudPlace, p.xz / 30000.0 + 0.71, 0.0);
    spread *= mix(0.8, 1.2, smoothstep(0.3, 0.7, pn.b));
    // Fibrous ice: long thin streaks along the wind aloft (the shape noise stretched out).
    vec2 al = vec2(dot(p.xz, uCloudAloft.xy), dot(p.xz, vec2(-uCloudAloft.y, uCloudAloft.x)));
    vec4 fn = textureLod(uCloudShape, vec3(al.x / 14000.0, p.y / 4000.0, al.y / 700.0), lod); // blurred for shading and shadows (no aliased dots)
    float fib = fn.r * 0.6 + fn.g * 0.4;
    // Thick near the storm, a thin veil at the rim; the underside sags in streaks (falling ice).
    float bot = mix(10800.0, 9400.0, spread) - (fn.b - 0.5) * 900.0 * smoothstep(0.3, 0.8, spread), top = mix(11000.0, 11600.0, spread);
    float rim = smoothstep(0.0, 0.7, spread);
    float f = smoothstep(bot, bot + 300.0, p.y) * (1.0 - smoothstep(top - 250.0, top, p.y)) * rim * rim * rim * 0.85;
    return f * mix(smoothstep(0.58, 0.72, fib), 1.0, smoothstep(0.35, 0.8, spread));
}

float cloudShapeAt(vec3 p, float lod, out float h, out vec4 w)
{
    w = cloudWeather(p.xz);
    h = 0.0;
    float anv = cloudAnvilAt(p, lod);
    // A storm tower here? Its billows: stacked heaps ~1 km and ~400 m across (two lookups, near storms only).
    float hs;
    float tower = cloudTowerAt(p, hs);
    if (tower > -1.2) {
        vec3 tq = vec3(p.x - uCloudSky.x * 0.3, p.y - uTime * 1.2, p.z - uCloudSky.y * 0.3);
        vec4 ln = textureLod(uCloudShape, tq / 2600.0, lod);
        float lc = textureLod(uCloudShape, tq / 900.0, lod).g;
        float big = textureLod(uCloudShape, tq / 5000.0, lod).r; // whole heaps bulging out or tucked in, km across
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
            vec4 sn = textureLod(uCloudPlace, (p.xz - uCloudSky.xy) / 2600.0 + 0.53, 0.0);
            scud = band * smoothstep(0.55, 0.85, sn.r) * smoothstep(0.5, 0.9, w.a) * 0.7;
        }
    }
    if (!inLayer) {
        if (anv <= 0.0 && scud <= 0.0 && tower <= 0.0) return 0.0;
        h = tower >= max(anv, scud) ? hs : scud > anv ? 0.02 : 0.92; // scud lit like a cloud's underside, an anvil like its top
    }
    vec2 q = p.xz - uCloudSky.xy;
    float heaped = 1.0, field = max(max(anv, scud), tower);
    if (inLayer) {
        vec4 pl = textureLod(uCloudPlace, q / (kPlacementTile * kFieldScale), 0.0);
        vec4 pl3 = textureLod(uCloudPlace, q / (kPlacementTile * kFieldScale / 2.2) + 0.71, 0.0); // mid-size heaps, lumpy deck bases
        heaped = smoothstep(0.25, 0.5, type);
        float cb = smoothstep(0.7, 1.0, type);
        float pattern = mix(pl.g, pl.r, heaped);
        float coverHere = clamp(cover + (pl.b - 0.5) * 1.2 * (1.0 - cover), 0.0, 1.0);
        float cov = clamp((pattern - 1.0 + coverHere) / mix(0.85, 0.5, heaped), 0.0, 1.0);
        cov = max(cov, smoothstep(0.85, 1.0, cover));
        cov = max(cov, cb * smoothstep(0.3, 0.8, cover));
        float hTop = mix(1.0, mix(0.2, 1.0, pow(cov, 1.3) * (0.55 + 0.45 * pl.b)), heaped * (1.0 - cb));
        float rag = (smoothstep(0.3, 0.75, pl.b) * 0.6 + smoothstep(0.35, 0.8, pl3.g) * 0.6) * min(220.0 / thick, 0.2) * (1.0 - heaped * (1.0 - cb)); // ragged deck and storm bases
        float profile = smoothstep(rag, rag + mix(0.2, 0.06, heaped), h) * (1.0 - smoothstep(hTop * 0.45, hTop, h));
        // Heaps are domes: higher up it takes more cover to still be cloud (see Clouds.cpp).
        float fill = max(smoothstep(0.85, 1.0, cover), cb * smoothstep(0.3, 0.8, cover));
        float depth = max((pattern - 1.0 + coverHere) * 3.5, fill * 1.3);
        // Natural sizes (C5): heaps at three sizes, the smaller ones more common but lower (a power law, see Clouds.cpp).
        float own = heaped * (1.0 - cb); // each heap its own height and base, rounded all round (see Clouds.cpp)
        float dMid = (pl3.r - 1.0 + cover * 0.55) * 2.6 * own;
        vec4 pl2 = textureLod(uCloudPlace, q / (kPlacementTile * kFieldScale / 5.0) + 0.37, 0.0);
        float dSmall = (pl2.r - 1.0 + cover * 0.4) * 1.6 * own;
        float dBig = depth;
        depth = max(depth, max(dMid, dSmall));
        float topH = mix(1.0, mix(0.5, 1.0, smoothstep(0.1, 0.8, pl3.b)), own);
        float hh = h / topH;
        // No flat bottoms: the underside is rounded like the top, thin edges curl up, and it bulges in lumps ~1 km across.
        float lift = (0.02 + pl.g * 0.04 + pl3.g * 0.09 + pl2.r * 0.03) * own;
        float belly = lift + 0.16;
        float bulge = 0.0;
        if (own > 0.0 && h < belly) {
            vec4 bn = textureLod(uCloudShape, vec3(q.x + uCloudSky.x * 0.35, p.y * 0.2 - uTime * 0.9, q.y + uCloudSky.y * 0.35) / 1700.0, lod);
            bulge = (bn.r * 0.6 + bn.g * 0.4 - 0.6) * 0.5;
        }
        float under = max(belly - h - bulge, 0.0) / 0.16;
        // Each size its own height (about as tall as it is wide): smaller heaps stop lower, not thin spires.
        float turret = mix(1.0, mix(0.72, 1.12, smoothstep(0.3, 0.75, pl2.b)), own); // a big heap's crown breaks into towers (see Clouds.cpp)
        float hb = hh / turret;
        float body = max(min(dBig, mix(dBig, 1.5, own)) - (1.0 - 0.75 * cb) * hb * hb, max(dMid - hh * hh / 0.36, dSmall - hh * hh / 0.144));
        float underside = mix(1e3, depth - 1.3 * under * under * (1.0 + 0.5 * depth), own);
        float dome = clamp(min(body, underside) * 0.8, 0.0, 1.3) * mix(smoothstep(rag, rag + 0.06, h), 1.0, own);
        float bank = smoothstep(0.5, 0.75, pl.b) * smoothstep(0.2, 0.5, cover) * (1.0 - smoothstep(0.06, 0.3, h)) * smoothstep(0.02 + 0.1 * pl3.g, 0.07 + 0.1 * pl3.g, h) * heaped * (1.0 - cb) * 0.7;
        // A storm's broad, flat, dark base merging into the cumulus round it (its tower is cloudTowerAt).
        float baseF = clamp(depth * 0.8, 0.0, 1.0) * (1.0 - smoothstep(250.0, 700.0, h * thick));
        dome = mix(dome, baseF * smoothstep(rag, rag + 0.02, h), cb);
        field = max(max(mix(cov * profile, max(dome, bank), heaped), anv), tower);
        if (tower > 0.0 && tower >= field - 1e-4 && cb > 0.0) h = hs; // the tower's own height (lighting)
    }
    if (field <= 0.0) return 0.0;
    // An anvil is a smooth sheet of ice, not billows.
    float sheet = anv > 0.0 && anv >= field - 1e-4 ? 1.0 : 0.0;
    // A thunderhead reads as a few huge joined domes: its own field shapes it, the billows only texture the surface.
)GLSL") +
R"GLSL(    float towerShare = tower > 0.0 && tower >= field - 1e-4 ? 1.0 : 0.0;
    heaped *= 1.0 - sheet;
    w.g = max(w.g, sheet); // and only its edges fray in the detail pass
    vec4 s = textureLod(uCloudShape, vec3(q.x + uCloudSky.x * 0.35, p.y - uTime * 0.9, q.y + uCloudSky.y * 0.35) / kShapeTile, lod);
    // Heaps take their outline from the big lobes; decks keep the even mix.
    float billow = mix(mix(s.r * 0.3 + s.g * 0.3 + s.b * 0.25 + s.a * 0.15, s.r * 0.5 + s.g * 0.35 + s.b * 0.15, heaped), 0.6, sheet);
    // Cauliflower: the same billows at a third the size, more of them higher up the cloud.
    // (Skipped far away, where they'd be under a pixel anyway: that pays for most of this sample.)
    if (heaped > 0.0 && lod < 3.5) {
        vec4 s2 = textureLod(uCloudShape, vec3(q.x + uCloudSky.x * 0.35, p.y * 1.3 - uTime * 1.6, q.y + uCloudSky.y * 0.35) / (kShapeTile / 3.2), lod + 1.6);
        float cauli = s2.g * 0.7 + s2.b * 0.3;
        billow = mix(billow, cauli, (0.22 + 0.13 * smoothstep(0.3, 0.8, h)) * heaped * (1.0 - 0.6 * towerShare) * (1.0 - smoothstep(2.5, 3.5, lod))); // mostly on the tops
    }
    // Heaps take deep bites out of their sides (stacked bulges); a wide ramp keeps the edges soft.
    float edge = max((1.0 - billow) * mix(0.9, 1.5, heaped), 0.3 * heaped) * (1.0 - 0.85 * sheet) * (1.0 - 0.5 * towerShare); // a sheet fades out gently at its rim
    return clamp(remapC(field, edge, edge + mix(mix(0.4, 0.5, heaped), 0.9, sheet), 0.0, 1.0), 0.0, 1.0);
}

// The detail noise frays the edges: wispy at the bottom, billowy higher up.
float cloudDetailOn(float d, vec3 p, float h, vec4 w, float lod)
{
    vec2 q = p.xz - uCloudSky.xy;
    vec4 dn = textureLod(uCloudDetail, vec3(q.x, p.y - uTime * 2.5, q.y) / kDetailTile, lod);
    float df = dn.r * 0.625 + dn.g * 0.25 + dn.b * 0.125;
    float m = mix(df, 1.0 - df, clamp(h * 5.0, 0.0, 1.0));
    // Fair cumulus tears into wisps along its underside.
    // The smallest bumps stay faint and near the edges: half strength on heaps, gone inside the body.
    float tear = (0.3 + 0.4 * (1.0 - smoothstep(0.0, 0.15, h))) * (1.0 - smoothstep(0.35, 0.8, d));
    return clamp(remapC(d, m * mix(0.65, tear, smoothstep(0.25, 0.5, w.g)), 1.0, 0.0, 1.0), 0.0, 1.0);
}
// Up close inside a cloud (C4): 0 in a clear pocket, 1 deep in a wall. Rooms ~300 m across
// (the billow noise at 900 m) with torn edges (detail at 110 m), drifting up slowly.
float cloudPocketAt(vec3 p)
{
    vec3 q = vec3(p.x - uCloudSky.x, p.y - uTime * 1.5, p.z - uCloudSky.y);
    // A third, finer level (38 m) tears the walls' edges into wisps like a cloud's outer skin.
    float n = textureLod(uCloudShape, q / 900.0, 0.0).r * 0.72 + textureLod(uCloudDetail, q / 110.0, 0.0).r * 0.18
            + textureLod(uCloudDetail, q / 38.0, 0.0).g * 0.1;
    return smoothstep(0.55, 0.72, n); // the noise sits mostly in 0.5-0.8: about a third is clear
}

float cloudScale(vec4 w) { return mix(0.55, 1.0, smoothstep(0.25, 0.5, w.g)) * (1.0 + 1.2 * w.a); }

// How much of the column over xz the clouds cover (before the height profile): the shadow map's g.
float cloudColumnCover(vec2 xz, out vec4 w)
{
    w = cloudWeather(xz);
    if (w.r < 0.01) return 0.0;
    vec4 pl = textureLod(uCloudPlace, (xz - uCloudSky.xy) / (kPlacementTile * kFieldScale), 0.0);
    float heaped = smoothstep(0.25, 0.5, w.g);
    float cb = smoothstep(0.7, 1.0, w.g);
    float coverHere = clamp(w.r + (pl.b - 0.5) * 1.2 * (1.0 - w.r), 0.0, 1.0);
    float cov = clamp((mix(pl.g, pl.r, heaped) - 1.0 + coverHere) / mix(0.85, 0.5, heaped), 0.0, 1.0);
    cov = max(cov, smoothstep(0.85, 1.0, w.r));
    return max(cov, cb * smoothstep(0.3, 0.8, w.r));
}

// Everything density() on the CPU gives (for the light march toward the sun: no detail).
float cloudDensityAt(vec3 p, float lod, bool detail)
{
    float h; vec4 w;
    float d = cloudShapeAt(p, lod, h, w);
    if (detail && d > 0.0) d = cloudDetailOn(d, p, h, w, lod + 1.0);
    return d * cloudScale(w);
}

float hgPhase(float c, float g) // Henyey-Greenstein, times 4 pi (1 = the same every way)
{
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5);
}

// Cirrus (clouds C3): thin ice streaks at ~9 km, far above the cumulus, drawn as one
// layer over the sky. The streaks stretch along the wind aloft (west to east), with
// fibres across them; the sun's 22-degree halo shows in it.
const float kCirrusHeight = 9000.0;
vec4 cirrusLayer(vec3 cam, vec3 dir, vec3 sun, vec3 skyTop, float cosA)
{
    float amount = uCloudGlow.w;
    if (amount <= 0.0 || dir.y < 0.015 || cam.y > kCirrusHeight - 200.0) return vec4(0.0);
    float tc = (kCirrusHeight - cam.y) / dir.y;
    vec2 xz = cam.xz + dir.xz * tc - uCloudSky.xy * 1.6; // faster aloft
    // Patches: whole regions of streaks with blue sky between (cirrus is never an even sheet).
    float patchy = textureLod(uCloudShape, vec3(xz.x / 60000.0, 0.13, xz.y / 42000.0), 0.0).r;
    // The streaks curve (hooked "mares' tails"), on two scales so no two look alike.
    float bend = textureLod(uCloudShape, vec3(xz.x / 34000.0, 0.81, xz.y / 34000.0), 0.0).g;
    float bend2 = textureLod(uCloudShape, vec3(xz.x / 9000.0, 0.27, xz.y / 9000.0), 0.0).r;
    xz.y += (bend - 0.5) * 5200.0 + (bend2 - 0.5) * 900.0;
    // Two families of long, soft streaks at different angles and sizes, mixed patch by patch.
    vec2 r2 = vec2(xz.x * 0.91 + xz.y * 0.42, xz.y * 0.91 - xz.x * 0.42);
    float streakA = textureLod(uCloudShape, vec3(xz.x / 42000.0, 0.63, xz.y / 3400.0), 1.0).r;
    float streakB = textureLod(uCloudShape, vec3(r2.x / 26000.0, 0.37, r2.y / 2100.0), 1.0).r;
    float streak = mix(streakA, streakB, smoothstep(0.3, 0.7, bend2));
    float fibre = textureLod(uCloudDetail, vec3(xz.x / 5200.0, 0.5, xz.y / 300.0), 0.5).r;
    float mask = smoothstep(0.66 - amount * 0.3, 0.9 - amount * 0.22, patchy);
    float d = max(smoothstep(0.45, 1.0, streak * 0.85 + fibre * 0.15), 0.25 * smoothstep(0.3, 1.0, streak)) * mask * smoothstep(0.015, 0.12, dir.y);
    float a = d * 0.42;
    float ang = acos(clamp(cosA, -1.0, 1.0));
    // 22-degree halo: reddish inner edge, white outward.
    vec3 halo = vec3(1.0, 0.8, 0.65) * exp(-pow((ang - 0.384) / 0.010, 2.0)) + vec3(0.8, 0.85, 1.0) * exp(-pow((ang - 0.40) / 0.02, 2.0)) * 0.5;
    vec3 col = sun * (0.3 + 0.08 * hgPhase(cosA, 0.6) + 0.35 * halo) + skyTop * 0.75;
    return vec4(col * a, a);
}

#ifdef CLOUD_SHADOW
// The cloud shadow map (clouds C2): for each texel, the sun's transmittance
// from the lowest cloud base up through the layer toward the sun; plus the
// coverage, base and top there (see cloudShadow / cloudDensity in kCommon).
uniform vec4 uShadowArea; // xy: the map's corner (world X/Z), z: its size (m)
void main()
{
    vec2 xz = uShadowArea.xy + vUv * uShadowArea.z;
    vec3 sd = cloudShadowSun();
    float lo = uCloudMarch.x, hi = uCloudMarch.y;
    // At most 14 km along a low sun's ray, in steps of under ~450 m: longer strides through a
    // thunderhead's tower dithered its shadow into rows of dots.
    float len = min((hi - lo) / sd.y, 14000.0);
    const int kSteps = 32;
    float dt = len / float(kSteps);
    float jitter = 0.5; // even steps: a per-texel jitter dithered thunderhead shadows into dots (the map isn't blurred or accumulated)
    float od = 0.0;
    for (int i = 0; i < kSteps; ++i)
        od += cloudDensityAt(vec3(xz.x, lo, xz.y) + sd * ((float(i) + jitter) * dt), 1.5, false) * dt;
    vec4 w;
    float cov = cloudColumnCover(xz, w);
    float base = cloudBaseOf(w);
    outLight = vec4(exp(-od * kExtinction), cov * cloudScale(w), base, base + cloudThickOf(w));
    outDepth = vec4(0.0);
}
#else
void main()
{
    ivec2 hp = ivec2(gl_FragCoord.xy);
    ivec2 full = ivec2(uFullSize);
    // The farthest thing the four full-size pixels under this one show (sky = no limit).
    float limit = 0.0;
    bool sky = false;
    for (int k = 0; k < 4; ++k) {
        ivec2 fp = min(hp * 2 + ivec2(k & 1, k >> 1), full - 1);
        float d = texelFetch(uSurface, fp, 0).w;
        if (d <= 0.0) sky = true; else limit = max(limit, d);
    }
    if (sky) limit = 1.0e9;

    vec4 farPoint = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(farPoint.xyz / farPoint.w - uCameraPos);
    vec3 cam = uCameraPos;

    // Where the ray is inside the layer of sky that can hold cloud.
    float lo = uCloudMarch.x, hi = uCloudMarch.y;
    float t0 = 0.0, t1 = 1.0e9;
    if (cam.y < lo) {
        if (dir.y > 1e-4) { t0 = (lo - cam.y) / dir.y; t1 = (hi - cam.y) / dir.y; } else t0 = 2.0e9;
    } else if (cam.y > hi) {
        if (dir.y < -1e-4) { t0 = (hi - cam.y) / dir.y; t1 = (lo - cam.y) / dir.y; } else t0 = 2.0e9;
    } else {
        t1 = dir.y > 1e-4 ? (hi - cam.y) / dir.y : (dir.y < -1e-4 ? (lo - cam.y) / dir.y : 1.0e9);
    }
    t1 = min(min(t1, limit), t0 + 60000.0);

    // Jitter: a different start each frame (golden ratio) and pixel (interleaved gradient noise).
    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float jitter = fract(ign + uCloudSky.w * 0.61803399);

    vec3 sunDir = normalize(uSunDir);
    float cosA = dot(dir, sunDir);
    // Is the camera itself in cloud? Then the light all round is the cloud's own (below).
    float camH; vec4 camW;
    float camIn = smoothstep(0.0, 0.15, cloudShapeAt(cam, 0.0, camH, camW));
    // Forward-scattering lobe (the silver lining toward the sun) plus a little back-scatter.
    float sunAbove = uCloudSky.z;
    vec3 sun = uSunColor * sunAbove * smoothstep(-0.1, 0.08, sunDir.y);
    // High sun: clouds are white, not cream (the grade's warmth is for low sun).
    sun = mix(sun, vec3(dot(sun, vec3(0.2126, 0.7152, 0.0722))), smoothstep(0.25, 0.6, sunDir.y) * 0.75);
    vec3 skyTop = uSkyZenith * 0.65 + uSkyHorizon * 0.55;
    vec3 skyLow = uSkyHorizon * 0.55 + uGroundBounce * 0.35;

    float T = 1.0;
    vec3 lastS = vec3(0.0, 0.0, 0.0); // the last lit sample (to close off a ray whose budget ran out in cloud)
    bool lastWasCloud = false;
    vec3 L = vec3(0.0);
    float front = -1.0, back = -1.0;
    if (t1 > t0) {
        float seg = t1 - t0;
        float steps = uCloudMarch.z;
        float baseDt = seg / steps;
        // Long strides through clear air, short ones inside cloud (and finer near the camera).
        float t = t0;
        // The segment's share sets the stride only far out: near the camera (inside or beside a cloud,
        // looking along the layer) strides follow distance, or a long level ray gets coarse steps right
        // at the camera and shows a band of stripes at eye level.
        float farShare = min(t / 6000.0, 1.0);
        float dtAir = clamp(max(baseDt * farShare, 10.0 + 0.012 * t), 10.0, 450.0);
        t += dtAir * jitter;
        int fine = 0; // samples left at the short stride (near cloud)
        // How fine a voxel this pixel spans at distance t: picks the noise mip.
        float pixelAngle = 2.0 * uCloudMapInfo.w;
        float budget = steps * 2.0;
        for (int i = 0; i < 480; ++i) {
            if (budget <= 0.0 || t > t1 || T < 0.02) break; // 2% left shows as nothing
            farShare = min(t / 6000.0, 1.0);
            dtAir = clamp(max(baseDt * farShare, 10.0 + 0.012 * t), 10.0, 450.0);
            float dt = clamp(max(baseDt * 0.35 * farShare, 3.0 + 0.006 * t), 3.0, 200.0);
            vec3 p = cam + dir * t;
            float lod = max(log2(max(t * pixelAngle, 1.0) / 14.0), 0.0);
            float h; vec4 w;
            float d = cloudShapeAt(p, lod, h, w);
            if (d <= 0.0) { // clear air: stride on
                // Rain shafts (C3): under a raining storm's base, grey curtains of rain down to the
                // ground in streaks, slanting a little; thin at the edges, a dark wall in the core that hides what's behind.
                if (h < 0.0 && w.a > 0.3 && w.r > 0.5) {
)GLSL" +
R"GLSL(                    // The rain slants with the wind: what falls here left the base upwind of here.
                    float fall = max(cloudBaseOf(w) - p.y, 0.0);
                    vec2 src = p.xz - uCloudAloft.xy * fall * 0.35;
                    vec4 wr = cloudWeather(src);
                    vec2 rq = src - uCloudSky.xy * 0.5;
                    vec4 rn = textureLod(uCloudPlace, rq / 9000.0 + 0.23, 0.0);
                    float core = smoothstep(0.7, 0.9, wr.a); // the heavy core: a dark wall of rain
                    // Ragged, soft sides (not the map's square cells), streaks and heavier and lighter bands.
                    float edge = smoothstep(0.35, 0.8, wr.a + (rn.b - 0.5) * 0.5);
                    float streaks = smoothstep(mix(0.35, 0.05, core), 0.75, rn.g);
                    float bands = mix(0.45, 1.0, smoothstep(0.3, 0.7, textureLod(uCloudPlace, rq / 2500.0 + 0.61, 0.0).r));
                    float rain = edge * streaks * bands * smoothstep(0.0, 0.01, -h);
                    if (rain > 0.0) {
                        float tr = exp(-rain * mix(0.003, 0.012, core) * (fine > 0 ? dt : dtAir));
                        L += T * (skyLow * mix(0.32, 0.2, core) + sun * 0.02) * (1.0 - tr); // in the storm's shadow: darker than the sky behind
                        T *= tr;
                        if (front < 0.0 && T < 0.97) front = t; // where it starts (its haze, and the history)
                    }
                }
                budget -= 0.35;
                lastWasCloud = false;
                t += fine > 0 ? dt : dtAir;
                fine -= 1;
                continue;
            }
            if (fine <= 0 && i > 0) { // just found cloud on a long stride: step back to its edge
                fine = 10;
                t = max(t - dtAir * 0.8, t0);
                continue;
            }
            fine = 10;
            budget -= 1.0;
            d = cloudDetailOn(d, p, h, w, max(log2(max(t * pixelAngle, 1.0) / 9.0), 0.0)) * cloudScale(w);
            // Flying through (clouds C4): up close a cloud isn't an even fog but torn into
            // denser walls and clear pockets tens of metres across, so the light comes and goes
            // (bright openings, dark walls) as you pass through. Fades out past ~1.4 km.
            // A wall shades itself: a sample with more wall between it and the sun gets less sunlight
            // (one look 60 m sunward), and its heart less sky, so walls have dark sides and bright faces.
            float closeBy = 1.0 - smoothstep(400.0, 1400.0, t);
            float nearSun = 1.0, nearSky = 1.0;
            if (closeBy > 0.0 && d > 0.0) {
                float pocket = cloudPocketAt(p);
                // Rooms open only in a cloud's outer part: deep in its heart it stays a white-out.
                float skin = closeBy * (1.0 - smoothstep(0.3, 0.6, d));
                d *= mix(1.0, pocket * 2.0, skin);
                float shade = cloudPocketAt(p + sunDir * 60.0);
                nearSun = mix(1.0, 1.0 - 0.55 * shade, skin);
                nearSky = mix(1.0, 1.0 - 0.35 * smoothstep(0.5, 1.0, pocket), skin);
            }
            if (d > 0.002) {
                float sigma = d * kExtinction;
                // Light from the sun: how much cloud lies between here and it (6 steps, each twice the last).
                // Once the pixel is mostly hidden already (deep in a storm deck), 3 longer light steps do.
                int lightSteps = T < 0.3 ? 3 : 6;
                // Up in a thunderhead the shade comes from kilometres of cloud, not the first one: reach ~3 km toward the sun there.
                float od = 0.0, s = 0.0, len = (T < 0.3 ? 66.0 : 22.0) * mix(1.0, 2.0, smoothstep(2500.0, 6000.0, p.y));
                for (int j = 0; j < lightSteps; ++j) {
                    float at = s + len * (0.5 + 0.35 * (jitter - 0.5));
                    od += cloudDensityAt(p + sunDir * at, lod + 1.5 + float(j) * 0.7, false) * len; // smoothed: shade falls over whole lobes, no speckles
                    s += len;
                    len *= 2.0;
                }
                od *= kExtinction;
                // Multiple scattering (Wrenninge's octaves): each bounce reaches deeper
                // in, spread more evenly; it's what makes a cloud's heart white, not grey.
                // Lobes: a lump's top sees the sky and the cloud's glow round it, the crease under the
                // next lump doesn't. One look 80 m up (heaps only, within ~20 km) shades every
                // cauliflower lobe over the whole face, not just its rim: it dims the sky light and the
                // bounced light (the second and third scattering octaves), not the direct sun.
                float lobe = 1.0;
                if (w.g > 0.25 && w.g < 0.7 && t < 20000.0) {
                    float up = cloudDensityAt(p + vec3(0.0, 80.0, 0.0), lod + 0.5, false) * 80.0 * kExtinction;
                    lobe = mix(0.45, 1.0, exp(-up * 0.8));
                }
                // Fair-weather cumulus (no rain in it, not a storm) is thin and bright: light gets through
                // it, its shade takes the sky's blue and the sunlit ground's light. Storms keep their charcoal.
                float fairCu = (1.0 - smoothstep(0.1, 0.5, w.a)) * (1.0 - smoothstep(0.6, 0.9, w.g));
                for (int k = 0; k < 4; ++k) // and nowhere near a thunderhead's tower (it leans ~2.5 km downwind)
                    if (uCloudStorms[k].z > 0.0) fairCu *= smoothstep(1.2, 2.0, length(p.xz - uCloudStorms[k].xy) / uCloudStorms[k].z);
                float deeper = mix(0.55, 0.42, fairCu);
                float lum = 0.0, a = 1.0, b = 1.0, c = 1.0;
                for (int o = 0; o < 3; ++o) {
                    float ph = mix(hgPhase(cosA, 0.8 * c), hgPhase(cosA, -0.3 * c), 0.25);
                    lum += a * exp(-od * b) * ph * (o == 0 ? 1.0 : lobe);
                    a *= 0.5; b *= deeper; c *= 0.5; // less light deep inside: darker cores
                }
                // Powder: a cloud's thin edges facing the sun are darker than its body.
                float powder = 1.0 - 0.6 * exp(-sigma * 60.0 - od * 0.5);
                // Looking toward the sun the thin edges glow instead (the silver lining), so powder fades out.
                powder = mix(powder, 1.0, max(cosA, 0.0));
                // Rain-laden storm cloud soaks up light (blue-grey, never green: tornadoes do that, elsewhere).
                vec3 albedo = mix(vec3(1.0), vec3(0.55, 0.59, 0.66), clamp(w.a * 1.2, 0.0, 1.0) * (1.0 - 0.5 * h));
                vec3 amb = mix(skyLow, skyTop, clamp(h * 1.3, 0.0, 1.0)) * mix(0.3, 1.0, h) * (1.0 - 0.5 * w.a) * 0.5;
                // Deep inside, less sky gets in either: the heart of a heap goes grey-blue, not cream.
                amb *= mix(0.45, 1.0, exp(-od * 0.35));
                amb *= lobe;
                amb *= mix(1.0, 1.8, fairCu);
                // A cloud's shade is lit by the sky and by light bounced off the cloud round it: a neutral
                // grey, not the sky's own blue (that made a storm's shaded side look see-through).
                amb = mix(amb, vec3(dot(amb, vec3(0.2126, 0.7152, 0.0722))), mix(0.55, 0.2, fairCu));
                amb += sun * 0.05 * (1.0 - h) * (1.0 - h) * fairCu; // light off the sunlit ground below
                // Seen from above with the sun behind you: the glory's coloured rings round the
                // anti-solar point (first red ring ~4 degrees out, red outside, fading by the third)
                // and the pale fogbow ~40 degrees out (droplets scattering back).
                // Only the sunlit skin of fair cloud shows them (single scattering).
                float anti = acos(clamp(-cosA, -1.0, 1.0));
                vec3 glory = (0.5 + 0.5 * cos(6.2832 * (anti / 0.075 + vec3(0.0, 0.33, 0.67)))) * exp(-anti / 0.09) * 1.2
                           + vec3(1.0, 0.95, 0.9) * exp(-pow((anti - 0.70) / 0.035, 2.0)) * 0.35;
                glory *= exp(-od * 1.5) * (1.0 - w.a);
                // At night the city's lights glow on the cloud's underside (orange sodium and white LED).
                vec3 glow = uCloudGlow.rgb * (1.0 - h) * (1.0 - h);
                // Flying inside a cloud, its light comes from all round (countless bounces): a soft
                // grey-white, brighter toward the sun and up, darker below; rain cloud stays slate.
                vec3 inner = (sun * 0.45 + skyTop * 0.6) * (0.8 + 0.2 * cosA + 0.15 * dir.y) * (1.0 - 0.8 * w.a) * camIn * closeBy;
                vec3 S = albedo * (sun * (lum + glory) * powder * 0.9 * nearSun + amb * nearSky + glow + inner);
                // Lightning flickering inside a storm.
                S += vec3(0.75, 0.8, 1.0) * uStorm.w * 5.0 * w.a;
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

    // Far clouds fade into the haze (and rain) toward the horizon.
    // The haze thins with height (scale height ~1.6 km): a storm's top 10 km up seen from 20 km
    // away keeps its contrast, while low cloud on the horizon fades.
    float hz0 = exp(-max(cam.y, 0.0) / 1600.0), hz1 = exp(-max(cam.y + dir.y * front, 0.0) / 1600.0);
    float hazeDepth = abs(dir.y) < 0.002 ? front * hz0 : 1600.0 * (hz0 - hz1) / dir.y;
    float haze = exp(-(hazeDepth * 0.00005 + front * rainSigma()));
    L = mix((1.0 - T) * skyColor(dir), L, haze);
    float cloudT = T;
    if (sky) {
        vec4 ci = cirrusLayer(cam, dir, sun, skyTop, cosA);
        L += T * ci.rgb;
        T *= 1.0 - ci.a;
    }

    vec4 current = vec4(L, T);
    // Smooth over frames: find where this was last frame.
    vec4 result = current;
    if (uCloudMarch.w > 0.5) {
        float rep = cloudT < 0.98 ? mix(front, back, 0.3) : (sky ? (T < 0.99 ? kCirrusHeight / max(dir.y, 0.02) : 1.0e6) : limit);
        vec4 prev = uPrevViewProj * vec4(cam + dir * min(rep, 1.0e6), 1.0);
        if (prev.w > 0.0) {
            vec2 puv = prev.xy / prev.w * 0.5 + 0.5;
            if (all(greaterThanEqual(puv, vec2(0.0))) && all(lessThanEqual(puv, vec2(1.0)))) {
                vec4 hist = textureLod(uCloudHistory, puv, 0.0);
                result = mix(hist, current, 0.2);
            }
        }
    }
    outLight = result;
    // No cloud (or rain) found in front of the surface: say so with a far start instead of the
    // surface's own distance. The depth target is 16-bit float, so a start written at the surface
    // came back rounded (1 m steps past 1 km, 2 m past 2 km) and the composite's share
    // (distance - start) / 1 m ran 0..1 over and over across a far wall: curved bands on towers.
    outDepth = found ? vec4(front, back, 0.0, 1.0) : vec4(65000.0, 65000.0, 0.0, 1.0);
}
#endif
)GLSL";

} // namespace redline::shaders
