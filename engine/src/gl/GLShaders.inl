// GLSL shader sources, built into the engine so there are no files to lose.
// Included only by Renderer.cpp.

namespace redline::shaders {

// Pieces shared by the sky and the lit-surface shaders.
// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kCommon = std::string(R"GLSL(
uniform vec3 uSunDir;      // toward the sun
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyZenith;
uniform vec4 uTwilight;   // xyz the horizon direction the sun set toward, w the warm band's strength (blue hour)
uniform vec3 uSkyHorizon;
uniform vec3 uGroundBounce;
uniform float uExposure;
uniform int uDebugView; // Renderer::debugView: 1 PBR range check (lit shader only)
uniform vec4 uGradeCurve;      // filmic curve: contrast, shoulder, b, c (ColorGrade::curve)
uniform vec4 uGradeBalance;    // rgb white balance, w saturation
uniform vec4 uGradeShadows;    // rgb tint at black, w S-curve amount
uniform vec4 uGradeHighlights; // rgb tint at white
uniform float uCloudCover;   // 0 clear .. 1 overcast
uniform float uCloudDensity; // how thick the clouds are (1 = fair-weather cumulus)
uniform float uAurora;       // 0 .. 1: the northern lights (at night)
uniform vec4 uStorm;   // weather here: x storm severity, y towering (cumulonimbus), z stratus deck, w lightning flash
uniform vec4 uRainFx;  // x rain rate (mm/h), y cloud base (m), z puddles 0..1, w water film on the road (mm)
uniform float uHaloReach; // lamp halos in the haze: how far round a lamp the glow reaches, as a share of its light's reach (resolve pass)
uniform vec4 uCloudPass; // x: 1 = the cloud pass (GLCloudShaders.inl) draws the clouds, so the sky leaves them out

// The cloud shadow map (clouds C2), shared by everything the sun lights: the
// ground and buildings, the fog's light shafts, reflections. Drawn each frame
// around the camera from the same clouds the cloud pass marches (Bauer,
// SIGGRAPH 2019: one cloud density for everything). Texel: r the sun's
// transmittance through the cloud layer (at the lowest base, along the sun),
// g coarse cloud coverage, b cloud base (m), a cloud top (m).
uniform sampler2D uCloudShadow;
uniform vec4 uCloudShadowInfo; // xy the map's corner (world X/Z), z its size (m; 0 = no map), w the plane it is drawn at (m)
vec3 cloudShadowSun()
{
    vec3 s = normalize(uSunDir);
    return normalize(vec3(s.x, max(s.y, 0.08), s.z)); // a low sun: the map can't follow its shadows across the whole island
}
// How much sunlight reaches p past the clouds (1 = clear sky).
float cloudShadow(vec3 p)
{
    if (uCloudShadowInfo.z <= 0.0) return 1.0;
    vec3 sd = cloudShadowSun();
    vec3 q = p + sd * ((uCloudShadowInfo.w - p.y) / sd.y);
    vec2 uv = (q.xz - uCloudShadowInfo.xy) / uCloudShadowInfo.z;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 1.0;
    float T = textureLod(uCloudShadow, uv, 0.0).r;
    float edge = smoothstep(0.5, 0.45, max(abs(uv.x - 0.5), abs(uv.y - 0.5))); // fade out at the map's edge
    return mix(1.0, T, edge);
}
// Coarse cloud density at p (0 clear .. ~1 inside a solid deck), for fog that
// must agree with the clouds: low bases, fog inside cloud.
float cloudDensity(vec3 p)
{
    if (uCloudShadowInfo.z <= 0.0) return 0.0;
    vec2 uv = (p.xz - uCloudShadowInfo.xy) / uCloudShadowInfo.z;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 0.0;
    vec4 c = textureLod(uCloudShadow, uv, 0.0);
    float h = (p.y - c.b) / max(c.a - c.b, 1.0);
    return c.g * smoothstep(0.0, 0.1, h) * (1.0 - smoothstep(0.7, 1.0, h));
}

// Rain murk: Shipley's extinction for rain, 0.16 R^0.74 per km, times 1.25 for
// the mist and spray a downpour throws up (a 50 mm/h storm hides things past
// ~800 m, like the storm reference). Grey: drops are far bigger than light's
// wavelengths, so every colour fades alike.
// Snow (winter S1) hides far more for the same water: NWS calls snow heavy
// when sight drops under ~400 m, which comes with ~2.5 mm/h of water; light
// snow (~0.5 mm/h) leaves ~1.5 km. Fitted: 0.0035 S^0.82 per metre.
uniform vec4 uSnow;   // x snowfall (mm/h of water), y snow on open ground (m), z fresh 0..1, w snow share of what falls
uniform vec4 uWinter; // x snow on the roads 0..1, y slush 0..1, z black ice 0..1, w snow line (m)
uniform vec4 uWetFx;  // wetness W5: x porous things soaked 0..1, y drops on glass and paint 0..1, z evaporation mm/h, w humidity
uniform vec4 uSeason; // winter S7: x grass green 0..1 (0 dormant), y hoar frost 0..1, z frozen puddles 0..1, w mud 0..1 (spring S9)
uniform vec4 uGreenRiver; // seasons S12: x the green river 0..1, y its half width (m)
uniform vec4 uGreenSeg;   // seasons S12: the dyed stretch, from xy to zw (world x,z)
uniform vec4 uCityGrid;   // winter look: the street grid: xy origin (world x,z), z pitch, w street width (0 none)
uniform vec4 uAutumn; // seasons S11: x fallen leaves 0..1, y how fresh their colour 0..1, z wet 0..1, w falling now 0..1
uniform vec4 uSummer; // summer S10: x road heat (mirage) 0..1, y shimmer 0..1, z sweat/heat 0..1, w humidity haze 0..1
float rainSigma()
{
    float s = uRainFx.x > 0.05 ? 0.0002 * pow(uRainFx.x, 0.74) : 0.0;
    if (uSnow.x > 0.02) s += 0.0035 * pow(uSnow.x, 0.82);
    return s;
}

// The clustered light grid (Renderer::LightGrid): street lamps, headlights,
// signs... Each cluster lists the lights that can reach it.
uniform usamplerBuffer uLightGrid; // rows of uvec4
uniform vec4 uLightGridInfo;       // header row, index row, slice scale, 1 = any lights
uniform vec3 uViewForward;
uniform vec2 uScreenSize;

vec4 gridRow(int row) { return uintBitsToFloat(texelFetch(uLightGrid, row)); }
uint gridUint(int at, int base) { return texelFetch(uLightGrid, base + at / 4)[at % 4]; }
// (first index, count) of the cluster at this pixel and distance along the view.
ivec2 lightCluster(float depth, vec2 frag)
{
    int x = min(int(frag.x / uScreenSize.x * 16.0), 15);
    int y = min(int(frag.y / uScreenSize.y * 9.0), 8);
    int z = depth < 1.0 ? 0 : min(1 + int(floor(log(depth) * uLightGridInfo.z)), 23);
    uint h = gridUint((z * 9 + y) * 16 + x, int(uLightGridInfo.x));
    return ivec2(int(h >> 12u), int(h & 4095u));
}
// Light `li` arriving at P: colour x brightness (0 outside its reach or cone); L toward it.
// Line lights (neon tubes, Renderer LocalLight::lineHalf): row 1 w = -3, row 2 xyz =
// half the tube's length along it. The nearest point of the segment c +- h to p:
vec3 segmentPoint(vec3 c, vec3 h, vec3 p)
{
    return c + h * clamp(dot(p - c, h) / max(dot(h, h), 1e-8), -1.0, 1.0);
}
// ... and the point of it nearest the ray o + dir * s (dir unit length).
vec3 segmentNearRay(vec3 c, vec3 h, vec3 o, vec3 dir)
{
    vec3 w = c - o;
    float dh = dot(dir, h);
    float t = (dot(dir, w) * dh - dot(h, w)) / max(dot(h, h) - dh * dh, 1e-8);
    return c + h * clamp(t, -1.0, 1.0);
}
vec3 lightAt(int li, vec3 P, out vec3 L, out float d2)
{
    vec4 Pr = gridRow(li * 3);
    vec4 C = gridRow(li * 3 + 1);
    if (C.w < -2.5)
        Pr.xyz = segmentPoint(Pr.xyz, gridRow(li * 3 + 2).xyz, P);
    vec3 Lv = Pr.xyz - P;
    d2 = dot(Lv, Lv);
    L = Lv * inversesqrt(max(d2, 1e-6));
    if (d2 >= Pr.w * Pr.w)
        return vec3(0.0);
    float fall = 1.0 - d2 / (Pr.w * Pr.w);
    // A tube is a long, dim source: softer up close than a lamp's point (its own sign isn't scorched).
    float atten = fall * fall / (d2 + (C.w < -2.5 ? 4.0 : 0.5));
    if (C.w > -1.5) {
        vec4 D = gridRow(li * 3 + 2);
        atten *= smoothstep(C.w, D.w, dot(-L, D.xyz));
    }
    return C.rgb * atten;
}

// Light `li` scattered toward the eye by the air along the ray o + dir * s,
// a <= s <= b: the 1 / distance^2 integral in closed form (no noise), with
// the light's reach and cone taken where the ray passes closest.
// A room's lamp (LocalLight cosInner below -4): it lights indoor surfaces only,
// and the street's lights only outdoor ones (walls don't stop local lights).
bool indoorLamp(int li) { return gridRow(li * 3 + 2).w < -4.0; }

vec3 lightHalo(int li, vec3 o, vec3 dir, float a, float b)
{
    if (indoorLamp(li))
        return vec3(0.0); // no glow in the street's haze from a lamp behind a wall
    vec4 Pr = gridRow(li * 3);
    vec4 C = gridRow(li * 3 + 1);
    if (C.w < -2.5)
        Pr.xyz = segmentNearRay(Pr.xyz, gridRow(li * 3 + 2).xyz, o, dir);
    vec3 w = Pr.xyz - o;
    float tc = dot(w, dir);
    float h2 = max(dot(w, w) - tc * tc, 0.0) + 0.15; // a soft core (a lamp seen through the haze is a glow, not a hard disc)
    float h = sqrt(h2);
    float sc = clamp(tc, a, b);
    vec3 Lv = Pr.xyz - (o + dir * sc);
    float d2 = dot(Lv, Lv);
    float r2 = Pr.w * Pr.w * uHaloReach * uHaloReach; // the glow keeps to the inner part of the light's reach (half; less on a clear night)
    if (d2 >= r2)
        return vec3(0.0);
    float fall = 1.0 - d2 / r2;
    float k = fall * fall * (atan((b - tc) / h) - atan((a - tc) / h)) / h;
    if (C.w > -1.5) {
        vec4 D = gridRow(li * 3 + 2);
        k *= smoothstep(C.w, D.w, dot(-Lv * inversesqrt(max(d2, 1e-6)), D.xyz));
    } else if (C.w > -2.5) {
        k *= gridRow(li * 3 + 2).x; // a point light's own halo strength (LocalLight::halo)
    }
    return C.rgb * k;
}

// The sky's shape from single scattering: air (Rayleigh, blue, even all
// round) and haze (Mie, white, bright toward the sun). Relative to the same
// height 90 degrees round from the sun, so the preset colours still set the
// overall look (time of day, weather) and this adds the glow on the sun's
// side, the deeper blue opposite and how it all shifts as the sun moves.
vec3 skyScatter(float c)
{
    const vec3 tauR = vec3(0.0464, 0.108, 0.265);
    const float tauM = 0.05, g = 0.76;
    float pR = 0.0596831 * (1.0 + c * c);
    float pM = 0.0795775 * (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * c, 1e-4), 1.5);
    return tauR * pR + tauM * pM;
}

// PBR range check (Renderer::debugView 1, like Unity's albedo validator and
// Unreal's "PBR material check"): paints each surface by whether its base
// colour is something a real material can have. Linear albedo luminance:
//   < 0.012 (sRGB 30)        red: darker than charcoal, no real surface
//   0.012 .. 0.032 (30..50)  yellow: only fresh tyres, coal, black paint
//   > 0.90 (sRGB 243)        blue: brighter than fresh snow
//   metal darker than 0.49   magenta: no real metal reflects that little
// anything else shows as its own luminance in grey, so painted, dirty and
// weathered surfaces read at a glance (concrete ~0.25, asphalt ~0.05).
vec3 pbrRangeColor(vec3 albedo, float metal)
{
    float y = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
    if (metal > 0.5)
        return max(max(albedo.r, albedo.g), albedo.b) < 0.491 ? vec3(1.0, 0.0, 1.0) : vec3(0.75, 0.75, 0.8) * y;
    if (y < 0.0122) return vec3(1.0, 0.0, 0.0);
    if (y < 0.0319) return vec3(1.0, 0.85, 0.0);
    if (y > 0.896) return vec3(0.0, 0.35, 1.0);
    return vec3(y, y, y);
}

vec3 skyColor(vec3 dir)
{
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 sky = mix(uSkyHorizon, uSkyZenith, pow(up, 0.55));
    // Below the horizon, fade toward a hazy ground colour.
    float down = clamp(-dir.y * 4.0, 0.0, 1.0);
    sky = mix(sky, uSkyHorizon * 0.75 + uGroundBounce * 0.25, down);
    // Brighter and warmer toward the sun, deeper opposite (less under cloud).
    vec3 sd = normalize(uSunDir);
    vec3 shape = pow(skyScatter(dot(dir, sd)) / skyScatter(max(dir.y, 0.0) * sd.y), vec3(0.35)) * 0.85;
    sky *= mix(vec3(1.0), shape, (1.0 - 0.8 * uCloudCover) * clamp(uSunIntensity, 0.0, 1.0));
    float s = max(dot(dir, sd), 0.0);
    sky += uSunColor * pow(s, 64.0) * 0.4 * min(uSunIntensity, 1.0); // the moon: a much smaller glow
    // Twilight: a thin warm band low over where the sun set, and opposite it the pink
    // Belt of Venus over the Earth's blue-grey shadow; the deep blue above is the zenith colour.
    float dusky = uTwilight.w * (1.0 - 0.85 * uCloudCover); // hidden under an overcast
    if (dusky > 0.0) {
        vec2 hz = normalize(dir.xz + vec2(1e-5, 0.0));
        float toward = dot(hz, uTwilight.xz);
        float low = exp(-up * 14.0) * (1.0 - down);
        sky += vec3(1.0, 0.40, 0.12) * low * pow(max(toward, 0.0), 3.0) * dusky * 0.7;
)GLSL") +
R"GLSL(        float belt = exp(-pow((up - 0.05) / 0.045, 2.0)) * pow(max(-toward, 0.0), 2.0);
        sky += vec3(0.42, 0.26, 0.34) * belt * dusky * 0.06;
    }
    return sky;
}

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// Neon (Material 29, redline/Neon.h): how lit a tube is at time t, 0..1: its
// group's blink, then its state's flicker. The same sums as neon::level() on the
// CPU (which flickers the tube's line light along with it).
float neonHash(float p)
{
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}
float neonLevel(float code, float blink, float time)
{
    float t = mod(max(time, 0.0), 3600.0);
    float state = mod(floor(code), 8.0);
    float seed = fract(code) * 1000.0;
    float lvl = 1.0;
    if (blink >= 1.0) {
        float period = floor(blink / 256.0) / 20.0;
        float duty = (mod(floor(blink / 16.0), 16.0) + 1.0) / 16.0;
        float phase = mod(floor(blink), 16.0) / 16.0;
        if (period > 0.0 && fract(t / period + phase) >= duty)
            lvl = 0.0;
    }
    if (state > 2.5 && state < 3.5) return 0.0;               // dead
    if (state > 1.5 && state < 2.5) {                          // failing: dark, struggling on in fits
        float fit = neonHash(floor(t * 0.4) + seed);
        float stutter = neonHash(floor(t * 22.0) + seed * 3.1);
        return lvl * (fit > 0.6 ? (stutter > 0.45 ? 0.85 : 0.08) : 0.04);
    }
    if (state > 0.5 && state < 1.5) {                          // flicker: steady, with stuttering spells
        float spell = neonHash(floor(t * 0.7) + seed);
        float stutter = neonHash(floor(t * 30.0) + seed * 1.7);
        return lvl * (spell > 0.8 ? (stutter > 0.35 ? 1.0 : 0.2) : 1.0);
    }
    return lvl;
}

float valueNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x),
               mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

float fbm(vec2 p)
{
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < 5; ++i) {
        sum += amp * valueNoise(p);
        p = p * 2.03 + vec2(17.1, 9.2);
        amp *= 0.5;
    }
    return sum;
}

// The sky with a layer of fair-weather clouds drifting over it, lit by the
// sun (bright on top and toward the sun, grey underneath). For the sky
// itself and for mirror-like reflections; fog uses the plain skyColor.
vec3 skyWithClouds(vec3 dir, float time)
{
    vec3 sky = skyColor(dir);
    if (dir.y <= 0.0) return sky;
    // A flat layer of cloud high overhead, seen in perspective (bigger
    // straight up, squeezed together toward the horizon).
    vec2 p = dir.xz / (dir.y + 0.06) * 1.3 + vec2(time * 0.0035, time * 0.0012);
    float n = fbm(p);
    float detail = valueNoise(p * 9.0) * 0.08;
    float cover = smoothstep(1.0 - uCloudCover * 1.1, 1.28 - uCloudCover * 1.1, n + detail);
    // Thicker cloud is darker underneath: compare with a step toward the sun.
    float n2 = fbm(p + normalize(uSunDir.xz + vec2(1e-4)) * 0.12);
    float lit = clamp(0.62 + (n - n2) * 4.0, 0.3, 1.0);
    float sunAbove = clamp(uSunDir.y * 3.0, 0.0, 1.0);
    vec3 cloud = uSunColor * uSunIntensity * (0.16 + 0.30 * lit) * mix(0.4, 1.0, sunAbove)
               + mix(uSkyHorizon, uSkyZenith, 0.3) * 0.55;
    // Silver lining: brighter edges where the sun shines through.
    float s = max(dot(dir, uSunDir), 0.0);
    cloud += uSunColor * uSunIntensity * pow(s, 12.0) * (1.0 - cover) * 0.6 * cover * 4.0;
    // Fade into the haze at the horizon.
    float fade = smoothstep(0.0, 0.22, dir.y);
    return mix(sky, mix(cloud, sky, 1.0 - fade), cover * fade * 0.92);
}

// The player's screen settings, after tone mapping: gamma, film grain, and a
// colour-blindness filter (daltonize: works out what a protan, deutan or
// tritan eye would lose and moves that difference into colours it can tell apart).
vec3 displayAdjust(vec3 c, vec4 settings, vec2 pixel, float seed)
{
    int mode = int(settings.z + 0.5);
    if (mode > 0) {
        vec3 lin = pow(clamp(c, 0.0, 1.0), vec3(2.2));
        float L = 17.8824 * lin.r + 43.5161 * lin.g + 4.11935 * lin.b;
        float M = 3.45565 * lin.r + 27.1554 * lin.g + 3.86714 * lin.b;
        float S = 0.0299566 * lin.r + 0.184309 * lin.g + 1.46709 * lin.b;
        if (mode == 1) L = 2.02344 * M - 2.52581 * S;
        else if (mode == 2) M = 0.494207 * L + 1.24827 * S;
        else S = -0.395913 * L + 0.801109 * M;
        vec3 sim = vec3(0.0809444479 * L - 0.130504409 * M + 0.116721066 * S,
                        -0.0102485335 * L + 0.0540193266 * M - 0.113614708 * S,
                        -0.000365296938 * L - 0.00412161469 * M + 0.693511405 * S);
        vec3 e = lin - sim;
        vec3 shift = mode == 3 ? vec3(e.r + 0.7 * e.b, e.g + 0.7 * e.b, 0.0) : vec3(0.0, 0.7 * e.r + e.g, 0.7 * e.r + e.b);
        lin = clamp(lin + shift * settings.w, 0.0, 1.0);
        c = pow(lin, vec3(1.0 / 2.2));
    }
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / max(settings.x, 0.2)));
    if (settings.y > 0.0) {
        float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
        float n = hash12(pixel + vec2(fract(seed * 0.618) * 913.0, fract(seed * 0.381) * 577.0)) - 0.5;
        c += n * settings.y * 0.16 * (1.0 - 0.6 * l);
    }
    return c;
}

// ---- Volumetric clouds, stars and the northern lights (the sky pass) ----
// A layer of cumulus between 1.5 and 3.4 km up, ray-marched: each step
// samples the cloud's density (a drifting "weather map" of where clouds
// form, shaped into rounded bottoms and towering tops, eroded by 3D noise),
// and a few steps toward the sun tell how much sunlight reaches it.
// uCloudCover (0 clear .. 1 overcast) and uCloudDensity come from the game,
// which sets them for wherever the camera is (so weather can differ across
// the island).
// The cloud base comes down in wet weather (uRainFx.y, ~300 m under a storm) and
// storm towers reach 7+ km (uStorm.y).
float cloudBottom() { return clamp(uRainFx.y, 250.0, 1500.0); }
float cloudTop() { return cloudBottom() + mix(1900.0, 7000.0, clamp(uStorm.y, 0.0, 1.0)); }

float hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

// Winter look: tyre ruts in a snowy or slushy street. Shy Town's streets are a
// grid (uCityGrid): four 3.5 m lanes, the outer two lined with parked cars,
// so traffic packs the snow into two wheel paths in each inner lane, wavering
// a little as drivers do, with a ridge of loose snow between and along the
// crown and a plowed windrow at the kerbs. At a crossing both streets' ruts
// cross. Returns the rut strength (0 snow .. 1 packed bare track); `across`
// is how far from the low kerb (-1 off the streets, -2 at a crossing).
float laneRuts(float a, float along, float rw)
{
    float lw = rw * 0.25, r = 0.0;
    float wob = 0.22 * sin(along * 0.043 + floor(along / 180.0)) + 0.18 * (valueNoise(vec2(along * 0.07, a * 0.3)) - 0.5);
    for (int i = 0; i < 4; ++i) {
        float c = (float(i) + 0.5) * lw + wob;
        float w = (i == 0 || i == 3) ? 0.15 : 1.0; // parking lanes: hardly driven
        for (int s = -1; s <= 1; s += 2) {
            float d = a - (c + float(s) * 0.86);
            r = max(r, w * exp(-d * d / 0.075));
        }
    }
    return r;
}
float tyreRuts(vec3 P, out float across)
{
    across = -1.0;
    if (uCityGrid.w <= 0.0) return 0.0;
    vec2 l = mod(P.xz - uCityGrid.xy, uCityGrid.z);
    float rw = uCityGrid.w;
    bool inX = l.y < rw, inZ = l.x < rw; // in a street running along x / along z
    if (inX && inZ) {
        across = -2.0;
        return max(laneRuts(l.y, P.x, rw), laneRuts(l.x, P.z, rw)) * 0.8;
    }
    if (inX) { across = l.y; return laneRuts(l.y, P.x, rw); }
    if (inZ) { across = l.x; return laneRuts(l.x, P.z, rw); }
    return 0.0;
}

float valueNoise3(vec3 p)
{
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float a = mix(mix(hash13(i), hash13(i + vec3(1.0, 0.0, 0.0)), u.x),
                  mix(hash13(i + vec3(0.0, 1.0, 0.0)), hash13(i + vec3(1.0, 1.0, 0.0)), u.x), u.y);
    float b = mix(mix(hash13(i + vec3(0.0, 0.0, 1.0)), hash13(i + vec3(1.0, 0.0, 1.0)), u.x),
                  mix(hash13(i + vec3(0.0, 1.0, 1.0)), hash13(i + vec3(1.0, 1.0, 1.0)), u.x), u.y);
    return mix(a, b, u.z);
}

float cloudDensity(vec3 p, float time, bool detail)
{
    float bottom = cloudBottom();
    float h = (p.y - bottom) / (cloudTop() - bottom);
    if (h < 0.0 || h > 1.0) return 0.0;
    vec2 wind = vec2(time * 7.0, time * 2.5);
    vec2 q = (p.xz + wind) * 0.00022;
    float weather = valueNoise(q) * 0.55 + valueNoise(q * 2.7 + vec2(3.1, 7.7)) * 0.3 + valueNoise(q * 6.1) * 0.15;
    // Rounded bottoms; where the weather map is strongest, the tops tower higher.
    float shape = smoothstep(0.0, 0.1, h) * (1.0 - smoothstep(0.25, min(1.0, 0.35 + weather * 0.8), h));
    float cover = max(uCloudCover, 0.0);
    float d = clamp((weather * shape - (1.0 - cover) * 0.85) / max(cover * 0.85, 0.05), 0.0, 1.0);
    // A stratus deck (nimbostratus in rain): one low, lumpy sheet over everything.
    float deck = uStorm.z * smoothstep(0.0, 0.03, h) * (1.0 - smoothstep(0.1, 0.25 + 0.5 * uStorm.y, h));
    d = max(d, deck * (0.6 + 0.4 * weather));
    if (detail && d > 0.0) {
        vec3 w3 = vec3(wind.x, 0.0, wind.y);
        float n = valueNoise3((p + w3) * 0.0011) * 0.65 + valueNoise3((p + w3 * 1.3) * 0.0042) * 0.35;
        d = clamp(d * 1.5 - (1.0 - n) * 0.75, 0.0, 1.0);
    }
    return d * uCloudDensity * (1.0 + 1.5 * uStorm.x); // rain-laden storm cloud is far denser
}

float phaseHG(float c, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5); // times 4 pi: 1 for even scattering
}

vec3 starsAndAurora(vec3 dir, float time)
{
    vec3 c = vec3(0.0);
    if (dir.y <= 0.0) return c;
    // Stars, once the sky is dark.
    float dark = 1.0 - smoothstep(0.015, 0.08, dot(uSkyZenith, vec3(0.2126, 0.7152, 0.0722))); // a night sky
    if (dark > 0.0) {
        vec3 cell = floor(dir * 300.0);
        float h = hash13(cell);
        float star = step(0.9965, h) * (1.0 - smoothstep(0.0, 0.35, length(fract(dir * 300.0) - 0.5)));
        c += vec3(0.8, 0.85, 1.0) * star * (h - 0.9965) * 900.0 * dark * smoothstep(0.0, 0.2, dir.y);
    }
    // The northern lights: curtains of green (pink at the top) over the
    // northern sky (-Z), drifting and rippling.
    if (uAurora > 0.001) {
        vec3 acc = vec3(0.0);
        for (int i = 0; i < 20; ++i) {
            float k = float(i) / 20.0;
            vec2 p = dir.xz / (dir.y + 0.1) * (0.9 + k * 0.5);
            float wave = valueNoise(vec2(p.x * 0.45 + time * 0.012, 1.7)) * 0.7 + valueNoise(vec2(p.x * 1.3 - time * 0.02, 5.3)) * 0.3;
            float curtain = 1.0 - smoothstep(0.0, 0.035, abs(p.y * 0.35 + 0.55 + (wave - 0.5) * 1.2));
            float rays = 0.15 + 1.7 * pow(valueNoise(vec2(p.x * 22.0 + wave * 10.0, time * 0.25)), 2.5);
            vec3 col = mix(vec3(0.12, 1.0, 0.42), vec3(0.85, 0.2, 0.75), smoothstep(0.45, 1.0, k));
            acc += col * curtain * rays * (1.0 - k * 0.6);
        }
        float north = smoothstep(-0.2, 0.55, -dir.z);
        c += acc * (3.0 / 20.0) * uAurora * north * smoothstep(0.0, 0.12, dir.y) * dark;
    }
    return c;
}

vec3 volumetricSky(vec3 dir, vec3 cam, float time, vec2 pixel)
{
    vec3 sky = skyColor(dir) + starsAndAurora(dir, time);
    if (dir.y < 0.01 || uCloudCover <= 0.001 || uCloudDensity <= 0.0 || uCloudPass.x > 0.5) return sky;
    float bottom = cloudBottom(), top = cloudTop();
    float t0 = max((bottom - cam.y) / dir.y, 0.0);
    float t1 = (top - cam.y) / dir.y;
    if (t1 <= 0.0 || t0 > 60000.0) return sky;
    t1 = min(t1, t0 + 14000.0);
    const int kSteps = 36;
    float stepLen = (t1 - t0) / float(kSteps);
    float jitter = hash12(pixel);
)GLSL" +
R"GLSL(    float cosA = dot(dir, uSunDir);
    float phase = mix(phaseHG(cosA, 0.65), phaseHG(cosA, -0.2), 0.35);
    vec3 sun = uSunColor * uSunIntensity * smoothstep(-0.08, 0.12, uSunDir.y);
    vec3 ambient = mix(uSkyHorizon, uSkyZenith, 0.45);
    float T = 1.0;
    vec3 light = vec3(0.0);
    for (int i = 0; i < kSteps; ++i) {
        vec3 p = cam + dir * (t0 + (float(i) + jitter) * stepLen);
        float d = cloudDensity(p, time, true);
        if (d < 0.003) continue;
        float toward = 0.0;
        for (int j = 1; j <= 4; ++j)
            toward += cloudDensity(p + uSunDir * (float(j * j) * 70.0), time, false) * float(2 * j - 1) * 70.0;
        float h = (p.y - bottom) / (top - bottom);
        float sunT = exp(-0.012 * toward);
        sunT *= 1.0 - 0.9 * uStorm.x * (1.0 - h * h); // a storm's base sits under kilometres of cloud
        float powder = 1.0 - 0.65 * exp(-d * 5.0);
        vec3 scatter = sun * sunT * phase * powder * 0.42 + ambient * (0.35 + 0.65 * h) * 0.6;
        // Storm cloud: deep and full of water, it soaks up the light (a dull blue-grey;
        // the game tints the sky green only under a tornadic supercell); lightning lights it from inside.
        scatter *= mix(vec3(1.0), vec3(0.5, 0.54, 0.6), uStorm.x * (1.0 - 0.5 * h));
        scatter += vec3(0.75, 0.8, 1.0) * uStorm.w * 4.0 * (0.4 + 0.6 * valueNoise(p.xz * 0.0004 + vec2(uStorm.w * 3.0)));
        float stepT = exp(-0.018 * d * stepLen);
        light += T * scatter * (1.0 - stepT);
        T *= stepT;
        if (T < 0.02) break;
    }
    vec3 c = sky * T + light;
    // Far-off clouds fade into the haze toward the horizon.
    float haze = exp(-t0 * (0.000032 + rainSigma()));
    return mix(skyColor(dir), c, haze);
}

// Film-style tone curve (Lottes' curve, see ColorGrade, inside the AgX-style
// inset / outset: see the Direct3D 12 filmCurve for the why). uFilm 0 = the
// plain per-channel curve, 1 = full.
uniform float uFilm;
vec3 filmCurve(vec3 c, vec4 curve, float film)
{
    // GLSL fills matrices by column: these are the same numbers as the HLSL rows.
    const mat3 inset = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                            0.0784335999999992, 0.878468636469772, 0.0784336,
                            0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 outset = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                             -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                             -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    c = max(c, vec3(0.0));
    c = mix(c, inset * c, film);
    float a = curve.x, ad = curve.x * curve.y;
    c = pow(c, vec3(a)) / (pow(c, vec3(ad)) * curve.z + curve.w);
    c = mix(c, outset * c, film);
    return clamp(c, 0.0, 1.0);
}

// The whole look, linear in, linear display-referred out (see the D3D12 grade()).
vec3 grade(vec3 c, vec4 curve)
{
    c = max(c * uGradeBalance.rgb, vec3(0.0)); // white balance, before the curve like a camera
    c = filmCurve(c, curve, uFilm);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, uGradeBalance.w);
    c *= 1.0 + (uGradeShadows.rgb - 1.0) * (1.0 - l);   // tinted shadows
    c *= 1.0 + (uGradeHighlights.rgb - 1.0) * l;        // tinted highlights
    c = clamp(c, 0.0, 1.0);
    c = c * c * (3.0 - 2.0 * c) * uGradeShadows.w + c * (1.0 - uGradeShadows.w); // gentle S-curve
    return c;
}

vec3 toneMapAndGrade(vec3 c)
{
    return pow(grade(c, uGradeCurve), vec3(1.0 / 2.2));
}

// Weather (look step 12). uWind: xy the wind over the ground (m/s, x east,
// y south), z how hard it rains (0..1), w the wild grass cards' texture layer.
uniform vec4 uWind;

// Trees and grass in their own wind (trees T2). params.w flag 1024: the
// instance carries the wind where it stands (xy, m/s, x east, y south) and
// how deep it is in a storm's gust front (z, 0..1); without it, the camera's
// wind (uWind). Flag 2048 (with 1024): a tree, whose whole shape leans and
// swings about the instance's origin (the foot of its trunk).
int drawFlags(vec4 params) { return int(max(params.w, 0.0) + 0.5); }
vec2 localWind(vec4 params) { return (drawFlags(params) & 1024) != 0 ? params.xy : uWind.xy; }

// A tree bending in the wind, like Crysis's "main bend" plus branch bobbing
// (GPU Gems 3, ch. 16): the trunk leans downwind more and more toward the
// top (the square of the height), swings on its own slow beat, and gusts roll
// through the wood as a wave moving downwind; branches bob more toward their
// tips. Each point is pulled back to its distance from the foot of the
// trunk, so the tree bends instead of stretching.
// Flag 4096: params.z packs the gust front (fraction) and the snow the
// boughs hold, 0..1, in hundredths above it (trees T8). Laden boughs sag:
// each turns down about the trunk, more the longer it is, and swings less.
float treeGust(vec4 params) { return (drawFlags(params) & 4096) != 0 ? fract(max(params.z, 0.0)) : clamp(params.z, 0.0, 1.0); }
float treeSnowLoad(vec4 params) { return (drawFlags(params) & 4096) != 0 ? floor(max(params.z, 0.0)) * 0.01 : 0.0; }
vec3 boughSag(vec3 p, vec3 origin, float load)
{
    vec2 radial = p.xz - origin.xz;
    float r = length(radial);
    if (load <= 0.0 || r < 0.25)
        return p;
    float sag = min(load * 0.075 * pow(r, 1.5), r * 0.45); // a 4 m bough fully laden: ~0.6 m at the tip
    vec2 inward = radial * (sqrt(max(r * r - sag * sag, 0.0)) / r);
    return vec3(origin.x + inward.x, p.y - sag, origin.z + inward.y);
}
vec3 treeBend(vec3 worldPos, vec3 origin, vec4 params, float time)
{
    if ((drawFlags(params) & 2048) == 0)
        return worldPos;
    float load = treeSnowLoad(params);
    vec2 w = params.xy;
    float s = length(w);
    vec3 rel = worldPos - origin;
    float len = length(rel);
    if (s < 0.05 || len < 1e-3)
        return boughSag(worldPos, origin, load);
    vec2 dir = w / s;
    // Gusts roll downwind at the wind's speed, their gaps growing with it (a gust
    // is a lump of air, ~10 s of wind long), so each tree feels one every ~12 s
    // whatever the speed: a strong wind bends further, not faster. (A fixed 70 m
    // wave had a 25 m/s gale pumping every tree every 2.8 s.)
    float along = dot(origin.xz, dir) / max(s, 4.0) - time; // seconds
    float gust = (0.62 + 0.38 * sin(along * 0.54)) * (0.75 + 0.25 * sin(along * 0.186 + 1.7));
    gust *= (1.0 + 1.5 * treeGust(params)) * (1.0 - 0.35 * load);
    float phase = fract(dot(origin.xz, vec2(0.137, 0.071))) * 6.2832;
    float swing = 0.8 + 0.2 * sin(time * 1.25 + phase); // the trunk's own sway: ~5 s
    float h = max(rel.y, 0.0) * 0.1;
    float lean = (0.012 * s + 0.0022 * s * s) * gust * swing * h * h; // metres; 10 m up in a 10 m/s wind: ~0.3 m
    vec3 bent = rel + vec3(dir.x, 0.0, dir.y) * min(lean, len * 0.35);
    float reach = length(rel.xz);
    float bp = dot(worldPos, vec3(0.31, 0.17, 0.23)) + phase;
    vec4 waves = sin(vec4(1.975, 0.793, 0.375, 0.193) * time * (1.0 + 0.01 * min(s, 30.0)) + bp * vec4(1.0, 1.3, 0.7, 1.9));
    bent.y += (waves.x + waves.y + 0.5 * (waves.z + waves.w)) * 0.03 * min(reach * 0.25, 1.0) * min(s / 6.0, 2.5) * gust;
    return boughSag(origin + bent * (len / max(length(bent), 1e-3)), origin, load);
}

// Leaves and grass move in the wind: the whole card for tree leaves, only the
// tips for grass (their roots stay put), a slow sway in the gusts plus flutter.
vec3 windSway(vec3 worldPos, int material, float layer, vec2 uv, float time, vec2 wind)
{
    float s = length(wind);
    if (material != 18 || s < 0.05)
        return worldPos;
    bool grass = abs(layer - uWind.w) < 0.5;
    float bend = grass ? clamp(1.0 - fract(uv.y * 2.0) * 1.1, 0.0, 1.0) : 1.0;
    float ph = dot(worldPos.xz, vec2(0.21, 0.17));
    vec2 dir = wind / s;
    // Gusts roll across the grass as waves moving downwind.
    float along = dot(worldPos.xz, dir) - s * time;
    float gust = grass ? 0.5 + 0.5 * sin(along * 0.11) * (0.7 + 0.3 * sin(along * 0.037 + 0.9))
                       : 0.55 + 0.45 * sin(time * 0.6 + dot(worldPos.xz, vec2(0.031, 0.027)));
    float sway = (grass ? 0.025 : 0.012) * s * gust * (0.7 + 0.3 * sin(time * 2.1 + ph));
    vec3 off = vec3(dir.x, 0.0, dir.y) * sway;
    off += vec3(sin(time * 7.3 + ph * 3.1), 0.5 * sin(time * 6.1 + ph * 2.3), cos(time * 8.1 + ph * 2.7)) *
           ((grass ? 0.008 : 0.02) * min(s / 6.0, 1.5));
    return worldPos + off * bend;
}

// Rain sheets: a downpour comes in curtains of heavier and lighter rain that
// the wind sweeps past (the "sheets" you see crossing a road or a field). The
// rain murk's optical depth along a view ray: Shipley's rainSigma, made uneven
// by drifting sheets sampled at a few distances (25, 75, 225, 675 m).
float rainMurkDepth(vec3 cam, vec3 dir, float dist, float time)
{
    float s = rainSigma();
    if (s <= 0.0) return 0.0;
    vec2 drift = uWind.xy * time * 1.2;
    float od = 0.0, prev = 0.0;
    for (int k = 0; k < 4; ++k) {
        float t = min(dist, 25.0 * pow(3.0, float(k)));
        vec3 p = cam + dir * t;
        vec2 q = (p.xz - drift) / (45.0 + 30.0 * float(k));
        float sheet = valueNoise(q) * 0.65 + valueNoise(q * 2.3 + vec2(time * 0.07, 3.1)) * 0.35;
        od += s * (t - prev) * (0.45 + 1.1 * smoothstep(0.3, 0.75, sheet));
        prev = t;
    }
    return od + s * max(dist - prev, 0.0);
}

// Rain on standing water: rings spreading from where drops land, one drop per
// 0.6 m cell at a time, two staggered sets. Returns the slope (xz) they add.
vec2 rainRipples(vec2 p, float time)
{
    vec2 g = vec2(0.0);
    for (int k = 0; k < 2; ++k) {
        vec2 q = p / 0.6 + float(k) * vec2(0.37, 0.61);
        vec2 c = floor(q);
        float h = hash12(c + float(k) * 17.0);
        vec2 centre = c + 0.3 + 0.4 * vec2(h, fract(h * 23.7));
        float phase = fract(time * 1.15 + h * 7.0);
        float r = phase * 0.3;
        vec2 d = q - centre;
        float len = length(d);
        float x = (len - r) * 26.0;
        float ring = sin(x * 3.1416) * exp(-x * x) * (1.0 - phase);
        g += (len > 1e-4 ? d / len : vec2(0.0)) * ring;
    }
    return g;
}

// Wetness W5: water standing on glass and car paint, worked out in the pane's
// own coordinates (metres, y up the glass: drops run down -y), so it stays put
// on a moving car. Beads, each its own size, shrinking as they evaporate; and
// while rain keeps feeding them on steep glass, runnels: a drop at a time
// sliding down in fits and starts (it stops where it meets a dry patch, then
// grows heavy enough to go on), wiping a clean track through the beads above
// it. Returns the tilt the water gives the surface (xy, in the pane's side and
// up directions) and how much of the point is water (z).
vec3 paneDrops(vec2 q, float amount, float running, float steep, float time, float cell)
{
    vec3 r = vec3(0.0);
    float wiped = 0.0;
    if (running > 0.0 && steep > 0.3) {
        float laneW = cell * 4.5;
        float lane = floor(q.x / laneW);
        float hl = hash12(vec2(lane, 19.3));
        if (hl < running * steep) {
            float period = 1.1 + 0.9 * hash12(vec2(lane, 8.1));
            float speed = (0.04 + 0.22 * hash12(vec2(lane, 4.4))) * steep;
            float t = time * speed / period + hl * 13.0;
            float go = t + 0.11 * sin(t * 12.566 + hl * 9.0); // stop and go
            float y = (1.0 - fract(go)) * period;
            float yl = mod(q.y + hl * 3.7, period);
            float xc = (lane + 0.5) * laneW + cell * 0.7 * sin(q.y * 6.0 + hl * 20.0);
            vec2 d = vec2((q.x - xc) / (cell * 0.5), (yl - y) / (cell * 0.75));
            float l = length(d);
            if (l < 1.0) {
                r.xy = d * 1.1 / max(sqrt(1.0 - l * l), 0.35);
                r.z = 1.0;
            }
            float above = yl - y;
            if (above > 0.0 && above < 0.5 * period && abs(q.x - xc) < cell * 0.32) {
)GLSL" +
R"GLSL(                wiped = 1.0;
                r.z = max(r.z, 0.5); // the track stays wet, smooth
            }
        }
    }
    for (int k = 0; k < 2; ++k) {
        float cs = cell * (k == 0 ? 1.0 : 0.55);
        vec2 g = q / cs + float(k) * vec2(0.31, 0.57);
        vec2 c = floor(g);
        vec2 f = fract(g) - 0.5;
        float h = hash12(c + float(k) * 41.0);
        if (h > amount * (k == 0 ? 0.8 : 0.6) || wiped > 0.5) continue;
        vec2 o = (vec2(hash12(c + 3.1), hash12(c + 7.7)) - 0.5) * 0.45;
        float rad = (0.14 + 0.3 * hash12(c + 1.3)) * (0.45 + 0.55 * amount);
        vec2 d = (f - o) / rad;
        d.y *= mix(1.0, 0.8, steep); // drops on steep glass sag into teardrops
        float l = length(d);
        if (l < 1.0 && r.z < 0.99) {
            r.xy = d * 1.1 / max(sqrt(1.0 - l * l), 0.35);
            r.z = 1.0;
        }
    }
    return r;
}

// The frame of a pane (or panel) for paneDrops: coordinates in the mesh's own
// space (pos, normal, up) and the matching world directions for the tilt.
vec3 waterOnPane(vec3 objPos, vec3 objN, vec3 objUp, vec3 N, float amount, float running, float time, float cell, float dist,
                 out float cover)
{
    cover = 0.0;
    float fadeOut = 1.0 - smoothstep(cell * 500.0, cell * 900.0, dist); // beads too small to see further off shimmer
    if (amount < 0.01 || fadeOut <= 0.0) return N;
    float upness = dot(objN, objUp);
    float steep = 1.0 - abs(upness);
    vec3 tO = objUp - objN * upness;
    vec3 tW = vec3(0.0, 1.0, 0.0) - N * N.y;
    if (dot(tO, tO) < 0.01) { // flat: any direction will do, the same in both spaces
        tO = abs(objN.x) < 0.9 ? cross(objN, vec3(1.0, 0.0, 0.0)) : cross(objN, vec3(0.0, 0.0, 1.0));
        tW = abs(N.x) < 0.9 ? cross(N, vec3(1.0, 0.0, 0.0)) : cross(N, vec3(0.0, 0.0, 1.0));
    }
    tO = normalize(tO);
    tW = normalize(tW);
    vec3 sO = cross(tO, objN), sW = cross(tW, N);
    vec3 d = paneDrops(vec2(dot(objPos, sO), dot(objPos, tO)), amount, running, steep, time, cell);
    cover = d.z * fadeOut;
    return normalize(N + (sW * d.x + tW * d.y) * 0.45 * fadeOut);
}

// Lake and sea waves (water milestone 1): the game's own wave function
// (game/src/water/Waves.cpp displacement()), evaluated the same way here so a
// boat rides exactly the wave you see. uWaves: direction, k, amplitude, phase
// at the grid origin; uWaveGrid: how much of the sea reaches each 80 m cell.
// Returns how far a point on the still surface moves, with the surface normal
// and how near a crest it is (0..1, for whitecaps). `detail` fades waves
// shorter than ~10 m with distance (they would shimmer).
uniform vec4 uWaves[16];
uniform vec4 uWaveInfo;    // x waves, y steepness Q, z seconds ahead of the phases, w 1 = patch drawn
uniform vec4 uWaveGrid[25];
uniform vec4 uWaveGridInfo; // xy grid origin (world X/Z), z 1 / cell, w sum of k * amplitude
uniform vec4 uWaveLook;     // x whitecap cover, y rough-sea murk, z spare, w wind direction (rad)
// Boats' wakes (water milestone 3, game/src/water/Wakes.cpp wakeHeight()): rings of
// waves left along each boat's track, three rows each: (x, z, k, seconds since),
// (transverse height, diverging height, diverging k, 0), (the sample before's x, z,
// foam, foam half width). Two families per ring: transverse waves (k) and the
// shorter diverging waves (k2).
uniform vec4 uWakes[120];
uniform vec4 uWakeInfo;     // x rings

void wakeFamily(float r, float k, float R, float phase, float amp, inout float h, inout float dhdr)
{
    float w = 3.14159265 / k + 0.1 * R;
    float s = (r - R) / w;
    float e = exp(-s * s);
    float ph = k * r - phase;
    float c = cos(ph);
    h += amp * e * c;
    dhdr += amp * e * (-2.0 * s / w * c - k * sin(ph));
}

float boatWakes(vec2 xz, out vec2 slope, out float foam)
{
    float h = 0.0;
    slope = vec2(0.0);
    foam = 0.0;
    int n = int(uWakeInfo.x + 0.5);
    for (int i = 0; i < 40; ++i) {
        if (i >= n)
            break;
        vec4 a = uWakes[3 * i], b = uWakes[3 * i + 1], c = uWakes[3 * i + 2];
        vec2 d = xz - a.xy;
        float r2 = dot(d, d);
        float r = sqrt(r2) + 1e-3;
        // Churned water: a strip along the track from this sample back to the one before.
        vec2 seg = c.xy - a.xy;
        vec2 off = d - seg * clamp(dot(d, seg) / max(dot(seg, seg), 1e-4), 0.0, 1.0);
        foam += c.z * exp(-dot(off, off) / max(c.w * c.w, 0.01));
        float dr = 0.0;
        if (b.x > 0.0)
            wakeFamily(r, a.z, 0.5 * sqrt(9.81 / a.z) * a.w, sqrt(9.81 * a.z) * a.w, b.x, h, dr);
        wakeFamily(r, b.z, 0.5 * sqrt(9.81 / b.z) * a.w, sqrt(9.81 * b.z) * a.w, b.y, h, dr);
        slope += d / r * dr;
    }
    foam = min(foam, 1.0);
    // Soft limit, as Wakes.cpp (kWakeLimit): waves break before they stack higher than 0.6 m.
    float t = tanh(h / 0.6);
    slope *= 1.0 - t * t;
    return 0.6 * t;
}

float waveExposure(vec2 xz)
{
    vec2 g = clamp((xz - uWaveGridInfo.xy) * uWaveGridInfo.z - 0.5, vec2(0.0), vec2(9.0));
    ivec2 i0 = min(ivec2(floor(g)), ivec2(8));
    vec2 t = g - vec2(i0);
    int n00 = i0.y * 10 + i0.x;
    float a = uWaveGrid[n00 / 4][n00 % 4];
    float b = uWaveGrid[(n00 + 1) / 4][(n00 + 1) % 4];
    float c = uWaveGrid[(n00 + 10) / 4][(n00 + 10) % 4];
    float d = uWaveGrid[(n00 + 11) / 4][(n00 + 11) % 4];
    return mix(mix(a, b, t.x), mix(c, d, t.x), t.y);
}

vec3 lakeWaves(vec2 xz, float time, float detail, out vec3 normal, out float crest, out float wake)
{
    float e = clamp(waveExposure(xz), 0.0, 1.0);
    float slope = uWaveGridInfo.w * e;
    float side = slope > uWaveInfo.y ? uWaveInfo.y / slope : 1.0;
    vec2 rel = xz - uWaveGridInfo.xy;
    int count = int(uWaveInfo.x + 0.5);
    vec3 disp = vec3(0.0);
    vec3 n = vec3(0.0, 1.0, 0.0);
    vec3 jac = vec3(0.0); // how the sideways motion squeezes the surface: dX/dx, dZ/dz, dX/dz
    for (int i = 0; i < 16; ++i) {
        if (i >= count)
            break;
        vec4 w = uWaves[i];
        vec2 d = vec2(cos(w.x), sin(w.x));
        float a = w.z * e * (w.y > 0.6 ? detail : 1.0);
        float h = a * side;
        float ph = w.y * dot(d, rel) + w.w - sqrt(9.81 * w.y) * uWaveInfo.z;
        float c = cos(ph), sn = sin(ph);
        disp.xz += h * d * c;
        disp.y += a * sn;
        n.xz -= d * w.y * a * c;
        n.y -= w.y * h * sn;
        jac -= w.y * h * sn * vec3(d.x * d.x, d.y * d.y, d.x * d.y);
    }
    vec2 wakeSlope;
    disp.y += boatWakes(xz, wakeSlope, wake);
    n.xz -= wakeSlope;
    normal = normalize(n);
    // Crests are where the surface bunches up (the Jacobian falls below 1): whitecaps break there.
    float squeeze = 1.0 - ((1.0 + jac.x) * (1.0 + jac.y) - jac.z * jac.z);
    crest = clamp(squeeze * 2.0, 0.0, 1.0);
    return disp;
}
)GLSL";

constexpr const char* kLitVertex = R"GLSL(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aNormal; // w: a character's own wetness (Mesh.h withOwnWetness), 0 = none
layout(location = 2) in vec4 aColorIn; // w: skin detail (Mesh.h skinDetailColourW), 1 = none
vec3 aColor;
layout(location = 3) in float aMaterial;
layout(location = 4) in vec2 aUV;
layout(location = 5) in float aLayer;
// Per instance: the rows of the copy's rotation, with where the mesh's (0,0,0)
// sits in the world in their w; then its MeshInstance::params.
layout(location = 6) in vec4 aInst0;
layout(location = 7) in vec4 aInst1;
layout(location = 8) in vec4 aInst2;
layout(location = 9) in vec4 aInstParams;
layout(location = 10) in vec4 aInstExtra; // x: first bone in the bone palette (skinned meshes)
layout(location = 13) in vec4 aInstMotion; // xyz: how far this copy moved since last frame
// GPU skinning: which bones bend this vertex and how much, and this frame's
// bones (three RGBA32F texels = the rows of a 3x4 matrix per bone).
layout(location = 11) in uvec4 aBones;
layout(location = 12) in vec4 aWeights;
uniform samplerBuffer uBones;
uniform int uSkinned; // 1 while drawing skinned meshes
void skinVertex(inout vec3 p, inout vec3 n)
{
    int base = int(aInstExtra.x + 0.5);
    vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0);
    for (int k = 0; k < 4; ++k) {
        int at = (base + int(aBones[k])) * 3;
        r0 += texelFetch(uBones, at) * aWeights[k];
        r1 += texelFetch(uBones, at + 1) * aWeights[k];
        r2 += texelFetch(uBones, at + 2) * aWeights[k];
    }
    vec4 q = vec4(p, 1.0);
    p = vec3(dot(r0, q), dot(r1, q), dot(r2, q));
    vec3 m = vec3(dot(r0.xyz, n), dot(r1.xyz, n), dot(r2.xyz, n));
    n = length(m) > 1e-6 ? normalize(m) : n;
}
// Where the bind-pose point p was last frame, by last frame's bones (instance extra.z = 1 + where they start in
// the palette, as in the Direct3D 12 shader): swinging hair gets its own motion, or temporal anti-aliasing
// blends each strand with where other strands were and a running head of hair turns to frizz.
vec3 skinBefore(vec3 p)
{
    int base = int(aInstExtra.z - 0.5);
    vec4 q = vec4(p, 1.0);
    vec3 before = vec3(0.0);
    for (int k = 0; k < 4; ++k) {
        int at = (base + int(aBones[k])) * 3;
        before += vec3(dot(texelFetch(uBones, at), q), dot(texelFetch(uBones, at + 1), q), dot(texelFetch(uBones, at + 2), q)) * aWeights[k];
    }
    return before;
}

uniform mat4 uViewProj;
uniform mat4 uLightViewProj;

out vec3 vWorldPos;
out vec3 vLocalPos; // the vertex in its mesh's own frame (a car's dirt and rust stay put as it drives)
out vec3 vNormal;
out vec3 vAlbedo;
out vec3 vRawColor;
out vec2 vUV;
out vec4 vLightSpacePos;
out vec4 vCloseLightPos; // the close shadow cascade's look-up point
uniform mat4 uCloseShadowViewProj;
uniform vec4 uCloseShadowInfo;
flat out int vMaterial;
flat out int vLayer;
out float vClipW; // distance along the view axis, for the logarithmic depth below
flat out vec4 vDrawParams;
flat out float vFade;
flat out float vNoSnow;
out float vOwnWet; // > 0: a character's own wetness (rain, sweat, fresh blood), 0.002 = dry
out vec3 vObjPos;    // wetness W5: the point in the mesh's own space (drops stay on a moving car's glass)
out vec3 vObjNormal;
flat out vec3 vObjUp; // world up, in the mesh's own space
out vec2 vSkinDetail; // skin detail (HF1): x strain -1..1, y flush 0..1; x < -5: none
out float vStrand; // a strand of hair (HairStrands.h): how much of the drawn ribbon is hair; -1: not one
uniform vec3 uSpriteCamera; // the camera, for light sprites // MeshInstance::fade (dithered detail-level cross-fade)
out vec4 vCurClip;  // unjittered, this frame (motion vectors)
out vec4 vPrevClip; // where this point was on last frame's screen
uniform mat4 uViewProjNoJitter;
uniform mat4 uPrevViewProj;
uniform float uTime;

void main()
{
    aColor = aColorIn.rgb;
    // Skin detail: strain step x 16 + flush step, over 512 above 2 (exact in a half float).
    if (aColorIn.w > 1.5) {
        float q = floor((aColorIn.w - 2.0) * 512.0 + 0.5);
        vSkinDetail = vec2((floor(q / 16.0) - 31.0) / 31.0, mod(q, 16.0) / 15.0);
    } else {
        vSkinDetail = vec2(-9.0, 0.0);
    }
    mat3 rotation = transpose(mat3(aInst0.xyz, aInst1.xyz, aInst2.xyz));
    vFade = aInstExtra.y;
    vec3 position = aPosition, modelNormal = aNormal.xyz;
    vec2 uvOut = aUV;
    vec3 skinMoved = vec3(0.0); // how far skinning moved this point since last frame, in the mesh's frame
    if (uSkinned != 0) {
        vec3 bind = position;
        skinVertex(position, modelNormal);
        if (aInstExtra.z > 0.5)
            skinMoved = position - skinBefore(bind);
    }
    vec3 instOrigin = vec3(aInst0.w, aInst1.w, aInst2.w);
    vec3 worldPos = rotation * position + instOrigin;
    vec3 normal = rotation * modelNormal;
    if (int(aMaterial + 0.5) == 27 && (int(max(aInstParams.w, 0.0) + 0.5) & 8192) != 0) {
        // A fur shell (params.w flag 8192, x = how far out, 0..1): the skin pushed out along
        // its normal by that share of the fur's length (layer = -1 - mm), the hairs sagging a
        // little under their own weight toward their tips.
        float furLen = max(-aLayer - 1.0, 0.0) * 0.001 * (aInstParams.y > 0.0 ? aInstParams.y : 1.0); // y: the season's share
        float s = clamp(aInstParams.x, 0.0, 1.0);
        worldPos += normalize(normal) * furLen * s - vec3(0.0, furLen * s * s * 0.3, 0.0);
    }
    worldPos = treeBend(worldPos, instOrigin, aInstParams, uTime);
    worldPos = windSway(worldPos, int(aMaterial + 0.5), aLayer, aUV, uTime, localWind(aInstParams));
    if (int(aMaterial + 0.5) == 16 && (int(max(aInstParams.w, 0.0) + 0.5) & 512) != 0) {
        // The wave patch round the camera (params.w flag 512): the lake's surface moves,
        // calming to the flat far water at its edge.
        float edge = 1.0 - smoothstep(170.0, 250.0, length(worldPos.xz - uSpriteCamera.xz));
        vec3 wn;
        float crest, wake;
        worldPos += lakeWaves(worldPos.xz, uTime, 1.0, wn, crest, wake) * edge;
    }
    if (int(aMaterial + 0.5) == 26) {
        // Lake ice floats a centimetre or two above the still water: far off, the depth
        // buffer can't tell the two apart, so the ice is lifted a little with distance
        // (0.4 mm a metre past 30 m: unseen, and nothing walks on the drawn copy).
        worldPos.y += max(length(worldPos.xz - uSpriteCamera.xz) - 30.0, 0.0) * 4e-4;
    }
    if (int(aMaterial + 0.5) == 23) {
        // A raindrop: falls with the wind through a box round the camera
        // (wrapping round it), drawn as a thin streak along its fall.
        // Winter look: a second, wider box (params.z = its scale) carries only
        // snowflakes, out past the near box, so heavy snow fills the street
        // into the distance the way it does, not just the air round you.
        float boxScale = max(aInstParams.z, 1.0);
        vec3 box = vec3(36.0, 24.0, 36.0) * boxScale;
        // Winter S1: a share of them (uSnow.w) are snowflakes instead, drifting
        // down at ~1 m/s, tumbling side to side, drawn as soft round flakes.
        bool flake = fract(aColor.r * 97.13 + 0.31) < uSnow.w;
        vec3 vel = flake ? vec3(uWind.x * 0.9, -1.1, uWind.y * 0.9) : vec3(uWind.x * 0.8, -9.5, uWind.y * 0.8);
        vec3 seed = aPosition / box + 0.5;
        vec3 p = uSpriteCamera + (fract(seed + (vel * uTime - uSpriteCamera) / box) - 0.5) * box;
        vec3 toCam = normalize(uSpriteCamera - p);
        float d = length(uSpriteCamera - p);
        if (flake) {
            float ph = aColor.r * 61.7;
            p += vec3(sin(uTime * 1.3 + ph), 0.0, cos(uTime * 1.1 + ph * 1.7)) * 0.35;
            vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toCam) + vec3(1e-4, 0.0, 0.0));
            vec3 up = cross(toCam, right);
            float size = 0.016 + 0.012 * fract(ph) + d * 0.0016; // clumped flakes (2-3 cm, blurred by their fall), never under ~2 pixels
            size *= smoothstep(0.5, 1.8, d); // none right on the lens (a flake an inch away fills the screen)
            worldPos = p + (right * aUV.x + up * (aUV.y * 2.0 - 1.0)) * size;
            uvOut = vec2(aUV.x, aUV.y * 2.0 - 1.0 + 10.0); // y > 5 tells the pixel shader it's a flake
        } else {
            vec3 dir = normalize(vel);
            vec3 side = cross(dir, toCam);
            side = length(side) > 1e-4 ? normalize(side) : vec3(1.0, 0.0, 0.0);
            worldPos = p + dir * (0.55 * aUV.y) + side * (0.006 + d * 0.0012) * smoothstep(0.4, 1.4, d) * aUV.x;
        }
        normal = toCam;
        if (aColor.r >= uWind.z || (boxScale > 1.0 && (!flake || d < 16.0)))
            worldPos = uSpriteCamera - vec3(0.0, 1000.0, 0.0); // not raining this hard (or the far box's rain/near flakes): put away
    } else if (int(aMaterial + 0.5) == 21) {
        // A distant light sprite: a disc facing the camera, never smaller than ~2 pixels.
        vec3 toCam = uSpriteCamera - worldPos;
        float d = max(length(toCam), 1e-3);
        toCam /= d;
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toCam));
        vec3 up = cross(toCam, right);
        worldPos += (right * aUV.x + up * aUV.y) * max(0.6, d * 0.0025);
        normal = toCam;
    } else if (int(aMaterial + 0.5) == 29) {
        // Neon glass: never thinner than ~1.5 pixels across (see the Direct3D 12 shader);
        // uv.y's fraction carries the share of the glow each pixel keeps.
        float r = (-aLayer - 1.0) * 0.1;
        float minR = length(uSpriteCamera - worldPos) * 0.0008;
        float widen = 1.0;
        if (r > 1e-5 && r < minR) {
            worldPos += normal * (minR - r);
            widen = r / minR;
        }
        uvOut.y = floor(uvOut.y + 0.5) + 0.999 * widen;
    } else if (int(aMaterial + 0.5) == 22) {
        // A decal: pulled toward the camera so it never fights the surface under it.
        // A tattoo (on a character: own wetness set) only a hair, so it stays under the clothes.
        vec3 toCam = uSpriteCamera - worldPos;
        float d = length(toCam);
        worldPos += toCam / max(d, 1e-3) * (aNormal.w > 0.0 ? 0.0006 + d * 0.00025 : 0.01 + d * 0.0012);
    }
    vStrand = -1.0;
    if (int(aMaterial + 0.5) == 19 && aLayer < -1.5) {
        // A strand of hair (HairStrands.h): a ribbon along the hair (normal = its
        // direction), turned to face the camera, as wide as a few real hairs (0.22 mm: each drawn strand stands for ~3,
        // thinning to the tip) but never under ~0.7 pixel across. A hair drawn
        // wider than it is keeps only its share of the pixels (vStrand), so far
        // off the hair thins out instead of going solid.
        vec3 T = normalize(normal);
        vec3 toCam = uSpriteCamera - worldPos;
        vec3 W = cross(T, toCam);
        W = dot(W, W) > 1e-12 ? normalize(W) : vec3(0.0, 1.0, 0.0);
        vec4 c0 = uViewProj * vec4(worldPos, 1.0), c1 = uViewProj * vec4(worldPos + W * 0.001, 1.0);
        float pxPerM = length((c1.xy / max(c1.w, 1e-5) - c0.xy / max(c0.w, 1e-5)) * 0.5 * uScreenSize) * 1000.0;
        float halfW = 0.00011 * abs(aUV.x) * (1.0 - 0.55 * aUV.y) * (1.0 - 0.8 * smoothstep(0.65, 1.0, aUV.y)); // (the last third tapers to a point) // |uv.x|: this strand's width (lashes finer)
        float drawn = max(halfW, 0.5 / max(pxPerM, 1e-3));
        // Thinner than a pixel: whole strands drop out (each by its own number, the
        // shade it was given) so the ones left keep the hair's coverage, as unbroken lines.
        float cover = halfW / drawn * (1.0 - 0.7 * smoothstep(0.85, 1.0, aUV.y));
        float pick = fract(sin(dot(aColor, vec3(127.1, 311.7, 74.7))) * 43758.5453);
        // Stubble and brow hairs (uv.x under 0.35) leave far views to the skin's own paint (see the Direct3D 12 shader).
        if (abs(aUV.x) < 0.35) cover *= smoothstep(700.0, 1700.0, pxPerM);
        if (pick > cover * 1.6) drawn = 0.0;
        worldPos += W * sign(aUV.x) * drawn;
        uvOut.x = sign(aUV.x); // -1..1 across, whatever the width
        vStrand = abs(aUV.x) < 0.35 ? 0.3 : 1.0; // brow and stubble hairs: little of the sky's sheen
    }
    vDrawParams = aInstParams;
    vWorldPos = worldPos;
    vLocalPos = position;
    vNormal = normal;
    vAlbedo = pow(aColor, vec3(2.2)); // sRGB -> linear
    vRawColor = aColor;
    vUV = uvOut;
    vNoSnow = (uSkinned != 0 || (int(max(aInstParams.w, 0.0) + 0.5) & 32768) != 0) ? 1.0 : 0.0; // people (skinned on the GPU, or flag 32768) don't wear the ground's snow
    vOwnWet = aNormal.w;
    vObjPos = position;
    vObjNormal = modelNormal;
    vObjUp = aInst1.xyz;
    vMaterial = int(aMaterial + 0.5);
    vLayer = int(floor(aLayer + 0.5));
    // Push the lookup point slightly off the surface to avoid "shadow acne".
    vLightSpacePos = uLightViewProj * vec4(worldPos + normal * 0.06, 1.0);
    vCloseLightPos = uCloseShadowViewProj * vec4(worldPos + normal * uCloseShadowInfo.w, 1.0);
    gl_Position = uViewProj * vec4(worldPos, 1.0);
    vClipW = gl_Position.w;
    vCurClip = uViewProjNoJitter * vec4(worldPos, 1.0);
    vPrevClip = uPrevViewProj * vec4(worldPos - aInstMotion.xyz - rotation * skinMoved, 1.0);
}
)GLSL";

// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kLitFragment = std::string(R"GLSL(
in float vClipW;
in vec3 vWorldPos;
in vec3 vLocalPos;
in vec3 vNormal;
in vec3 vAlbedo;
in vec3 vRawColor;
in vec2 vUV;
in vec4 vLightSpacePos;
in vec4 vCloseLightPos;
flat in int vMaterial;
flat in int vLayer;

uniform vec3 uCameraPos;
uniform float uAmbientIntensity;
uniform float uFogDensity;
uniform float uFogFalloff;
uniform float uFogEnd;
uniform float uWetness;
uniform vec4 uGrime; // weathering (look step 10): x the masks' texture layer (-1 = off), y strength
uniform float uNightLights;
uniform float uTime;
uniform int uShadowsEnabled;
uniform sampler2DShadow uShadowMap;
uniform float uShadowTexel;
uniform sampler2DArray uAlbedoMaps;
uniform sampler2DArray uNormalMaps;
uniform sampler2DArray uArmMaps;
uniform sampler2D uSoftDepth; // the solid scene's surface (w = distance), copied for the see-through pass
uniform sampler2D uSoftColor; // ...and its colour (the heat shimmer over a fire bends it)
uniform int uTexturesLoaded;
uniform vec4 uLayers[256];     // x: repeats per metre, y: normal strength, z: roughness, w: metalness
uniform int uIndoorCount;
uniform vec4 uIndoorMin[16];
uniform vec4 uIndoorMax[16];
uniform vec4 uIndoorLight[16];
uniform int uOccluderCount;
uniform vec4 uOccluderA[24]; // xyz: footprint centre at ground height, w: yaw
uniform vec4 uOccluderB[24]; // xy: half width and length, z: strength
uniform vec4 uBlackout[8];      // districts without power: xy min corner, zw max corner (world X/Z)
uniform vec4 uBlackoutLevel[2]; // how dark each one is (0 none .. 1 out)

layout(location = 0) out vec4 fragColor;   // lit colour (HDR, linear)
layout(location = 1) out vec4 fragSurface; // xyz: normal, w: distance from the camera (for ambient occlusion)
layout(location = 2) out vec4 fragAmbient; // the part of fragColor that is sky / bounce light (ambient occlusion darkens it)
layout(location = 3) out vec4 fragMotion;  // screen motion since last frame (uv units)
in vec4 vCurClip;
in vec4 vPrevClip;

const int MAT_PLAIN = 0, MAT_FACADE = 1, MAT_ASPHALT = 2, MAT_CONCRETE = 3,
          MAT_FOLIAGE = 4, MAT_GLASS = 5, MAT_EMISSIVE = 6, MAT_INTERIOR = 7,
          MAT_WINDOW = 8, MAT_SKIN = 9, MAT_HAIR = 10, MAT_PAINT = 11,
          MAT_METAL = 12, MAT_CARGLASS = 13, MAT_LAMP = 14, MAT_SIGN = 15, MAT_WATER = 16,
          MAT_TERRAIN = 17, MAT_LEAVES = 18, MAT_STRANDS = 19, MAT_BLOOD = 20, MAT_LIGHTSPRITE = 21, MAT_DECAL = 22, MAT_RAIN = 23, MAT_EYE = 24, MAT_ROCK = 25, MAT_ICE = 26, MAT_FUR = 27, MAT_GEM = 28, MAT_NEON = 29;
flat in vec4 vDrawParams; // per instance: cars' paint colour (rgb) and lights (w)
flat in float vFade;      // dithered cross-fade between detail levels: +t fading in, -t fading out
flat in float vNoSnow;    // 1: skinned (people): no snow from the ground's cover
in float vOwnWet;         // > 0: a character's own wetness (CharacterGrime): 0.002 dry .. 1 soaked
in vec3 vObjPos;          // wetness W5: the mesh's own space (see paneDrops)
in vec3 vObjNormal;
flat in vec3 vObjUp;
in float vStrand;         // a strand of hair (HairStrands.h): its share of the ribbon; -1: not one
in vec2 vSkinDetail;      // skin detail (HF1): x strain -1 stretched .. +1 bunched, y flush; x < -5: none
const float PI = 3.14159265;

// The scene probe (Renderer::sceneProbe): six square faces of the world
// around the camera, one array layer each, with mips for rough surfaces.
// Face f looks along kProbeFwd[f] with kProbeUp[f] up (Renderer::kProbeFaces).
uniform sampler2DArray uProbe;
uniform int uProbeOn;
uniform float uReflect; // reflection strength (Renderer::reflectionStrength): 1 = true to life
const vec3 kProbeFwd[6] = vec3[6](vec3(1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0), vec3(0, -1, 0), vec3(0, 0, 1), vec3(0, 0, -1));
const vec3 kProbeUp[6] = vec3[6](vec3(0, 1, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0, 0, -1), vec3(0, 1, 0), vec3(0, 1, 0));
vec3 probeLookup(vec3 d, float lod)
{
    vec3 a = abs(d);
    int f = a.x >= a.y && a.x >= a.z ? (d.x > 0.0 ? 0 : 1) : a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5);
    vec3 F = kProbeFwd[f], U = kProbeUp[f];
    vec2 ndc = vec2(dot(d, cross(F, U)), dot(d, U)) / max(dot(d, F), 1e-4);
    return textureLod(uProbe, vec3(ndc * 0.5 + 0.5, float(f)), lod).rgb;
}

// The close shadow cascade (GLRenderer: a sharp map of the first few metres round the camera, on unit 14).
uniform sampler2DShadow uCloseShadow;
uniform mat4 uCloseShadowViewProj;
uniform vec4 uCloseShadowInfo; // x: on, y: reach (m), z: one pixel (map units), w: look-up offset off the surface (m)

float bigMapShadow()
{
    vec3 p = vLightSpacePos.xyz / vLightSpacePos.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += texture(uShadowMap, vec3(p.xy + vec2(x, y) * uShadowTexel, p.z - 0.0004));
    return sum / 9.0;
}

float sunShadow()
{
    if (uShadowsEnabled == 0) return 1.0;
    if (uCloseShadowInfo.x < 0.5) return bigMapShadow();
    vec3 p = vCloseLightPos.xyz / vCloseLightPos.w * 0.5 + 0.5;
    // How far out on the close map (its square holds the first few metres of the view): 0 at the middle, 1 at the edge.
    float e = max(abs(p.x - 0.5), abs(p.y - 0.5)) * 2.0;
    if (e >= 1.0 || p.z < 0.0 || p.z > 1.0) return bigMapShadow();
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += texture(uCloseShadow, vec3(p.xy + vec2(x, y) * uCloseShadowInfo.z, p.z - 0.00002)); // ~1 cm over its ~620 m depth
    float s = sum / 9.0;
    // Over its outer fifth it fades into the big map, so no line shows where they meet.
    float t = smoothstep(0.8, 1.0, e);
    return t > 0.0 ? mix(s, bigMapShadow(), t) : s;
}

// People's sun shadow: a wider disc filter (12 taps; not turned per pixel,
// which left a speckled edge wherever temporal AA is off). Up close a brow, jaw or lock of hair
// is only a few shadow-map texels across, so the 3x3 filter leaves hard
// stair-stepped patches on faces; light also scatters a few millimetres
// inside skin, which blurs a real shadow's edge. spread is in texels.
const vec2 kShadowDisc[12] = vec2[12](vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696, 0.457), vec2(-0.203, 0.621),
                                     vec2(0.962, -0.195), vec2(0.473, -0.480), vec2(0.519, 0.767), vec2(0.185, -0.893),
                                     vec2(0.507, 0.064), vec2(0.896, 0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));
// The sun's shadow at one point (no filter, no offset): is the far side of a
// thin part lit? (light through an ear, not through a lower lid under the brow).
uniform mat4 uLightViewProj;
float sunShadowAt(vec3 worldP)
{
    if (uShadowsEnabled == 0) return 1.0;
    vec4 l = uLightViewProj * vec4(worldP, 1.0);
    vec3 p = l.xyz / l.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    float sum = 0.0;
    for (int k = 0; k < 4; ++k)
        sum += texture(uShadowMap, vec3(p.xy + kShadowDisc[k * 3] * uShadowTexel, p.z - 0.0004));
    return sum * 0.25;
}

// How the shadow map's depth runs across this pixel's surface (receiver plane
// depth bias, Isidoro 2006): set once at the top of the lit shader. A wide
// filter's outer taps compare against the surface's own depth over there,
// not the centre's; without it, gently curved skin turned to the sun shadows
// itself in rings, one per shadow texel of depth (contour lines on cheeks).
vec3 gShadowDx = vec3(0.0), gShadowDy = vec3(0.0);
float receiverPlane(vec2 off)
{
    float det = gShadowDx.x * gShadowDy.y - gShadowDx.y * gShadowDy.x;
    if (abs(det) < 1e-14) return 0.0;
    vec2 dz = vec2(gShadowDy.y * gShadowDx.z - gShadowDx.y * gShadowDy.z, gShadowDx.x * gShadowDy.z - gShadowDy.x * gShadowDx.z) / det;
    return clamp(dot(dz, off), -0.002, 0.002);
}
// plane: tilt the comparison with the receiver's slope (skin). Not on clothes: across a fold's crease the
// slope jumps from triangle to triangle, and the outer taps then compare against depths up to a couple of
// metres off: hard-edged light and dark patches, like camouflage, all over a tee or a jacket.
float sunShadowSoft(float spread, bool plane)
{
    if (uShadowsEnabled == 0) return 1.0;
    vec3 p = vLightSpacePos.xyz / vLightSpacePos.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    float sum = 0.0;
    for (int k = 0; k < 12; ++k) {
        vec2 off = kShadowDisc[k] * spread * uShadowTexel;
        sum += texture(uShadowMap, vec3(p.xy + off, p.z + (plane ? receiverPlane(off) : 0.0) - 0.0004));
    }
    return sum / 12.0;
}

float D_GGX(float NdotH, float a)
{
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d + 1e-7);
}

// Cloth sheen (Estevez & Kulla 2017, "Charlie" distribution, with Neubelt's
// visibility): fibres standing off the weave catch light at grazing angles,
// a soft rim instead of a plastic highlight.
float D_Charlie(float NdotH, float r)
{
    float inv = 1.0 / max(r, 0.05);
    float sin2 = max(1.0 - NdotH * NdotH, 0.0078125);
    return (2.0 + inv) * pow(sin2, inv * 0.5) / (2.0 * PI);
}
float V_Neubelt(float NdotV, float NdotL) { return clamp(1.0 / (4.0 * (NdotL + NdotV - NdotL * NdotV)), 0.0, 1.0); }

float V_SmithGGX(float NdotV, float NdotL, float a)
{
    float a2 = a * a;
    float gv = NdotL * sqrt(NdotV * NdotV * (1.0 - a2) + a2);
    float gl = NdotV * sqrt(NdotL * NdotL * (1.0 - a2) + a2);
    return 0.5 / (gv + gl + 1e-5);
}

vec3 fresnel3(vec3 f0, float c) { return f0 + (1.0 - f0) * pow(1.0 - clamp(c, 0.0, 1.0), 5.0); }

// Street lamps, headlights, signs... (Renderer::localLights), read from the
// clustered light grid (Renderer::LightGrid): this pixel's cluster lists the
// lights that can reach it.

// Lamps are not points: a bulb behind a lens is ~20 cm across, so a mirror-
// smooth surface shows a small disc, not a needle-bright dot. Widening the
// highlight by the lamp's size over its distance (Karis 2013, "representative
// point" sphere lights: alpha' = alpha + radius / (3 * distance)) keeps the
// energy but lowers the peak, which is what made glass and wet streets glare.
const float kLampRadius = 0.2;

// A lamp in a room lights that room only (see the D3D12 twin).
bool gInRoom = false;
vec3 gRoomLo = vec3(0.0), gRoomHi = vec3(0.0);
bool lightReaches(int li, vec3 P)
{
    if (indoorLamp(li)) return true; // a room's own ceiling lamp (only ever asked for indoors)
    float mark = gridRow(li * 3 + 1).w;
    bool lamp = mark < -2.1 && mark > -2.4;
    if (lamp != gInRoom) return false;
    vec3 to = gridRow(li * 3).xyz - P;
    return !lamp || (all(greaterThan(to, gRoomLo - 0.05)) && all(lessThan(to, gRoomHi + 0.05)));
}

vec3 localLightsOf(vec3 P, vec3 N, vec3 V, vec3 diffuseColor, vec3 f0, float a, float NdotV, bool indoor)
{
    vec3 sum = vec3(0.0);
    if (uLightGridInfo.w < 0.5)
        return sum;
    ivec2 cl = lightCluster(dot(P - uCameraPos, uViewForward), gl_FragCoord.xy);
    for (int k = 0; k < cl.y; ++k) {
        int li = int(gridUint(cl.x + k, int(uLightGridInfo.y)));
        if (indoorLamp(li) != indoor)
            continue;
        vec3 L;
        float d2;
        if (!lightReaches(li, P)) continue;
        vec3 radiance = lightAt(li, P, L, d2);
        float NdotL = dot(N, L);
        if (NdotL <= 0.0 || radiance.r + radiance.g + radiance.b <= 0.0)
            continue;
        // A tube's highlight comes from the point along it nearest the reflection:
        // a long streak on wet ground, a line of light along a car's side.
        vec3 Ls = L;
        if (gridRow(li * 3 + 1).w < -2.5)
            Ls = normalize(segmentNearRay(gridRow(li * 3).xyz, gridRow(li * 3 + 2).xyz, P, reflect(-V, N)) - P);
        vec3 H = normalize(Ls + V);
        vec3 F = fresnel3(f0, clamp(dot(V, H), 0.0, 1.0));
        float aL = min(a + kLampRadius / (3.0 * sqrt(max(d2, 1e-4))), 1.0);
        float NdotLs = clamp(dot(N, Ls), 0.0, 1.0);
        vec3 spec = D_GGX(clamp(dot(N, H), 0.0, 1.0), aL) * V_SmithGGX(NdotV, max(NdotLs, 1e-4), a) * F;
        sum += (diffuseColor / PI * (1.0 - F) * NdotL + spec * NdotLs) * radiance;
    }
    return sum;
}
vec3 localLights(vec3 P, vec3 N, vec3 V, vec3 diffuseColor, vec3 f0, float a, float NdotV)
{
    return localLightsOf(P, N, V, diffuseColor, f0, a, NdotV, false);
}

// An eyeball's colour at e (across, up; in eyeball radii, seen from the
)GLSL") +
R"GLSL(// front): pupil, a fibrous iris with a lighter ring round the pupil and a
// dark limbal ring at its edge, then the white, pinker toward the corners.
// occ: how much light the lids and the socket let reach it.
vec3 eyeAlbedo(vec2 e, vec3 irisColor, out float occ)
{
    float r = length(e) * 1.15; // iris radius 0.43 of the eyeball's (6 of 14 mm with the cornea)
    float ang = atan(e.y, e.x);
    float fib = valueNoise(vec2(ang * 9.0, r * 5.0)) * 0.55 + valueNoise(vec2(ang * 31.0, r * 14.0)) * 0.45;
    vec3 iris = irisColor * (0.55 + 0.9 * fib);
    iris *= mix(1.45, 1.0, smoothstep(0.17, 0.3, r));                            // the lighter ring round the pupil
    iris *= mix(1.0, 0.35, smoothstep(0.36, 0.48, r));                           // the limbal ring
    iris = mix(vec3(0.008), iris, smoothstep(0.14, 0.165, r));                   // the pupil
    float corner = smoothstep(0.45, 0.95, abs(e.x));
    float veins = smoothstep(0.62, 0.8, valueNoise(e * 23.0)) * corner;
    vec3 white = mix(vec3(0.80, 0.77, 0.73), vec3(0.78, 0.58, 0.55), corner * 0.45 + veins * 0.4);
    occ = (1.0 - 0.6 * smoothstep(-0.05, 0.55, e.y)) * (1.0 - 0.3 * smoothstep(0.45, 0.85, abs(e.x))) *
          (1.0 - 0.15 * smoothstep(-0.2, -0.6, e.y));
    return mix(iris, white, smoothstep(0.47, 0.51, r)) * occ;
}

// Skin's diffuse light (a cheap stand-in for pre-integrated subsurface
// scattering): each colour wraps past the shadow line by how far it travels
// in skin, and red and green see a smoother normal (the bumps blur in them).
// Fur (Material 27): one hair per cell of a grid in the coat's own surface
// coordinates (uv, metres; u runs root to tip the way the hair lies). `h`: the
// height being drawn (0 the skin/undercoat, else a shell's share of the fur's
// length). Returns how much of a hair is here (>= 0.5: a hair) and, for the
// shading, how deep in the coat it is (`shade`: light is shadowed by the hairs
// above) and the hair's own tone. Hairs taper, vary in length, gather in
// clumps, and clump and flatten when wet.
float furCoverage(vec2 uv, float len, float h, float wet, float dist, out float shade, out float tone)
{
    float cell = mix(0.0017, 0.0045, clamp(len / 0.09, 0.0, 1.0)); // hair spacing grows with length
    vec2 q = uv / cell;
    q.x -= h * len * 0.45 / cell;                                   // tips lie back along the coat
    vec2 sway = vec2(valueNoise(uv / (cell * 3.0) + 7.1), valueNoise(uv / (cell * 3.0) + 3.7)) - 0.5;
    q += sway * (1.0 + 2.6 * wet) * h * 2.0;                        // wavy, clumping when wet
    float clump = valueNoise(uv / (cell * 6.0));
    vec2 id = floor(q);
    vec2 f = fract(q) - 0.5;
    vec2 off = (vec2(hash12(id), hash12(id + 17.31)) - 0.5) * 0.45;
    float hairLen = mix(0.5, 1.0, hash12(id + 5.13)) * mix(0.7, 1.0, clump) * mix(1.0, 0.72, wet);
    // Hairs finer than ~2 pixels would shimmer into moire: their tones blend to the average.
    vec2 px = fwidth(uv) / cell;
    float fine = smoothstep(0.3, 0.8, max(px.x, px.y));
    tone = mix(0.8 + 0.38 * hash12(id + 9.71), 1.0, max(fine, smoothstep(6.0, 22.0, dist)));
    float nearCoat = 1.0 - smoothstep(14.0, 24.0, dist);            // shells are only drawn close up
    shade = h > 0.0 ? mix(0.42, 1.0, h) : mix(1.0, 0.5, nearCoat);
    if (h <= 0.0) return 1.0;
    float r = 0.4 * (1.0 - h / max(hairLen, 1e-3)) * mix(1.0, 0.75, wet);
    return smoothstep(-0.06, 0.06, r - length(f - off)) * step(h, hairLen);
}

vec3 skinScatter(vec3 Ngeo, vec3 N, vec3 L)
{
    float nlBump = dot(N, L), nlGeo = dot(Ngeo, L);
    vec3 nl = vec3(mix(nlGeo, nlBump, 0.35), mix(nlGeo, nlBump, 0.75), nlBump);
    vec3 w = vec3(0.21, 0.15, 0.125); // red wraps furthest; kept short (a neck in part shade shows only a faint warm edge)
    vec3 d = clamp((nl + w) / (1.0 + w), 0.0, 1.0);
    d *= d; // squared wrap: 1 facing the sun (no ruddy overbright on the lit side)
    float edge = clamp(1.0 - abs(nlGeo) * 2.2, 0.0, 1.0);
    return d + vec3(0.009, 0.003, 0.0) * edge; // a faint warm band at the shadow line
}

// Light through thin skin (Jimenez, Whelan, Sundstedt and Gutierrez, "Real-Time
// Realistic Skin Translucency", 2010): skin's diffusion profile as a sum of six
// Gaussians, evaluated at s (distance through the skin, scaled). Red goes
// furthest, so the glow through an ear is deep red-orange.
// Hair (HF6): light off and through a strand, after Marschner et al. 2003
// ("Light Scattering from Human Hair Fibers") in the cheap fitted form
// Karis (Epic, SIGGRAPH 2016) gives: R = the white glint off the cuticle,
// shifted toward the root by the tilted scales; TT = light passing through
// (strong when the hair is backlit); TRT = the coloured second highlight,
// bounced off the far wall of the fibre. Plus a soft multiple-scattering
// diffuse that tints toward the hair colour where light has gone deep.
// T = along the strand (root to tip), absorb = the hair's colour (linear).
float hairGauss(float b, float x) { return exp(-0.5 * x * x / (b * b)) / (2.5066283 * b); }
float hairFresnel(float c) { float f0 = 0.046; float m = 1.0 - c; return f0 + (1.0 - f0) * m * m * m * m * m; }
vec3 hairLobes(vec3 T, vec3 V, vec3 L, vec3 absorb, float rough, out vec3 scatter)
{
    float sinI = clamp(dot(L, T), -1.0, 1.0), sinO = clamp(dot(V, T), -1.0, 1.0);
    vec3 Lp = L - sinI * T, Vp = V - sinO * T;
    float cosPhi = dot(Lp, Vp) * inversesqrt(dot(Lp, Lp) * dot(Vp, Vp) + 1e-4);
    float cosHalfPhi = sqrt(clamp(0.5 + 0.5 * cosPhi, 0.0, 1.0));
    float cosThetaD = cos(0.5 * abs(asin(sinI) - asin(sinO)));
    cosThetaD = max(cosThetaD, 0.05);
    float shift = 0.035, b = rough * rough;
    float th = sinI + sinO;
    vec3 S = vec3(0.0);
    // R
    S += vec3(hairGauss(b, th + 2.0 * shift) * 0.25 * cosHalfPhi * min(hairFresnel(sqrt(clamp(0.5 + 0.5 * dot(L, V), 0.0, 1.0))), 0.08)); // (at 0.2 dark hair went light grey on top in the sun; at 0.045 the glint on near-black hair was lost)
    // TT
    float a = 1.0 / (1.19 / cosThetaD + 0.36 * cosThetaD);
    float h = cosHalfPhi * (1.0 + a * (0.6 - 0.8 * cosPhi));
    float f = hairFresnel(cosThetaD * sqrt(clamp(1.0 - h * h, 0.0, 1.0)));
    // Through the fibre and out: the hair's colour once per pass (dark hair passes next to nothing;
    // Karis's half-strength absorption made dark lashes glow gold against the sun).
    vec3 Tp = pow(max(absorb, vec3(1e-4)), vec3(sqrt(clamp(1.0 - h * h * a * a, 0.0, 1.0)) / cosThetaD));
    S += hairGauss(0.5 * b, th - shift) * exp(-3.65 * cosPhi - 3.98) * (1.0 - f) * (1.0 - f) * Tp;
    // TRT
    f = hairFresnel(cosThetaD * 0.5);
    Tp = pow(max(absorb, vec3(1e-4)), vec3(1.6 / cosThetaD));
    S += hairGauss(2.0 * b, th - 4.0 * shift) * exp(17.0 * cosPhi - 16.78) * (1.0 - f) * (1.0 - f) * f * Tp;
    // Multiple scattering: soft, wrapped, coloured (in proportion to the hair's
    // colour: Karis's sqrt(colour) lifted dark hair to mid brown in sun).
    vec3 Nf = normalize(V - T * sinO + vec3(0.0, 1e-5, 0.0));
    float wrapL = clamp((dot(Nf, L) + 1.0) * 0.25, 0.0, 1.0);
    float kajiya = 1.0 - abs(sinI);
    scatter = absorb * (mix(wrapL, kajiya, 0.33) * 1.3 / PI);
    return S;
}

vec3 skinTransmittance(float s)
{
    float dd = -s * s;
    return vec3(0.233, 0.455, 0.649) * exp(dd / 0.0064) + vec3(0.1, 0.336, 0.344) * exp(dd / 0.0484) +
           vec3(0.118, 0.198, 0.0) * exp(dd / 0.187) + vec3(0.113, 0.007, 0.007) * exp(dd / 0.567) +
           vec3(0.358, 0.004, 0.0) * exp(dd / 1.99) + vec3(0.078, 0.0, 0.0) * exp(dd / 7.41);
}

// Specular occlusion from ambient occlusion (Lagarde and de Rousiers, "Moving
// Frostbite to PBR", 2014): no shine deep in a crease or pore.
float specOcclusion(float NdotV, float ao, float roughness)
{
    return clamp(pow(NdotV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao, 0.0, 1.0);
}

vec2 envBRDF(float NdotV, float roughness)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}

vec3 perturbNormalD(vec3 N, vec3 dp1, vec3 dp2, vec2 duv1, vec2 duv2, vec3 tn)
{
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float m = max(dot(T, T), dot(B, B));
    if (m < 1e-20) return N;
    float invmax = inversesqrt(m);
    return normalize(tn.x * T * invmax - tn.y * B * invmax + tn.z * N);
}
vec3 perturbNormal(vec3 N, vec3 p, vec2 uv, vec3 tn)
{
    return perturbNormalD(N, dFdx(p), dFdy(p), dFdx(uv), dFdy(uv), tn);
}

// One window's light (look step 5): who is in, and what lamp they use.
// building: a seed per building (or face), cell: the window's (bay, storey),
// night: 0 day .. 1 night, t: seconds. Offices light whole floors (a few
// desks dark), homes light rooms one by one; every few minutes someone
// switches a light on or off; a stairwell column stays lit at night; lamps
// run warm incandescent to cool fluorescent, with the odd flickering TV or
// coloured party light. rgb = colour x brightness (0 = dark), a = 1 if lit.
// How much of a pixel the openings of a row of windows cover: a box filter over the
// pulse train [e0, e1) of every unit cell, worked out exactly (the integral of the
// pulses up to t is floor(t) * width + the part of this one so far). Far facades keep
// their rows of windows (and, further still, their floors) as soft stripes instead of
// sparkling between window and wall as the camera moves.
float pulseCover(float x, float dx, float e0, float e1)
{
    dx = max(dx, 1e-4);
    float a = x - dx * 0.5, b = x + dx * 0.5;
    float ia = floor(a) * (e1 - e0) + clamp(fract(a) - e0, 0.0, e1 - e0);
    float ib = floor(b) * (e1 - e0) + clamp(fract(b) - e0, 0.0, e1 - e0);
    return clamp((ib - ia) / dx, 0.0, 1.0);
}

vec4 windowLight(float building, vec2 cell, float night, float t)
{
    bool office = fract(building * 5.31) > 0.62;
    float rnd = hash12(cell + vec2(building * 71.0, building * 29.0));
    float period = 180.0 + 420.0 * fract(rnd * 31.7);
    float flip = hash12(vec2(rnd * 97.0, floor(t / period + fract(rnd * 3.1))));
    float on;
    if (office) {
        float occ = mix(0.75, 0.32, night) * mix(0.7, 1.3, fract(building * 9.73));
        on = step(hash12(vec2(cell.y, building * 113.0)), occ) * step(0.1, fract(rnd * 17.3));
        on = max(on, step(0.985, mix(rnd, flip, 0.5)));
    } else {
        float occ = mix(0.08, 0.5, night) * mix(0.6, 1.4, fract(building * 9.73));
        on = step(mix(rnd, flip, 0.3), occ);
    }
    on = max(on, step(0.94, hash12(vec2(cell.x, building * 7.0))) * step(0.5, night)); // the stairwell
    float p = fract(rnd * 37.0 + building * 3.3);
    vec3 c;
    if (office)
        c = p < 0.55 ? vec3(0.80, 0.90, 1.0) : (p < 0.85 ? vec3(0.96, 0.95, 0.90) : vec3(1.0, 0.82, 0.60));
    else if (p < 0.42) c = vec3(1.0, 0.62, 0.32);
    else if (p < 0.70) c = vec3(1.0, 0.78, 0.52);
    else if (p < 0.84) c = vec3(0.95, 0.93, 0.86);
    else if (p < 0.93) c = vec3(0.78, 0.88, 1.0);
    else if (p < 0.975) c = vec3(0.30, 0.45, 1.0) * (0.6 + 0.4 * sin(t * 7.0 + rnd * 40.0) * sin(t * 2.3 + rnd * 9.0)); // a TV
    else c = fract(rnd * 7.7) < 0.5 ? vec3(0.9, 0.3, 1.0) : vec3(1.0, 0.3, 0.4);
    return vec4(c * (0.35 + 0.65 * fract(rnd * 13.0)) * on, on);
}

vec3 fakeRoom(vec3 P, vec3 V, vec3 N, vec2 uv, float seed, vec2 size, float night, out float lit)
{
    // The room kind rides in the seed's whole part (see buildings::roomCode):
    // 0 a flat, 1 offices, 2 a shop, 3 a warehouse, 4 a hotel room, 5 a loft.
    float kind = floor(seed);
    seed = fract(seed);
    vec3 dp1 = dFdx(P), dp2 = dFdy(P);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    vec3 Tu = (dp1 * duv2.y - dp2 * duv1.y) / det;
    vec3 Tv = (dp2 * duv1.x - dp1 * duv2.x) / det;
)GLSL" +
R"GLSL(    vec3 right = normalize(Tu), down = normalize(Tv);
    vec3 d = -V;
    float depth = 3.5 + 2.5 * fract(seed * 7.13);
    if (kind == 1.0) depth = 6.0 + 4.0 * fract(seed * 7.13);      // open-plan floors run deep
    else if (kind == 3.0) depth = 10.0 + 8.0 * fract(seed * 7.13); // warehouse halls deeper still
    else if (kind == 5.0) depth = 6.0 + 3.0 * fract(seed * 7.13);
    vec3 rd = vec3(dot(d, right) / size.x, dot(d, down) / size.y, dot(d, -N) / depth);
    vec3 ro = vec3(clamp(uv, 0.0, 1.0), 0.0);
    vec3 safeRd = vec3(abs(rd.x) > 1e-5 ? rd.x : 1e-5, abs(rd.y) > 1e-5 ? rd.y : 1e-5, abs(rd.z) > 1e-5 ? rd.z : 1e-5);
    vec3 tExit = (step(0.0, rd) - ro) / safeRd;
    float t = min(min(tExit.x, tExit.y), tExit.z);
    vec3 h = ro + rd * t;
    vec3 wallTint = mix(vec3(0.75, 0.72, 0.66), vec3(0.62, 0.66, 0.70), fract(seed * 3.7));
    wallTint = mix(wallTint, vec3(0.72, 0.60, 0.50), step(0.75, fract(seed * 11.3)));
    vec3 c;
    float shade;
    if (t == tExit.z) {
        c = wallTint;
        shade = 0.85;
        vec2 q = h.xy;
        if (fract(seed * 5.1) > 0.5 && abs(q.x - 0.5) < 0.15 && q.y > 0.3 && q.y < 0.55) c = vec3(0.3, 0.25, 0.2);
        else if (fract(seed * 5.1) < 0.3 && abs(q.x - 0.25) < 0.1 && q.y > 0.3) c = wallTint * 0.45;
    } else if (t == tExit.y) {
        if (rd.y > 0.0) {
            float boards = fract(h.x * 6.0 * size.x);
            c = mix(vec3(0.36, 0.24, 0.15), vec3(0.45, 0.42, 0.38), step(0.6, fract(seed * 2.3)));
            c *= 0.85 + 0.15 * step(0.05, boards);
            shade = 0.7;
        } else {
            c = vec3(0.85, 0.84, 0.80);
            shade = 1.0;
        }
    } else {
        c = wallTint * 0.9;
        shade = 0.75;
        if (h.y > 0.6 && h.z > 0.3 && h.z < 0.8 && fract(seed * 9.7) > 0.4) c = vec3(0.25, 0.2, 0.18);
    }
    // Each kind of room dressed its own way (h: where the view ray leaves the room box,
    // x across, y down from the top of the window, z into the room).
    vec3 lampTint = vec3(1.0);
    if (kind == 1.0) {          // offices: pale walls, grey carpet, ceiling panels, desks and screens
        lampTint = vec3(0.86, 0.94, 1.08) * 0.45; // many panels, each dim: no blown-out glare
        if (t == tExit.z) {
            c = vec3(0.80, 0.81, 0.80);
            float cell = fract(h.x * size.x * 0.6);
            if (h.y > 0.62 && h.y < 0.8) c = vec3(0.42, 0.44, 0.47);                      // partitions
            if (h.y > 0.55 && h.y < 0.64 && cell > 0.2 && cell < 0.5) c = vec3(0.05, 0.06, 0.08); // screens
        } else if (t == tExit.y && rd.y > 0.0) {
            c = mix(vec3(0.30, 0.32, 0.36), vec3(0.38, 0.35, 0.30), step(0.6, fract(seed * 2.3)));
            c *= 0.92 + 0.08 * step(0.5, fract(h.x * size.x * 2.0 + floor(h.z * 8.0) * 0.5));
        } else if (t == tExit.y) {
            vec2 g = fract(vec2(h.x * size.x / 1.2, h.z * 6.0));
            c = (g.x > 0.15 && g.x < 0.85 && g.y > 0.3 && g.y < 0.7) ? vec3(1.6, 1.65, 1.7) : vec3(0.82);
        } else {
            c = vec3(0.76, 0.77, 0.76);
            if (h.y > 0.62 && fract(h.z * 4.0) < 0.7) c = vec3(0.42, 0.44, 0.47);
        }
    } else if (kind == 2.0) {   // a shop: bright, shelves of stock on the back wall
        lampTint = vec3(1.05, 1.03, 0.98) * 0.5;
        if (t == tExit.z || (t != tExit.y && h.z > 0.6)) {
            float shelf = fract(h.y * 5.0);
            vec3 stock = vec3(fract(floor(h.x * size.x * 3.0) * 0.37 + seed), fract(floor(h.x * size.x * 3.0) * 0.61 + seed * 2.0), 0.5);
            c = shelf < 0.12 ? vec3(0.85) : mix(vec3(0.75, 0.3, 0.2), vec3(0.2, 0.45, 0.75), stock.x) * (0.6 + 0.5 * stock.y);
            if (h.y < 0.25) c = vec3(0.92, 0.92, 0.9);
        } else if (t == tExit.y && rd.y > 0.0) {
            vec2 g = fract(vec2(h.x * size.x, h.z * 4.0));
            c = vec3(0.78, 0.77, 0.74) * (0.9 + 0.1 * step(0.04, min(g.x, g.y)));
        } else if (t == tExit.y) {
            c = fract(h.z * 3.0) < 0.2 ? vec3(1.7) : vec3(0.9);
        } else {
            c = vec3(0.9, 0.9, 0.88);
        }
    } else if (kind == 3.0) {   // a warehouse: concrete, steel racking, sodium high-bays
        lampTint = vec3(1.1, 0.85, 0.55);
        if (t == tExit.z) {
            c = vec3(0.36, 0.27, 0.22);
            float bay = fract(h.x * size.x / 2.7);
            if (h.y > 0.2) c = bay < 0.06 ? vec3(0.8, 0.35, 0.08) : (fract(h.y * 4.0) < 0.1 ? vec3(0.2, 0.35, 0.6) : vec3(0.5, 0.38, 0.24) * (0.7 + 0.3 * fract(bay * 7.0)));
        } else if (t == tExit.y && rd.y > 0.0) {
            c = vec3(0.48, 0.47, 0.45);
            if (abs(h.x - 0.5) < 0.04) c = vec3(0.7, 0.6, 0.1); // a painted aisle line
        } else if (t == tExit.y) {
            c = fract(h.z * 3.0) < 0.12 ? vec3(0.15) : vec3(0.32, 0.31, 0.3);
        } else {
            c = vec3(0.34, 0.33, 0.32);
        }
    } else if (kind == 4.0) {   // a hotel room: wallpaper, carpet, the bed against the back wall
        lampTint = vec3(1.1, 0.92, 0.72);
        vec3 paper = mix(vec3(0.72, 0.62, 0.46), vec3(0.55, 0.6, 0.58), step(0.5, fract(seed * 3.7)));
        if (t == tExit.z) {
            c = paper * (0.92 + 0.08 * step(0.5, fract(h.x * size.x * 4.0)));
            if (abs(h.x - 0.5) < 0.32 && h.y > 0.5 && h.y < 0.68) c = vec3(0.25, 0.16, 0.1); // headboard
            if (abs(h.x - 0.5) < 0.3 && h.y >= 0.68) c = vec3(0.92, 0.9, 0.86);               // bedding
        } else if (t == tExit.y && rd.y > 0.0) {
            c = mix(vec3(0.42, 0.12, 0.12), vec3(0.18, 0.2, 0.32), step(0.6, fract(seed * 2.3)));
            if (h.z > 0.55 && abs(h.x - 0.5) < 0.3) c = vec3(0.9, 0.88, 0.84);
        } else if (t == tExit.y) {
            c = vec3(0.86, 0.84, 0.8);
        } else {
            c = paper * 0.9;
            if (h.y > 0.72 && h.z > 0.6) c = vec3(0.3, 0.2, 0.12); // a bedside table
        }
    } else if (kind == 5.0) {   // a loft: bare brick, old timber floor, beams overhead
        lampTint = vec3(1.15, 0.9, 0.62);
        if (t == tExit.z || t != tExit.y) {
            vec2 b = vec2(h.x * size.x * 4.0 + (t == tExit.z ? 0.0 : h.z * 6.0), h.y * size.y * 13.0);
            b.x += 0.5 * mod(floor(b.y), 2.0);
            c = vec3(0.52, 0.26, 0.18) * (0.85 + 0.25 * fract(sin(dot(floor(b), vec2(12.9, 78.2))) * 43758.5));
            if (fract(b.x) < 0.06 || fract(b.y) < 0.1) c = vec3(0.62, 0.6, 0.55);
        } else if (rd.y > 0.0) {
            c = vec3(0.42, 0.28, 0.17) * (0.85 + 0.15 * step(0.06, fract(h.x * 5.0 * size.x)));
        } else {
            c = fract(h.z * 4.0) < 0.25 ? vec3(0.22, 0.15, 0.1) : vec3(0.75, 0.72, 0.66);
        }
    }
    float qs = floor(seed * 4096.0 + 0.5) / 4096.0; // steady across the pane (the colour is interpolated)
    vec4 wl = windowLight(fract(qs * 3.7), vec2(floor(fract(qs * 517.0) * 64.0), floor(P.y / 3.6)), night, uTime);
    lit = wl.a;
    if (kind == 2.0) lit = max(lit, 0.85);     // shops keep their lights on
    else if (kind == 1.0) lit = max(lit, (1.0 - night) * 0.8); // offices lit through the working day
    vec3 lamp = wl.rgb * 1.3 * lampTint;
    if (kind > 0.5) lamp *= mix(1.0, 0.3, night); // whole rooms you can read at night, not glare
    float lampFall = 1.0 / (1.0 + 2.0 * dot(h.xz - vec2(0.5, 0.4), h.xz - vec2(0.5, 0.4)));
    vec3 daylight = (uSkyHorizon * 0.6 + uSkyZenith * 0.4) * uAmbientIntensity * 0.55 * (1.0 - h.z * 0.6);
    vec3 light = daylight + lamp * lit * mix(0.9, 2.2, night) * lampFall;
    float blind = fract(seed * 23.9) * 0.6;
    if (kind == 2.0 || kind == 3.0) blind = 0.0;
    if (kind == 4.0 && (uv.x < 0.14 || uv.x > 0.86)) {
        // Heavy hotel curtains drawn to the sides.
        float fold = 0.8 + 0.2 * sin(uv.x * 90.0);
        return mix(vec3(0.45, 0.1, 0.1), vec3(0.6, 0.5, 0.3), step(0.5, fract(seed * 5.3))) * fold * (daylight * 1.2 + lamp * lit * 0.7);
    }
    if (uv.y < blind) {
        c = mix(vec3(0.82, 0.78, 0.68), vec3(0.55, 0.58, 0.6), step(0.5, fract(seed * 3.3)));
        shade = 1.0;
        light = daylight * 1.4 + lamp * lit * mix(0.6, 1.5, night) * 0.6;
    }
)GLSL" +
R"GLSL(}
    return c * shade * light;

// Soft darkening of the ground under cars (see Renderer::groundOccluders).
float groundOcclusion(vec3 P, vec3 N)
{
    float occ = 1.0;
    if (N.y < 0.5) return occ;
    for (int k = 0; k < uOccluderCount; ++k) {
        vec4 A = uOccluderA[k], B = uOccluderB[k];
        float h = P.y - A.y;
        if (h < -0.4 || h > 0.6) continue;
        vec2 d = P.xz - A.xz;
        float c = cos(A.w), s = sin(A.w);
        vec2 q = abs(vec2(c * d.x - s * d.y, s * d.x + c * d.y)) - B.xy;
        float sd = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        float under = 1.0 - smoothstep(-0.8, 0.7, sd);
        occ *= 1.0 - B.z * under * (1.0 - smoothstep(0.05, 0.6, h));
    }
    return occ;
}

// How much power the grid gives this spot (0 blacked out .. 1 normal).
float gridPower(vec2 p)
{
    float power = 1.0;
    for (int k = 0; k < 8; ++k) {
        float l = uBlackoutLevel[k / 4][k % 4];
        if (l <= 0.0) continue;
        vec2 d = max(uBlackout[k].xy - p, p - uBlackout[k].zw);
        float inside = 1.0 - smoothstep(-4.0, 4.0, max(d.x, d.y));
        power = min(power, 1.0 - l * inside);
    }
    return power;
}


// Gemstones (GemProject G1). How light comes back out of a cut stone: it goes
// in through the crown, bounces off the pavilion's mirrored facets and leaves
// through the crown again, each colour bent a little differently (fire). We
// trace that one bounce per colour from the facet we're looking at: the
// pavilion facet it meets is picked from the facet's own id, so every facet
// flashes on its own as the stone or the eye moves. What it sees out there is a
// key light (the sun, or a ceiling lamp indoors) and a scatter of bright lamps.
vec3 gemHash3(vec3 p)
{
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
vec3 gemFire(vec3 Nf, vec3 V, float ior, vec3 keyDir, vec3 facetId)
{
    float disp = clamp((ior - 1.38) * 0.045, 0.004, 0.06);
    vec3 tilt = gemHash3(facetId) - 0.5;
    vec3 pav = normalize(-Nf + tilt * 0.95);
    vec3 col;
    for (int c = 0; c < 3; ++c) {
        float n = ior + (float(c) - 1.0) * disp * 3.0;
        vec3 t = refract(-V, Nf, 1.0 / n);
        vec3 r = reflect(t, pav);
        vec3 o = refract(r, -Nf, n);
        if (dot(o, o) < 1e-4) o = reflect(r, -Nf); // trapped: one more bounce inside
        o = normalize(o);
        float key = pow(clamp(dot(o, keyDir), 0.0, 1.0), 48.0) * 9.0;
        float lamps = step(0.955, gemHash3(floor(o * 7.0) + 17.0).x) * 2.2;
        float room = 0.18 + 0.25 * clamp(o.y, 0.0, 1.0);
        col[c] = key + lamps + room;
    }
    return col;
}

vec3 indoorLight(vec3 P)
{
    for (int k = 0; k < uIndoorCount; ++k)
        if (all(greaterThanEqual(P, uIndoorMin[k].xyz)) && all(lessThanEqual(P, uIndoorMax[k].xyz)))
            return uIndoorLight[k].rgb;
    return vec3(0.0);
}

float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// The box of the room a point is in, from the point; a middling room round it if it isn't in a known one.
void roomAround(vec3 P, out vec3 lo, out vec3 hi)
{
    lo = vec3(-2.6, -1.0, -2.2);
    hi = vec3(2.6, 1.8, 2.2);
    for (int k = 0; k < uIndoorCount; ++k)
        if (all(greaterThanEqual(P, uIndoorMin[k].xyz)) && all(lessThanEqual(P, uIndoorMax[k].xyz))) {
            lo = uIndoorMin[k].xyz - P;
            hi = uIndoorMax[k].xyz - P;
            break;
        }
}

// What a surface inside a room mirrors: the room itself. The ray is traced to
// the room's box (`lo`/`hi` from the point: its real walls, so the picture
// slides over a table top as you walk past), and the walls, floor and ceiling
// are painted in: rows of light panels overhead, walls brighter near the
// ceiling, one side a tall window. `rough` blurs it all together. 1 = the room's light.
vec3 roomReflection(vec3 R, float rough, vec3 lo, vec3 hi)
{
    vec3 inv = 1.0 / (abs(R) + 1e-4);
    vec3 t3 = vec3(R.x > 0.0 ? hi.x : -lo.x, R.y > 0.0 ? hi.y : -lo.y, R.z > 0.0 ? hi.z : -lo.z);
    t3 = max(t3, vec3(0.02, 0.02, 0.02)) * inv;
    float t = min(t3.x, min(t3.y, t3.z));
    vec3 q = R * t;                                       // where it lands, from the point
    float soft = 0.04 + rough * (0.25 + 0.5 * min(t, 4.0)); // the blur's reach there, metres
    float high = clamp((q.y - lo.y) / max(hi.y - lo.y, 0.5), 0.0, 1.0);
    // Walls, floor, ceiling, running into each other as the blur grows.
    vec3 wall = mix(vec3(0.33, 0.32, 0.31), vec3(0.62, 0.605, 0.585), high);
    // What stands along the walls, or polished chrome (whose upright parts see nothing else) turns flat grey: each wall
    // has its own light (the window's is the darkest), corners are dim, there is a dark doorway opposite the window and
    // tall dark things and low furniture along the others.
    {
        bool side = t3.x < t3.z;
        float along = side ? q.z - (lo.z + hi.z) * 0.5 : q.x - (lo.x + hi.x) * 0.5;
        float halfWide = (side ? hi.z - lo.z : hi.x - lo.x) * 0.5;
        float up = q.y - lo.y;
        float turn = clamp(0.5 + (t3.z - t3.x) / ((t3.x + t3.z) * (0.02 + rough * 1.5)), 0.0, 1.0); // (a dull surface sees both walls at a corner)
        wall *= mix(R.z > 0.0 ? 0.98 : 0.84, R.x > 0.0 ? 0.72 : 1.12, turn);
        wall *= mix(0.62, 1.0, smoothstep(0.0, 0.5 + soft, halfWide - abs(along)));
        float tall = 1.0 - smoothstep(-soft, soft, max(abs(along - halfWide * (side ? -0.35 : 0.4)) - 0.45, up - 2.05));
        float stands = side && R.x > 0.0 ? 0.0 : tall / (1.0 + soft * soft * 4.0);
        wall = mix(wall, vec3(0.055, 0.05, 0.045), stands * 0.9);
        float low = (1.0 - smoothstep(-soft, soft, up - 0.78)) * smoothstep(-soft, soft, 0.34 - abs(fract(along / 1.9 + 0.2) - 0.5));
        wall *= 1.0 - 0.6 * low / (1.0 + soft * soft * 4.0);
    }
    vec3 c = wall;
    float edge = 0.02 + rough * 0.35;
    c = mix(c, vec3(0.11, 0.096, 0.085), 1.0 - smoothstep(0.0, 2.0 * edge, high));
    c = mix(c, vec3(0.60, 0.58, 0.55), smoothstep(1.0 - edge, 1.0 + edge, high + edge * 0.5));
    // Light panels, 0.6 m square every 2.4 m, counted from the room's middle.
    if (R.y > 0.0) {
        float up = hi.y * inv.y;
        vec2 p = R.xz * up - (lo.xz + hi.xz) * 0.5;
        vec2 g = abs(p - floor(p / 2.4 + 0.5) * 2.4) - 0.3;
        float d = max(g.x, g.y);
        float cover = (1.0 - smoothstep(-soft, soft, d)) * 0.7 / (0.7 + soft * soft * 6.0);
        float inside = up <= min(t3.x, t3.z) * 1.02 ? 1.0 : 0.0;
        c += vec3(1.0, 0.95, 0.86) * 7.0 * cover * inside;
        c += vec3(1.0, 0.95, 0.86) * 0.15 * rough * R.y; // very rough: just "bright above"
    }
    // The window side: 1.4 m wide, 0.9 to 2.2 m up, on the +X wall.
    if (R.x > 0.0) {
        vec3 w = R * (max(hi.x, 0.02) * inv.x);
        vec2 g = abs(vec2(w.z - (lo.z + hi.z) * 0.5, w.y - lo.y - 1.55)) - vec2(0.7, 0.65);
        float d = max(g.x, g.y);
        float bars = smoothstep(0.015, 0.03 + soft, abs(w.z - (lo.z + hi.z) * 0.5));
        c += vec3(0.78, 0.88, 1.0) * 2.6 * (1.0 - smoothstep(-soft, soft, d)) * mix(bars, 1.0, clamp(rough * 2.0, 0.0, 1.0)) / (1.0 + soft * soft * 3.0);
    }
    return c;
}

// Weathering (look step 10): one tileable set of masks baked in Blender
// (tools/blender/bake_grime.py): R rain streaks, G stains, B grit.
vec3 grimeMasks(vec2 uv) { return texture(uArmMaps, vec3(uv, uGrime.x)).rgb; }

// Outside walls: dirt washed down in streaks, soot stains, grit, and the
// grime splashed up from the street along the bottom metre.
float wallGrime(vec3 P, float across, float amount)
{
    if (uGrime.x < 0.0 || amount <= 0.0) return 0.0;
    vec3 big = grimeMasks(vec2(across, P.y) / 11.0);
    vec3 str = grimeMasks(vec2(across / 14.0, P.y / 30.0 + 0.37));
    vec3 fine = grimeMasks(vec2(across, P.y) / 1.9);
    float splash = P.y > -0.5 ? (1.0 - smoothstep(0.1, 1.3, P.y + big.g * 0.4)) * (0.55 + 0.45 * fine.g) : 0.0;
    // Thresholded, so most of a wall stays clean and the dirt gathers in places
    // (a uniform darkening would just be undone by auto exposure).
    float stain = smoothstep(0.42, 0.85, big.g);
)GLSL" +
R"GLSL(    float streak = smoothstep(0.18, 0.6, str.r) * (0.35 + 0.65 * smoothstep(0.25, 0.6, big.g));
    float g = amount * (0.55 * stain + 0.9 * streak) + splash * 0.9 + smoothstep(0.4, 1.0, fine.b) * 0.3;
    return clamp(g * 2.2 * uGrime.y, 0.0, 0.9);
}

// Pavement: broad stains and grit (the decals add the oil and cracks).
float groundGrime(vec3 P)
{
    if (uGrime.x < 0.0) return 0.0;
    vec3 big = grimeMasks(P.xz / 13.0);
    vec3 fine = grimeMasks(P.xz / 2.3 + 0.5);
    return clamp((0.5 * smoothstep(0.45, 0.9, big.g) + 0.3 * smoothstep(0.3, 1.0, fine.b)) * 1.6 * uGrime.y, 0.0, 0.6);
}

void applyGrime(inout vec3 albedo, inout float roughness, float g)
{
    albedo *= mix(vec3(1.0), vec3(0.26, 0.23, 0.19), g);
    roughness = mix(roughness, 0.95, g * 0.35);
}

// Slope of a smooth noise field (for water waves).
vec2 waveGrad(vec2 p)
{
    const float e = 0.35;
    return vec2(valueNoise(p + vec2(e, 0.0)) - valueNoise(p - vec2(e, 0.0)),
                valueNoise(p + vec2(0.0, e)) - valueNoise(p - vec2(0.0, e))) / (2.0 * e);
}

// Lake ice (winter S5): how close p is to a crack between the ice's plates
// (cells of a jittered grid `scale` metres across; 0 on the crack).
float iceCrack(vec2 p, float scale)
{
    vec2 g = p / scale;
    vec2 c = floor(g);
    float f1 = 9.0, f2 = 9.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            vec2 o = c + vec2(float(i), float(j));
            vec2 pt = o + vec2(hash12(o), hash12(o + 17.3)) * 0.9 + 0.05;
            float d = length(g - pt);
            if (d < f1) { f2 = f1; f1 = d; } else if (d < f2) { f2 = d; }
        }
    return (f2 - f1) * scale;
}

// One texture set sampled at world-space coordinates (metres).
void sampleSet(int layer, vec2 uvMetres, out vec3 albedo, out vec2 nxy, out vec3 arm)
{
    vec4 lp = uLayers[layer];
    vec3 tc = vec3(uvMetres * lp.x, float(layer));
    albedo = texture(uAlbedoMaps, tc).rgb;
    nxy = (texture(uNormalMaps, tc).xy * 2.0 - 1.0) * lp.y;
    arm = texture(uArmMaps, tc).rgb;
    arm.g *= lp.z;
}

void main()
{
    // Logarithmic depth: the window's 24-bit depth buffer can't tell the
    // shore from the sea a few kilometres away with ordinary depth, so store
    // log(distance) instead (good to a centimetre at 10 km). Written first:
    // every path through the shader must set it.
    gl_FragDepth = log2(max(1.0 + vClipW, 1e-6)) * (1.0 / log2(1.0 + 20000.0));
    gShadowDx = dFdx(vLightSpacePos.xyz / vLightSpacePos.w * 0.5);
    gShadowDy = dFdy(vLightSpacePos.xyz / vLightSpacePos.w * 0.5);

    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    // Which way the texture's v runs across the surface (hair strands run along it).
    vec3 strandT;
    {
        vec3 dp1 = dFdx(vWorldPos), dp2 = dFdy(vWorldPos);
        vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
        strandT = cross(dp2, N) * du1.y + cross(N, dp1) * du2.y;
        if (vMaterial == 27) // fur: the hair lies along u, not v
            strandT = cross(dp2, N) * du1.x + cross(N, dp1) * du2.x;
    }
    // A strand of hair (HairStrands.h): its direction came as the normal; the
    // surface is the round fibre seen side on (uv.x runs across it, -1..1).
    bool strandRibbon = vStrand > -0.5;
    float strandShade = 1.0; // how far down in the hair this strand lies (light reaches the ones on top)
    if (strandRibbon) {
        strandT = N;
        vec3 B = cross(strandT, V);
        B = dot(B, B) > 1e-10 ? normalize(B) : vec3(0.0, 1.0, 0.0);
        vec3 front = cross(B, strandT);
        float s = clamp(vUV.x, -1.0, 1.0);
        N = normalize(front * sqrt(1.0 - s * s) + B * s);
        // No hair runs dead straight: each strand tilts its own way and waves a
        // little along its length, which spreads the glint into a broken band
        // of sparkle instead of one stripe (or none, on straight hanging hair).
        float strandOwn = fract(sin(dot(vRawColor, vec3(127.1, 311.7, 74.7))) * 43758.5453);
        // A lock (groomScalp gives its strands one colour, give or take less than a 64th) shades mostly as one, each strand a little its own way.
        float lockOwn = fract(sin(dot(floor(vRawColor * 64.0), vec3(127.1, 311.7, 74.7))) * 43758.5453);
        float own = mix(lockOwn, strandOwn, 0.35);
        // Hair shades itself: most strands lie under others and see little of the sun or the sky, so a head of
        // dark hair is dark strands with lit ones on top, not one even sheet (that read as a grey felt cap).
        strandShade = own * (0.84 + 0.16 * sin(vUV.y * 3.0 + strandOwn * 31.0)); // (varies slowly along each strand, and from strand to strand inside a lock: a faster swing lit each short hair at the crown as its own dash) // 0 deep in, 1 on top (made a shade below)
        // Only a little, and slowly along it: neighbours tilting their own ways, waved every few mm, broke the glint into
        // single bright pixels (a white sparkle over the crown that DLSS shimmers); now it runs along the locks.
        strandT = normalize(strandT + front * ((own - 0.5) * 0.16 + 0.05 * sin(vUV.y * 5.0 + own * 40.0)));
    }
    vec3 L = normalize(uSunDir);
    vec3 P = vWorldPos;
    // Horizon meshes (distant land) step aside where the detailed world is loaded.
    bool horizon = (int(max(vDrawParams.w, 0.0) + 0.5) & 16) != 0;
    if (horizon && vDrawParams.x > 0.0 && length(uCameraPos - P) < vDrawParams.x) discard;
    // A window with a real room behind it (interiors/: room code + 8): close up
    // the glass steps aside and you see the room itself; further off the
    // shader's room stands in for it.
    float windowSeed = vRawColor.r;
    if (vMaterial == MAT_WINDOW && windowSeed >= 8.0) {
        if (length(uCameraPos - P) < 105.0) discard;
        windowSeed -= 8.0;
    }
    if (vFade != 0.0) {
        // 4x4 ordered dither: the copy fading in takes the pixels under t, the one fading out the rest.
        ivec2 q = ivec2(gl_FragCoord.xy) & 3;
        int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
        float b = (float(bayer[q.y * 4 + q.x]) + 0.5) / 16.0;
        if (vFade > 0.0 ? b >= vFade : b < -vFade) discard;
    }
    bool grassDraw = (int(max(vDrawParams.w, 0.0) + 0.5) & 128) != 0;
    // Wild grass (params.w flag 128) thins out with distance instead of ending in a line.
    if (grassDraw &&
        hash12(floor(gl_FragCoord.xy)) < smoothstep(40.0, 62.0, length(uCameraPos - P))) discard;
    // See-through glass (params.w flag 32): drawn last, blended over what is behind it.
    bool pane = (int(max(vDrawParams.w, 0.0) + 0.5) & 32) != 0;
    float paneAlpha = 1.0;
    // Fur: the undercoat, or a shell showing only the hairs that reach its height.
    bool fur = vMaterial == MAT_FUR;
    float furH = 0.0, furShade = 1.0, furTone = 1.0;
    if (fur) {
        furH = (int(max(vDrawParams.w, 0.0) + 0.5) & 8192) != 0 ? clamp(vDrawParams.x, 0.0, 1.0) : 0.0;
        // Each pixel tests a slightly different height (z = the gap between shells), so the
        // layers' edges blur into one another under temporal AA instead of showing as terraces.
        float furTest = furH > 0.0 ? max(furH + (hash12(gl_FragCoord.xy + fract(uTime * 7.3) * 61.0) - 0.5) * 2.0 * vDrawParams.z, 0.001) : 0.0;
        float cov = furCoverage(vUV, max(float(-vLayer - 1), 0.0) * 0.001, furTest, uWetness, length(uCameraPos - P),
                                furShade, furTone);
        if (cov < 0.5) discard;
    }

    vec3 albedo = vAlbedo;
    float roughness = 0.75;
    float metal = 0.0;
    float f0s = 0.04;
    float mirror = 0.0;
    float eyeOcc = 1.0; // an eye: how much of the sky its brow and lids leave the cornea
    float paintFlake = 0.0; // car paint: how metallic its flake (glints in the sun, below)
    vec3 emissive = vec3(0.0);
    float texAO = 1.0;
    vec3 gemBody = vec3(0.0); // gems: body colour; zero for everything else
    float gemIor = 1.55, gemClear = 0.0;
    vec3 gemNf = N;
    bool wall = abs(N.y) < 0.5;
    float across = abs(N.x) > 0.5 ? P.z : P.x;
    float wet = uWetness * (wall ? 0.35 : 1.0);
    // Characters carry their own wetness (soaked by rain where it hits them, sweat,
    // fresh blood, a swim), in place of the street's.
    bool ownWet = vOwnWet > 0.001;
    if (ownWet) wet = clamp((vOwnWet - 0.002) / 0.998, 0.0, 1.0);
    else if (vMaterial == MAT_INTERIOR || any(greaterThan(indoorLight(P), vec3(0.0)))) wet = 0.0; // the rain stays outside
    // Tattoo ink sits in the skin: lit as skin.
    bool skinLit = vMaterial == MAT_SKIN || (vMaterial == MAT_DECAL && ownWet);

    bool textured = vLayer >= 0 && uTexturesLoaded != 0 && vMaterial != MAT_TERRAIN && vMaterial != MAT_ROCK;
    vec3 Ngeo = N; // before the normal map: skin's red light scatters past the fine bumps
    bool leaves = vMaterial == MAT_LEAVES;
    bool strands = vMaterial == MAT_STRANDS;
    // Skin detail (HF1): a pack's skin reads its detail layer (the next layer):
    // wrinkle normals that show only where the face bunches up (Jimenez et al.,
    // "Practical and Realistic Facial Wrinkles Animation"), blood under the skin
    // (flushed folds, pale stretched skin, effort and anger), how thin it is
    // (light through ears and nostrils) and its cavities (no shine in pores).
    bool skinDetail = textured && vMaterial == MAT_SKIN && vSkinDetail.x > -5.0 && vLayer + 1 < 256;
    float skinThin = 0.0, skinCavity = 1.0, skinFold = 1.0;
    // A car cabin's trim (one-off car packs: plain, uv.y -1 inside, uv.x the trim code 1-7; the game gives codes
    // 1-6 a scan's layer, game/src/Surfaces.h CarTrim). Its uv carries codes, not coordinates: the scan is laid on
    // in the car's own frame from the three sides, blended by which way the surface faces, so it stays put on the
    // seat as the car drives. The colour stays the car's own (deep reds, stone greys): the scan gives only its
    // light and dark (grain, creases, nap, pile) against its own average, its bumps and its uneven shine.
    bool carTrim = vMaterial == MAT_PLAIN && abs(vUV.y + 1.0) < 2e-3 && vUV.x > 0.5 && vUV.x < 11.5 &&
                   abs(vUV.x - floor(vUV.x + 0.5)) < 2e-3;
    bool carpetPile = carTrim && abs(vUV.x - 4.0) < 2e-3;
    if (textured && carTrim && !carpetPile) {
        vec4 lp = uLayers[vLayer];
        vec3 Lp = vLocalPos * lp.x;
        vec3 dLx = dFdx(Lp), dLy = dFdy(Lp);
        // which way the surface faces, from its smooth normal: the face normal from the derivatives is flat per triangle,
        // so on a seat's long thin strips each strip blended the three planes its own way and the hide read as brushed
        // streaks along them (round 10)
        vec3 nl = vObjNormal;
        vec3 w = pow(abs(nl) / max(length(nl), 1e-12), vec3(4.0));
        w /= max(w.x + w.y + w.z, 1e-6);
        float layerF = float(vLayer);
        float meanL = max(dot(textureLod(uAlbedoMaps, vec3(0.5, 0.5, layerF), 14.0).rgb, vec3(0.2126, 0.7152, 0.0722)), 0.02);
        float detail = 0.0;
        vec3 arm = vec3(0.0), Nt = vec3(0.0);
        // within arm's reach the grain stands out more (round 9: at 50-80 cm the hide read smooth); its mips keep it
        // from shimmering further off
        float nearK = 1.0 - smoothstep(0.9, 2.5, length(uCameraPos - P));
        for (int a = 0; a < 3; ++a) {
            float wa = a == 0 ? w.x : a == 1 ? w.y : w.z;
            vec2 tuv = a == 0 ? Lp.zy : a == 1 ? Lp.xz : Lp.xy;
            vec2 gx = a == 0 ? dLx.zy : a == 1 ? dLx.xz : dLx.xy;
            vec2 gy = a == 0 ? dLy.zy : a == 1 ? dLy.xz : dLy.xy;
            vec3 tc = vec3(tuv, layerF);
            detail += wa * dot(textureGrad(uAlbedoMaps, tc, gx, gy).rgb, vec3(0.2126, 0.7152, 0.0722));
            vec2 nxy = (textureGrad(uNormalMaps, tc, gx, gy).xy * 2.0 - 1.0) * lp.y * (1.0 + 0.5 * nearK);
            vec3 tn = normalize(vec3(nxy, 1.0)); // (scaled up, a unit z would clip: steep grain went flat and streaky)
            Nt += wa * perturbNormal(N, P, tuv, tn);
            arm += wa * textureGrad(uArmMaps, tc, gx, gy).rgb;
        }
)GLSL" +
R"GLSL(        albedo *= clamp(1.0 + (1.6 + 0.8 * nearK) * (detail / meanL - 1.0), 0.35, 1.8); // the scans are evenly lit: their grain a little stronger
        N = normalize(Nt);
        if (abs(vUV.x - 3.0) > 0.5 && abs(vUV.x - 6.0) > 0.5) {
            // Fine creases where the hide has been sat in and bent: thin ridged lines a few centimetres long running
            // every which way, in the bump and a shade darker in their folds; gone past a couple of metres.
            float cf = 1.0 - smoothstep(1.2, 2.8, length(uCameraPos - P));
            // (no direction to them: stretched noise read as brushed streaks, round 10)
            float r1_ = 1.0 - abs(2.0 * valueNoise3(vLocalPos * 70.0) - 1.0);
            float r2_ = 1.0 - abs(2.0 * valueNoise3(vLocalPos * 125.0 + 7.3) - 1.0);
            float cr = max(pow(r1_, 10.0), pow(r2_, 12.0)) * smoothstep(0.55, 0.85, valueNoise3(vLocalPos * 5.0));
            // and the hide's own pebble, round and even, a millimetre across, within arm's reach
            float pebL = 1.0 - abs(2.0 * valueNoise3(vLocalPos * 1100.0) - 1.0);
            float hc = cr * 0.00022 * cf + pebL * 0.00005 * nearK;
            vec3 cpx = dFdx(P), cpy = dFdy(P);
            vec3 q1 = cross(cpy, N), q2 = cross(N, cpx);
            float cdet = dot(cpx, q1);
            if (abs(cdet) > 1e-14)
                N = normalize(abs(cdet) * N - sign(cdet) * (dFdx(hc) * q1 + dFdy(hc) * q2));
            albedo *= 1.0 - 0.08 * cr * cf;
        }
        texAO = mix(1.0, arm.r, 0.8);
        roughness = clamp(arm.g * lp.z, 0.0, 1.0) * (0.80 + 0.32 * valueNoise3(vLocalPos * 4.0)); // rubbed a little shinier in patches
        // hand polish: the code's fraction (0-0.0018) says how much hands have worn it there (a wheel's rim at ten to two):
        // smoother, a touch darker, shinier
        float handWear = clamp((vUV.x - floor(vUV.x + 0.5)) / 0.0018, 0.0, 1.0);
        roughness *= 1.0 - 0.6 * handWear;
        albedo *= 1.0 - 0.18 * handWear;
        metal = 0.0;
        textured = false; // done here
    } else if (carpetPile) {
        // Car carpet: a dense, even cut pile (not the scan's dirty floor rug, which read as asphalt from the door):
        // tufts a millimetre or two across in a soft bump, a faint lighter and darker nap where it's been brushed
        // different ways, fully matt, and the pile's tips catching the light at a grazing angle. The tufts fade out
        // past a couple of metres, leaving the even nap. Same in Direct3D 12.
        float dist = length(uCameraPos - P);
        float fade = 1.0 - smoothstep(0.8, 2.5, dist);
        float tuft = valueNoise3(vLocalPos * 650.0) * 0.6 + valueNoise3(vLocalPos * 1500.0) * 0.4;
        float nap = valueNoise3(vLocalPos * 11.0) * 0.6 + valueNoise3(vLocalPos * 37.0) * 0.4;
        float h = tuft * 0.00025 * fade;
        vec3 dpx = dFdx(P), dpy = dFdy(P);
        vec3 r1 = cross(dpy, N), r2 = cross(N, dpx);
        float det = dot(dpx, r1);
        vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
        if (abs(det) > 1e-14)
            N = normalize(abs(det) * N - g);
        float graze = 1.0 - clamp(abs(dot(N, normalize(uCameraPos - P))), 0.0, 1.0);
        albedo *= (0.95 + 0.10 * (nap - 0.5)) * (1.0 + 0.08 * (tuft - 0.5) * fade) * (1.0 + 0.30 * graze * graze);
        roughness = 0.97;
        metal = 0.0;
        texAO = 0.92 + 0.08 * tuft;
    } else if (carTrim && abs(vUV.x - 7.0) < 2e-3) {
        // Hard moulded plastic (dash lowers, kick panels, console sides): a fine stipple a tenth of a millimetre
        // deep (a bump on the true surface), matt with a faint uneven sheen; gone past a couple of metres.
        float fade = 1.0 - smoothstep(1.2, 3.0, length(uCameraPos - P));
        float h = (valueNoise3(vLocalPos * 900.0) * 0.7 + valueNoise3(vLocalPos * 260.0) * 0.3) * 0.00012 * fade;
        vec3 dpx = dFdx(P), dpy = dFdy(P);
        vec3 r1 = cross(dpy, N), r2 = cross(N, dpx);
        float det = dot(dpx, r1);
        vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
        if (abs(det) > 1e-14)
            N = normalize(abs(det) * N - g);
        roughness = 0.62 + 0.1 * valueNoise3(vLocalPos * 31.0);
            // scuffed by shoes low down (kick panels, sills, seat bases): paler, smoother scrapes
        float scuff = smoothstep(0.50, 0.30, vLocalPos.y) * smoothstep(0.55, 0.85, valueNoise3(vLocalPos * vec3(26.0, 7.0, 26.0)) * 0.7 + valueNoise3(vLocalPos * 140.0) * 0.3);
        albedo *= 1.0 + 0.45 * scuff;
        roughness -= 0.2 * scuff;
        // a little dust settled on the ledges that face up (the console's flats, the dash's lower shelf), thicker in
        // drifts, never on the panels that face the seats
        float dustUp = smoothstep(0.55, 0.92, normalize(vObjNormal).y);
        float dust = dustUp * (0.15 + 0.6 * smoothstep(0.45, 0.80, valueNoise3(vLocalPos * 9.0)));
        albedo = mix(albedo, vec3(0.20, 0.19, 0.17), 0.35 * dust);
        roughness = mix(roughness, 0.92, 0.5 * dust);
    } else if (carTrim && abs(vUV.x - 8.0) < 2e-3) {
        // Soft-touch (padded dash tops, knee pads, door tops): a pebbled grain half a millimetre across, like a
        // moulded skin over foam, a softer sheen than hard plastic that varies a little across the panel; the grain
        // fades out past a couple of metres (no shimmer at road distance).
        float fade = 1.0 - smoothstep(1.0, 2.6, length(uCameraPos - P));
        float pa = valueNoise3(vLocalPos * 1400.0), pb = valueNoise3(vLocalPos * 420.0);
        float peb = 1.0 - abs(2.0 * pa - 1.0);
        float h = (peb * 0.65 + pb * 0.35) * 0.00009 * fade;
        vec3 dpx = dFdx(P), dpy = dFdy(P);
        vec3 r1 = cross(dpy, N), r2 = cross(N, dpx);
        float det = dot(dpx, r1);
        vec3 g = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
        if (abs(det) > 1e-14)
            N = normalize(abs(det) * N - g);
        albedo *= 1.0 + 0.05 * (pb - 0.5) * fade;
        roughness = 0.74 + 0.08 * valueNoise3(vLocalPos * 23.0);
        metal = 0.0;
    } else if (carTrim && abs(vUV.x - 9.0) < 2e-3) {
        // Brushed aluminium trim (dash and door strips, pedal faces, spokes): fine lines along the car's width,
        // their light and dark streaks in the colour and the shine; the lines blend into an even satin once they
        // get finer than a pixel.
        float fine = 1.0 - smoothstep(0.25, 1.0, length(fwidth(vLocalPos)) * 1800.0);
        float st = valueNoise3(vLocalPos * vec3(7.0, 1800.0, 1800.0)) * 0.6 + valueNoise3(vLocalPos * vec3(2.0, 520.0, 520.0)) * 0.4;
        albedo *= 1.0 + 0.16 * (st - 0.5) * fine;
        roughness = 0.30 + 0.10 * (st - 0.5) * fine;
        metal = 1.0;
    } else if (carTrim && abs(vUV.x - 10.0) < 2e-3) {
        // Perforated speaker grille: round holes 1.2 mm across on a 2 mm grid, laid on the plane the grille faces,
        // dark inside; they blend into an even grey once they get finer than a pixel.
        vec3 an = abs(cross(dFdx(vLocalPos), dFdy(vLocalPos))); // which way it faces in the car's own frame
        vec2 g2 = an.x > an.y && an.x > an.z ? vLocalPos.zy : an.y > an.z ? vLocalPos.xz : vLocalPos.xy;
        vec2 cell = fract(g2 * 500.0) - 0.5;
        float px = length(fwidth(g2)) * 500.0;
        float hole = (1.0 - smoothstep(0.30 - px, 0.30 + px, length(cell))) * (1.0 - smoothstep(0.3, 0.9, px));
        albedo *= mix(1.0 - 0.25 * smoothstep(0.3, 0.9, px), 0.15, hole);
        roughness = 0.6;
        metal = 0.0;
    } else if (carTrim && abs(vUV.x - 11.0) < 2e-3) {
        // Carbon fibre in its clear coat: a 2x2 twill of 3 mm tows laid on the plane the panel faces. Each tow is a
        // rounded bundle (lighter along its crown), the warp and the weft catch the light differently, the steps of
        // the twill run on the diagonal; it settles to an even dark grey once the tows are finer than a pixel.
        vec3 an = abs(normalize(vObjNormal));
        vec2 g2 = (an.x > an.y && an.x > an.z ? vLocalPos.zy : an.y > an.z ? vLocalPos.xz : vLocalPos.xy) / 0.003;
        vec2 cell = floor(g2), f = fract(g2);
        bool warp = mod(cell.x + cell.y, 4.0) < 2.0;
        float crown = sin(3.14159 * (warp ? f.y : f.x));
        float px = length(fwidth(g2));
        // Which way the warp's fibres run on screen (the cotangent frame of the weave's plane): a tow lying along
        // the view's line across the panel shines, one across it stays dark, and the checks swap as you move your
        // head (the "flip" that tells carbon from a grey print).
        vec3 cp1 = dFdx(P), cp2 = dFdy(P);
        vec2 cg1 = dFdx(g2), cg2 = dFdy(g2);
        vec3 Tw = cross(cp2, N) * cg1.x + cross(N, cp1) * cg2.x;
        vec3 Vp = V - N * dot(V, N);
        float along = dot(Tw, Tw) > 1e-20 && dot(Vp, Vp) > 1e-8 ? abs(dot(normalize(Tw), normalize(Vp))) : 0.5;
        float lit = warp ? along : 1.0 - along;
        float weave = mix(0.42, 1.0, lit) * (0.55 + 0.45 * crown);
        weave = mix(weave, 0.62, smoothstep(0.6, 1.4, px)); // (round 2: it went flat grey at arm's length)
        albedo *= 0.45 + 0.9 * weave;
        roughness = mix(0.06, 0.14, 1.0 - crown);
        metal = 0.0;
    }
    if (textured) {
        vec4 lp = uLayers[vLayer];
        vec2 tuv = vUV * lp.x;
        vec3 tc = vec3(tuv, float(vLayer));
        // Leaf, needle and grass cards: the cut-out is read first, and the gaps (about half of
        // every card) are dropped before their colour and normal are read: the forest's
        // costliest step. The slopes are taken before the cut, so the reads after it pick
        // the same mip, and the normal the same tilt, as before (a quad may lose pixels there).
        vec2 tdx = dFdx(tuv), tdy = dFdy(tuv);
        vec3 pdx = dFdx(P), pdy = dFdy(P);
        vec3 arm = texture(uArmMaps, tc).rgb;
        if (leaves && arm.r < 0.5) discard;
        albedo *= textureGrad(uAlbedoMaps, tc, tdx, tdy).rgb; // sRGB texture: already linear
        vec2 nxy = (textureGrad(uNormalMaps, tc, tdx, tdy).xy * 2.0 - 1.0) * lp.y;
        if (skinDetail) {
            vec3 dc = vec3(tuv, float(vLayer + 1));
            vec3 dm = texture(uAlbedoMaps, dc).rgb; // r blood, g thin, b cavity (stored gamma-encoded: reads back linear)
            vec2 wn = texture(uNormalMaps, dc).xy * 2.0 - 1.0;
            float strain = vSkinDetail.x;
            float crease = smoothstep(0.03, 0.45, strain);
            float smooth_ = clamp(-strain, 0.0, 1.0);
            nxy = nxy * (1.0 - 0.45 * smooth_) + wn * crease; // stretched skin: pores and lines pulled flatter
            float vasc = dm.r;
            float flushed = vasc * clamp(0.15 * max(strain, 0.0) + 0.65 * vSkinDetail.y, 0.0, 1.0);
            float pale = vasc * smooth_ * 0.7;
            albedo *= mix(vec3(1.0), vec3(1.10, 0.90, 0.91), flushed);  // haemoglobin: more red, less green and blue
            albedo *= mix(vec3(1.0), vec3(0.97, 1.02, 1.03) * 1.05, pale); // blood pushed out: lighter, less red
            skinThin = dm.g;
            float fold = texture(uArmMaps, dc).r; // detail ARM red: 1 open skin, 0 deepest part of a fold
            skinFold = mix(1.0, fold, 0.35 * crease); // a fold shades its own crease (grey: ambient only, see ao3)
            skinCavity = mix(1.0, dm.b, 0.85) * (1.0 - 0.5 * crease * (1.0 - dm.b)) * skinFold;
        }
        vec3 tn = vec3(nxy, sqrt(clamp(1.0 - dot(nxy, nxy), 0.0, 1.0)));
        N = perturbNormalD(N, pdx, pdy, tdx, tdy, tn);
        texAO = mix(1.0, arm.r, 0.8);
        roughness = clamp(arm.g * lp.z, 0.0, 1.0);
        metal = clamp(arm.b * lp.w, 0.0, 1.0);
        if (leaves || strands) {
            // The gaps between the leaves (or strands). Hair (cards, lashes,
            // brows): an anti-aliased alpha test (Golus 2017). Coverage is
            // boosted as the texture shrinks (else thin strands vanish in the
            // mips), then sharpened to a one-pixel edge, and only that edge is
)GLSL" +
R"GLSL(            // dithered (temporal AA blends it). The old wide dither band broke
            // thin lashes and brow hairs into speckles up close.
            if (strands) {
                vec2 ts = vec2(textureSize(uArmMaps, 0).xy);
                vec2 du = dFdx(tuv) * ts, dv = dFdy(tuv) * ts;
                float lod = max(0.5 * log2(max(max(dot(du, du), dot(dv, dv)), 1e-8)), 0.0);
                // A lash or brow hair is narrower than a pixel up close: thicken each
                // strand with its own blurred coverage (a mip up), so
                // the row reads as hairs in a soft band rather than scattered dots.
                float soft = texture(uArmMaps, tc, 1.0).r;
                float a = max(arm.r, soft * 1.15) * (1.0 + 0.25 * lod);
                float cov = clamp((a - 0.5) / max(fwidth(a), 1e-4) + 0.5, 0.0, 1.0);
                if (cov <= 0.02 + 0.96 * hash12(gl_FragCoord.xy + fract(uTime * 13.7) * 97.0)) discard;
            }
            texAO = 1.0;
        }
        if (vMaterial == MAT_DECAL) {
            // Soft edges: dithered against how much shows (temporal AA smooths it), fading far off.
            float show = arm.r * (1.0 - smoothstep(80.0, 120.0, length(uCameraPos - P)));
            // Filled in (snow tracks): the whole part of u, 0..15 sixteenths (the atlas wraps).
            show *= 1.0 - clamp(floor(vUV.x) / 16.0, 0.0, 1.0);
            if (show <= hash12(gl_FragCoord.xy + fract(uTime * 13.7) * 97.0) * 0.98 + 0.01) discard;
            texAO = 1.0;
        }
    }

    if (vMaterial == MAT_FACADE && wall) {
        // Each building its own rhythm (picked from its colour): storey height,
        // bay width, and punched, tall or ribbon windows.
        float sty = hash12(floor(vRawColor.rg * 255.0 + 0.5) + floor(vRawColor.b * 255.0 + 0.5) * 0.37);
        float floorH = mix(3.2, 4.0, fract(sty * 7.13));
        float bayW = fract(sty * 3.71) < 0.3 ? 1.7 : mix(2.6, 3.8, fract(sty * 11.3));
        float wx0 = 0.14, wx1 = 0.86, wy0 = 0.24, wy1 = 0.88;
        if (sty > 0.78) { wx0 = 0.02; wx1 = 0.98; wy0 = 0.3; wy1 = 0.82; }      // ribbon windows
        else if (sty < 0.25) { wx0 = 0.2; wx1 = 0.8; wy0 = 0.14; wy1 = 0.92; } // tall, narrow
        vec2 cell = vec2(across / bayW, P.y / floorH);
        vec2 f = fract(cell);
        vec2 id = floor(cell);
        bool storefront = P.y < 4.2;
        bool window = storefront
            ? (f.x > 0.06 && f.x < 0.94 && P.y > 0.55 && P.y < 3.5)
            : (f.x > wx0 && f.x < wx1 && f.y > wy0 && f.y < wy1);
        if (!storefront && f.y < 0.05) albedo *= 0.72;
        vec3 wallColor = textured ? albedo : albedo * (0.92 + 0.16 * valueNoise(vec2(across, P.y) * 1.7));
        {
            // Each building weathered its own amount; dirt runs down from every sill.
            float g = wallGrime(P, across, mix(0.3, 1.0, fract(sty * 5.71)));
            if (!storefront && uGrime.x >= 0.0) {
                float under = smoothstep(wx0 - 0.02, wx0 + 0.06, f.x) * (1.0 - smoothstep(wx1 - 0.06, wx1 + 0.02, f.x));
                float drip = grimeMasks(vec2(across / 6.0, P.y / 12.0 + 0.11)).r;
                g = max(g, under * step(f.y, wy0) * (f.y / max(wy0, 0.01)) * drip * 1.1 * uGrime.y);
            }
            float r = roughness;
            applyGrime(wallColor, r, g);
            roughness = r;
        }
        float rnd = hash12(id + vec2(N.x * 7.0, N.z * 13.0));
        vec3 glassColor = mix(vec3(0.025, 0.035, 0.05), vec3(0.07, 0.06, 0.05), rnd);
        vec2 fw = fwidth(cell);
        float detail = 1.0 - smoothstep(0.25, 0.6, max(fw.x, fw.y));
        // The glass sits 22 cm back in the wall: seen at an angle, each opening
        // shows its reveal (lit by the sun as its own little surface), with a
        // stone sill below, a mullion down the middle and some blinds drawn.
        bool glass = window;
        if (!storefront && window && detail > 0.01) {
            vec3 T = abs(N.x) > 0.5 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
            float vn = max(abs(dot(V, N)), 0.25);
            vec2 g = f - vec2(dot(V, T) / bayW, V.y / floorH) * (0.22 / vn);
            glass = g.x > wx0 && g.x < wx1 && g.y > wy0 && g.y < wy1;
            if (!glass && detail > 0.5) {
                vec3 Nr = g.x <= wx0 ? T : (g.x >= wx1 ? -T : (g.y <= wy0 ? vec3(0.0, 1.0, 0.0) : vec3(0.0, -1.0, 0.0)));
                N = Nr;
                wallColor *= 0.85;
            } else if (glass) {
                float blinds = step(0.55, fract(rnd * 91.7)) * fract(rnd * 53.3) * 0.64;
                if (g.y > wy1 - (wy1 - wy0) * blinds)
                    glassColor = vec3(0.42, 0.40, 0.37) * (0.8 + 0.4 * fract(rnd * 17.1));
                if (abs(g.x - 0.5) < 0.012)
                    glassColor = vec3(0.06);
            }
        }
        if (!storefront && !window && f.y > wy0 - 0.05 && f.y <= wy0 && f.x > wx0 - 0.03 && f.x < wx1 + 0.03)
            wallColor = mix(wallColor, vec3(0.62, 0.6, 0.55), 0.6 * detail); // the sill
        // Past where single windows hold, the openings' real share of each pixel (rows and floors
        // stay as stripes while they're a couple of pixels apart), never a flat 35% wash.
        float cover = storefront ? 0.6 : pulseCover(cell.x, fw.x, wx0, wx1) * pulseCover(cell.y, fw.y, wy0, wy1);
        float w = mix(cover, glass ? 1.0 : 0.0, detail);
        albedo = mix(wallColor, glassColor, w);
        roughness = mix(textured ? roughness : 0.85, 0.06, w);
        metal *= 1.0 - w;
        mirror = w * (0.2 + 0.35 * fract(rnd * 7.31)); // some panes catch the sky, some show the room
        vec4 wl = windowLight(sty + round(N.x) * 0.37 + round(N.z) * 0.73, id, uNightLights, uTime);
        vec3 lamp = wl.rgb;
        if (storefront) lamp = window ? vec3(1.0, 0.78, 0.55) * mix(0.15, 1.0, uNightLights) : vec3(0.0);
        else lamp *= mix(cover, window ? 1.0 : 0.0, detail); // far away: lit by how much of the pixel is window
        emissive = lamp * mix(0.05, 0.45, uNightLights);
        emissive += vec3(1.0, 0.8, 0.6) * w * (1.0 - detail) * uNightLights * 0.1; // far away: the average glow
    } else if (vMaterial == MAT_WINDOW) {
        float lit;
        vec3 room = fakeRoom(P, V, N, vUV, windowSeed, max(vRawColor.gb * 4.0, vec2(0.2)), uNightLights, lit);
        albedo = vec3(0.02, 0.025, 0.03);
        roughness = 0.04;
        mirror = 0.85;
        float F = 0.04 + 0.96 * pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 5.0);
        emissive = room * (1.0 - F * 0.6);
        textured = false;
    } else if (vMaterial == MAT_GLASS && wall && !pane) {
        // Curtain wall: box-filtered frame lines and, past a pixel an office, the offices'
        // average glow (same as the Direct3D 12 shader).
        vec2 gc = vec2(across / 1.6, P.y / 3.4);
        vec2 fw = fwidth(gc);
        float cx = pulseCover(gc.x, fw.x, 0.0, 0.05), cy = pulseCover(gc.y, fw.y, 0.0, 0.04);
        float frame = 1.0 - (1.0 - cx) * (1.0 - cy);
        albedo = mix(vAlbedo * 0.25, vec3(0.12), frame);
        roughness = mix(0.03, 0.4, frame);
        mirror = 1.0 - frame;
        float tower = hash12(floor(vAlbedo.rg * 255.0 + 0.5) + round(N.xz) * 5.0) * 0.068 + 0.119; // x 5.31 lands in (0.63, 0.99): glass towers are offices
        vec2 lc = vec2(across / 4.8, P.y / 3.4);
        vec4 wl = windowLight(tower, floor(lc), uNightLights, uTime);
        vec2 lfw = fwidth(lc);
        float tiny = smoothstep(0.5, 1.5, max(lfw.x, lfw.y));
        float occ = mix(0.75, 0.32, uNightLights) * mix(0.7, 1.3, fract(tower * 9.73)) * 0.9 + 0.06 * step(0.5, uNightLights);
        vec3 avgLit = min(occ, 1.0) * 0.675 * vec3(0.88, 0.90, 0.92);
        emissive = mix(wl.rgb, avgLit, tiny) * uNightLights * 0.2 * (1.0 - frame);
    } else if (vMaterial == MAT_SIGN) {
        // Shop signs: printed, and lit from inside after dark.
        emissive = albedo * mix(0.3, 2.4, uNightLights);
        roughness = 0.3;
    } else if (vMaterial == MAT_WATER && (int(max(vDrawParams.w, 0.0) + 0.5) & 16384) != 0) {
        // Flood water (storm damage SD4): shallow, brown with silt and running. Colour r
        // = silt (0 clear .. 1 thick brown), g = depth (m, to 1); uv = the flow (m/s).
        float silt = clamp(vRawColor.r, 0.0, 1.0);
        float deep = clamp(vRawColor.g, 0.0, 1.0);
        vec2 flow = vUV;
        float spd = length(flow);
        float d = length(uCameraPos - P);
        float fade = 1.0 / (1.0 + d * 0.012);
        // Ripples carried along by the current: two copies a half cycle apart, each
        // dragged downstream and faded out before it has gone far (a flow map).
        float ph1 = fract(uTime * 0.35), ph2 = fract(uTime * 0.35 + 0.5);
        float w1 = 1.0 - abs(ph1 * 2.0 - 1.0);
        vec2 g1 = waveGrad(P.xz * 0.8 - flow * ph1 * 2.2);
        vec2 g2 = waveGrad(P.xz * 0.8 - flow * ph2 * 2.2 + 13.7);
        vec2 g = mix(g2, g1, w1) * (0.06 + 0.22 * min(spd, 2.5)) +
                 waveGrad(P.xz * 0.21 + vec2(uTime * 0.04, -uTime * 0.03)) * 0.05;
        // Standing waves and boils where it runs fast and deep.
        g += waveGrad(P.xz * 2.3 - flow * uTime * 0.6) * 0.12 * smoothstep(1.0, 3.0, spd) * fade;
        N = normalize(vec3(-g.x * fade, 1.0, -g.y * fade));
        // Floodwater is opaque with what it carries: a few cm reads dark (the wet road under
        // a skin of silt), from ~25 cm it's the khaki-brown of a river in spate.
        vec3 mud = mix(vec3(0.085, 0.075, 0.055), vec3(0.230, 0.170, 0.095), silt);
        albedo = mix(vec3(0.040, 0.037, 0.032), mud, smoothstep(0.03, 0.25, deep));
        // Foam and scum in streaks along the current (stretched with it), denser in fast water.
        vec2 dir = spd > 0.05 ? flow / spd : vec2(1.0, 0.0);
        vec2 fq = vec2(dot(P.xz, dir) - uTime * spd * 0.9, dot(P.xz, vec2(-dir.y, dir.x)));
        float streak = valueNoise(vec2(fq.x * 0.35, fq.y * 2.6)) * 0.65 + valueNoise(fq * vec2(1.3, 6.0)) * 0.35;
        float foam = smoothstep(0.62, 0.82, streak) * smoothstep(0.5, 2.2, spd) * (0.4 + 0.6 * silt);
        albedo = mix(albedo, vec3(0.42, 0.38, 0.31), foam * 0.8);
        roughness = mix(0.03 + 0.04 * min(spd, 2.0), 0.6, foam);
        metal = 0.0;
        f0s = 0.02;
        mirror = 0.45 * (1.0 - foam); // muddy water: the sky's glare at a low angle, not a lake's mirror
        textured = false;
    } else if (vMaterial == MAT_NEON) {
        // A neon tube (redline/Neon.h); see the Direct3D 12 shader.
        float code = vUV.x;
        bool paintedRun = mod(floor(code / 8.0), 2.0) > 0.5;
        bool coated = code >= 16.0;
        float widen = clamp(fract(vUV.y) / 0.999, 0.0, 1.0);
        float lvl = neonLevel(code, floor(vUV.y), uTime) * clamp(vDrawParams.x, 0.0, 1.0) * widen;
        vec3 glow = max(vRawColor, vec3(0.0));
        float peak = max(max(glow.r, glow.g), max(glow.b, 1e-3));
        float facing = clamp(dot(N, V), 0.0, 1.0);
        textured = false;
        if (paintedRun) {
            albedo = vec3(0.018, 0.018, 0.02);
            roughness = 0.5;
            emissive = glow * lvl * 0.08;
        } else {
            albedo = coated ? mix(vec3(0.12, 0.12, 0.115), glow / peak * 0.25, 0.2) : vec3(0.03, 0.03, 0.035);
            roughness = 0.06;
            mirror = coated ? 0.12 : 0.5;
            float profile = coated ? 0.8 + 0.3 * facing : 0.4 + 0.9 * facing * facing;
            emissive = (glow * profile + peak * 0.15 * pow(facing, 8.0)) * 4.0 * lvl;
        }
    } else if (vMaterial == MAT_WATER) {
        // The flat far water gives way to the moving wave patch round the camera
        // (troughs reach below the still level now the waves are real size).
        if (uWaveInfo.w > 0.5 && (int(max(vDrawParams.w, 0.0) + 0.5) & 512) == 0 && P.y < -0.9 &&
            length(P.xz - uCameraPos.xz) < 250.0)
            discard;
        // Three sets of moving ripples, calmer in the distance (where they would shimmer).
        float d = length(uCameraPos - P);
)GLSL" +
R"GLSL(        float fade = 1.0 / (1.0 + d * 0.006);
        vec2 q = P.xz;
        vec2 g = waveGrad(q * 0.045 + vec2(uTime * 0.021, uTime * 0.013)) * 0.9
               + waveGrad(q * 0.16 + vec2(-uTime * 0.05, uTime * 0.034)) * 0.45
               + waveGrad(q * 0.55 + vec2(uTime * 0.09, -uTime * 0.07)) * 0.25 * fade;
        vec3 ripple = vec3(-g.x * (0.08 + 0.3 * fade), 1.0, -g.y * (0.08 + 0.3 * fade));
        // The wind's waves underneath (look step 13), the ripples riding on them.
        vec3 wn;
        float crest, wake;
        lakeWaves(P.xz, uTime, 1.0 - smoothstep(60.0, 200.0, d), wn, crest, wake);
        float waveFade = 1.0 - smoothstep(300.0, 1500.0, d);
        wn = normalize(mix(vec3(0.0, 1.0, 0.0), wn, waveFade));
        N = normalize(wn + vec3(ripple.x, 0.0, ripple.z));
        // Rough water is churned full of bubbles and silt: lighter, greener.
        albedo = mix(vec3(0.010, 0.030, 0.040), vec3(0.030, 0.055, 0.050), uWaveLook.y);
        roughness = 0.05 + 0.1 * uWaveLook.y;
        metal = 0.0;
        f0s = 0.02;
        mirror = 1.0;
        // Whitecaps (water milestone 1): cover from the wind over the water (Monahan's law),
        // on the crests where the surface bunches up, broken up.
        float cover = uWaveLook.x;
        float top = 1.0 - clamp(cover * 3.0, 0.0, 0.55);
        float foam = smoothstep(top - 0.05, top + 0.2, crest) * min(cover * 25.0, 1.0) * waveFade *
                     smoothstep(0.45, 0.75, valueNoise(P.xz * 0.35 + vec2(uTime * 0.2, -uTime * 0.15)));
        // A boat's wake: white churned water along its track, breaking up as it spreads.
        // Dense white right behind the hull; further back it thins to a lace of streaks and
        // patches (two scales of noise, stretched a little along the drift) before it's gone.
        float lace = 0.6 * valueNoise(P.xz * 0.55 + vec2(uTime * 0.3, -uTime * 0.2)) +
                     0.4 * valueNoise(P.xz * vec2(2.1, 1.6) + vec2(-uTime * 0.25, uTime * 0.35));
        float churn = clamp(wake, 0.0, 1.0);
        foam = max(foam, smoothstep(1.1 - 0.75 * churn, 1.3 - 0.75 * churn, lace + 0.1 * churn) * (0.5 + 0.4 * churn) * waveFade);
        albedo = mix(albedo, vec3(0.75, 0.78, 0.78), foam);
        roughness = mix(roughness, 0.7, foam);
        mirror *= 1.0 - foam;
        // Seasons S12: the St. Patrick's green river. The parade Saturday morning
        // a few boats churn vegetable dye into the main stem and it turns an
        // opaque emerald, brightest that afternoon, swirled where the dye mixes,
        // paling over the next day as the river carries it out to the lake.
        if (uGreenRiver.x > 0.001) {
            vec2 sa = uGreenSeg.xy, sb = uGreenSeg.zw;
            vec2 sd = sb - sa;
            float st = clamp(dot(P.xz - sa, sd) / max(dot(sd, sd), 1.0), 0.0, 1.0);
            float sdist = length(P.xz - (sa + sd * st));
            float swirl = valueNoise(P.xz * 0.06 + vec2(uTime * 0.01, 0.0)) * 0.6 + valueNoise(P.xz * 0.25 - vec2(uTime * 0.03, 0.0)) * 0.4;
            float dye = uGreenRiver.x * (1.0 - smoothstep(uGreenRiver.y - 6.0, uGreenRiver.y + 4.0, sdist)) *
                        smoothstep(0.0, 0.08, st) * smoothstep(0.0, 0.08, 1.0 - st) * (0.75 + 0.35 * swirl);
            dye = clamp(dye, 0.0, 1.0);
            albedo = mix(albedo, mix(vec3(0.012, 0.19, 0.03), vec3(0.035, 0.32, 0.06), swirl), dye);
            mirror *= 1.0 - 0.45 * dye;
        }
        textured = false;
    } else if (vMaterial == MAT_ICE) {
        // Ice on the water (winter S5). Clear "black" ice: you look down through it
        // into the dark water, its frozen bubbles and the white planes of its cracks
        // catching the light; white ice (frozen pancakes, snow ice) mottled grey;
        // snow drifted over it in wind streaks; thawing ice grey, wet and pooled.
        float snowC = clamp(vRawColor.r, 0.0, 1.0);
        float whiteC = clamp(vRawColor.g, 0.0, 1.0);
        float rotC = clamp(vRawColor.b, 0.0, 1.0);
        float thick = max(vUV.x, 0.0);
        float d = length(uCameraPos - P);
        float nearF = 1.0 - smoothstep(40.0, 260.0, d);
        vec2 q = P.xz;
        vec3 clear = mix(vec3(0.010, 0.018, 0.022), vec3(0.030, 0.052, 0.060), smoothstep(0.015, 0.2, thick));
        float mott = valueNoise(q * 0.6) * 0.6 + valueNoise(q * 2.9) * 0.4;
        vec3 whiteIce = mix(vec3(0.40, 0.44, 0.46), vec3(0.63, 0.67, 0.69), mott);
        albedo = mix(clear, whiteIce, whiteC);
        roughness = mix(0.05, 0.42, whiteC);
        mirror = mix(0.55, 0.04, whiteC);
        f0s = 0.02;
        // Bubbles frozen in the clear ice: small white specks, a few in strings.
        if (d < 35.0) {
            // Round specks in drifting clusters (the gas came out of the water in streams).
            vec2 bc = floor(q * 14.0);
            vec2 bp = (bc + vec2(hash12(bc), hash12(bc + 5.1)) * 0.8 + 0.1) / 14.0;
            float br = 0.006 + 0.012 * hash12(bc + 9.7);
            float cluster = smoothstep(0.5, 0.8, valueNoise(q * 0.35) * 0.7 + valueNoise(q * 2.0) * 0.3);
            float b = (1.0 - smoothstep(br * 0.6, br, length(q - bp))) * step(0.55, hash12(bc + 3.3)) * cluster;
            albedo = mix(albedo, vec3(0.6, 0.65, 0.67), b * (1.0 - whiteC) * (1.0 - smoothstep(15.0, 35.0, d)) * 0.85);
        }
        // Cracks: big plates ~30 m across, then finer ones closer in; white where the
        // crack's plane catches the light, wet and dark where water has seeped up.
        // Cracks wander (warped), come and go along their length, and fade into the distance.
        vec2 qw = q + (vec2(valueNoise(q * 0.07), valueNoise(q * 0.07 + 31.0)) - 0.5) * 9.0 +
                  (vec2(valueNoise(q * 0.6 + 3.0), valueNoise(q * 0.6 + 17.0)) - 0.5) * 0.8;
        float c1 = iceCrack(qw, 31.0), c2 = iceCrack(qw + 7.7, 6.5);
        float crack = (1.0 - smoothstep(0.015, 0.05 + 0.0015 * d, c1)) * smoothstep(0.3, 0.55, valueNoise(q * 0.05 + 11.0)) *
                          (1.0 - smoothstep(150.0, 700.0, d)) +
                      (1.0 - smoothstep(0.006, 0.02, c2)) * smoothstep(0.45, 0.7, valueNoise(q * 0.2 + 5.0)) * nearF * 0.6;
        crack = clamp(crack, 0.0, 1.0) * (1.0 - 0.7 * whiteC);
        albedo = mix(albedo, vec3(0.62, 0.68, 0.70), crack * 0.75);
        roughness = mix(roughness, 0.3, crack);
        // Snow on it, blown into streaks along the prevailing wind (from the west).
        // Drifts are long along the wind but ragged: warp the field so no two run parallel,
        // and soften their edges with distance (else they comb into stripes from the air).
        vec2 qs = q + (vec2(valueNoise(q * 0.013 + 41.0), valueNoise(q * 0.013 + 87.0)) - 0.5) * 70.0;
        float streak = valueNoise(vec2(qs.x * 0.022, qs.y * 0.07)) * 0.45 + valueNoise(qs * 0.04) * 0.35 +
                       valueNoise(q * 0.5) * 0.2;
        float soft = 0.1 + min(0.0008 * d, 0.3);
        float snowMask = smoothstep(0.52 - soft, 0.52 + soft, snowC * 0.85 + (streak - 0.5) * 0.75 + 0.18);
        float glint = step(0.986, hash12(floor(q * 160.0) + floor(dot(V, vec3(13.1, 7.7, 3.3)) * 3.0)));
        vec3 snowCol = vec3(0.86, 0.88, 0.92) * (0.93 + 0.07 * valueNoise(q * 4.1));
        albedo = mix(albedo, snowCol, snowMask);
        roughness = mix(roughness, mix(0.75, 0.2, glint), snowMask);
        mirror *= 1.0 - snowMask;
        f0s = mix(f0s, 0.02 + 0.4 * glint, snowMask);
        // Wind-packed snow lies in low ripples and drifts across the wind (sastrugi).
        // Close up only: far off, ripples this small would shimmer into a false sea.
        vec2 sg = (waveGrad(vec2(qs.x * 0.06, qs.y * 0.3)) * vec2(0.06, 0.3) + waveGrad(q * 0.45) * 0.08) *
                  (1.0 - smoothstep(30.0, 160.0, d));
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.3 * snowMask) + vec3(-sg.x, 0.0, -sg.y) * snowMask * 0.9);
        albedo *= 1.0 - 0.08 * snowMask * smoothstep(0.0, 0.25, length(sg)); // a touch bluer-grey in the hollows
        // Thawing: grey, soaked, pools of melt water lying on it.
        float pool = rotC * smoothstep(0.5, 0.7, valueNoise(q * 0.09) * 0.7 + valueNoise(q * 0.7) * 0.3);
        albedo *= 1.0 - 0.3 * rotC;
        albedo = mix(albedo, vec3(0.02, 0.03, 0.035), pool * 0.7);
        roughness = mix(roughness, 0.03, pool);
        mirror = max(mirror, pool * 0.8);
        wet = max(wet, rotC * 0.6);
        float kind = vUV.y;
        if (kind > 0.5 && kind < 1.5) {
            // A broken edge: the slab's side, green-white through its thickness,
            // darkening down into the water.
            float depth = clamp((-1.0 - P.y) / max(thick, 0.02), 0.0, 1.0);
            albedo = mix(vec3(0.42, 0.55, 0.55), vec3(0.03, 0.07, 0.08), depth) * (0.85 + 0.3 * valueNoise(q * 3.0 + P.y * 9.0));
            roughness = 0.25;
            mirror = 0.1;
        } else if (kind > 1.5) {
            // A pancake: slushy white, its rim of frozen-on slush whiter still.
            float rim = clamp(vRawColor.r, 0.0, 1.0);
            albedo = mix(vec3(0.5, 0.55, 0.57), vec3(0.8, 0.83, 0.85), rim * 0.6 + 0.3 * valueNoise(q * 5.0));
            roughness = 0.6;
            mirror = 0.05;
        }
        metal = 0.0;
        textured = false;
    } else if (vMaterial == MAT_TERRAIN) {
        // Grass (or paving), rock and sand, blended per vertex by height (the
        // rock's high points break through the grass first, sand fills the
        // hollows), a floor of leaves and moss under the woods, snow up high.
        float rockW = clamp(vUV.y, 0.0, 1.0);
        float sandW = clamp(vRawColor.r, 0.0, 1.0);
        float lush = clamp(vRawColor.g, 0.0, 1.0);
        float floorW = clamp(vRawColor.b, 0.0, 1.0);
        int layerPair = int(vUV.x + 0.5);
        int rockL = layerPair - (layerPair / 256) * 256, sandL = layerPair / 256;
        vec2 guv = P.xz;
        vec2 ruv = N.y > 0.7 ? P.xz : (abs(N.x) > abs(N.z) ? P.zy : P.xy);
        vec3 gA = vec3(0.16, 0.24, 0.08), rA = vec3(0.30, 0.29, 0.27), sA = vec3(0.62, 0.55, 0.42);
        vec2 gN = vec2(0.0), rN = vec2(0.0), sN = vec2(0.0);
        vec3 gM = vec3(1.0, 0.9, 0.0), rM = vec3(1.0, 0.85, 0.0), sM = vec3(1.0, 0.9, 0.0);
        if (uTexturesLoaded != 0 && vLayer >= 0) {
            sampleSet(vLayer, guv, gA, gN, gM);
            sampleSet(rockL, ruv, rA, rN, rM);
            sampleSet(sandL, guv, sA, sN, sM);
            // Cliffs: blend all three projections of the rock, so faces that
            // turn between them don't smear or seam.
            if (N.y < 0.9 && rockW > 0.02) {
                vec3 bw = pow(abs(N), vec3(4.0));
                bw /= bw.x + bw.y + bw.z;
                vec3 aX, aY, aZ, mX, mY, mZ;
                vec2 nT;
                sampleSet(rockL, P.zy, aX, nT, mX);
                sampleSet(rockL, P.xz, aY, nT, mY);
                sampleSet(rockL, P.xy, aZ, nT, mZ);
                rA = aX * bw.x + aY * bw.y + aZ * bw.z;
                rM = mX * bw.x + mY * bw.y + mZ * bw.z;
            }
            // A second, much larger repeat of the grass hides the tiling.
            vec3 big = texture(uAlbedoMaps, vec3(guv * uLayers[vLayer].x * 0.11, float(vLayer))).rgb;
            gA *= clamp(luminance(big) / max(luminance(gA), 0.02), 0.6, 1.5) * 0.5 + 0.5;
        }
        float gLum = luminance(gA);
        // Dry or lush grass, and big patches of light and shade.
        // The grass photo is a leafy, autumn brown: keep its detail, but
        // colour it summer green (yellower where it's dry).
        gA = mix(vec3(0.15, 0.17, 0.05), vec3(0.07, 0.15, 0.035), lush) * clamp(gLum / 0.2, 0.45, 1.7);
        gA *= 0.8 + 0.4 * valueNoise(P.xz * 0.011);
        // Winter S7: the season. Kaskaw's lawns and meadows go dormant after the
        // hard freezes (straw and buff, a little faded green in the low damp
        // spots) and green up again in April (uSeason.x: 0 dormant .. 1 lush).
        {
)GLSL" +
R"GLSL(            float green = clamp(uSeason.x + (valueNoise(P.xz * 0.05) - 0.5) * 0.3 * (1.0 - uSeason.x) * uSeason.x * 4.0, 0.0, 1.0);
            vec3 straw = mix(vec3(0.21, 0.17, 0.10), vec3(0.15, 0.14, 0.08), lush * 0.6 + valueNoise(P.xz * 0.3) * 0.4) *
                         clamp(gLum / 0.2, 0.5, 1.6);
            gA = mix(straw, gA, smoothstep(0.0, 1.0, green));
        }
        // The forest floor: brown leaf litter with green moss in the damp,
        // patchy at the wood's edge.
        float fw = floorW * smoothstep(0.2, 0.6, floorW + (valueNoise(P.xz * 0.09) - 0.5) * 0.7);
        if (fw > 0.0) {
            float moss = smoothstep(0.45, 0.8, valueNoise(P.xz * 0.23) * 0.7 + valueNoise(P.xz * 1.7) * 0.3);
            vec3 litter = mix(vec3(0.12, 0.085, 0.052), vec3(0.06, 0.08, 0.035), moss) * clamp(gLum / 0.2, 0.55, 1.5);
            litter *= 0.85 + 0.3 * valueNoise(P.xz * 0.6);
            // From far off the floor between the (thinned) distant trees would
            // read as bare earth: there it takes the canopy's shaded green.
            litter = mix(litter, vec3(0.045, 0.06, 0.028), smoothstep(250.0, 700.0, length(P - uCameraPos)));
            gA = mix(gA, litter, fw);
            gM.g = mix(gM.g, 0.95, fw);
        }
        // Rocky ground is mottled by lichen and weather at a scale the photo can't hold,
        // a far bigger repeat of the rock hides its tiling on the mountainsides,
        // and steep faces show their bedding as faint level bands.
        rA *= 0.82 + 0.36 * valueNoise(P.xz * 0.045 + P.y * 0.03);
        if (uTexturesLoaded != 0 && vLayer >= 0) {
            vec3 bigR = texture(uAlbedoMaps, vec3(ruv * uLayers[rockL].x * 0.09 + vec2(0.37, 0.11), float(rockL))).rgb;
            rA *= clamp(luminance(bigR) / max(luminance(rA), 0.02), 0.6, 1.6) * 0.55 + 0.45;
        }
        rA *= 1.0 - 0.14 * (1.0 - smoothstep(0.55, 0.85, N.y)) * smoothstep(0.35, 0.9, sin(P.y * 0.55 + valueNoise(P.xz * 0.02) * 6.0) * 0.5 + 0.5);
        float edge = valueNoise(P.xz * 0.15) * 0.3 - 0.15;
        rockW = clamp(rockW + edge * step(0.02, rockW), 0.0, 1.0);
        float wS = sandW, wR = rockW * (1.0 - sandW), wG = (1.0 - rockW) * (1.0 - sandW);
        // Height blend: the material standing proudest wins where they meet
        // (the texture's ambient occlusion stands in for its height).
        float hG = gM.r * 0.5 + 0.2, hR = rM.r * 0.7 + 0.25 * valueNoise(P.xz * 0.8), hS = sM.r * 0.35 + 0.1;
        float bG = wG + hG * step(0.001, wG), bR = wR + hR * step(0.001, wR), bS = wS + hS * step(0.001, wS);
        float top = max(bG, max(bR, bS)) - 0.22;
        wG = max(bG - top, 0.0) * step(0.001, wG);
        wR = max(bR - top, 0.0) * step(0.001, wR);
        wS = max(bS - top, 0.0) * step(0.001, wS);
        float wSum = max(wG + wR + wS, 1e-4);
        wG /= wSum; wR /= wSum; wS /= wSum;
        albedo = gA * wG + rA * wR + sA * wS;
        vec2 nxy = gN * wG + rN * wR + sN * wS;
        vec3 arm = gM * wG + rM * wR + sM * wS;
        texAO = mix(1.0, arm.r, 0.8);
        roughness = clamp(arm.g, 0.3, 1.0);
        vec3 tn = vec3(nxy, sqrt(clamp(1.0 - dot(nxy, nxy), 0.0, 1.0)));
        N = perturbNormal(N, P, guv, tn);
        // Spring S9: mud season. Over ground still frozen below, the thawed top
        // holds every drop: the sward goes dark and sodden, worn and low spots
        // turn to brown mud, glossy where it's wettest, water standing in the
        // hollows and ruts (uSeason.w: 0 firm .. 1 a quagmire).
        if (uSeason.w > 0.001) {
            float mudN = valueNoise(P.xz * 0.07) * 0.55 + valueNoise(P.xz * 0.6) * 0.3 + valueNoise(P.xz * 3.1) * 0.15;
            float soft = wG * (1.0 - 0.6 * fw) * uSeason.w;
            float bare = smoothstep(0.62 - 0.22 * uSeason.w, 0.7 - 0.2 * uSeason.w, mudN) * soft;
            vec3 mudA = mix(vec3(0.075, 0.058, 0.04), vec3(0.045, 0.036, 0.026), smoothstep(0.6, 0.9, mudN)) *
                        (0.85 + 0.3 * valueNoise(P.xz * 7.0));
            albedo *= 1.0 - 0.28 * soft;
            albedo = mix(albedo, mudA, bare);
            roughness = mix(roughness, mix(0.45, 0.14, uSeason.w), bare);
            float pool = smoothstep(0.8 - 0.1 * uSeason.w, 0.84 - 0.1 * uSeason.w, mudN) * soft * smoothstep(0.85, 0.95, N.y);
            albedo = mix(albedo, mudA * 0.45 + vec3(0.02, 0.018, 0.012), pool);
            mirror = max(mirror, pool * 0.75);
            roughness = mix(roughness, 0.03, pool);
            N = normalize(mix(N, vec3(0, 1, 0), max(pool, bare * 0.4)));
        }
        float snow = smoothstep(540.0, 620.0, P.y + (valueNoise(P.xz * 0.01) - 0.5) * 90.0) * smoothstep(0.55, 0.8, N.y);
        albedo = mix(albedo, vec3(0.86, 0.88, 0.92), snow);
        roughness = mix(roughness, 0.5, snow);
        textured = false;
    } else if (vMaterial == MAT_ROCK) {
        // Stone: its texture projected from all three directions in the world
        // (no stretching, no UVs), mottled by weather, lichen-spotted, mossy
        // where it faces up (params.x = how mossy here), darker at its foot
        // (vertex colour).
        vec3 bw = pow(abs(N), vec3(4.0));
        bw /= bw.x + bw.y + bw.z;
        vec3 rA = vec3(0.32, 0.31, 0.29), rM = vec3(1.0, 0.85, 0.0);
        vec2 rN = vec2(0.0);
        bool topFace = abs(N.y) > max(abs(N.x), abs(N.z));
        vec2 ruv = topFace ? P.xz : (abs(N.x) > abs(N.z) ? P.zy : P.xy);
        if (uTexturesLoaded != 0 && vLayer >= 0) {
            vec3 aX, aY, aZ, mX, mY, mZ;
            vec2 nX, nY, nZ;
            sampleSet(vLayer, P.zy, aX, nX, mX);
            sampleSet(vLayer, P.xz, aY, nY, mY);
            sampleSet(vLayer, P.xy, aZ, nZ, mZ);
            rA = aX * bw.x + aY * bw.y + aZ * bw.z;
            rM = mX * bw.x + mY * bw.y + mZ * bw.z;
            rN = topFace ? nY : (abs(N.x) > abs(N.z) ? nX : nZ);
        }
        rA *= 0.8 + 0.4 * valueNoise(P.xz * 0.35 + vec2(P.y * 0.5));
        float lichen = smoothstep(0.64, 0.72, valueNoise(P.xz * 2.7 + vec2(P.y * 1.9, -P.y * 1.3)));
        rA = mix(rA, vec3(0.46, 0.45, 0.36), lichen * 0.55);
        float moss = smoothstep(0.35, 0.8, N.y + (valueNoise(P.xz * 0.9 + vec2(P.y)) - 0.5) * 0.6) * clamp(vDrawParams.x, 0.0, 1.0);
        vec3 mossA = mix(vec3(0.05, 0.075, 0.025), vec3(0.1, 0.12, 0.04), valueNoise(P.xz * 3.1));
        albedo = vAlbedo * mix(rA, mossA, moss);
        texAO = mix(1.0, rM.r, 0.85);
        roughness = mix(clamp(rM.g, 0.45, 1.0), 0.95, moss);
        vec3 tn = vec3(rN * (1.0 - moss * 0.7), 0.0);
        tn.z = sqrt(clamp(1.0 - dot(tn.xy, tn.xy), 0.0, 1.0));
        N = perturbNormal(N, P, ruv, tn);
        textured = false;
    } else if (vMaterial == MAT_ASPHALT) {
        float n = valueNoise(P.xz * 0.35);
        if (!textured) {
            n = valueNoise(P.xz * 3.0) * 0.5 + n * 0.5;
            albedo *= 0.8 + 0.4 * n;
            roughness = 0.82 - 0.12 * n;
        } else {
            albedo *= 0.88 + 0.24 * valueNoise(P.xz * 0.08);
        }
        // Wetness W5: puddles lie in the road's real low spots. Its relief (mm below
        // the crown): broad dips and sags, wheel-worn hollows, small pits. The
        // water level (puddles 0..1 = 0..9 mm over the deepest) fills them from
        // the bottom up; as it evaporates the level falls and every puddle shrinks
        // toward its own deepest point, leaving a dark damp rim where it stood.
        // Only on level road: water runs off a slope.
        float relief = valueNoise(P.xz * 0.27) * 0.5 + valueNoise(P.xz * 0.83 + 5.7) * 0.32 + valueNoise(P.xz * 3.1) * 0.18;
        float lowMM = smoothstep(0.42, 0.92, relief) * 9.0;
        float level = clamp(uRainFx.z, 0.0, 1.0) * 9.0 * smoothstep(0.975, 0.996, Ngeo.y);
        float waterMM = lowMM - 9.0 + level;
        float puddle = smoothstep(0.0, 0.5, waterMM) * step(0.02, level);
        float damp = smoothstep(-2.5, 0.0, waterMM) * step(0.02, level);
        wet = max(wet, max(puddle, damp * 0.85));
        // In a downpour the whole road runs with a film of water (Gallaway: ~0.8 mm at 50 mm/h).
        float film = smoothstep(0.08, 0.9, uRainFx.w) * uWetness;
        puddle = max(puddle, film * (0.25 + 0.3 * valueNoise(P.xz * 0.6)));
        // Deeper water hides the road under it: darker, a cleaner mirror.
        albedo *= mix(1.0, 0.75, smoothstep(0.5, 4.0, waterMM) * puddle);
        mirror = max(mirror, puddle * 0.9);
        roughness = mix(roughness, 0.02, puddle);
        N = normalize(mix(N, vec3(0, 1, 0), puddle));
        // Winter S7: frozen puddles: cloudy grey-white ice in the same low
        // spots, cracked where it's been stepped and driven on, a white rim of
        // air bubbles where it froze in from the edge.
        if (uSeason.z > 0.001) {
            // A puddle frozen over: clear, dark ice in its middle (the asphalt
            // showing through), a white rim where the water drained from under
            // the edge and left air, milky streaks of trapped bubbles, and a few
            // thin cracks where it has been stepped on or driven over.
            float hollow = valueNoise(P.xz * 0.22) * 0.7 + n * 0.3;
            float fz = smoothstep(0.58, 0.62, hollow + uSeason.z * 0.04) * uSeason.z;
            float inner = smoothstep(0.6, 0.68, hollow); // 0 at the edge .. 1 the middle
            vec2 qw = P.xz + vec2(valueNoise(P.xz * 1.3), valueNoise(P.xz * 1.3 + 5.2)) * 0.5;
            float cr = (1.0 - smoothstep(0.002, 0.009, iceCrack(qw, 0.45))) * smoothstep(0.5, 0.72, valueNoise(P.xz * 0.9 + 3.3));
            float bubbles = smoothstep(0.55, 0.85, valueNoise(vec2(P.x * 7.0, P.z * 2.5) + valueNoise(P.xz * 0.7) * 3.0)) * 0.45;
            float white = clamp((1.0 - inner) * 0.85 + bubbles * (1.0 - 0.5 * inner) + cr * 0.8, 0.0, 1.0);
            vec3 clearIce = albedo * 0.5 + vec3(0.015, 0.018, 0.022);
            vec3 iceA = mix(clearIce, vec3(0.70, 0.72, 0.75) * (0.88 + 0.12 * valueNoise(P.xz * 9.0)), white);
            albedo = mix(albedo, iceA, fz);
            mirror = mix(mirror, 0.2 * (1.0 - white), fz);
            roughness = mix(roughness, mix(0.07, 0.6, white), fz);
            N = normalize(mix(N, vec3(0, 1, 0), fz));
        }
        // Summer S10: a hot road's inferior mirage. A metre-thin layer of
        // superheated air over sun-baked tarmac bends grazing sight lines back
        // up, so the road far ahead "pools" with the sky and the cars on it, and
        // the pools shiver and slide as the hot air boils (ripples of ~0.3-1 m,
        // drifting a few metres a second). Only at grazing angles (under ~1.5
        // degrees) and some tens of metres out, as in life.
        if (uSummer.x > 0.01) {
            vec3 toEye = uCameraPos - P;
            float far = length(toEye);
            float sinA = toEye.y / max(far, 0.01);
            float mir = uSummer.x * (1.0 - smoothstep(0.004, 0.022 + 0.012 * uSummer.x, sinA)) * smoothstep(20.0, 55.0, far);
            float boil = valueNoise(vec2(P.x * 0.12 + uTime * 0.9, P.z * 0.12 - uTime * 0.7)) * 0.6 +
                         valueNoise(vec2(P.x * 0.45 - uTime * 2.3, P.z * 0.45 + uTime * 1.9)) * 0.4;
            mir *= smoothstep(0.25, 0.65, boil) * (0.7 + 0.3 * n);
            float shiver = uSummer.y * mir;
            vec3 wob = vec3(valueNoise(P.xz * 1.7 + vec2(uTime * 3.1, 0.0)) - 0.5, 0.0, valueNoise(P.xz * 1.7 + vec2(0.0, uTime * 2.7)) - 0.5);
            mirror = max(mirror, mir * 0.85);
            roughness = mix(roughness, 0.03, mir);
            N = normalize(mix(N, vec3(0, 1, 0), mir) + wob * 0.08 * shiver);
        }
        // Summer S10: soft tar. Tar-sealed cracks and patches shine and go
        // black on a hot afternoon (bitumen softens from ~50 C surface heat).
        if (uSummer.x > 0.3) {
            float seam = 1.0 - smoothstep(0.0, 0.035, abs(valueNoise(P.xz * 0.5 + vec2(13.1, 4.7)) - 0.5));
            float tar = seam * smoothstep(0.3, 0.9, uSummer.x) * smoothstep(0.45, 0.7, valueNoise(P.xz * 0.13 + vec2(2.2, 9.1)));
)GLSL" +
R"GLSL(            albedo = mix(albedo, vec3(0.025, 0.025, 0.027), tar * 0.8);
            roughness = mix(roughness, 0.25, tar);
        }
    } else if (vMaterial == MAT_RAIN) {
        // The box of drops goes with the camera: none of it falls inside a lit room (a tower's
        // floor, a place), however near the glass.
        if (any(greaterThan(indoorLight(P), vec3(0.0))))
            discard;
        albedo = vUV.y > 5.0 ? vec3(0.9, 0.92, 0.95) : vec3(0.55, 0.58, 0.62); // snowflake or raindrop
        roughness = vUV.y > 5.0 ? 0.9 : 0.2;
        textured = false;
    } else if (vMaterial == MAT_CONCRETE) {
        if (!textured) {
            vec2 tile = fract(P.xz / 2.0);
            if (!wall && (tile.x < 0.015 || tile.y < 0.015)) albedo *= 0.75;
            albedo *= 0.92 + 0.12 * valueNoise(P.xz * 4.0);
            roughness = 0.9;
        } else {
            albedo *= 0.9 + 0.2 * valueNoise(P.xz * 0.3);
        }
    } else if (leaves) {
        // Leaves deeper inside the crown get less sky (vertex colour carries it).
        roughness = grassDraw ? 0.85 : 0.55; // a meadow is matte
        if (grassDraw && uSeason.x < 0.999) {
            // Dormant meadow grass (winter S7): the blades bleach to straw.
            float l = luminance(albedo);
            albedo = mix(vec3(0.58, 0.48, 0.30) * l * 1.7, albedo, smoothstep(0.0, 1.0, uSeason.x));
        }
        f0s = grassDraw ? 0.02 : 0.03;
    } else if (strands) {
        // Hair's sheen comes from the strand highlights below, not the sky.
        // Wet hair (rain) goes darker and glossier.
        albedo *= 1.0 - 0.45 * wet;
        roughness = mix(0.7, 0.42, wet); // wet hair clumps and shines
        f0s = 0.012;
    } else if (vMaterial == MAT_FOLIAGE) {
        albedo *= 0.7 + 0.6 * valueNoise(P.xz * 1.3 + P.y * 2.1);
        if (!textured) roughness = 0.7;
    } else if (vMaterial == MAT_EMISSIVE) {
        emissive = vAlbedo * mix(4.0, 12.0, uNightLights);
        if ((int(max(vDrawParams.w, 0.0) + 0.5) & 4194304) != 0) // a lamp or a screen that switches on and off
            emissive = albedo * vDrawParams.x;
    } else if (vMaterial == MAT_LIGHTSPRITE) {
        float r = length(vUV);
        if (r > 1.0 || uNightLights < 0.02) discard;
        emissive = vAlbedo * (1.0 - r) * (1.0 - r) * 40.0 * uNightLights;
        albedo = vec3(0.0);
    } else if (vMaterial == MAT_SKIN) {
        float pores = valueNoise(vUV * 900.0) - 0.5;
        albedo *= 0.94 + 0.12 * valueNoise(vUV * 60.0);
        // A baked gloss map read straight makes skin look oiled (Teo's averages
        // 0.28): real skin is a soft sheen, 0.4 at the shiny T-zone and lips to
        // ~0.65 on the cheeks and body (the second, sharper lobe is in skinScatter).
        roughness = textured ? 0.4 + 0.25 * roughness + pores * 0.04 : 0.5 + pores * 0.1;
        f0s = 0.028;
        // Summer S10: sweat. In muggy heat skin glistens: a thin film over the
        // brow, cheeks and arms (patchy, beading on the pores), not a wet look.
        if (uSummer.z > 0.01) {
            float film = uSummer.z * smoothstep(0.3, 0.7, valueNoise(vUV * 25.0)) * (0.7 + 0.6 * max(pores, 0.0));
            roughness = mix(roughness, 0.22, film);
            albedo *= 1.0 - 0.04 * film;
        }
    } else if (vMaterial == MAT_GEM) {
        // A gemstone (see gemFire). Colour: the instance's params rgb if set,
        // else the vertex colour. uv.x = optics: 0 clear faceted, 1 included
        // faceted, 2 opaque polished, 3 opal (play of colour), 4 star stone,
        // 5 cat's eye, 6 pearl, 7 banded (agate, malachite), 8 glittering
        // (aventurine, sunstone), 9 labradorite flash. uv.y = refractive index.
        gemBody = any(greaterThan(vDrawParams.rgb, vec3(0.0))) ? vDrawParams.rgb : vAlbedo;
        int optic = int(vUV.x + 0.5);
        gemIor = vUV.y > 1.0 ? vUV.y : 1.55;
        gemNf = normalize(cross(dFdx(P), dFdy(P)));
        if (dot(gemNf, V) < 0.0) gemNf = -gemNf;
        float r0 = (gemIor - 1.0) / (gemIor + 1.0);
        f0s = r0 * r0;
        metal = 0.0;
        textured = false;
        gemClear = optic == 0 ? 1.0 : optic == 1 ? 0.55 : 0.0;
        albedo = gemBody * (1.0 - gemClear * 0.92);
        roughness = optic <= 1 ? 0.02 : 0.09;
        mirror = optic <= 1 ? 1.0 : 0.7;
        if (optic <= 1) N = gemNf; // a cut stone's facets are flat
        vec3 lp = (P - floor(P / 8.0) * 8.0) * 60.0; // (local: world coordinates are too big for fine noise)
        if (optic == 2) {
            albedo *= 0.8 + 0.4 * valueNoise3(lp * 0.7);
        } else if (optic == 3) { // opal: flecks of spectral colour that shift as you move
            float cell = valueNoise3(lp * 1.3);
            float hue = fract(cell * 3.0 + dot(V, N) * 1.7 + dot(V, vec3(0.3, 0.5, 0.2)));
            vec3 spec = clamp(abs(fract(hue + vec3(0.0, 0.333, 0.667)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
            emissive += spec * smoothstep(0.55, 0.8, valueNoise3(lp * 2.1 + 5.0)) * 0.6;
            roughness = 0.06;
        } else if (optic == 4 || optic == 5) { // asterism / chatoyancy: bright rays through the highlight
            vec3 H0 = normalize(normalize(uSunDir) + V);
            vec3 t1 = normalize(cross(N, vec3(0.0, 1.0, 0.001)));
            vec3 t2 = cross(N, t1);
            vec3 h = H0 - N * dot(H0, N);
            float rays = exp(-abs(dot(h, t1)) * 40.0);
            if (optic == 4)
                rays += exp(-abs(dot(h, t1 * 0.5 + t2 * 0.866)) * 40.0) + exp(-abs(dot(h, t1 * 0.5 - t2 * 0.866)) * 40.0);
            emissive += vec3(0.95, 0.97, 1.0) * rays * 0.5 * smoothstep(0.0, 0.4, dot(N, H0));
            albedo = gemBody * 0.7;
        } else if (optic == 6) { // pearl: soft lustre with a pink-green orient at the edges
            float rim = 1.0 - clamp(dot(N, V), 0.0, 1.0);
            albedo = gemBody * (0.85 + 0.15 * valueNoise3(lp * 0.5));
            emissive += mix(vec3(1.0, 0.8, 0.85), vec3(0.75, 0.95, 0.85), valueNoise3(lp * 0.3)) * rim * rim * 0.12;
            roughness = 0.2;
            mirror = 0.4;
        } else if (optic == 7) { // banded: concentric layers wandering through the stone
            float b = sin(dot(P, vec3(70.0, 23.0, 41.0)) + valueNoise3(lp * 0.25) * 9.0);
            albedo = gemBody * mix(0.45, 1.25, b * 0.5 + 0.5);
        } else if (optic == 8) { // glitter: tiny mirror platelets inside
            float g = step(0.93, gemHash3(floor(lp * 3.0)).x) * pow(clamp(dot(reflect(-V, N), normalize(uSunDir)) * 0.5 + 0.5, 0.0, 1.0), 3.0);
            emissive += vec3(1.0, 0.85, 0.6) * g * 2.0;
        } else if (optic == 9) { // labradorescence: whole patches flash blue or gold at their angle
            float patch = valueNoise3(lp * 0.35);
            float flash = pow(clamp(dot(N, V), 0.0, 1.0), 4.0) * smoothstep(0.45, 0.7, patch);
            emissive += mix(vec3(0.1, 0.4, 1.0), vec3(1.0, 0.7, 0.15), step(0.6, patch)) * flash * 0.8;
            albedo = gemBody * 0.5;
        }
    } else if (vMaterial == MAT_EYE) {
        // An eyeball, painted from where the pixel sits on it (uv: across and
        // up, in eyeball radii) under a wet, mirror-smooth cornea that
        // catches the sky and the lights. The vertex colour is the iris's.
        float occ;
        if (textured) {
            // His own painted iris (OwnBody.h), sunk behind the clear dome: the view
            // ray bends into the eye (n 1.336) and lands on the iris plane, so it
            // shifts as he looks round and the pupil sits in the depth of the eye.
            vec2 e = vec2(vUV.x * 2.0 - 1.0, 1.0 - vUV.y * 2.0); // eyeball radii from the pupil
            vec3 Ne = normalize(vNormal);
            vec3 dp1 = dFdx(P), dp2 = dFdy(P);
            vec2 du1 = dFdx(e), du2 = dFdy(e);
            float det = du1.x * du2.y - du1.y * du2.x;
            float r2 = dot(e, e);
            if (abs(det) > 1e-14 && r2 < 0.30) {
                vec3 X = (dp1 * du2.y - dp2 * du1.y) / det, Y = (dp2 * du1.x - dp1 * du2.x) / det;
                X = normalize(X); Y = normalize(Y - X * dot(X, Y));
                vec3 axis = normalize(cross(X, Y));
                axis *= dot(axis, Ne) < 0.0 ? -1.0 : 1.0;
                vec3 R = refract(-V, Ne, 1.0 / 1.336);
                float deep = 0.24 * clamp(1.0 - r2 / 0.27, 0.0, 1.0); // how far the iris lies under the dome here
                e += vec2(dot(R, X), dot(R, Y)) * (deep / max(-dot(R, axis), 0.35));
            }
            vec2 euv = vec2(e.x * 0.5 + 0.5, 0.5 - e.y * 0.5);
            albedo = textureGrad(uAlbedoMaps, vec3(euv, float(vLayer)), dFdx(vUV), dFdy(vUV)).rgb;
            vec2 q = vec2(vUV.x * 2.0 - 1.0, 1.0 - vUV.y * 2.0);
            occ = 1.0 - 0.62 * smoothstep(-0.02, 0.50, q.y); // the upper lid and its lashes shade the top
            occ *= 1.0 - 0.25 * smoothstep(0.55, 0.9, abs(q.x));
            albedo *= occ;
            N = Ne; // (a wet, smooth surface: no normal map)
        } else {
            albedo = eyeAlbedo(vUV, vAlbedo, occ);
        }
        texAO = occ;
        roughness = 0.05;
        metal = 0.0;
        f0s = 0.025;
        // The brow, lids and lashes hide most of the sky and street from the cornea: left at full strength the mirrored
        // street lay over a dark iris and brown eyes read grey-green in the sun. What is left is the catchlight.
        mirror = 0.6 * occ * occ * 0.3;
        eyeOcc = occ * occ * 0.3;
        textured = false;
    } else if (fur) {
        // Each hair its own shade, tips catching a little more light than roots.
        albedo *= furTone * mix(1.0, 1.1, furH);
        roughness = 0.62;
        f0s = 0.035;
        texAO = furShade;
    } else if (vMaterial == MAT_HAIR) {
        float strands = valueNoise(vec2(vUV.x * 900.0, vUV.y * 40.0));
        albedo *= 0.65 + 0.7 * strands;
        roughness = 0.38;
        f0s = 0.046;
    } else if (vMaterial == MAT_PAINT) {
        // uv.x of 2 is a second colour (a two-tone's roof): the body's own, whatever the car is painted.
        // uv.x -1 - flake: a fixed colour under the same clear coat (a police car's white doors), which the
        // car's own paint colour doesn't tint either, with its own flake.
        bool second = vUV.x > 1.5;
        bool fixedPaint = vUV.x < -0.5;
        vec3 tint = !second && !fixedPaint && any(greaterThan(vDrawParams.rgb, vec3(0.0))) ? vDrawParams.rgb : vec3(1.0);
        float flake = second ? 0.0 : fixedPaint ? clamp(-1.0 - vUV.x, 0.0, 1.0) : (int(max(vDrawParams.w, 0.0) + 0.5) & 8) != 0 ? 1.0 : clamp(vUV.x, 0.0, 1.0);
        float sparkle = hash12(floor(P.xz * 900.0) + floor(P.y * 900.0));
        albedo = vAlbedo * tint;
        metal = flake * 0.6;
        roughness = mix(0.11, 0.16, flake) - sparkle * 0.04 * flake;
        mirror = 0.45; // a deep clear coat
        if (vUV.y < -0.5 && vUV.y > -1.5) { // (uv.y -2: a cabin part in a full clear coat, e.g. carbon trim: gloss, never weathered)
            // uv.y -1: the inner face of a door or lid skin (its shut face and inner panel), painted body
            // colour in a thin satin coat with no flake: the full clear coat, facing the dark cabin and road,
            // mirrored them as patchy black.
            flake = 0.0;
            metal = 0.0;
            roughness = 0.38;
            mirror = 0.08;
        }
        // Road grime: where it collects on this body (vUV.y, CarModels addGrime: low down, behind
        // the wheels, in the creases) times how dirty the car is (draw flags bits 13-15), broken
        // up like splashes dried on; it dulls the clear coat and hides the flake. Past ~4 of 7 a
        // mud wash: a dust film over everything and drips running down the doors from the sills.
        // Wear (bits 22-23): the sun fades the tops, stone chips, the clear coat peels, rust
        // blooms at the arches and sills. All in the car's own frame, so it rides with the car.
        int carBits = int(max(vDrawParams.w, 0.0) + 0.5);
        float dirtLevel = float((carBits >> 13) & 7) / 7.0;
        float wear = float((carBits >> 22) & 3) / 3.0;
        vec3 Lp = vLocalPos;
)GLSL" +
R"GLSL(        // uv.y 2..3: crash damage (DamageView), how much paint has cracked and scraped off there.
        float scrape = vUV.y > 1.5 ? clamp(vUV.y - 2.0, 0.0, 1.0) : 0.0;
        float mask = vUV.y > 1.5 ? 0.3 : clamp(vUV.y, 0.0, 1.0);
        float n = valueNoise3(Lp * 5.0) * 0.6 + valueNoise3(Lp * 29.0) * 0.4; // dried splashes, blotchy
        if (wear > 0.0 && vUV.y > -0.5) { // not on the satin inner coat (uv.y -1): it never sees the sun or the road
            float up = smoothstep(0.35, 0.95, N.y);
            float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
            float sunFade = up * wear * (0.75 + 0.25 * n);
            albedo = mix(albedo, vec3(lum) * 1.1 + 0.035, sunFade * 0.5); // chalky, washed out
            roughness = mix(roughness, 0.42, sunFade * 0.7);
            mirror *= 1.0 - sunFade * 0.6;
            // Clear coat failing in patches on the roof and bonnet (the oldest cars).
            // Clear coat gone chalky in soft, ragged patches (see the D3D12 twin).
            float peel = smoothstep(0.56, 0.72, valueNoise3(Lp * 2.7) * 0.6 + valueNoise3(Lp * 11.0) * 0.25 + valueNoise3(Lp * 37.0) * 0.15) * up * smoothstep(0.5, 1.0, wear);
            albedo = mix(albedo, albedo * 0.86 + 0.012, peel);
            roughness = mix(roughness, 0.62, peel);
            mirror *= 1.0 - peel;
            flake *= 1.0 - peel;
            // Stone chips: specks of grey primer where the road throws grit.
            // Only where a chip is big enough on screen to read as one (see the D3D12 twin).
            float chip = step(1.0 - 0.012 * wear * (0.3 + mask), hash13(floor(Lp * 260.0))) * (1.0 - smoothstep(0.25, 0.6, length(fwidth(Lp)) * 260.0));
            albedo = mix(albedo, vec3(0.24, 0.24, 0.23), chip);
            roughness = mix(roughness, 0.6, chip);
            // Rust: where water sits (low, the arches, the creases), blooming out from the seams,
            // a dark ring of bubbled paint round it and rust-brown runs below.
            float rn = valueNoise3(Lp * 7.0) * 0.6 + valueNoise3(Lp * 33.0) * 0.4;
            float r = mask * 0.85 + rn * 0.45 + (valueNoise3(Lp * 95.0) - 0.5) * 0.12 - (1.0 - wear) * 0.9 - 0.1; // ragged edges
            float rust = smoothstep(0.66, 0.72, r);
            float bubble = smoothstep(0.58, 0.66, r) - rust;
            float run = smoothstep(0.62, 0.85, valueNoise(vec2((Lp.x + Lp.z) * 60.0, Lp.y * 2.0))) * smoothstep(0.45, 0.6, r) * (1.0 - rust);
            albedo *= 1.0 - bubble * 0.25;
            albedo = mix(albedo, vec3(0.3, 0.13, 0.055), run * 0.5);
            albedo = mix(albedo, mix(vec3(0.2, 0.085, 0.035), vec3(0.075, 0.035, 0.02), smoothstep(0.3, 0.8, rn + hash13(floor(Lp * 180.0)) * 0.25)), rust);
            roughness = mix(roughness, 0.92, max(rust, run * 0.5));
            metal *= 1.0 - rust;
            mirror *= 1.0 - max(rust, bubble * 0.5);
            flake *= 1.0 - rust;
        }
        if (dirtLevel > 0.0 && vUV.y > 0.0) {
            float mud = clamp((dirtLevel - 0.5) / 0.5, 0.0, 1.0);
            float dirt = smoothstep(0.25, 0.85, mask * dirtLevel * (0.55 + 0.9 * n));
            // Drips: the wash running down from the belt line, thin and broken.
            float streak = valueNoise(vec2((Lp.x + Lp.z) * 42.0, Lp.y * 1.4)) * 0.75 + valueNoise(vec2((Lp.x + Lp.z) * 150.0, Lp.y * 4.0)) * 0.25;
            float col = valueNoise(vec2((Lp.x + Lp.z) * 9.0, 3.7));
            // clustered where the spray hit, each run stopping at its own length
            float drip = smoothstep(0.62, 0.82, streak) * smoothstep(0.4, 0.65, valueNoise(vec2((Lp.x + Lp.z) * 3.0, 1.3)))
                       * smoothstep(0.45 + 0.6 * col, 0.25 + 0.3 * col, Lp.y) * mud;
            float film = mud * (0.1 + 0.16 * n) * (0.45 + 0.55 * smoothstep(1.3, 0.35, Lp.y)); // dust, heavier low down
            dirt = max(dirt, drip * 0.85);
            vec3 dirtCol = mix(vec3(0.42, 0.36, 0.27), vec3(0.2, 0.175, 0.14), smoothstep(0.75, 0.2, Lp.y) * (0.5 + 0.5 * dirtLevel));
            float cover = max(dirt * 0.9, film);
            albedo = mix(albedo, dirtCol * (0.8 + 0.4 * n), cover);
            roughness = mix(roughness, 0.82, max(dirt, film * 1.5));
            metal *= 1.0 - cover;
            mirror *= 1.0 - max(dirt, film * 1.6);
            flake *= 1.0 - cover;
        }
        if (scrape > 0.0) {
            // Crash damage: paint cracked and scraped off in ragged patches (smaller pieces first, growing with
            // the fold), a rim of scorched, crazed paint round each, and bare steel inside.
            float sn = valueNoise3(Lp * 7.0) * 0.6 + valueNoise3(Lp * 31.0) * 0.33 + valueNoise3(Lp * 120.0) * 0.07; // (the fine octave small: at 0.15 it pocked a crumpled hood with lone bare specks)
            float edge = 0.97 - scrape * 0.3; // at most about a sixth of a badly folded panel bare (it was nearly half: white camouflage blotches in sun)
            float bare = smoothstep(edge, edge + 0.06, sn); // (a soft edge: 0.025 cut hard-edged patches like camouflage)
            // The clear coat crazes where the panel folded: its mirror and the flake's glitter go first, so a crumpled
            // silver or metallic panel reads as bent paint, not liquid chrome (vvslov's 12-26 PC run).
            float craze = smoothstep(0.0, 0.6, scrape);
            roughness = mix(roughness, 0.42, craze);
            mirror *= 1.0 - 0.8 * craze;
            metal *= 1.0 - 0.6 * craze;
            flake *= 1.0 - 0.6 * craze;
            // A thin rim of cracked, lifted paint round the bare steel. (A wide dark band, scorched-looking, read as
            // grey camouflage blotches over a crumpled white hood with no fire anywhere: PC check 8.)
            float soot = smoothstep(edge - 0.06, edge - 0.01, sn) - bare;
            albedo = mix(albedo, albedo * 0.62 + 0.01, soot * 0.7);
            roughness = mix(roughness, 0.72, soot);
            mirror *= 1.0 - soot * 0.85;
            flake *= 1.0 - soot;
            albedo = mix(albedo, vec3(0.12, 0.12, 0.125) * (0.8 + 0.35 * hash13(floor(Lp * 300.0))), bare);
            // Bare steel ground off by the road: dull grey, scored in streaks along the scrape, never a mirror.
            float score = valueNoise(vec2(dot(Lp, vec3(0.8, 0.2, 0.55)) * 190.0, Lp.y * 9.0));
            metal = mix(metal, 0.55, bare);
            roughness = mix(roughness, 0.5 + 0.18 * score, bare);
            mirror *= 1.0 - bare;
            flake *= 1.0 - bare;
        }
        paintFlake = flake;
        textured = false;
    } else if (vMaterial == MAT_BLOOD) {
        // Wet blood: dark and glossy (a soft highlight, no mirror); matt and browner as it dries.
        float dry = clamp(vUV.x, 0.0, 1.0);
        albedo = vAlbedo;
        roughness = mix(0.13, 0.72, dry);
        f0s = 0.03;
        mirror = 0.02 * (1.0 - dry);
        textured = false;
    } else if (vMaterial == MAT_METAL) {
        metal = 1.0;
        roughness = vUV.x > 0.0 ? vUV.x : 0.25;
        textured = false;
        // A worn car's chrome and alloys (draw bits 22-23): pitted, hazed, spotted with rust; its
        // wheels the brake dust and mud of the car (bits 13-15). uv.y -1: metal inside the cabin or a lid's
        // bay (carbon trim, the engine's castings), which the road doesn't reach.
        int carBits = int(max(vDrawParams.w, 0.0) + 0.5);
        float wear = float((carBits >> 22) & 3) / 3.0;
        float grime = float((carBits >> 13) & 7) / 7.0;
        if ((wear > 0.0 || grime > 0.0) && !ownWet && vUV.y > -0.5) { // (not on a person: see the tyres below)
            float n = valueNoise3(vLocalPos * 9.0);
            float pit = step(1.0 - 0.05 * wear, hash13(floor(vLocalPos * 420.0)));
            roughness = mix(roughness, 0.5, wear * (0.35 + 0.4 * n) + grime * 0.3);
            albedo *= 1.0 - pit * 0.6;
            float spot = smoothstep(0.7, 0.8, n * 0.8 + wear * 0.35) * wear;
            albedo = mix(albedo, vec3(0.3, 0.14, 0.06), spot);
            metal *= 1.0 - spot;
            float dust = grime * 0.55 * (0.6 + 0.4 * n);
            albedo = mix(albedo, vec3(0.16, 0.13, 0.1), dust);
            metal *= 1.0 - dust * 0.6;
        }
    } else if (vMaterial == MAT_CARGLASS) {
        albedo = vec3(0.012, 0.014, 0.016);
        roughness = 0.03;
        mirror = 0.6;
        textured = false;
    } else if (vMaterial == MAT_LAMP) {
        int bits = int(max(vDrawParams.w, 0.0) + 0.5);
        roughness = 0.1;
        mirror = 0.45;
        // The car's own lamp switches (vehicles/VehicleControls.h lampBits): the right side's
        // lamps carry +0.25 on their kind; each side's signal blinks (65536 / 131072 lit now,
        // 1048576 / 2097152 signalling at all), 262144 high beams.
        bool rightSide = fract(vUV.x) > 0.1;
        bool sigLit = (bits & (rightSide ? 131072 : 65536)) != 0;
        bool sigOn = (bits & (rightSide ? 2097152 : 1048576)) != 0;
        bool highBeam = (bits & 262144) != 0;
        if (vUV.x < 0.5) {
            albedo = vec3(0.78, 0.8, 0.84);
            metal = 0.9;
            emissive = vec3(1.0, 0.95, 0.86) * (highBeam ? 15.0 : ((bits & 1) != 0 ? 10.0 : 0.0));
        } else if (vUV.x < 1.5) {
            // A US-style combined lamp: while it signals, that side blinks bright and dark (the brake light gives way).
            // Off, a red lens still reads ruby by day: the chrome reflector behind it throws the daylight back.
            albedo = vec3(0.78, 0.035, 0.03);
            mirror = 0.25;
            float brake = (bits & 2) != 0 && !sigOn ? 7.0 : 0.0;
            float signal = sigOn ? (sigLit ? 8.0 : 0.0) : 0.0;
            emissive = vec3(1.0, 0.03, 0.015) * (max(brake, signal) + ((bits & 1) != 0 ? 3.0 : 0.0));
        } else if (vUV.x < 2.5) {
            albedo = vec3(0.72, 0.72, 0.74);
            metal = 0.8;
            emissive = vec3(1.0) * ((bits & 4) != 0 ? 5.0 : 0.0);
        } else if (vUV.x < 3.5) {
            albedo = vec3(0.8, 0.36, 0.02);
            emissive = vec3(1.0, 0.45, 0.04) * (sigLit ? 9.0 : 0.0);
        } else if (vUV.x >= 6.75 && vUV.x < 7.75) {
            // A thin LED tail strip (kind 7: a hypercar's 1-2 cm light blade): the same lamp as kind 1, but
            // an LED strip that thin is far brighter per area than a bulb behind a big lens, so it still
            // reads as lit from down the street. (Running, it burned out to white at
            // 10, its bloom over the body: 4.5 still reads lit, and the brakes stand well above it.)
            albedo = vec3(0.78, 0.035, 0.03);
            mirror = 0.25;
            float brake = (bits & 2) != 0 && !sigOn ? 14.0 : 0.0;
            float signal = sigOn ? (sigLit ? 14.0 : 0.0) : 0.0;
            emissive = vec3(1.0, 0.03, 0.015) * (max(brake, signal) + ((bits & 1) != 0 ? 4.5 : 0.0));
        } else if (vUV.x >= 4.75 && vUV.x < 5.75) {
            // A headlamp that is also the daytime running light (kind 5: an LED outline, a modern
            // headlamp's rings): lit in its own colour whenever the ignition is on (flag 4096), brighter
            // with the headlights and the high beams.
            albedo = vec3(0.22) + vAlbedo * 0.5;
            metal = 0.3;
            emissive = vAlbedo * (highBeam ? 15.0 : (bits & 1) != 0 ? 10.0 : (bits & 4096) != 0 ? 7.0 : 0.0);
        } else if (vUV.x >= 7.75 && vUV.x < 8.75) {
            // A truck's clearance and marker lamps (kind 8): amber up front and along the sides, red at the back, lit
            // in their own colour whenever the lights are on.
            albedo = vAlbedo * 0.6;
            metal = 0.0;
            emissive = vAlbedo * ((bits & 1) != 0 ? 6.0 : 0.0);
        } else {
            // A dashboard display (gauge faces, the infotainment screen): black glass, lit in
            // its own colours while the ignition is on (flag 4096).
            albedo = vec3(0.006, 0.007, 0.008);
            metal = 0.0;
            roughness = 0.05;
            emissive = vAlbedo * ((bits & 4096) != 0 ? 2.2 : 0.0);
        }
        textured = false;
    }
    // A car's tyres and black plastic trim (draw bits 13-15 = how dirty): dried mud caked on the
    // sidewalls and the lower edges, lighter and duller than the rubber under it.
    {
        int cb = int(max(vDrawParams.w, 0.0) + 0.5);
        float cg = float((cb >> 13) & 7) / 7.0;
        // (Not on a person: Teo's draw flag 32768 is bit 15 of these too, and his dark olive jacket took
)GLSL" +
R"GLSL(        // the caked mud as big pale and dark blotches. Only characters carry their own wetness.)
        if (vMaterial == MAT_PLAIN && cg > 0.0 && !ownWet && vUV.y > -0.5 && dot(albedo, vec3(0.333)) < 0.06) { // uv.y -1 = inside the cabin
            float mn = valueNoise3(vLocalPos * 11.0) * 0.6 + valueNoise3(vLocalPos * 47.0) * 0.4;
            float caked = smoothstep(0.45, 0.8, mn + cg * 0.45 - 0.15) * cg;
            albedo = mix(albedo, vec3(0.2, 0.17, 0.13) * (0.8 + 0.4 * mn), caked * 0.9);
            albedo = mix(albedo, vec3(0.1, 0.09, 0.075), cg * 0.35); // a grey dust film
            roughness = mix(roughness, 0.95, max(caked, cg * 0.5));
            mirror *= 1.0 - cg;
        }
    }
    // Weathering on the rest of the outside world: walls of plain and
    // concrete buildings (world-mapped textures only: not models), and pavement.
    if (uGrime.x >= 0.0 && textured && uLayers[vLayer].x < 0.9) {
        if (wall && (vMaterial == MAT_PLAIN || vMaterial == MAT_CONCRETE)) {
            float amount = mix(0.25, 0.8, hash12(floor(vRawColor.rg * 255.0 + 0.5) + floor(P.xz / 40.0)));
            applyGrime(albedo, roughness, wallGrime(P, across, amount));
        } else if (!wall && (vMaterial == MAT_ASPHALT || vMaterial == MAT_CONCRETE)) {
            applyGrime(albedo, roughness, groundGrime(P));
        }
    }
    // Winter (S1): slush and black ice on the roads, then snow on whatever faces
    // up outdoors (not people, glass, lights or water). Deeper snow buries more:
    // a dusting leaves the grass and dark ground showing in drifts, ~8 cm covers it.
    // Winter look: the street grid's lanes, for tyre ruts (see tyreRuts).
    float streetAcross = -1.0;
    float ruts = (uWinter.x > 0.001 || uWinter.y > 0.001) ? tyreRuts(P, streetAcross) : 0.0;
    bool street = streetAcross != -1.0 && !wall && normalize(vNormal).y > 0.85 &&
                  abs(P.y) < 0.3 && (vMaterial == MAT_ASPHALT || vMaterial == MAT_PLAIN);
    if (!street) ruts = 0.0;
    // Lane and crosswalk paint vanish under packed snow and grime (it shows again in the ruts, greyed).
    if (street && vMaterial == MAT_PLAIN) albedo = mix(albedo, vec3(0.1, 0.1, 0.1), clamp(uWinter.x + uWinter.y, 0.0, 1.0) * 0.8);
    if (vMaterial == MAT_ASPHALT && !wall && (uWinter.y > 0.001 || uWinter.z > 0.001)) {
        float n = valueNoise(P.xz * 0.5);
        float sl = uWinter.y * smoothstep(0.2, 0.6, n * 0.6 + valueNoise(P.xz * 2.3) * 0.4 + uWinter.y * 0.3);
        // Tyres throw the slush out of the wheel paths: wet black tracks, brown
        // slush heaped between them and along the crown.
        if (street) {
            sl = uWinter.y * clamp((1.0 - ruts) * (0.75 + 0.5 * n), 0.0, 1.0);
            wet = max(wet, ruts * max(uWinter.y, uWinter.x));
        }
        albedo = mix(albedo, vec3(0.2, 0.18, 0.16), sl * 0.85); // grey-brown slush
        roughness = mix(roughness, 0.18, sl);
        mirror = max(mirror, sl * 0.35);
        wet = max(wet, sl);
        float ic = uWinter.z * smoothstep(0.35, 0.65, valueNoise(P.xz * 0.3) + 0.3 * uWinter.z);
        albedo *= 1.0 - 0.35 * ic; // black ice: the dark road under a glaze
        roughness = mix(roughness, 0.04, ic);
        mirror = max(mirror, ic * 0.7);
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), ic));
    }
    // Seasons S11: fallen leaves. Each 15 cm cell may hold a leaf (a rotated
    // oval with a midrib), two layers deep where it's thick; maple gold,
    // orange and red, oak and linden brown, fading to brown and matting flat
    // as they age and get rained on. Most on lawns and in the woods, drifted
    // along pavements, thinner on roads (traffic and sweepers clear them).
    // (lawns are judged by their flat geometry: the grass photo's bumps tilt N)
    if (uAutumn.x > 0.01 && !wall && max(N.y, normalize(vNormal).y) > 0.6 && !ownWet && !pane &&
        (vMaterial == MAT_TERRAIN || vMaterial == MAT_ASPHALT || vMaterial == MAT_CONCRETE || (vMaterial == MAT_FOLIAGE && normalize(vNormal).y > 0.92)) &&
        !any(greaterThan(indoorLight(P), vec3(0.0)))) {
        // Lawns (flat foliage) hold them like open ground.
        float onIt = vMaterial == MAT_TERRAIN || vMaterial == MAT_FOLIAGE ? 1.0 : vMaterial == MAT_CONCRETE ? 0.6 : 0.3;
        float drift = valueNoise(P.xz * 0.35 + vec2(7.3, 1.9)) * 0.7 + valueNoise(P.xz * 1.6) * 0.3;
        float density = clamp(uAutumn.x * onIt * (0.35 + 1.1 * drift), 0.0, 0.95);
        float cover = 0.0;
        vec3 leafCol = vec3(0.0, 0.0, 0.0);
        for (int layer = 0; layer < 2; ++layer) {
            vec2 q = P.xz * 6.5 + vec2(float(layer) * 0.47, float(layer) * 0.31);
            vec2 c = floor(q);
            float h = hash12(c + float(layer) * 17.0);
            if (h > density) continue;
            vec2 d = fract(q) - 0.5 - (vec2(hash12(c + 3.1), hash12(c + 7.7)) - 0.5) * 0.35;
            float a = hash12(c + 11.3) * 6.2832;
            vec2 r = vec2(cos(a) * d.x + sin(a) * d.y, -sin(a) * d.x + cos(a) * d.y);
            float size = 0.24 + 0.12 * hash12(c + 5.5);
            float e = length(r * vec2(1.0, 1.7)) / size;
            float shape = 1.0 - smoothstep(0.85, 1.0, e + 0.12 * sin(atan(r.y, r.x) * 5.0)); // lobed edge
            if (shape <= 0.0) continue;
            float k = hash12(c + 23.9);
            vec3 col = k < 0.35 ? vec3(0.62, 0.42, 0.06) : k < 0.6 ? vec3(0.66, 0.26, 0.04) : k < 0.75 ? vec3(0.48, 0.07, 0.04)
                     : vec3(0.32, 0.2, 0.08);
            col = mix(vec3(0.22, 0.14, 0.07), col, uAutumn.y * (0.6 + 0.4 * hash12(c + 2.2)));
            col *= 1.0 - 0.35 * smoothstep(0.03, 0.0, abs(r.x)) * step(e, 0.8); // the midrib
            col *= 0.85 + 0.3 * hash12(c + 9.4);
            leafCol = mix(leafCol, col, shape);
            cover = max(cover, shape);
        }
        if (cover > 0.0) {
            float wetLeaf = max(uAutumn.z, wet);
            leafCol *= 1.0 - 0.35 * wetLeaf;
            albedo = mix(albedo, leafCol, cover);
            roughness = mix(roughness, mix(0.75, 0.35, wetLeaf), cover);
            mirror *= 1.0 - cover;
            N = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.5 * cover));
        }
    }
    bool snowable = vNoSnow < 0.5 && !ownWet && !pane && !grassDraw &&
        (vMaterial == MAT_PLAIN || vMaterial == MAT_FACADE || vMaterial == MAT_ASPHALT || vMaterial == MAT_CONCRETE ||
         vMaterial == MAT_FOLIAGE || vMaterial == MAT_PAINT || vMaterial == MAT_METAL || vMaterial == MAT_TERRAIN || leaves) &&
        !(abs(vUV.y + 1.0) < 2e-3 && (vMaterial == MAT_PLAIN || vMaterial == MAT_PAINT || vMaterial == MAT_METAL)) /* a car's cabin (uv.y -1): no snow or hoar frost inside it (round 8 found rime on the wheel and console) */;
    // An aircraft carries its own snow (params.z = -2 - load, none of the flags that use z; x and y 0, so its
    // paint takes no tint): the ground's cover is laid in the world and would slide over it as it moves, so on
    // it the cover is laid in the mesh's own frame, `load` (0..1) of the ground's depth (snowed on parked,
    // blown off on the take-off run).
    int ownBits = int(max(vDrawParams.w, 0.0) + 0.5);
    bool ownFrame = vDrawParams.z < -1.5 && (ownBits & (512 | 1024 | 4096 | 8192)) == 0;
    bool ownSnow = ownFrame;
    vec2 snowXZ = ownFrame ? vObjPos.xz : P.xz;
    float ownDepth = ownFrame ? uSnow.y * clamp(-vDrawParams.z - 2.0, 0.0, 1.0) : -1.0;
    // Trees carry their own snow (trees T8): what their boughs caught and
    // haven't shed yet, worked out per stand of trees from the weather.
    float treeSnow = (int(max(vDrawParams.w, 0.0) + 0.5) & 4096) != 0 ? floor(max(vDrawParams.z, 0.0)) * 0.01 : -1.0;
    // The side of the bough or needle spray we're looking at, from its real
    // shape (the shading normals of a crown are bent outward for its light):
    // seen from below, the snow on top is hidden.
    vec3 faceN = normalize(cross(dFdx(P), dFdy(P)));
    if (dot(faceN, V) < 0.0) faceN = -faceN;
    if (snowable && N.y > 0.25 && (ownFrame ? ownDepth > 0.0005 : (uSnow.y > 0.0005 || P.y > uWinter.w - 120.0 || treeSnow > 0.0)) &&
        !any(greaterThan(indoorLight(P), vec3(0.0)))) {
        float n1 = valueNoise(snowXZ * 0.9), n2 = valueNoise(snowXZ * 0.11), n3 = valueNoise(snowXZ * 4.3);
        float drift = n2 * 0.6 + n1 * 0.3 + n3 * 0.1;
        // Up the Ironbacks it stays white above the season's snow line.
        // Only the land itself and its plants: a tower's roof in the city isn't
        // above any snow line (and the weather's own tiles bring the mountain towns theirs).
        bool natural = vMaterial == MAT_TERRAIN || vMaterial == MAT_ROCK || vMaterial == MAT_FOLIAGE || leaves;
        // Below the Ironbacks' upper slopes (~350 m) the snow lying is the
        // weather's own (thaws and bare spells show); above, the season's pack holds.
        float mtnLine = max(uWinter.w, 350.0);
        float mtn = natural ? smoothstep(mtnLine, mtnLine + 90.0, P.y + (valueNoise(P.xz * 0.01) - 0.5) * 90.0) : 0.0;
        float depth = ownFrame ? ownDepth : max(uSnow.y, mtn * 0.3);
        float cover = smoothstep(drift * 0.07 - 0.005, drift * 0.07 + 0.02, depth) * (vMaterial == MAT_TERRAIN ? smoothstep(0.3, 0.65, N.y) : smoothstep(0.5, 0.85, N.y)); // 30 cm holds on slopes to ~45-50 deg
        bool road = vMaterial == MAT_ASPHALT;
        // Pavements at street level get shovelled, salted and trodden: a wandering
        // bare strip, grey trampled snow either side, white only along the edges.
        if (vMaterial == MAT_CONCRETE && P.y < 30.0) {
            float path = smoothstep(0.35, 0.6, valueNoise(P.xz * 0.35) * 0.7 + n3 * 0.3);
            cover *= mix(0.08, 1.0, path);
        }
        float windrow = 0.0;
        if (street) {
            // Grid streets: snow packed between the wheel paths and on the crown,
            // the paths themselves worn to wet tarmac unless it's deep, and the
            // plow's windrow heaped along the kerbs (when there's snow about).
            float rs = uWinter.x;
            float packedSnow = rs * (1.0 - ruts * mix(0.97, 0.7, rs * rs)) * (0.8 + 0.2 * n1);
            if (streetAcross >= 0.0) {
                float edge = min(streetAcross, uCityGrid.w - streetAcross);
                windrow = smoothstep(1.2, 0.35, edge + 0.3 * (n1 - 0.5)) * smoothstep(0.01, 0.06, uSnow.y);
            }
            cover = min(cover, max(packedSnow, windrow));
        } else if (road) // what's left on the road after the plows and tyres: packed patches, bare ruts
            cover = min(cover, uWinter.x * smoothstep(0.25, 0.75, n1 * 0.7 + n3 * 0.3 + uWinter.x * 0.5));
        float fresh = clamp(uSnow.z, 0.0, 1.0);
        vec3 snowCol = mix(vec3(0.62, 0.63, 0.66), vec3(0.88, 0.9, 0.94), fresh * 0.7 + 0.3) * (0.92 + 0.08 * n3);
        if (road) snowCol = mix(vec3(0.5, 0.49, 0.48), snowCol, 0.45); // packed and tyre-grey
        if (street) // trodden-in grey-brown near the tracks, whiter on the crown, the windrow dirty white
            snowCol = mix(mix(vec3(0.36, 0.33, 0.3), snowCol, 0.8 - 0.7 * ruts), mix(snowCol, vec3(0.62, 0.6, 0.57), 0.25), windrow);
        // Trees: snow sits on the tops of the boughs, the dark needles and
        // leaves show beneath (the trees' own snow-laden look comes with them).
        if (treeSnow >= 0.0) {
            // Clumps on the upper side of every bough and twig, the dark
            // needles showing beneath and between; more of it the fuller they are.
            float clump = valueNoise(P.xz * 1.9 + vec2(P.y * 1.3, -P.y * 0.7)) * 0.65 + n3 * 0.35;
            cover = smoothstep(clump - 0.08, clump + 0.08, treeSnow * 0.8) * smoothstep(0.15, 0.6, faceN.y) * smoothstep(0.0, 0.4, N.y);
        } else if (leaves || vMaterial == MAT_FOLIAGE) {
            // Bushes hold some on top; a lawn (a flat, level foliage sheet) is buried like the ground.
            float lawn = smoothstep(0.97, 0.995, abs(faceN.y)) * (leaves ? 0.0 : 1.0);
)GLSL" +
R"GLSL(            cover *= mix(0.55 * smoothstep(0.6, 0.9, N.y), 1.0, lawn);
        }
        if (road && !street) cover *= 0.85;
        // Fresh snow glitters: single ice crystals catch the light as you move.
        float glint = fresh * step(0.985, hash12(floor(P.xz * 180.0) + floor(dot(V, vec3(13.1, 7.7, 3.3)) * 3.0)));
        albedo = mix(albedo, snowCol, cover);
        roughness = mix(roughness, mix(0.72, 0.2, glint), cover);
        metal = mix(metal, 0.0, cover);
        mirror *= 1.0 - cover;
        f0s = mix(f0s, 0.02 + 0.4 * glint, cover);
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), cover * 0.6));
        texAO = mix(texAO, 1.0, cover * 0.5);
        wet *= 1.0 - cover;
    }
    // Winter S7: hoar frost after a clear, still, freezing night: a thin rime
    // of feathery crystals on grass, leaves, roofs, benches and the kerbs (less
    // on the roads, where tyres and their warmth wipe it), the surface still
    // showing through, thickest on what radiates best (grass blades, thin
    // wood), sparkling as you move, gone where the sun has been. Parked cars'
    // windscreen frost is a step of its own (cars aren't told apart from
    // moving ones here), so not on car paint.
    if (snowable && !ownSnow && uSeason.y > 0.01 && N.y > 0.3 && !any(greaterThan(indoorLight(P), vec3(0.0)))) {
        bool plantish = vMaterial == MAT_TERRAIN || leaves || vMaterial == MAT_FOLIAGE;
        float onIt = plantish ? 1.0 : vMaterial == MAT_ASPHALT ? 0.35 : 0.75;
        if (vMaterial == MAT_PAINT) onIt = 0.0;
        float fine = valueNoise(P.xz * 37.0);
        float patchy = valueNoise(P.xz * 1.7) * 0.6 + valueNoise(P.xz * 6.0) * 0.4;
        float fr = uSeason.y * onIt * smoothstep(0.3, 0.7, N.y) * smoothstep(0.55 - 0.45 * uSeason.y, 0.8 - 0.3 * uSeason.y, patchy) *
                   (0.55 + 0.45 * fine);
        float sparkle = step(0.988, hash12(floor(P.xz * 260.0) + floor(dot(V, vec3(11.7, 5.3, 9.1)) * 4.0)));
        vec3 rime = vec3(0.80, 0.84, 0.90) * (0.8 + 0.2 * fine);
        albedo = mix(albedo, max(albedo, rime), fr * (plantish ? 0.62 : 0.55));
        roughness = mix(roughness, mix(0.6, 0.15, sparkle), fr);
        f0s = mix(f0s, 0.02 + 0.5 * sparkle, fr);
        mirror *= 1.0 - fr;
    }
    // Winter S6: people out in falling snow wear a dusting of it on their
    // shoulders, hats and sleeves (stuck to the cloth, not the world, so it
    // walks with them); they shake off what builds up, so it follows the
    // snowfall now rather than piling up.
    if (vNoSnow > 0.5 && vMaterial == MAT_PLAIN && !pane && uSnow.x > 0.03 && uSnow.w > 0.3 && N.y > 0.3 &&
        !any(greaterThan(indoorLight(P), vec3(0.0)))) {
        float fall = smoothstep(0.03, 1.2, uSnow.x) * smoothstep(0.3, 0.8, uSnow.w);
        float flakes = valueNoise(vUV * 90.0) * 0.6 + valueNoise(vUV * 23.0) * 0.4;
        float dust = smoothstep(0.35, 0.85, N.y) * smoothstep(0.75 - 0.45 * fall, 0.95 - 0.3 * fall, flakes) * fall;
        albedo = mix(albedo, vec3(0.86, 0.88, 0.92), dust);
        roughness = mix(roughness, 0.7, dust);
        mirror *= 1.0 - dust;
        wet *= 1.0 - dust;
    }
    // Wild grass sinks into deep snow.
    if (grassDraw && uSnow.y > 0.02 && hash12(floor(P.xz * 7.0)) < smoothstep(0.01, 0.08, uSnow.y)) discard;
    // While it rains, drops ring the water lying on flat ground (strongest in puddles).
    if (uWind.z > 0.0 && !wall && N.y > 0.7 && wet > 0.0 && !ownWet) {
        float d = length(uCameraPos - P);
        vec2 rg = rainRipples(P.xz, uTime) * uWind.z * wet * (1.0 - smoothstep(10.0, 25.0, d));
        N = normalize(N + vec3(rg.x, 0.0, rg.y) * (0.04 + 0.3 * mirror));
    }
    // Wet plants and soil drink the water: a little darker, a soft sheen, no mirror.
    bool plant = vMaterial == MAT_FOLIAGE || leaves || vMaterial == MAT_TERRAIN;
    // People: their own wetness (Teo, CharacterGrime) or, for the crowd, a
    // share of the street's (umbrellas, awnings, coats shed it): never the
    // ground's puddle mirror, which made clothes and skin look oiled.
    bool person = ownWet || vNoSnow > 0.5;
    if (person && !ownWet) wet *= 0.4;
    // Clothes, shoes and bags are fabric and worn leather: matte, whatever the
    // baked map says (no plastic sheen on a tee or a trainer).
    // Woven cloth (cotton, denim, wool) is rough through and through, 0.75-0.9; only what the map
    // bakes really smooth (leather, vinyl, a nylon shell) keeps a soft sheen. At 0.58 for everything a
    // tee or a pair of jeans shone like spandex: the oily, slick look on the crowd.
    if (person && vMaterial == MAT_PLAIN && !strands) roughness = roughness < 0.4 ? max(roughness, 0.62) : max(roughness, 0.78);
    if (person) {
        // On people: wet skin darkens a touch under a thin bright film; wet
        // cloth drinks the water and goes much darker, with only a soft sheen
        // (water fills the weave); hair is handled above; blood keeps its own.
        if (skinLit) {
            albedo *= mix(1.0, 0.86, wet);
            roughness = mix(roughness, min(roughness, 0.3), wet); // a thin film, not a glaze
        } else if (!strands && vMaterial != MAT_EYE && vMaterial != MAT_BLOOD) {
            // (bright cotton darkens most: wet, it lets light into the weave and out the far side)
            float bright = dot(albedo, vec3(0.333));
            albedo *= mix(1.0, mix(0.5, 0.36, clamp(bright * 1.5, 0.0, 1.0)), wet);
            roughness = mix(roughness, max(roughness * 0.85, 0.55), wet); // water fills the weave: no gloss
        }
    } else {
        // Wetness W5: every material wets and dries its own way.
        bool sealed = vMaterial == MAT_PAINT || vMaterial == MAT_METAL || vMaterial == MAT_CARGLASS || vMaterial == MAT_GLASS ||
                      vMaterial == MAT_WINDOW || vMaterial == MAT_LAMP || vMaterial == MAT_SIGN || vMaterial == MAT_EMISSIVE ||
                      vMaterial == MAT_WATER || vMaterial == MAT_ICE || vMaterial == MAT_BLOOD || vMaterial == MAT_RAIN || vMaterial == MAT_NEON || pane;
        bool sheltered = any(greaterThan(indoorLight(P), vec3(0.0)));
        float soak = sheltered ? 0.0 : clamp(uWetFx.x, 0.0, 1.0);
        float dist = length(uCameraPos - P);
        if (sealed) {
            // Glass, paint and metal take no water in: they stay their colour, a
            // touch glossier, with drops standing on them (paneDrops) until they dry.
            float amount = sheltered ? 0.0 : clamp(max(uWetFx.y, smoothstep(0.1, 1.5, uRainFx.x)), 0.0, 1.0);
            bool glassy = vMaterial == MAT_CARGLASS || vMaterial == MAT_GLASS || vMaterial == MAT_WINDOW;
            if (wall && vMaterial != MAT_CARGLASS && vMaterial != MAT_PAINT) {
                // Building glass and metal: rain only reaches the side the wind drives it at.
                float drive = clamp(-dot(N.xz, uWind.xy) / 6.5, 0.0, 1.0);
                amount *= 0.15 + 0.85 * drive;
            }
            if ((glassy || vMaterial == MAT_PAINT) && amount > 0.01 && dot(N, V) > 0.0) {
                float running = smoothstep(0.3, 4.0, uRainFx.x) * (sheltered ? 0.0 : 1.0);
                float cover;
                vec3 Nd = waterOnPane(vObjPos, normalize(vObjNormal), normalize(vObjUp), N, amount * (vMaterial == MAT_PAINT ? 0.85 : 1.0),
                                      running, uTime, vMaterial == MAT_PAINT ? 0.009 : 0.014, dist, cover);
                N = Nd;
                roughness = mix(roughness, 0.03, cover);
                if (vMaterial == MAT_PAINT) mirror = max(mirror, cover * 0.4);
                // Far off, the drops are only a haze that blurs the reflection.
                roughness = mix(roughness, max(roughness, 0.14), amount * smoothstep(5.0, 14.0, dist) * (glassy ? 1.0 : 0.4));
            }
            if (vMaterial == MAT_METAL) roughness = mix(roughness, roughness * 0.6, max(wet, amount));
        } else {
            float surf;
            if (wall) {
                // Wind-driven rain: drops fall at ~6 m/s, so a 6 m/s wind drives them in at 45
                // degrees onto the walls facing it; the lee walls stay dry. Water gathers at the
                // top and down from ledges and sills in streaks; soaked brick keeps the pattern
                // for hours after.
                float drive = clamp(-dot(N.xz, uWind.xy) / 6.5, 0.0, 1.0);
                float streak = valueNoise(vec2(across * 2.3, P.y * 0.12)) * 0.6 + valueNoise(vec2(across * 9.0, P.y * 0.7)) * 0.4;
                float rainNow = sheltered ? 0.0 : smoothstep(0.2, 8.0, uRainFx.x) * (0.12 + 0.88 * drive);
                surf = clamp(max(rainNow, soak * (0.2 + 0.8 * drive)) * (0.45 + 0.75 * streak) - 0.05, 0.0, 1.0);
                if (plant) surf *= 0.6;
            } else {
                // Drying out: the high points of the surface's grain dry first, the hollows last.
                float hi = valueNoise(P.xz * 1.7) * 0.55 + valueNoise(P.xz * 7.3) * 0.3 + valueNoise(P.xz * 0.23) * 0.15;
                surf = smoothstep(hi - 0.12, hi + 0.12, wet * 1.3 - 0.15);
                if (vMaterial == MAT_ASPHALT) surf = max(surf, wet > 0.99 ? 1.0 : 0.0);
            }
            if (sheltered) surf = 0.0;
            // What soaked in: concrete dries in blotches with its joints darkest, soil and
            // brick stay dark for hours; asphalt takes little in.
            float inside = soak;
            if (vMaterial == MAT_CONCRETE) {
                vec2 tile = fract(P.xz / 2.0);
                float joint = (!wall && (min(tile.x, 1.0 - tile.x) < 0.02 || min(tile.y, 1.0 - tile.y) < 0.02)) ? 1.0 : 0.0;
                inside = soak * max(smoothstep(0.25, 0.75, valueNoise(P.xz * 0.8) * 0.7 + soak * 0.5), joint);
            } else if (vMaterial == MAT_ASPHALT) {
                inside = soak * 0.3;
            } else if (vMaterial == MAT_TERRAIN || vMaterial == MAT_ROCK || vMaterial == MAT_FACADE || vMaterial == MAT_PLAIN) {
                inside = soak * smoothstep(0.2, 0.6, valueNoise(P.xz * 0.5 + P.y * 0.3) * 0.6 + soak * 0.6);
            }
            if (wall) inside = 0.0; // (the walls' own soaking is in surf)
            float dark = max(surf, inside * 0.85);
            // How much darker each gets wet (Lekner & Dorf 1988: water in the pores
            // traps light by total internal reflection; dark grain darkens most).
            float k = vMaterial == MAT_ASPHALT ? 0.55 : vMaterial == MAT_CONCRETE ? 0.64 : vMaterial == MAT_FACADE ? 0.6 :
                      vMaterial == MAT_TERRAIN ? 0.7 : (leaves || vMaterial == MAT_FOLIAGE) ? 0.85 : vMaterial == MAT_ROCK ? 0.62 : 0.68;
            albedo *= mix(1.0, k, dark);
            // Only standing water shines; soaked-in water just darkens.
            float gloss = surf * (wall ? 0.6 : 1.0);
            float rWet = vMaterial == MAT_ASPHALT ? 0.12 : vMaterial == MAT_CONCRETE ? 0.3 : plant ? 0.45 : wall ? 0.4 : 0.22;
            roughness = mix(roughness, min(roughness, rWet), gloss);
            mirror = max(mirror, gloss * (wall ? 0.0 : (plant ? 0.03 : vMaterial == MAT_ASPHALT ? 0.25 : 0.1)));
            wet = gloss;
        }
    }

    float ao = texAO * ((wall && vMaterial != MAT_WINDOW) ? mix(0.6, 1.0, smoothstep(0.0, 3.0, P.y)) : 1.0);
    float contact = groundOcclusion(P, N);
    ao *= contact;
    // Specular anti-aliasing (Tokuyoshi & Kaplanyan 2019): where the normal
    // swings within a pixel (ripples, rain rings, window reveals, far-off
    // bumps) the highlight is spread over the pixel instead of flashing as one
    // over-bright dot. Widens alpha^2 by the normal's screen-space variance.
    {
        vec3 dNx = dFdx(N), dNy = dFdy(N);
        float kernel = min(0.5 * (dot(dNx, dNx) + dot(dNy, dNy)), 0.18);
        float a2 = roughness * roughness * roughness * roughness;
        roughness = sqrt(sqrt(clamp(a2 + kernel, 0.0, 1.0)));
    }
    float NdotV = max(dot(N, V), 1e-4);
    float a = max(roughness * roughness, 0.002);
)GLSL" +
R"GLSL(    vec3 f0 = mix(vec3(f0s), albedo, metal);
    vec3 diffuseColor = albedo * (1.0 - metal);

    // The static world (params.w flag 64) is on the city's grid: a blackout puts its lights out.
    float grid = 1.0;
    if ((int(max(vDrawParams.w, 0.0) + 0.5) & 64) != 0) {
        grid = gridPower(P.xz);
        if (vMaterial == MAT_FACADE || vMaterial == MAT_WINDOW || vMaterial == MAT_GLASS || vMaterial == MAT_SIGN ||
            vMaterial == MAT_EMISSIVE || vMaterial == MAT_INTERIOR || vMaterial == MAT_LIGHTSPRITE)
            emissive *= grid;
    }
    vec3 color;
    vec3 ambientPart = vec3(0.0);
    // Interior surfaces take the room's own light where the game has given the room one (a
    // dim museum, a bright food hall, warm in homes, cooler in offices), else the standard
    // warm ceiling light, dimmed in a blackout (seen from the dark street: not a glare).
    vec3 volumeLight = indoorLight(P);
    vec3 roomLight = vMaterial == MAT_INTERIOR ? (any(greaterThan(volumeLight, vec3(0.0))) ? volumeLight * 1.05
                                                  : vec3(1.0, 0.9, 0.76) * 1.05 * mix(0.05, 1.0, grid) * mix(1.0, 0.2, uNightLights))
                                               : volumeLight;
    bool indoors = any(greaterThan(roomLight, vec3(0.0)));
    float shadow = 1.0;
    // Light hair passes light on down between its strands, dark hair swallows it: blonde stays bright all through.
    if (strandRibbon) strandShade = mix(mix(0.40, 0.7, clamp(max(albedo.r, max(albedo.g, albedo.b)) * 2.5, 0.0, 1.0)), 1.0, strandShade);
    if (indoors) {
        float up = max(N.y, 0.0), down = max(-N.y, 0.0);
        float lightAmount = 0.75 + 0.55 * up - 0.35 * down + 0.16 * N.x + 0.07 * N.z; // a little stronger from the window side
        vec3 Lc = normalize(vec3(0.2, 1.0, 0.3));
        vec3 H = normalize(Lc + V);
        float NdotL = clamp(dot(N, Lc), 0.0, 1.0);
        vec3 spec = D_GGX(clamp(dot(N, H), 0.0, 1.0), a) * V_SmithGGX(NdotV, NdotL, a) * fresnel3(f0, clamp(dot(V, H), 0.0, 1.0));
        // The room in its shine (see the D3D12 twin).
        vec3 roomLo, roomHi;
        roomAround(P, roomLo, roomHi);
        vec2 roomBrdf = envBRDF(NdotV, roughness);
        vec3 shine = roomReflection(reflect(-V, N), roughness, roomLo, roomHi) * (f0 * roomBrdf.x + roomBrdf.y);
        shine *= clamp(pow(NdotV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao, 0.0, 1.0);
        gInRoom = true;
        gRoomLo = roomLo;
        gRoomHi = roomHi;
        color = (diffuseColor * lightAmount * ao + spec * NdotL * 0.15 + shine) * roomLight + emissive +
                localLights(P, N, V, diffuseColor, f0, a, NdotV) * ao; // the furniture's own lamps, in this room
        // The room's own ceiling lamps: pools of light under each fitting, falling off to the corners.
        color += localLightsOf(P, N, V, diffuseColor, f0, max(a, 0.25), NdotV, true) * ao; // rough: no sparkle off plaster
        ambientPart = (diffuseColor * lightAmount * ao + shine * 0.6) * roomLight * 0.78;
        if (vMaterial == MAT_INTERIOR) {
            float v = 0.9 + 0.15 * valueNoise(vUV * 2.0); // on the surface's own coordinates: world ones slid over a moving lift car's floor and walls
            color *= v;
            ambientPart *= v;
        }
        mirror = 0.0;
#ifndef PROBE
        // Polished stone indoors (a lobby's honed floor, a granite top): the room in it, from the
        // scene probe (taken at the camera, so near the eye it is the room itself), strongest at
        // a grazing angle. Rougher surfaces keep only the lamps' highlights.
        if (vMaterial == MAT_INTERIOR && roughness < 0.2 && N.y > 0.7 && uProbeOn != 0) { // floors only, as Direct3D 12
            float Fp = 0.04 + 0.96 * pow(1.0 - NdotV, 5.0);
            float w = clamp((0.08 + 0.9 * Fp) * (1.0 - roughness / 0.2) * uReflect, 0.0, 0.75);
            color = mix(color, probeLookup(reflect(-V, N), 1.0), w);
            ambientPart *= 1.0 - w;
        }
#endif
    } else {
        // People (skin, eyes, hair, their clothes): a soft penumbra (see sunShadowSoft).
        bool personShade = vMaterial == MAT_SKIN || vMaterial == MAT_EYE || vMaterial == MAT_STRANDS || ownWet || vNoSnow > 0.5;
        shadow = (personShade ? sunShadowSoft(vMaterial == MAT_SKIN ? 3.0 : 2.2, vMaterial == MAT_SKIN) : sunShadow()) * contact * cloudShadow(P);
        // The deepest creases of skin are finer than the shadow map: the baked shade keeps the sun out (see the Direct3D 12 shader).
        if (vMaterial == MAT_SKIN) shadow *= smoothstep(0.08, 0.40, (texAO - 0.2) / 0.8);
        float NdotLraw = dot(N, L);
        float NdotL = clamp(NdotLraw, 0.0, 1.0);
        vec3 H = normalize(L + V);
        vec3 F = fresnel3(f0, clamp(dot(V, H), 0.0, 1.0));
        vec3 radiance = uSunColor * uSunIntensity * PI;
        vec3 diffuse = diffuseColor / PI * (1.0 - F) * NdotL;
        if (skinLit) {
            // Subsurface scattering: light enters the skin and comes out a
            // little further on, red travelling furthest (blood), so the
            // shadow line is soft and warm and the fine bumps soften in red.
            diffuse = diffuseColor / PI * skinScatter(Ngeo, N, L);
        } else if (vMaterial == MAT_EYE) {
            diffuse = diffuseColor / PI * clamp((NdotLraw + 0.2) / 1.2, 0.0, 1.0);
        }
        if (leaves) {
            // Light passes through thin leaves: a soft glow on the shaded
            // side, strongest looking toward the sun.
            float wrap = clamp((NdotLraw + 0.6) / 1.6, 0.0, 1.0);
            float through = pow(clamp(dot(-V, L), 0.0, 1.0), 3.0) * 0.6 + 0.25;
            diffuse = diffuseColor / PI * (wrap * 0.8 + through * clamp(-NdotLraw + 0.3, 0.0, 1.0) * vec3(0.9, 1.0, 0.55));
        }
        // The sun is a disc 0.53 degrees across, not a point: same widening as the lamps.
        vec3 spec = D_GGX(clamp(dot(N, H), 0.0, 1.0), min(a + 0.0016, 1.0)) * V_SmithGGX(NdotV, NdotL, a) * F * NdotL;
        if (vMaterial == MAT_PAINT && paintFlake > 0.0) {
            // Metallic flake: tiny mirrors (~0.7 mm) under the clear coat, each tilted its own way,
            // so the sun glints off a scatter of them, moving as you walk round the car.
            vec3 cell = floor(P * 1500.0);
            vec3 tilt = vec3(hash12(cell.xy + cell.z * 0.37), hash12(cell.yz + 11.3), hash12(cell.zx + 5.1)) - 0.5;
            vec3 fn = normalize(N + tilt * 0.7);
            float fade = clamp(1.0 - length(uCameraPos - P) / 14.0, 0.0, 1.0);
            float g = pow(clamp(dot(fn, H), 0.0, 1.0), 900.0) * step(0.5, hash12(cell.xz * 1.7 + cell.y));
            vec3 fc = mix(vec3(1.0), albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02), 0.55);
            spec += fc * (g * 0.7 * paintFlake * fade * NdotL);
        }
        if (skinLit) {
            // Two highlights: the oily film (sharp) and the skin's own roughness (broad).
            // (The film is thin and broken up by the pores: a third of the light at most, and not mirror sharp.
            // Weighted 0.55 on top of a full broad lobe, every face in the crowd looked oiled.)
            float a1 = max(a * 0.7, 0.002), a2 = min(a * 1.7, 1.0);
            spec = (D_GGX(clamp(dot(N, H), 0.0, 1.0), a1 + 0.0016) * V_SmithGGX(NdotV, NdotL, a1) * 0.25 +
                    D_GGX(clamp(dot(N, H), 0.0, 1.0), a2) * V_SmithGGX(NdotV, NdotL, a2) * 0.75) * F * NdotL;
            if (!skinDetail) spec *= specOcclusion(NdotV, ao, roughness); // (no pore map: at least its creases hold no highlight)
        }
        if (skinDetail) spec *= skinCavity * specOcclusion(NdotV, ao, roughness);
        if (person && vMaterial == MAT_PLAIN && !strands && metal < 0.5) {
            // Fabric: a little of the broad highlight, the rest as sheen.
            vec3 sheenCol = mix(albedo, vec3(1.0), 0.12) * 0.22 * smoothstep(0.0, 0.4, NdotL); // (see the D3D12 shader)
            spec = spec * 0.08 + sheenCol * D_Charlie(clamp(dot(N, H), 0.0, 1.0), 0.65) * V_Neubelt(NdotV, max(NdotL, 1e-4)) * NdotL;
        }
        if (strands) {
            // Hair: a sharp white sheen and a softer tinted one, both running
            // across the strands (Kajiya-Kay), and light that wraps around.
            vec3 T = strandT - N * dot(strandT, N);
            T = dot(T, T) > 1e-12 ? normalize(T) : vec3(0.0, 1.0, 0.0);
            float wrap = clamp((NdotLraw + 0.5) / 1.5, 0.0, 1.0);
            float t1 = dot(T, H);
            vec3 T2 = normalize(T + N * 0.2);
            float t2 = dot(T2, H);
            float s1 = pow(sqrt(max(1.0 - t1 * t1, 0.0)), 140.0);
            float s2 = pow(sqrt(max(1.0 - t2 * t2, 0.0)), 28.0);
            vec3 tint = albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02);
            diffuse = diffuseColor / PI * wrap;
            spec = (vec3(0.085) * s1 + tint * 0.075 * s2) * (1.0 + 1.6 * wet) * clamp(NdotLraw * 0.8 + 0.25, 0.0, 1.0); // silky
        }
        if (strandRibbon) {
            vec3 scatter;
            spec = hairLobes(normalize(strandT), V, L, albedo, mix(0.34, 0.30, wet), scatter) * (1.0 + 0.8 * wet) * vStrand * strandShade * 0.75 // (once, not squared: squared, only the top strands glinted, each a lone bright dash across the crown)
                * (1.4 - 0.85 * smoothstep(0.55, 1.0, vUV.y)); // (the ends, thinning and turned every way, glint less) // a thin glint on the strands on top
            diffuse = scatter * strandShade;
        }
        if (fur) {
            // Fur: light wraps round and scatters through the coat (soft terminator,
            // a fuzzy glow at the rim), with a dull sheen running across the hairs,
            // which stand a little off the skin (Kajiya-Kay on the tilted strand).
            // The hair's direction: down the coat as it hangs (the smooth normal's own slope,
            // so the sheen flows across the body instead of banding with its triangles).
            vec3 T = vec3(0.0, -1.0, 0.0) - N * (-N.y);
            T = dot(T, T) > 1e-6 ? normalize(T) : normalize(strandT - N * dot(strandT, N) + vec3(1e-4, 0.0, 0.0));
            T = normalize(T + N * (0.35 + 0.5 * furH));
            float wrap = clamp((NdotLraw + 0.55) / 1.55, 0.0, 1.0);
            float t1 = dot(T, H);
            float t2 = dot(normalize(T + N * 0.3), H);
            float s1 = pow(sqrt(max(1.0 - t1 * t1, 0.0)), 60.0);
            float s2 = pow(sqrt(max(1.0 - t2 * t2, 0.0)), 12.0);
            vec3 tint = albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02);
            float rim = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.0) * 0.35;
            diffuse = diffuseColor / PI * (wrap + rim * clamp(NdotLraw + 0.4, 0.0, 1.0));
            spec = (vec3(0.04) * s1 + tint * 0.06 * s2) * (1.0 + 1.2 * wet) * clamp(NdotLraw * 0.8 + 0.25, 0.0, 1.0) * furShade;
        }
        vec3 direct = (diffuse + spec) * radiance * shadow;
        if (skinDetail && skinThin > 0.01) {
            // Back-lit: the sun through ears, nostrils, lips and fingers (the
            // baked thinness picks the distance through; thick parts pass nothing).
            // The sun shadow's bias is far wider than an ear, so it only says
            // whether a building or a tree is between the head and the sun;
            // the far side must be in the sun too (1.2 cm in: behind an ear
            // that's open air, behind a lower lid or a lip it's under the brow
            // or the nose, which glowed orange at noon).
            float through = clamp(0.3 - NdotLraw, 0.0, 1.0);
            vec3 tr = skinTransmittance(mix(2.6, 0.55, skinThin)) * skinThin * 0.15; // (an ear glows, it is not a lamp: as Direct3D 12)
            float farSide = sunShadowAt(P - Ngeo * 0.012);
            direct += diffuseColor * tr * through * radiance / PI * shadow * farSide * clamp(1.4 * ao, 0.0, 1.0) *
                      smoothstep(0.24, 0.5, texAO); // (never on the inner side of a lip)
        }
        vec3 hemi = mix(uGroundBounce, uSkyZenith * 0.6 + uSkyHorizon * 0.4, N.y * 0.5 + 0.5);
        // The inside of a car (uv.y -1: the cabin's trim and the parts in the engine bay; -2: cabin
        // parts in a full clear coat; untextured plain or painted parts, and the trim scans). Daylight reaches them
        // from every side, through the glass and the open doors and lids, and the sunlit street and
        // body throw more in, which one sky hemisphere over the surface misses: in full sun the black
        // trim, the footwells and the bay's near side went to flat black. Their sky and bounce light
        // is lifted up to 3x (a black footwell in full sun then reads like the street in shade), in
)GLSL" +
R"GLSL(        // daylight only: the lift fades out with the sun (the moon is ~0.1), so a cabin at night
        // stays dark. Same in Direct3D 12.
        if ((vLayer < 0 || carTrim) && (vMaterial == MAT_PLAIN || vMaterial == MAT_PAINT) &&
            (abs(vUV.y + 1.0) < 2e-3 || abs(vUV.y + 2.0) < 2e-3))
        {
            // The extra light is mostly the sunlit street, the body and the cabin itself bouncing in: near neutral,
            // a touch warm, not the sky's blue (a lift of the sky colour alone turned black leather navy).
            vec3 bounce = dot(hemi, vec3(0.2126, 0.7152, 0.0722)) * vec3(1.04, 1.0, 0.93);
            hemi += 2.0 * smoothstep(0.3, 1.5, uSunIntensity) * mix(hemi, bounce, 0.75);
        }
        // Skin's creases stay a little warm (light bounces around inside them: red survives; stronger went orange under a jaw).
        vec3 ao3 = skinLit ? pow(vec3(ao), vec3(0.75, 0.92, 1.0)) : vec3(ao);
        ao3 *= skinFold; // folds: plain shade, not the warm crease colour
        if (strandRibbon) ao3 *= strandShade;
        vec3 ambient = diffuseColor * hemi * uAmbientIntensity * ao3;
        // Bare metal inside a car (uv.y -1: the engine bay's cam covers, runners, brackets; cabin fittings) has almost no
        // diffuse colour, so the cabin lift above never reached it and the bay sat darker than the body round it. In
        // daylight it gets a moderate share of the same neutral bounce as a broad sheen in its own metal colour.
        if (vMaterial == MAT_METAL && abs(vUV.y + 1.0) < 2e-3)
            ambient += f0 * f0 * dot(hemi, vec3(0.2126, 0.7152, 0.0722)) * 0.5 * (0.25 + 0.75 * max(N.y, 0.0)) *
                       smoothstep(0.3, 1.5, uSunIntensity) * uAmbientIntensity * ao3; // (about a third of the cabin lift, in the metal's own
                       // grey and mostly on its upward faces: an even lift turned trumpets and runners into flat white plastic)
        if (strandRibbon) {
            // The sky's sheen on hair runs along each strand (its R lobe lit from above, and
            // a little from the horizon), so even dark hair in shade shows its strands.
            vec3 sc;
            vec3 T = normalize(strandT);
            vec3 up, side;
            vec3 sheen = hairLobes(T, V, vec3(0.0, 1.0, 0.0), albedo, 0.5, up) * uSkyZenith +
                         hairLobes(T, V, normalize(vec3(V.x, 0.3, V.z)), albedo, 0.5, side) * uSkyHorizon * 0.5;
            // ...and what gets in between the hairs comes out again in their own colour (as Direct3D 12).
            ambient += (sheen * 0.4 * vStrand + (up * uSkyZenith + side * uSkyHorizon) * 8.0) * uAmbientIntensity * ao * strandShade;
        }
        // Hair under a street lamp: a fibre's own faint glint, not a broad grey shine off every strand
        // (each lamp's highlight on dark hair read silver-white at night).
        bool hairLit = strands || strandRibbon;
        color = direct + ambient + emissive + localLights(P, N, V, diffuseColor, hairLit ? f0 * 0.3 : f0, hairLit ? max(a, 0.36) : a, NdotV) * ao3;
        ambientPart = ambient;
    }

    // How fast the mirrored direction turns from one pixel to the next (a curved hull, a normal map's
    // ripples): a reflection read sharper than that breaks up into hard blotches of cloud and city (polished
    // bare metal on the aircraft). So the probe is read at the level whose texel covers that turn (about
    // 64 texels a radian at its top level), as a filtered cube map would be. Worked out here, outside any
    // branch, so the derivatives are good.
    vec3 reflTurnX = dFdx(reflect(-V, N)), reflTurnY = dFdy(reflect(-V, N));
    float reflFootprintLod = log2(max(sqrt(max(dot(reflTurnX, reflTurnX), dot(reflTurnY, reflTurnY))) * 64.0, 1.0));
    // Reflections: the scene probe (the streets and buildings around), or just the sky.
    if (!indoors) {
        vec2 brdf = envBRDF(vMaterial == MAT_SKIN ? max(NdotV, 0.24) : NdotV, roughness);
        vec3 envSpec = f0 * brdf.x + brdf.y;
        // (as Direct3D 12) Cloth scatters what is around it and never shows it; no street mirrored inside a
        // mouth; skin seen edge-on breaks the reflection up (it drew pale streaks down jaws and necks).
        if (person && vMaterial == MAT_PLAIN && !strands && metal < 0.5) envSpec *= 0.30;
        if (vMaterial == MAT_SKIN) envSpec *= smoothstep(0.2, 0.5, texAO) * (1.0 - 0.60 * smoothstep(0.45, 0.88, 1.0 - NdotV));
        if (vMaterial == MAT_SKIN && !skinDetail) envSpec *= specOcclusion(NdotV, ao, roughness);
        if (strandRibbon) envSpec = vec3(0.03) * strandShade; // a fibre reflects ~5% all round (Marschner R), no grazing flare at a ribbon's edges
        vec3 R = reflect(-V, N);
        vec3 refl;
        // Inside a car the street probe is mostly hidden (the cabin round the surface sees itself, dark): its blocky,
        // low-detail street came out in camouflage patches on glossy carbon and leather. Blurrier and weaker there.
        // (Clear-coated cabin parts, carbon and the -2 gloss parts, keep a sharp reflection: their highlight is the look.)
        bool cabinGloss = abs(vUV.y + 2.0) < 2e-3 || (carTrim && abs(vUV.x - 11.0) < 2e-3);
        bool cabinSurf = (vLayer < 0 || carTrim) && (vMaterial == MAT_PLAIN || vMaterial == MAT_PAINT) &&
                         abs(vUV.y + 1.0) < 2e-3 && !cabinGloss;
        if (cabinSurf) envSpec *= 0.45;
#ifndef PROBE
        if (uProbeOn != 0) {
            refl = probeLookup(R, cabinSurf ? 4.5 : max(clamp(roughness * 5.0, 2.0, 4.0), min(reflFootprintLod, 4.5)));
        } else
#endif
        {
            refl = mirror > 0.05 ? skyWithClouds(R, uTime) : skyColor(R);
            refl = mix(refl, uGroundBounce * 0.5, smoothstep(0.05, -0.3, R.y));
            refl = mix(refl, uSkyHorizon * 0.5 + uGroundBounce * 0.5, clamp(roughness * 1.2, 0.0, 1.0));
            if (vMaterial == MAT_CARGLASS)
                refl *= 0.55; // the street and buildings reflected in it are darker than open sky
        }
        // Fresnel with roughness (Fdez-Aguera 2019): glass reflects ~4% of
        // what is in front of it looking straight on (water 2%), nearly all of
        // it at a grazing angle, and a rough surface never becomes a full
        // mirror. No flat floor on top: that made every window glare head-on.
        float F = f0s + (max(1.0 - roughness, f0s) - f0s) * pow(1.0 - NdotV, 5.0);
        float mirrorWeight = clamp(mirror * F * uReflect, 0.0, 1.0);
        if (skinDetail) envSpec *= skinCavity * specOcclusion(NdotV, ao, roughness);
        color = mix(color, refl, mirrorWeight) + refl * envSpec * ao * eyeOcc * (1.0 - mirrorWeight) * 0.6 * uReflect;
        ambientPart *= 1.0 - mirrorWeight;
    }

    // Gems: the light the stone sends back out of its body (fire and brilliance),
    // tinted by its colour, as bright as the light falling on it.
    if (vMaterial == MAT_GEM && gemClear > 0.0) {
        vec3 keyDir = indoors ? normalize(vec3(0.15, 1.0, 0.1)) : normalize(uSunDir);
        vec3 lit = indoors ? roomLight * 1.4 : uSunColor * uSunIntensity * PI * 0.12 * shadow + uSkyZenith * uAmbientIntensity * 0.6;
        vec3 fire = gemFire(gemNf, V, gemIor, keyDir, floor(gemNf * 23.0) + floor((P - floor(P / 64.0) * 64.0) * 7.0));
        vec3 tint = mix(vec3(1.0), gemBody / max(max(gemBody.r, max(gemBody.g, gemBody.b)), 0.02), 0.85);
        color += fire * tint * lit * gemClear * 0.35 * (1.0 - fresnel3(f0, NdotV).r);
    }

    bool haze = (int(max(vDrawParams.w, 0.0) + 0.5) & 256) != 0;
    bool flame = (int(max(vDrawParams.w, 0.0) + 0.5) & 512) != 0;
    bool flipbook = (int(max(vDrawParams.w, 0.0) + 0.5) & 32768) != 0;
    if (pane && (int(max(vDrawParams.w, 0.0) + 0.5) & 8388608) != 0) {
        // The shade furniture throws on the floor (see the D3D12 twin).
        color = vec3(0.0);
        ambientPart = vec3(0.0);
        paneAlpha = clamp(vUV.x, 0.0, 1.0) * 0.92;
    } else if (pane && flame && flipbook && vDrawParams.y < 0.0) {
        // Heat shimmer over a fire (flags 32 + 512 + 32768, params.y < 0): the scene
        // behind seen through rising, wobbling hot air. -y = strength. A card like the
        // flames' (uv 0..1, v down): strongest low in the middle, fading out at its edges.
        float here = length(uCameraPos - P);
        vec2 q = vec2(vUV.x * 5.0, vUV.y * 3.0 + uTime * 2.3);
        vec2 wob = vec2(valueNoise(q) - 0.5, valueNoise(q * 1.7 + vec2(4.1, uTime * 1.1)) - 0.5)
                 + 0.5 * vec2(valueNoise(q * 3.1 + 7.7) - 0.5, valueNoise(q * 2.9 - 2.3) - 0.5);
        float mask = sin(3.14159 * clamp(vUV.x, 0.0, 1.0)) * smoothstep(0.0, 0.35, vUV.y) * smoothstep(1.0, 0.55, vUV.y);
        vec2 ssz = vec2(textureSize(uSoftColor, 0));
        vec2 suv = gl_FragCoord.xy / ssz + wob * (-vDrawParams.y) * 0.012 * mask * clamp(4.0 / max(here, 1.0), 0.0, 1.5);
        float behind = texelFetch(uSoftDepth, ivec2(gl_FragCoord.xy), 0).w;
        mask *= behind > 0.0 ? clamp((behind - here) / 0.7, 0.0, 1.0) : 1.0; // not over what stands in front of it
        color = texture(uSoftColor, suv).rgb;
        ambientPart = vec3(0.0);
        paneAlpha = clamp(mask * 1.5, 0.0, 1.0);
    } else if (pane && (flame || haze) && flipbook) {
        // (or, flags 32 + 256 + 32768, the smoke column baked the same way: see below)
        // Fire from a baked simulation (flags 32 + 512 + 32768; tools/fire: Blender
        // Mantaflow, rendered from the side): a looping flipbook of 32 frames, 8 x 4
        // in one texture layer. Colour = the flame's own light; ARM = r how much it
        // covers, g how much of that is flame, b soot; normal map xy = where each pixel
        // has moved by the next frame. params.y = the clock in frames: two frames are
        // blended along that motion, so the fire flows instead of stepping.
        // x = opacity, z = brightness. Soft where it meets the car or the road.
        float opacity = clamp(vDrawParams.x, 0.0, 1.0);
        float clock = max(vDrawParams.y, 0.0);
        float f0 = floor(clock), fa = clock - f0;
        int i0 = int(mod(f0, 32.0)), i1 = int(mod(f0 + 1.0, 32.0));
        const vec2 cell = vec2(0.125, 0.25);
        float L = float(max(vLayer, 0));
        vec2 fuv = clamp(vUV, vec2(0.0), vec2(1.0));
        vec2 c0 = vec2(float(i0 % 8), float(i0 / 8)) * cell, c1 = vec2(float(i1 % 8), float(i1 / 8)) * cell;
        // A mip no coarser than 1/8 of a frame, or the frames bleed into each other.
        vec2 tsz = vec2(textureSize(uAlbedoMaps, 0).xy) * cell;
        vec2 dx = dFdx(fuv) * tsz, dy = dFdy(fuv) * tsz;
        float lod = clamp(0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-6)), 0.0, 3.0);
        vec2 mv = (textureLod(uNormalMaps, vec3(c0 + fuv * cell, L), lod).xy * 2.0 - 1.0) * 0.08;
        vec2 ua = clamp(fuv - mv * fa, vec2(0.0), vec2(1.0)), ub = clamp(fuv + mv * (1.0 - fa), vec2(0.0), vec2(1.0));
        vec3 glow = mix(textureLod(uAlbedoMaps, vec3(c0 + ua * cell, L), lod).rgb, textureLod(uAlbedoMaps, vec3(c1 + ub * cell, L), lod).rgb, fa);
        vec3 fm = mix(textureLod(uArmMaps, vec3(c0 + ua * cell, L), lod).rgb, textureLod(uArmMaps, vec3(c1 + ub * cell, L), lod).rgb, fa);
        float here = length(uCameraPos - P);
        float behind = texelFetch(uSoftDepth, ivec2(gl_FragCoord.xy), 0).w; // 0 = sky
        float soft = (behind > 0.0 ? clamp((behind - here) / 0.7, 0.0, 1.0) : 1.0) * smoothstep(0.3, 1.2, here);
        // The frame's own edges (the smoke runs off its top): faded, not cut off in a line.
        soft *= smoothstep(0.0, 0.18, fuv.y) * smoothstep(0.0, 0.08, fuv.x) * smoothstep(1.0, 0.92, fuv.x);
        float cover = clamp(fm.r * opacity * soft, 0.0, 1.0);
        // Soot: lit like the smoke column (no sheen), black where thick.
        vec3 sootLit = indoors ? roomLight * 1.4
                               : uSunColor * uSunIntensity * PI * 0.12 * (0.35 + 0.65 * max(normalize(uSunDir).y, 0.0)) + uSkyZenith * uAmbientIntensity * 0.6;
        // Deeper towards orange the cooler it is: green and blue fall away faster, so only
        // the hottest core stays near white (the baked colours, scaled up, read as pale steam).
        glow = pow(max(glow, 0.0), vec3(1.0, 1.3, 2.1));
        if (haze && vDrawParams.y < 0.0) {
)GLSL" +
R"GLSL(            // A puff of the smoke column (fx/SmokeColumn: params.y = -(1 + its turn)). It has no outline
            // of its own: a soft round falloff, its lumps and torn edges cut from one field of rising
            // turbulence in world space (across the view and up), so the puffs overlapping in a column
            // share it and merge into one torn mass instead of reading as separate balls. Lit from the
            // sun's side by the same field (its tops, where it rises towards the light) and only a little
            // by the puff's own roundness; its underside orange over the flames (z).
            // Its own fade into what stands behind it, over a puff's depth (3 m) rather than 0.7 m, averaged
            // over the pixel and a ring of eight points 8 px round it. Per pixel, a puff drifting by a wall
            // traced every window recess and blown-out edge as a sharp dark line (worst after DLSS: 12-31 PC
            // check); against the farthest of four taps 12 px out it switched in big steps a tap's width
            // from every edge (hard pale stairs round a blast's rubble). Nine even shares blur it in small steps.
            {
                ivec2 sp = ivec2(gl_FragCoord.xy), sz = textureSize(uSoftDepth, 0) - 1;
                float sum = behind > 0.0 ? clamp((behind - here) / 3.0, 0.0, 1.0) : 1.0;
                for (int t = 0; t < 8; ++t) {
                    const ivec2 ring[8] = ivec2[8](ivec2(8, 0), ivec2(6, 6), ivec2(0, 8), ivec2(-6, 6), ivec2(-8, 0), ivec2(-6, -6),
                                                   ivec2(0, -8), ivec2(6, -6));
                    float b2 = texelFetch(uSoftDepth, clamp(sp + ring[t], ivec2(0), sz), 0).w;
                    sum += b2 > 0.0 ? clamp((b2 - here) / 3.0, 0.0, 1.0) : 1.0;
                }
                soft = sum / 9.0 * smoothstep(0.3, 1.2, here);
            }
            float turn = -vDrawParams.y - 1.0;
            // A blast's fireball (fx/ExplosionFx: z = 4 + its heat, 0 cold soot .. 1 orange-yellow ..
            // 1.2 white-hot): the same puff, burnt from inside by a temperature cut from the same field,
            // so fire and soot fold through each other in one torn mass and it cools into its cloud.
            float fireHeat = vDrawParams.z > 3.5 ? vDrawParams.z - 4.0 : -1.0;
            bool fireball = fireHeat > -0.5;
            vec2 cq = (fuv - 0.5) * 2.0; // -1..1 across the card, y down
            float rr = length(cq);
            vec3 Vh = vec3(uCameraPos.x - P.x, 0.0, uCameraPos.z - P.z);
            Vh = length(Vh) > 1e-4 ? normalize(Vh) : vec3(0.0, 0.0, 1.0);
            vec3 Rh = vec3(Vh.z, 0.0, -Vh.x);
            // The field: plain world space, rising with the smoke (~1.3 m/s; a fireball churns a little faster and
            // finer) and turned off the noise's grid. (Not on the view's axes: worked out per pixel, their
            // tiny turn across the screen times the world's coordinates, thousands of metres, made the
            // field race sideways into vertical streaks.)
            vec3 wq = vec3(P.x, P.y - uTime * (fireball ? 1.8 : 1.3), P.z) * (fireball ? 0.55 : 0.42);
            wq = vec3(wq.x * 0.8 - wq.y * 0.6, wq.x * 0.6 + wq.y * 0.8, wq.z * 0.9 + wq.x * 0.3) + vec3(turn * 0.05, 0.0, 0.0);
            float fw = length(fwidth(wq));
            // Four octaves, the finer ones dropped for their mean once they're under a couple of pixels:
            // the fine one gives each puff its small curls and broken edges close up.
            float aa1 = clamp(1.6 - fw * 2.1 * 4.2, 0.0, 1.0), aa2 = clamp(1.6 - fw * 4.4 * 4.2, 0.0, 1.0), aa3 = clamp(1.6 - fw * 9.3 * 4.2, 0.0, 1.0);
            // (The finer octaves are only worked out where they show: on the PC the effect budget sits near
            // its five screens of smoke with burning cars about, so every sample of every puff pixel counts.)
            float n1 = valueNoise3(wq), n2 = aa1 > 0.0 ? valueNoise3(wq * 2.1 + 3.7) : 0.5;
            float n3 = aa2 > 0.0 ? valueNoise3(wq * 4.4 - 1.9) : 0.5;
            float n4 = aa3 > 0.0 ? valueNoise3(wq * 9.3 + 5.3) : 0.5;
            float lump = n1 * 0.46 + mix(0.5, n2, aa1) * 0.28 + mix(0.5, n3, aa2) * 0.16 + mix(0.5, n4, aa3) * 0.10;
            // Lit tops: the two coarse octaves a little way down the field against the same here (the fine
            // ones only add speckle to the light).
            vec3 wu = wq + vec3(0.6, -0.8, 0.0) * 0.18;
            float coarse = n1 * 0.46 + mix(0.5, n2, aa1) * 0.28;
            float coarseDown = valueNoise3(wu) * 0.46 + (aa1 > 0.0 ? mix(0.5, valueNoise3(wu * 2.1 + 3.7), aa1) : 0.5) * 0.28;
            float topLit = clamp(0.5 + (coarse - coarseDown) * 8.0, 0.0, 1.0);
            // Soft round falloff, eaten from its edge inwards by the field: torn, never a drawn outline,
            // and soft over a wide band, so the puffs of a column blend where they meet.
            float fall = clamp(1.0 - rr * rr, 0.0, 1.0);
            fall *= fall; // (a smooth bell: no slope at its rim, so no edge to see)
            float dens = fall * 2.0 + (lump - 0.5) * (fireball ? 3.0 : 2.4) - (fireball ? 0.3 : 0.2); // (torn: the field eats into it)
            // (Faded out before the card's round rim: past it the field alone could still give the card some cover
            // where its lumps run high, right out to the straight edges of its quad, which showed through a cloud
            // of puffs as a hard rectangle and a seam across it, PC one-puff test 12-28.)
            // (And over its outer half, torn by the field: a thick puff on its own, with nothing of its column over
            // it, had its cover saturate right out to rr 0.8 and read as a solid ball with a hard round outline,
            // PC smokeceil 01-01.)
            float shape = smoothstep(0.0, 0.95, dens) * smoothstep(1.0, 0.45, rr + (lump - 0.5) * 0.5);
            cover = clamp(min(max(vDrawParams.x, 0.0), 1.3) * soft * shape * 1.3, 0.0, 1.0);
            float nx = cq.x, ny = -cq.y;
            vec3 Nw = normalize(Rh * nx * 0.45 + vec3(0.0, ny * 0.45 + (topLit - 0.5) * 1.6, 0.0) + Vh);
            vec3 Ls = normalize(uSunDir);
            float lit = clamp(dot(Nw, Ls) * 0.5 + 0.5, 0.0, 1.0);
            float upFace = clamp(Nw.y * 0.5 + 0.5, 0.0, 1.0);
            // Indoors as dark as outdoors: soot under a ceiling's lamps, lit from above, its tops a little lighter.
            // Outdoors the sky lights it all round (a blast's cloud in daylight is grey-brown, never darker
            // than the shaded walls behind it), the sun its sunward folds.
            vec3 sunPart = indoors ? roomLight * 0.26 * (0.3 + 0.7 * upFace)
                                   : uSunColor * uSunIntensity * PI * 0.12 * (0.45 + 0.55 * max(Ls.y, 0.0)) * (0.08 + 1.1 * lit * lit); // (its sunward folds lit, the rest in its own shade)
            vec3 skyPart = indoors ? roomLight * 0.07 : uSkyZenith * uAmbientIntensity * 0.8 * (0.45 + 0.35 * upFace);
            float flameGlow = 0.35 * (fireball ? 0.0 : clamp(vDrawParams.z, 0.0, 1.0)) * 0.4 * (1.0 - upFace) * (0.5 + 0.5 * lump);
            color = vAlbedo * (sunPart + skyPart) * (0.45 + 1.1 * lump) + vec3(1.0, 0.36, 0.08) * flameGlow;
            if (fireball) {
                // Its temperature: hottest at its middle, folded by a faster, finer churn so dark soot
                // curls in between the hot orange and yellow; white only where a fresh core is hottest.
                // (Churned slowly: much faster and the frames' temporal blending smeared it into flat orange.)
                vec3 hq = vec3(P.x, P.y - uTime * 2.0, P.z) * 0.8 + vec3(0.0, turn * 0.11, 0.0);
                hq = vec3(hq.x * 0.8 + hq.z * 0.6, hq.y, hq.z * 0.8 - hq.x * 0.6);
                float fold = valueNoise3(hq) * 0.62 + mix(0.5, valueNoise3(hq * 2.3 + 1.7), aa2) * 0.38;
                float T = fireHeat * (0.35 + 0.65 * fall) * (0.1 + 1.5 * fold) + (lump - 0.5) * 0.5 * clamp(fireHeat * 2.0, 0.0, 1.0); // (a cooled puff is only soot: no dull red left in it)
                vec3 fire = T < 0.5 ? mix(vec3(0.3, 0.035, 0.006), vec3(0.95, 0.24, 0.03), smoothstep(0.3, 0.5, T))
                          : T < 0.8 ? mix(vec3(0.95, 0.24, 0.03), vec3(1.0, 0.52, 0.1), (T - 0.5) / 0.3)
                                    : mix(vec3(1.0, 0.52, 0.1), vec3(1.0, 0.88, 0.66), smoothstep(1.0, 1.4, T));
                float burn = smoothstep(0.32, 0.52, T);
                vec3 sootGlow = vec3(1.0, 0.32, 0.06) * 0.05 * clamp(fireHeat, 0.0, 1.0) * (1.0 - upFace); // (soot lit from inside)
                color = mix(color * (1.0 - 0.8 * clamp(fireHeat * 2.0, 0.0, 1.0)) + sootGlow, fire * (0.55 + 1.6 * smoothstep(0.6, 1.2, T)), burn); // (fresh soot darker than the cloud it becomes)
                cover = max(cover, clamp(shape * 1.7, 0.0, 1.0) * soft); // (fire is never see-through)
            }
            // Debug view 2 on a puff (see D3D12Shaders.inl): its lighting terms, not flat.
            if (uDebugView == 2)
                color = (indoors ? vec3(0.0, 0.5, 0.0) : vec3(lit, lump, upFace)) * 0.25 / max(uExposure, 1e-4);
        } else if (haze) {
            // The smoke column (tools/fire 'plume'): colour = how much of the sun (r), the sky (g)
            // and the fire below (b) reaches the smoke seen there, worked out through the
            // simulation's own soot (black where it is thick and in its own shadow, lit at its
            // rim and on top, orange low down over the flames). The vertex colour is the soot's
            // (near black from a fire, grey from a smoulder); z = how strongly the fire lights it.
            // Faded at its top and foot as well: the column is a stack of these.
            // The card's own fades go on after the soot has been made opaque (applied before, the
            // clamp below cut them to a hard edge: steps where one card met the next at noon).
            soft /= max(smoothstep(0.0, 0.18, fuv.y) * smoothstep(0.0, 0.08, fuv.x) * smoothstep(1.0, 0.92, fuv.x), 1e-3);
            float fadeY = smoothstep(1.0, 0.88, fuv.y) * smoothstep(0.0, 0.3, fuv.y), fade = smoothstep(0.0, 0.12, fuv.x) * smoothstep(1.0, 0.88, fuv.x);
            // The column's outline: narrow at its foot, spreading as it climbs (the simulation's soot
            // fills its frame from side to side), its edges torn by rising turbulence.
            // Billows: the width swells and pinches up the column, on world height so the cards
            // stacked up it agree (on the card's own coordinates each card had its own: bands).
            float billow = valueNoise(vec2(P.y * 0.23 - clock * 0.012, P.x * 0.04 + P.z * 0.04)) * 0.65
                         + valueNoise(vec2(P.y * 0.61 + 3.3 - clock * 0.02, P.z * 0.07)) * 0.35;
            float halfW = mix(0.5, 0.36, fuv.y) * (0.72 + 0.5 * billow);
            vec2 tq = vec2(fuv.x * 4.0, P.y * 0.42 + clock * 0.045);
            tq = vec2(tq.x * 0.866 + tq.y * 0.5, tq.y * 0.866 - tq.x * 0.5);
            float tornAA = clamp(1.6 - fwidth(tq.x) * 5.1 * 2.0, 0.0, 1.0);
            float torn = valueNoise(tq) * 0.45 + valueNoise(tq * 2.3 + 5.1) * 0.35 + mix(0.5, valueNoise(tq * 5.1 - 2.7), tornAA) * 0.2;
            soft *= 1.0 - smoothstep(0.6, 1.05, abs(fuv.x - 0.5) / halfW + (torn - 0.5) * 1.0);
            cover = clamp(fm.r * opacity * soft * fadeY * (3.6 + 2.6 * fuv.y), 0.0, 1.0) * fade; // (denser low down) // (thick soot: opaque well inside its outline)
            vec3 shares = mix(textureLod(uAlbedoMaps, vec3(c0 + ua * cell, L), lod).rgb, textureLod(uAlbedoMaps, vec3(c1 + ub * cell, L), lod).rgb, fa);
            vec3 sunPart = indoors ? roomLight * 1.1 * (0.3 + 0.7 * shares.r)
                                   : uSunColor * uSunIntensity * PI * 0.12 * (0.45 + 0.55 * max(normalize(uSunDir).y, 0.0)) * (0.3 + 0.7 * shares.r); // (light gets in past the column's rim too)
            vec3 skyPart = indoors ? roomLight * 0.5 * shares.g : uSkyZenith * uAmbientIntensity * 0.6 * shares.g;
            // Rolling lumps on top of the simulation's own light: each lump's sunward top catches the
            // light and its underside goes darker (the reference car fires: black smoke reads as
)GLSL" +
R"GLSL(            // brown-grey, lumpy and lit on its tops, not a flat black shape). They rise with the clock.
            vec2 bq = vec2(fuv.x * 4.6, P.y * 0.6 + clock * 0.03);
            bq = vec2(bq.x * 0.866 - bq.y * 0.5, bq.x * 0.5 + bq.y * 0.866); // (off the noise's grid: thresholded on it, the lumps came out square)
            // (Octaves finer than a couple of pixels are dropped for their mean: far off they aliased into
            // a blocky camouflage pattern.)
            float aa1 = clamp(1.6 - fwidth(bq.x) * 4.2, 0.0, 1.0), aa2 = clamp(1.6 - fwidth(bq.x) * 8.6, 0.0, 1.0);
            float lump = valueNoise(bq) * 0.55 + mix(0.5, valueNoise(bq * 2.1 + 3.7), aa1) * 0.3 + mix(0.5, valueNoise(bq * 4.3 - 1.9), aa2) * 0.15;
            vec2 bu = bq - vec2(-0.125, 0.217); // (a quarter of a cell down the column, in the turned coordinates)
            float lumpUp = valueNoise(bu) * 0.55 + mix(0.5, valueNoise(bu * 2.1 + 3.7), aa1) * 0.3 + mix(0.5, valueNoise(bu * 4.3 - 1.9), aa2) * 0.15;
            float topLit = clamp(0.5 + (lump - lumpUp) * 5.0, 0.0, 1.0); // brighter where the lump rises toward its top
            cover *= smoothstep(0.0, 0.3, lump + cover * 0.5);
            vec3 soot = vAlbedo;
            float flameGlow = shares.b * max(vDrawParams.z, 0.0) * 0.3 * smoothstep(0.6, 1.0, fuv.y) * (0.35 + 0.65 * smoothstep(0.3, 0.7, lump));
            color = soot * (sunPart * (0.08 + 1.6 * topLit * topLit) + skyPart * (0.6 + 0.6 * lump)) + vec3(1.0, 0.36, 0.08) * flameGlow; // (glow from the flames under its foot)
        } else {
            vec3 light = glow * max(vDrawParams.z, 0.0) * opacity * soft;
            // The dim, cool edges of a flame go into its smoke, not into a band of deep red (at night,
            // with the exposure up, they lit up as a saturated red halfway up the fire).
            light *= smoothstep(0.02, 0.22, glow.r);
            color = vec3(0.03, 0.028, 0.026) * sootLit * (1.0 - fm.g) + light / max(cover, 0.04);
        }
        ambientPart = vec3(0.0);
        paneAlpha = cover;
    } else if (pane && flame) {
        // Fire (flags 32 + 512): glowing, see-through, soft at the edges, licking
        // upward. x = opacity, y = heat (1 white-yellow core .. 0 dull red), z = brightness.
        float nv = clamp(abs(dot(N, V)), 0.0, 1.0);
        float heat = clamp(vDrawParams.y, 0.0, 1.0);
        // Licks: turbulence in 3D (not painted on the shape, so it doesn't swim as
        // the camera moves), rising faster than it spreads, in three octaves so a
        // tongue breaks into curling fingers and torn-off wisps at its edges.
        vec3 fq = vec3(P.x, P.y * 1.5 - uTime * 3.1, P.z);
        float licks = valueNoise3(fq * 2.6) * 0.5 + valueNoise3(fq * 5.9 + 7.3) * 0.32 + valueNoise3(fq * 12.1 - 3.1) * 0.18;
        // A car fire's flames say in their vertex colour how far up each point is (blue 1
        // marks them, green = 0 foot .. 1 tip): bright at the foot, cooling to deep orange
        // and dull red up the tongue, dimmer and torn to rags at the tip.
        float tipH = vAlbedo.b > 0.5 ? vAlbedo.g : 0.3;
        float t = clamp(heat * (0.55 + 0.6 * nv) + (licks - 0.5) * 0.45 - (tipH - 0.3) * 0.55, 0.0, 1.0);
        vec3 ramp = t < 0.5 ? mix(vec3(0.55, 0.06, 0.01), vec3(1.0, 0.36, 0.04), t * 2.0)
                            : mix(vec3(1.0, 0.36, 0.04), vec3(1.0, 0.86, 0.55), (t - 0.5) * 2.0);
        color = ramp * max(vDrawParams.z, 0.0) * (0.7 + 0.6 * licks) * (1.15 - 0.55 * tipH);
        ambientPart = vec3(0.0);
        paneAlpha = clamp(vDrawParams.x, 0.0, 1.0) * smoothstep(0.05, 0.75, nv) * smoothstep(0.3, 0.55, licks + nv * 0.38 - (tipH - 0.3) * 0.35);
    } else if (pane && haze) {
        // Smoke and steam (flags 32 + 256): lit like a matte surface, soft at the edges, params.x = opacity.
        float nv = clamp(abs(dot(N, V)), 0.0, 1.0);
        paneAlpha = clamp(vDrawParams.x, 0.0, 1.0) * smoothstep(0.0, 0.7, nv);
        if (vDrawParams.y > 1.5) {
            // Billowing smoke (y 2: fires, wrecks, blasts): a puff of a rolling column.
            // Its outline is eaten into by 3D turbulence that rises with it, so the
            // puffs merge into one cauliflower mass instead of a stack of balls;
            // thick parts are darker inside, tops catch the sky and bottoms go dim,
            // and z > 0 lights the underside orange from a fire below it.
            vec3 sq = P * 0.9 - vec3(0.15, 0.55, 0.1) * uTime;
            float billow = valueNoise3(sq) * 0.5 + valueNoise3(sq * 2.17 + 3.7) * 0.3 + valueNoise3(sq * 4.9 - 1.3) * 0.2;
            float body = nv * nv * (3.0 - 2.0 * nv);
            float dens = clamp(body * (0.45 + 1.4 * billow) - 0.1, 0.0, 1.0);
            paneAlpha = clamp(vDrawParams.x, 0.0, 1.0) * dens;
            float up = N.y * 0.5 + 0.5;
            // Lit as soot, not as a surface: no sheen or sky reflection (that turned
            // black smoke pale grey in sunlight), the sun wrapped round it, the sky
            // from above, and the albedo kept so black smoke stays black.
            vec3 smokeLit = indoors ? roomLight * 1.4
                                    : uSunColor * uSunIntensity * PI * 0.12 * (0.35 + 0.65 * max(dot(N, normalize(uSunDir)), 0.0)) * (0.55 + 0.45 * up)
                                      + uSkyZenith * uAmbientIntensity * 0.6 * (0.45 + 0.55 * up);
            color = albedo * smokeLit * (1.35 - 0.75 * billow * body); // the thick knots darker, thin edges catch the light
            ambientPart = vec3(0.0);
            color += vec3(1.0, 0.38, 0.09) * 0.3 * max(vDrawParams.z, 0.0) * smoothstep(0.55, 0.0, up) * (0.4 + 0.6 * billow);
        } else if (vDrawParams.y > 0.5) {
            // A wisp (breath, exhaust vapour): no hard rim at all, densest through
            // its middle, broken up by drifting eddies so overlapping puffs read
            // as one curling plume rather than a string of beads.
            // The eddies are 3D (they were 2D, across and up: seen from above, as tyre smoke
            // is from a chase camera, each puff was a plain round disc: vvslov's 12-26 playtest).
            // (Finer and faster, 18 cm eddies racing up through it at 5 a second, the frames' temporal blending smeared
            // them into hard vertical streaks: radiator steam on vvslov's PC looked like stretched square sprites.)
            vec3 q3 = P * 3.2 + vec3(uTime * 0.22, -uTime * 0.4, uTime * 0.16);
            float eddy = valueNoise3(q3) * 0.6 + valueNoise3(q3 * 2.3 + 4.1) * 0.4;
            paneAlpha = clamp(vDrawParams.x, 0.0, 1.0) * smoothstep(0.0, 0.85, nv) * smoothstep(0.38, 0.8, eddy * (0.5 + 0.65 * nv)) * 1.8;
        }
        if (vMaterial != MAT_RAIN) {
            // Soft where it meets what stands behind it, averaged over the pixel and a ring of eight points 6 px
            // round it (with no fade at all a wisp or dust puff cut a hard line wherever it passed into a wall,
            // and drew a blown-out window's edges as thin dark lines through the smoke: 12-31 PC check).
            float here = length(uCameraPos - P);
            ivec2 sp = ivec2(gl_FragCoord.xy), sz = textureSize(uSoftDepth, 0) - 1;
            float b0 = texelFetch(uSoftDepth, sp, 0).w;
            float sum = b0 > 0.0 ? clamp((b0 - here) / 0.6, 0.0, 1.0) : 1.0;
            for (int t = 0; t < 8; ++t) {
                const ivec2 ring[8] = ivec2[8](ivec2(6, 0), ivec2(4, 4), ivec2(0, 6), ivec2(-4, 4), ivec2(-6, 0), ivec2(-4, -4),
                                               ivec2(0, -6), ivec2(4, -4));
                float b2 = texelFetch(uSoftDepth, clamp(sp + ring[t], ivec2(0), sz), 0).w;
                sum += b2 > 0.0 ? clamp((b2 - here) / 0.6, 0.0, 1.0) : 1.0;
            }
            paneAlpha *= sum / 9.0;
        }
        if (vMaterial == MAT_RAIN && vUV.y > 5.0) // a snowflake: a soft round blob
            paneAlpha = clamp(vDrawParams.x * 4.5, 0.0, 0.95) * (1.0 - smoothstep(0.3, 1.0, length(vec2(vUV.x, vUV.y - 10.0))));
        else if (vMaterial == MAT_RAIN) // a streak: soft across, fading at both ends
            paneAlpha = clamp(vDrawParams.x, 0.0, 1.0) * (1.0 - abs(vUV.x)) * sin(clamp(vUV.y, 0.0, 1.0) * 3.1416);
    } else if (pane) {
        float Fp = 0.04 + 0.96 * pow(1.0 - clamp(abs(dot(N, V)), 0.0, 1.0), 5.0);
        vec3 refl = indoors ? color * 0.6 + vec3(0.03) : skyColor(reflect(-V, N));
#ifndef PROBE
        if (!indoors && uProbeOn != 0) {
            vec3 Rg = reflect(-V, N);
            refl = probeLookup(Rg, 0.0);
            if (vMaterial == MAT_CARGLASS) {
                // Blurred by how fast the reflection turns, never sharper than mip 1.5 (see the D3D12 twin).
                vec3 dRx = dFdx(Rg), dRy = dFdy(Rg);
                float turn = sqrt(max(dot(dRx, dRx), dot(dRy, dRy)));
                float glassLod = clamp(log2(max(turn * 81.0, 1.0)) + 1.5, 1.5, 4.5);
                vec3 gT = normalize(cross(Rg, abs(Rg.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
                vec3 gB = cross(Rg, gT);
                refl = probeLookup(Rg, glassLod) * 0.4 + 0.15 * (probeLookup(normalize(Rg + gT * 0.035), glassLod) + probeLookup(normalize(Rg - gT * 0.035), glassLod) +
                                                                 probeLookup(normalize(Rg + gB * 0.035), glassLod) + probeLookup(normalize(Rg - gB * 0.035), glassLod));
            }
        }
#endif
        color = mix(color * 0.35, refl, clamp((Fp * 1.2 + 0.2) * uReflect, 0.0, 1.0));
        paneAlpha = clamp(0.12 + 0.8 * Fp, 0.0, 0.92);
        if (vMaterial == MAT_CARGLASS) {
            // Tinted car glass: lets about 60% of the light through face-on, as real side glass
            // does (front sides ~70%, a windscreen ~75%), so the cabin, or the street behind an
            // open door, shows through it darkened; it turns to a mirror toward grazing angles.
            // uv.x 3 marks a supercar's deeper tint (the handed-over packs: tools/cars/newset):
            // ~40% through, or from the rear quarter, two clear panes in line read as an empty frame.
            color = mix(vec3(0.004, 0.0045, 0.005), refl * 0.5, clamp((Fp * 1.0 + 0.08) * uReflect, 0.0, 1.0)) + color * 0.2;
            paneAlpha = clamp((vUV.x > 2.5 ? 0.58 : 0.36) + (vUV.x > 2.5 ? 0.4 : 0.62) * Fp, 0.0, 0.98);
        } else if (indoors) {
            // Clear glass in a room (see the D3D12 twin).
            float through = 0.985 * sqrt(clamp(luminance(albedo), 0.0, 1.0));
            float shine = min(Fp * 1.8, 1.0);
            paneAlpha = 1.0 - through * (1.0 - shine);
            color = (roomReflection(reflect(-V, N), 0.02, gRoomLo, gRoomHi) * shine + albedo * (1.0 - through) * 0.03) * roomLight / max(paneAlpha, 0.02);
        }
    }

    float dist = length(uCameraPos - P);
    float rayY = (P.y - uCameraPos.y) / max(dist, 1e-3);
    float k = uFogFalloff;
    float amount = uFogDensity * exp(-k * max(uCameraPos.y, 0.0)) * dist;
    if (abs(rayY * dist * k) > 1e-4)
        amount *= (1.0 - exp(-k * rayY * dist)) / (k * rayY * dist);
    // Aerial perspective: the air scatters blue more than red, so distance
    // goes blue-grey and the far haze takes the sky's colour toward the sun.
    vec3 fog3 = 1.0 - exp(-amount * vec3(0.78, 0.95, 1.25));
    if (uFogEnd > 0.0 && !horizon) fog3 = max(fog3, vec3(smoothstep(uFogEnd * 0.72, uFogEnd, dist)));
    float murk = 1.0 - exp(-rainMurkDepth(uCameraPos, -V, dist, uTime));
    // Splash mist: heavy rain bouncing off the ground hangs in a low haze, seen
    // edge-on over roads and fields further off.
    if (!wall && N.y > 0.7)
        murk = 1.0 - (1.0 - murk) * (1.0 - 0.3 * smoothstep(8.0, 70.0, uRainFx.x) * smoothstep(6.0, 60.0, dist));
    fog3 = 1.0 - (1.0 - fog3) * (1.0 - murk);
    float fog = dot(fog3, vec3(0.2126, 0.7152, 0.0722));
    color = mix(color, skyColor(-V) * 0.95, fog3);

    // PBR range check: opaque surfaces become flat colours (no light or fog).
    // Glass, water, lamps, signs, neon and the like keep their lit look; car
    // paint (a clear coat over coloured paint) is checked as paint.
    if (uDebugView == 1 && vMaterial != MAT_GLASS && vMaterial != MAT_EMISSIVE && vMaterial != MAT_WINDOW && vMaterial != MAT_CARGLASS && vMaterial != MAT_LAMP && vMaterial != MAT_SIGN && vMaterial != MAT_WATER && vMaterial != MAT_LIGHTSPRITE && vMaterial != MAT_RAIN && vMaterial != MAT_EYE && vMaterial != MAT_ICE && vMaterial != MAT_GEM && vMaterial != MAT_NEON)
        color = pbrRangeColor(albedo, vMaterial == MAT_PAINT ? 0.0 : metal) / max(uExposure, 1e-4);
    if (uDebugView == 2 && !pane) // where each pixel thinks it is: red outdoors, green indoors (see D3D12Shaders.inl)
        color = vec3(indoors ? 0.0 : 0.8, indoors ? 0.6 : 0.0, 0.0) / max(uExposure, 1e-4);
    // Debug views 4-6 (see D3D12Shaders.inl): mesh normals, lighting normals, material colours.
    if (uDebugView == 4 && !pane)
        color = (normalize(vNormal) * 0.5 + 0.5) * 0.8 / max(uExposure, 1e-4);
    if (uDebugView == 5 && !pane)
        color = (N * 0.5 + 0.5) * 0.8 / max(uExposure, 1e-4);
    if (uDebugView == 6 && !pane) {
        vec3 mc = vMaterial == MAT_PAINT ? vec3(0.1, 0.3, 0.9) : vMaterial == MAT_METAL ? vec3(0.95, 0.8, 0.1) :
)GLSL" +
R"GLSL(                  vMaterial == MAT_LAMP ? vec3(0.9, 0.1, 0.1) : vMaterial == MAT_CARGLASS ? vec3(0.1, 0.9, 0.9) :
                  vMaterial == MAT_PLAIN ? vec3(0.6) : vec3(0.9, 0.2, 0.9);
        color = mc * (0.25 + 0.75 * sqrt(clamp(dot(albedo, vec3(0.3333)), 0.0, 1.0))) / max(uExposure, 1e-4);
    }
    // Never hand on a NaN or an overflow (see D3D12Shaders.inl): bloom's blur spreads one bad
    // pixel into a box.
    if (any(isnan(color)) || any(isinf(color)))
        color = vec3(0.0);
    color = min(color, vec3(30000.0));
    if (pane) {
        color = max(color, vec3(0.0));
        paneAlpha = isnan(paneAlpha) ? 0.0 : clamp(paneAlpha, 0.0, 1.0);
    }
    fragColor = vec4(color, paneAlpha);
    fragSurface = vec4(N, dist);
    // A pane darkens what is behind it, and that includes its sky light: the resolve pass takes the occluded part of the
    // ambient target back out of the colour, so behind glass it must shrink by the same (1 - alpha) as the colour did
    // (blended in the glass pass). Left whole, the full sky light of a seat came out of a colour the glass had already
    // dimmed to a half: clamped at zero channel by channel, the cabin behind every car window turned to coloured noise.
    fragAmbient = pane ? vec4(0.0, 0.0, 0.0, paneAlpha) : vec4(ambientPart * (1.0 - fog), 1.0);
    fragMotion = vec4((vCurClip.xy / vCurClip.w - vPrevClip.xy / max(vPrevClip.w, 1e-4)) * 0.5, 0.0, 1.0);
}
)GLSL";

constexpr const char* kDepthVertex = R"GLSL(
layout(location = 0) in vec3 aPosition;
layout(location = 3) in float aMaterial;
layout(location = 4) in vec2 aUV;
layout(location = 5) in float aLayer;
layout(location = 6) in vec4 aInst0; // per instance, as in the lit shader
layout(location = 7) in vec4 aInst1;
layout(location = 8) in vec4 aInst2;
layout(location = 9) in vec4 aInstParams;
layout(location = 10) in vec4 aInstExtra;
// GPU skinning: which bones bend this vertex and how much, and this frame's
// bones (three RGBA32F texels = the rows of a 3x4 matrix per bone).
layout(location = 11) in uvec4 aBones;
layout(location = 12) in vec4 aWeights;
uniform samplerBuffer uBones;
uniform int uSkinned; // 1 while drawing skinned meshes
void skinVertex(inout vec3 p, inout vec3 n)
{
    int base = int(aInstExtra.x + 0.5);
    vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0);
    for (int k = 0; k < 4; ++k) {
        int at = (base + int(aBones[k])) * 3;
        r0 += texelFetch(uBones, at) * aWeights[k];
        r1 += texelFetch(uBones, at + 1) * aWeights[k];
        r2 += texelFetch(uBones, at + 2) * aWeights[k];
    }
    vec4 q = vec4(p, 1.0);
    p = vec3(dot(r0, q), dot(r1, q), dot(r2, q));
    vec3 m = vec3(dot(r0.xyz, n), dot(r1.xyz, n), dot(r2.xyz, n));
    n = length(m) > 1e-6 ? normalize(m) : n;
}
uniform mat4 uLightViewProj;
uniform float uTime;
out vec2 vUV;
flat out int vCutout; // texture layer whose outline cuts holes (leaves), or -1
void main()
{
    vUV = aUV;
    int m = int(aMaterial + 0.5);
    vCutout = (m == 18 || m == 19) ? int(floor(aLayer + 0.5)) : -1;
    mat3 rotation = transpose(mat3(aInst0.xyz, aInst1.xyz, aInst2.xyz));
    vec3 position = aPosition, unusedNormal = vec3(0.0, 1.0, 0.0);
    if (uSkinned != 0)
        skinVertex(position, unusedNormal);
    vec3 instOrigin = vec3(aInst0.w, aInst1.w, aInst2.w);
    vec3 worldPos = treeBend(rotation * position + instOrigin, instOrigin, aInstParams, uTime);
    worldPos = windSway(worldPos, m, aLayer, aUV, uTime, localWind(aInstParams));
    gl_Position = uLightViewProj * vec4(worldPos, 1.0);
    if (m == 22 || m == 23)
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // decals and rain cast no shadow
}
)GLSL";

constexpr const char* kDepthFragment = R"GLSL(
in vec2 vUV;
flat in int vCutout;
uniform sampler2DArray uArmMaps;
uniform vec4 uLayers[256];
uniform int uTexturesLoaded;
void main()
{
    if (vCutout >= 0 && uTexturesLoaded != 0 &&
        texture(uArmMaps, vec3(vUV * uLayers[vCutout].x, float(vCutout))).r < 0.5)
        discard;
}
)GLSL";

// Sky: one triangle that covers the screen, drawn behind everything.
constexpr const char* kSkyVertex = R"GLSL(
out vec2 vNdc;
void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vNdc = p;
    gl_Position = vec4(p, 1.0, 1.0);
}
)GLSL";

constexpr const char* kSkyFragment = R"GLSL(
in vec2 vNdc;
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform float uTime;
uniform float uFogDensity;
uniform float uFogFalloff;
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragSurface;
layout(location = 2) out vec4 fragAmbient;
layout(location = 3) out vec4 fragMotion;
// Below the horizon where the world has run out (the sea stops at the far plane, but from
// high up the true horizon is far beyond it), carry on the sea: the sky reflected off water,
// under the same aerial perspective the scene's fog gives, instead of a flat pale band.
vec3 farSeaFill(vec3 c, vec3 dir, vec3 cam)
{
    if (dir.y >= 0.0 || cam.y < 30.0) return c;
    float dist = min(cam.y / max(-dir.y, 1e-4), 400000.0);
    float F = 0.02 + 0.98 * pow(1.0 - clamp(-dir.y, 0.0, 1.0), 5.0);
    vec3 water = mix(uSkyHorizon * 0.12 + uGroundBounce * 0.05, skyColor(vec3(dir.x, -dir.y, dir.z)) * 0.9, F);
    float k = uFogFalloff;
    float amount = uFogDensity * exp(-k * cam.y) * dist;
    if (abs(dir.y * dist * k) > 1e-4) amount *= (1.0 - exp(-k * dir.y * dist)) / (k * dir.y * dist);
    vec3 fog3 = 1.0 - exp(-amount * vec3(0.78, 0.95, 1.25));
    vec3 sea = mix(water, skyColor(dir) * 0.95, fog3);
    return mix(c, sea, smoothstep(30.0, 120.0, cam.y));
}
void main()
{
    vec4 farPoint = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(farPoint.xyz / farPoint.w - uCameraPos);
    vec3 c = farSeaFill(volumetricSky(dir, uCameraPos, uTime, gl_FragCoord.xy), dir, uCameraPos);
    float s = dot(dir, normalize(uSunDir));
    c += uSunColor * uSunIntensity * 6.0 * smoothstep(0.9993, 0.9997, s); // the sun's disc
    fragColor = vec4(c, 1.0);
    fragSurface = vec4(0.0); // distance 0: nothing here (no ambient occlusion)
    fragAmbient = vec4(0.0);
    fragMotion = vec4(0.0);  // the sky's motion comes from the camera's turn (motion blur pass)
}
)GLSL";

// ---------------------------------------------------------------------------
// Full-screen passes after the scene: ambient occlusion, bloom, tone mapping,
// anti-aliasing. All share this vertex shader (one big triangle).
constexpr const char* kPostVertex = R"GLSL(
out vec2 vUv;
void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

// Ambient occlusion: how much of the sky each point can see, judged from the
// depth around it on screen (corners, the foot of a wall, under a car are
// darker). Samples a hemisphere over the surface and checks each sample
// against what the screen shows there.
constexpr const char* kSsaoFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uSurface; // xyz normal, w distance (0 = sky)
uniform mat4 uViewProj;
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform float uTime;
out vec4 fragColor;

vec3 rayDir(vec2 uv)
{
    vec4 f = uInvViewProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    return normalize(f.xyz / f.w - uCameraPos);
}

void main()
{
    vec4 sd = texture(uSurface, vUv);
    float dist = sd.w;
    if (dist <= 0.0 || dist > 250.0) { fragColor = vec4(1.0); return; }
    vec3 N = normalize(sd.xyz);
    vec3 dir = rayDir(vUv);
    vec3 P = uCameraPos + dir * dist;
    vec3 V = -dir;
    // Within a few metres (sat in a car, a room's corner up close) half a metre is a whole cabin: every dash,
    // door and visor shaded every other one, through so few far-apart steps that a light cabin came out
    // covered in soft dark speckle (the Arc, 12-27). Up close the reach shrinks to creases-and-gaps size.
    float radius = clamp(0.5 + dist * 0.035, 0.5, 3.5) * mix(0.3, 1.0, smoothstep(0.6, 4.0, dist));
    // Ground-truth ambient occlusion (GTAO): in a few slices through the
    // view direction, find the highest horizon on each side and integrate
    // the cosine-weighted sky that the normal can still see between them.
    vec2 screen = vec2(textureSize(uSurface, 0));
    vec3 side = normalize(abs(dir.y) < 0.99 ? cross(dir, vec3(0.0, 1.0, 0.0)) : cross(dir, vec3(1.0, 0.0, 0.0)));
    vec4 c0 = uViewProj * vec4(P, 1.0), c1 = uViewProj * vec4(P + side * radius, 1.0);
    float radiusPx = length((c1.xy / c1.w - c0.xy / c0.w) * 0.5 * screen);
    if (radiusPx < 1.0) { fragColor = vec4(1.0); return; }
    radiusPx = min(radiusPx, 160.0);
    // Interleaved gradient noise, shifted every frame (as the bounce light's rays): neighbours take well spread
    // slices and TAA settles them smooth. A fixed white-noise pattern stayed put as grain the blur couldn't hide.
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + fract(uTime * 37.31) * 0.618034);
    float spin = noise * 3.14159265;
    const int kSlices = 2, kSteps = 6;
    float visibility = 0.0;
    for (int s = 0; s < kSlices; ++s) {
        float phi = spin + float(s) * 3.14159265 / float(kSlices);
        vec2 d = vec2(cos(phi), sin(phi));
        // This slice's direction in the world, at right angles to the view.
        vec4 cd = uViewProj * vec4(P, 1.0);
        vec2 uvd = (cd.xy / cd.w * 0.5 + 0.5) + d * 4.0 / screen;
        vec3 Pd = uCameraPos + rayDir(uvd) * dist;
        vec3 dir3 = Pd - P;
        dir3 = normalize(dir3 - V * dot(dir3, V) + vec3(1e-6));
        vec3 axis = normalize(cross(dir3, V));
        vec3 projN = N - axis * dot(N, axis);
        float projLen = length(projN);
        float cosN = clamp(dot(projN, V) / max(projLen, 1e-4), -1.0, 1.0);
        float n = sign(dot(projN, dir3)) * acos(cosN);
        float h[2];
        for (int side2 = 0; side2 < 2; ++side2) {
            vec2 sd2 = side2 == 0 ? d : -d;
            float best = -1.0;
            for (int k = 0; k < kSteps; ++k) {
                float f = (float(k) + fract(noise + float(k) * 0.618)) / float(kSteps);
                vec2 uv = vUv + sd2 * (f * f * radiusPx + 1.5) / screen;
                if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
                float sdist = texture(uSurface, uv).w;
                if (sdist <= 0.0) continue;
                vec3 S = uCameraPos + rayDir(uv) * sdist - P;
                float len = length(S);
                float cosH = dot(S / max(len, 1e-4), V);
                best = max(best, mix(cosH, -1.0, clamp(len / radius - 1.0, 0.0, 1.0)));
            }
            h[side2] = best;
        }
        float h0 = n + max(-acos(h[1]) - n, -1.5707963);
        float h1 = n + min(acos(h[0]) - n, 1.5707963);
        float a0 = (cosN + 2.0 * h0 * sin(n) - cos(2.0 * h0 - n)) * 0.25;
        float a1 = (cosN + 2.0 * h1 * sin(n) - cos(2.0 * h1 - n)) * 0.25;
        visibility += projLen * (a0 + a1);
    }
    float ao = pow(clamp(visibility / float(kSlices), 0.0, 1.0), 1.3); // a little extra punch in the creases
    ao = mix(ao, 1.0, smoothstep(120.0, 250.0, dist));
    fragColor = vec4(ao, ao, ao, 1.0);
}
)GLSL";

// Smooths the ambient occlusion, without blurring across edges.
constexpr const char* kSsaoBlurFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uAo;
uniform sampler2D uSurface;
uniform vec2 uTexel;
out vec4 fragColor;
void main()
{
    float d0 = texture(uSurface, vUv).w;
    float sum = 0.0, weight = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec2 uv = vUv + vec2(x, y) * uTexel;
            float d = texture(uSurface, uv).w;
            float w = 1.0 / (1.0 + abs(d - d0) * 8.0 / max(d0, 0.5));
            w *= (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            sum += texture(uAo, uv).r * w;
            weight += w;
        }
    float ao = sum / max(weight, 1e-4);
    fragColor = vec4(ao, ao, ao, 1.0);
}
)GLSL";

// Takes the ambient light back out where it is occluded.
constexpr const char* kResolveFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uScene;
uniform sampler2D uAmbient;
uniform sampler2D uAo;
uniform int uAoEnabled;
// Volumetric light (look step 6): sun shafts through the haze and halos
// round lamps, marched along each pixel's ray through the height fog.
uniform sampler2D uSurface;       // w: distance to the surface (0 = sky)
uniform int uResolveIndoorCount;  // the rooms with their own light (world boxes): no sun contact shadows in them
uniform vec4 uResolveIndoorMin[16];
uniform vec4 uResolveIndoorMax[16];
uniform sampler2DShadow uShadowMap;
uniform mat4 uLightViewProj;
uniform int uShadowsEnabled;
uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform float uFogDensity;
uniform float uFogFalloff;
uniform float uTime;
uniform vec4 uVolume; // x sun strength (0 = off), y lamp strength, z how far (m), w haze forward scatter (g)
uniform mat4 uViewProj;
uniform float uAmbientIntensity;
uniform float uBounce; // screen-space bounce light strength (0 = off)
// The cloud pass (clouds C1), half size: light + how much shows through, and where the cloud starts / turns opaque.
uniform sampler2D uCloudLight;
uniform sampler2D uCloudDepth;
uniform sampler2D uSmokeLight; // smoke volumes (GLSmokeShaders.inl), half size: rgb light, a what shows through
uniform sampler2D uSmokeDepth; // x where the smoke starts along the ray, y where it is mostly opaque (m)
uniform float uSmokePass;      // 1 = the smoke pass ran this frame
out vec4 fragColor;

float hash12v(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 volumetricLight(vec3 dir, float reach)
{
    float g = uVolume.w;
    float cosS = dot(dir, normalize(uSunDir));
    float hg = 0.0795775 * (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * cosS, 1e-4), 1.5);
    vec3 sun = uSunColor * uSunIntensity * smoothstep(-0.05, 0.1, uSunDir.y) * hg * uVolume.x;
    float jitter = hash12v(gl_FragCoord.xy + vec2(fract(uTime * 7.31) * 913.0, fract(uTime * 3.17) * 577.0));
    float fwd = dot(dir, uViewForward);
    vec3 sum = vec3(0.0);
    float T = 1.0, prev = 0.0;
    const int kSteps = 12;
    for (int i = 0; i < kSteps; ++i) {
        float x = (float(i) + jitter) / float(kSteps);
        float t = reach * x * x; // more steps near the camera
        float dt = t - prev;
        prev = t;
        vec3 p = uCameraPos + dir * t;
        float dens = uFogDensity * exp(-uFogFalloff * max(p.y, 0.0));
        vec3 light = vec3(0.0);
        if (uShadowsEnabled != 0) {
            vec4 ls = uLightViewProj * vec4(p, 1.0);
            vec3 q = ls.xyz / ls.w * 0.5 + 0.5;
            float lit = (any(lessThan(q, vec3(0.0))) || any(greaterThan(q, vec3(1.0)))) ? 1.0
                      : texture(uShadowMap, vec3(q.xy, q.z - 0.0004));
            light += sun * lit * cloudShadow(p);
        } else {
            light += sun * cloudShadow(p);
        }
        sum += T * dens * dt * light;
        if (uLightGridInfo.w > 0.5 && uVolume.y > 0.0) {
            ivec2 cl = lightCluster(t * fwd, gl_FragCoord.xy);
            vec3 halo = vec3(0.0);
            for (int k = 0; k < min(cl.y, 12); ++k)
                halo += lightHalo(int(gridUint(cl.x + k, int(uLightGridInfo.y))), uCameraPos, dir, t - dt, t);
            sum += T * dens * halo * (0.0795775 * uVolume.y);
        }
        T *= exp(-dens * dt);
    }
    return sum;
}

// Contact shadows (look step 7): a short march toward the sun in screen
// space catches the small shadows the shadow map is too coarse for (feet,
// kerbs, props, window reveals). Only the direct light is darkened: the
// colour minus its ambient part.
vec3 applyContactShadow(vec3 color, vec3 ambient, vec3 P, vec3 N, float dist)
{
    vec3 L = normalize(uSunDir);
    float sunUp = clamp(uSunIntensity, 0.0, 1.0) * smoothstep(-0.02, 0.1, L.y);
    if (sunUp <= 0.0 || dist > 60.0 || dot(N, L) <= 0.0 || uShadowsEnabled == 0)
        return color;
    for (int k = 0; k < uResolveIndoorCount; ++k) // no sun indoors (see D3D12Shaders.inl)
        if (all(greaterThanEqual(P, uResolveIndoorMin[k].xyz)) && all(lessThanEqual(P, uResolveIndoorMax[k].xyz)))
            return color;
    // Up close (faces, hands: within 3 m) the march is shorter and finer, so a
    // brow shades the lid and the jaw the neck: 8 steps over 10-40 cm, and a
    // surface only millimetres behind counts as an occluder.
    float nearK = clamp(dist / 3.0, 0.0, 1.0);
    float reach = dist < 3.0 ? mix(0.1, 0.436, nearK) : min(0.4 + dist * 0.012, 1.2);
    float thick = mix(0.004, 0.02, nearK);
    // ...and only something within a few centimetres of the ray blocks it up close:
    // hair or a hand well in front of a neck on screen isn't between it and the sun.
    float maxThick = mix(0.06, 0.6, nearK);
    // Up close the steps stay put (no jitter): a jittered march left a ragged,
    // speckled edge where a jaw shades the neck.
    float jitter = dist < 3.0 ? 0.5 : hash12v(gl_FragCoord.xy + fract(uTime * 5.3) * 517.0);
    vec3 start = P + N * (mix(0.004, 0.02, nearK) + dist * 0.001);
    float hit = 0.0;
    for (int k = 0; k < 8; ++k) {
        vec3 S = start + L * reach * (float(k) + jitter) / 8.0;
        vec4 c = uViewProj * vec4(S, 1.0);
        if (c.w <= 0.05) break;
        vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float sceneDist = texture(uSurface, uv).w;
        if (sceneDist <= 0.0) continue;
        float behind = length(S - uCameraPos) - sceneDist;
        if (behind > thick && behind < maxThick) { hit = 1.0; break; }
    }
    float shade = hit * sunUp * (1.0 - smoothstep(40.0, 60.0, dist)) * mix(0.65, 0.85, nearK)
                 * smoothstep(0.9, 1.6, dist); // within arm's length (face close-ups) the depth buffer is too coarse a
                                              // guide: it cut ragged false shadows across necks; the sun shadow map's
                                              // soft penumbra (and virtual shadow maps on D3D12) shade those instead
    return color - max(color - ambient, vec3(0.0)) * shade;
}

// Bounce light (look step 8, screen-space GI): a few rays over the
// hemisphere march the screen; where one hits a surface, that surface's lit
// colour lights this one instead of the sky. The ambient target holds
// albedo x sky light, so dividing by the sky light (the lit shader's same
// hemisphere term) gives the albedo to tint the bounce with.
vec3 bounceLight(vec3 P, vec3 N, float dist, vec3 ambientRaw)
{
    if (dist > 90.0 || uBounce <= 0.0)
        return vec3(0.0);
    vec3 hemi = mix(uGroundBounce, uSkyZenith * 0.6 + uSkyHorizon * 0.4, N.y * 0.5 + 0.5) * uAmbientIntensity;
    // (Indoors the ambient is the room's light, not the sky's: divided by the sky it gave
    // an "albedo" many times over 1, and leaves by a bright wall threw white sparks round them.)
    vec3 albedo = min(ambientRaw / max(hemi, vec3(1e-4)), vec3(0.9));
    if (dot(albedo, vec3(1.0)) <= 1e-4)
        return vec3(0.0);
    vec3 T = normalize(abs(N.y) < 0.9 ? cross(N, vec3(0.0, 1.0, 0.0)) : cross(N, vec3(1.0, 0.0, 0.0)));
    vec3 B = cross(N, T);
    // Interleaved gradient noise, shifted every frame: neighbouring pixels take well spread rays,
    // so the frame blending settles to a smooth result (white noise left grain on bright surfaces).
    float n0 = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + fract(uTime * 37.31) * 0.618034 + fract(uTime * 3.7));
    float n1 = fract(52.9829189 * fract(dot(gl_FragCoord.yx + 19.0, vec2(0.06711056, 0.00583715))) + fract(uTime * 23.17) * 0.754878 + fract(uTime * 2.3));
    float reach = min(2.0 + dist * 0.05, 7.0);
    vec3 start = P + N * (0.03 + dist * 0.002);
    vec3 gathered = vec3(0.0);
    float cap = 4.0 * max(dot(hemi, vec3(0.3333)), 0.02);
    const int kRays = 4, kSteps = 6;
    for (int r = 0; r < kRays; ++r) {
        // Cosine-weighted directions over the hemisphere.
        float u = fract(n0 + float(r) * 0.25), v = fract(n1 + float(r) * 0.618);
        float rr = sqrt(u), a = v * 6.2831853;
        vec3 d = normalize(T * (rr * cos(a)) + B * (rr * sin(a)) + N * sqrt(max(1.0 - u, 0.0)));
        for (int k = 0; k < kSteps; ++k) {
            float t = reach * (float(k) + 0.5 + 0.5 * n1) / float(kSteps);
            vec3 S = start + d * t * t / reach;
            vec4 cs = uViewProj * vec4(S, 1.0);
            if (cs.w <= 0.05) break;
            vec2 uv = cs.xy / cs.w * 0.5 + 0.5;
            if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
            float sceneDist = texture(uSurface, uv).w;
            if (sceneDist <= 0.0) continue;
            float behind = length(S - uCameraPos) - sceneDist;
            if (behind > 0.05 && behind < 1.5) {
                // Squash very bright hits (a sunlit table top seen by one ray in four): they made
                // lone bright dots that the frame blending can't average away.
                vec3 hit = texture(uScene, uv).rgb;
                gathered += hit / (1.0 + max(hit.r, max(hit.g, hit.b)) / cap);
                break;
            }
        }
    }
    vec3 bounce = albedo * gathered / float(kRays) * uBounce * (1.0 - smoothstep(60.0, 90.0, dist));
    // A bad value (a leaf card with no normal, say) must not reach the frame: TAA and bloom
    // spread one into a cloud of white squares round it.
    return any(isnan(bounce)) || any(isinf(bounce)) ? vec3(0.0) : min(bounce, vec3(cap * 2.0));
}

void main()
{
    vec3 c = texture(uScene, vUv).rgb;
    vec3 ambient = texture(uAmbient, vUv).rgb;
    vec3 ambientRaw = ambient;
    if (uAoEnabled != 0) {
        float ao = texture(uAo, vUv).r;
        c = max(c - ambient * (1.0 - ao), vec3(0.0));
        ambient *= ao;
        if (uAoEnabled == 2) c = vec3(ao * 0.6);
    }
    {
        vec4 sd = texture(uSurface, vUv);
        if (sd.w > 0.0 && uAoEnabled != 2) {
            vec4 farPoint = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
            vec3 dir = normalize(farPoint.xyz / farPoint.w - uCameraPos);
            vec3 P = uCameraPos + dir * sd.w;
            // Only on the share of the surface that still shows: smoke, fire and glass drawn over it multiplied
            // the colour's alpha down (its edges came through a dense cloud as dark lines otherwise).
            float open = clamp(texture(uScene, vUv).a, 0.0, 1.0);
            c = mix(c, applyContactShadow(c, ambient, P, normalize(sd.xyz), sd.w), open);
            if (dot(sd.xyz, sd.xyz) > 1e-6 && open > 0.01) c += bounceLight(P, normalize(sd.xyz), sd.w, ambientRaw) * open;
        }
    }
    if (uVolume.x > 0.0 || uVolume.y > 0.0) {
        vec4 farPoint = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
        vec3 dir = normalize(farPoint.xyz / farPoint.w - uCameraPos);
        float dist = texture(uSurface, vUv).w;
        c += volumetricLight(dir, dist > 0.0 ? min(dist, uVolume.z) : uVolume.z);
    }
    if (uCloudPass.x > 0.5) {
        // Clouds over everything, except what stands in front of them: a
        // surface between where the cloud starts and where it turns opaque
        // gets that share of it (a peak in fog, a wingtip inside a cloud).
        // The clouds are marched at half size with a jittered start: a small tent filter as they're
        // laid over the full-size frame hides the leftover dither (a woven pattern along edges).
        vec2 ch = 1.0 / vec2(textureSize(uCloudLight, 0));
        vec4 cl = texture(uCloudLight, vUv) * 0.4
                + (texture(uCloudLight, vUv + vec2(0.7, 0.7) * ch) + texture(uCloudLight, vUv + vec2(-0.7, 0.7) * ch)
                 + texture(uCloudLight, vUv + vec2(0.7, -0.7) * ch) + texture(uCloudLight, vUv + vec2(-0.7, -0.7) * ch)) * 0.15;
        vec2 fb = texture(uCloudDepth, vUv).xy;
        float dist = texture(uSurface, vUv).w;
        float f = dist <= 0.0 ? 1.0 : clamp((dist - fb.x) / max(fb.y - fb.x, 1.0), 0.0, 1.0);
        float T = mix(1.0, cl.a, f);
        if (T < 0.995) {
            // Seen through cloud, little comes straight through: most of what does was scattered on
            // the way, so it arrives spread out. A street lamp under a deck dims and blooms into a
            // soft glow with the cloud in front, and under thick cloud is gone (T*T straight
            // through, the rest of T a blur that widens as the cloud thickens).
            vec2 px = 1.0 / vec2(textureSize(uScene, 0));
            float r = mix(3.0, 28.0, 1.0 - T);
            vec3 spread = vec3(0.0);
            float wsum = 0.0;
            // Turned at random pixel by pixel and frame by frame (TAA smooths the grain; a patterned
            // turn left a woven dot pattern), and each tap weighted down by its brightness so a
            // single lamp can't speckle the average.
            float spin = 6.2832 * fract(sin(dot(gl_FragCoord.xy + fract(uTime * 7.13) * 97.0, vec2(12.9898, 78.233))) * 43758.5453);
            for (int k = 0; k < 16; ++k) {
                float a = float(k) * 2.39996 + spin, rr = r * sqrt((float(k) + fract(spin * 7.31)) / 16.0);
                vec3 tap = texture(uScene, vUv + vec2(cos(a), sin(a)) * rr * px).rgb;
                float wt = 1.0 / (1.0 + dot(tap, vec3(0.2126, 0.7152, 0.0722)) * 0.08);
                spread += tap * wt;
                wsum += wt;
            }
            c = c * T * T + spread / wsum * (T - T * T) * 2.2;
        } else {
            c *= T;
        }
        c += cl.rgb * f;
    }
    if (uSmokePass > 0.5) {
        // Smoke volumes over everything, except what stands in front of where the smoke starts (as the
        // clouds above): a surface inside the smoke gets the share of it that lies in front of it.
        // (a 3 x 3 tent over the half-size light hides the march's per-pixel jitter; each tap counts less the
        // shorter its own march stopped than this pixel's depth, while still mostly see-through: else at a
        // blown-out window's edge the room's pixels took the wall's thin smoke, thin dark stepped lines round
        // the opening, 12-31 PC check. Same as D3D12SmokeShaders.inl's smokeOver.)
        vec2 sh = 1.0 / vec2(textureSize(uSmokeLight, 0));
        float dist = texture(uSurface, vUv).w;
        float margin = max(0.08 * dist, 0.5);
        vec4 sum = vec4(0.0), plain = vec4(0.0);
        float wsum = 0.0;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) {
                vec2 tuv = vUv + vec2(x, y) * sh;
                float tent = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0) / 16.0;
                vec4 l = texture(uSmokeLight, tuv);
                float reach = texture(uSmokeDepth, tuv).y;
                float w = tent;
                if (dist > 0.0 && dist > reach + margin)
                    w *= mix(1.0, exp(-(dist - reach - margin) / margin), clamp(l.a * 2.0 - 0.6, 0.0, 1.0));
                sum += l * w;
                wsum += w;
                plain += l * tent;
            }
        vec4 sl = wsum > 0.02 ? sum / wsum : plain;
        vec2 fs = texture(uSmokeDepth, vUv).xy;
        float f = dist <= 0.0 ? 1.0 : clamp((dist - fs.x) / max(fs.y - fs.x, 0.3), 0.0, 1.0);
        c = c * mix(1.0, sl.a, f) + sl.rgb * f;
    }
    fragColor = vec4(c, 1.0);
}
)GLSL";

// Bloom, going down: each level is half the size of the one before.
constexpr const char* kBloomDownFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uSource;
uniform vec2 uTexel;  // one pixel of the source
uniform int uFirst;
out vec4 fragColor;
void main()
{
    vec3 c = texture(uSource, vUv + vec2(-1, -1) * uTexel).rgb + texture(uSource, vUv + vec2(1, -1) * uTexel).rgb
           + texture(uSource, vUv + vec2(-1, 1) * uTexel).rgb + texture(uSource, vUv + vec2(1, 1) * uTexel).rgb;
    c *= 0.25;
    if (uFirst != 0)
        c *= 1.0 / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722)) / 24.0);
    fragColor = vec4(c, 1.0);
}
)GLSL";

// Bloom, going up: blur the smaller level and add it onto the bigger one.
constexpr const char* kBloomUpFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uSource;
uniform vec2 uTexel;
out vec4 fragColor;
void main()
{
    vec2 t = uTexel;
    vec3 c = texture(uSource, vUv).rgb * 4.0;
    c += (texture(uSource, vUv + vec2(-t.x, 0)).rgb + texture(uSource, vUv + vec2(t.x, 0)).rgb
        + texture(uSource, vUv + vec2(0, -t.y)).rgb + texture(uSource, vUv + vec2(0, t.y)).rgb) * 2.0;
    c += texture(uSource, vUv - t).rgb + texture(uSource, vUv + vec2(t.x, -t.y)).rgb
       + texture(uSource, vUv + vec2(-t.x, t.y)).rgb + texture(uSource, vUv + t).rgb;
    fragColor = vec4(c / 16.0, 1.0);
}
)GLSL";

// HDR scene + bloom -> tone mapped, graded, gamma. Alpha keeps the
// brightness for the anti-aliasing pass.
constexpr const char* kTonemapFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uBloomStrength;
uniform sampler2D uExposureTex; // 1x1, r = this frame's auto exposure
uniform int uAutoExposure;
// Local exposure (Renderer::localExposure): the 1/16 size log2 brightness
// (r edge-aware base, g plain blur); uLocal = highlight contrast, shadow
// contrast, blurred blend, detail strength; uLocalInfo = x on, y middle grey
// (log2) when auto exposure is off, z dev heat map.
uniform sampler2D uLocalLum;
uniform vec4 uLocal;
uniform vec4 uLocalInfo;
// The base brightness here: the four nearest low-res texels, weighted by how
// close their brightness is to this pixel's (a joint bilateral upsample), so
// the base doesn't smear across a roofline into the sky.
float localBase(vec2 uv, float here)
{
    vec2 size = vec2(textureSize(uLocalLum, 0));
    vec2 p = uv * size - 0.5;
    vec2 f = fract(p);
    ivec2 i0 = ivec2(floor(p));
    float sum = 0.0, wsum = 0.0;
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x) {
            ivec2 q = clamp(i0 + ivec2(x, y), ivec2(0), ivec2(size) - 1);
            vec2 t = texelFetch(uLocalLum, q, 0).rg;
            float b = mix(t.r, t.g, uLocal.z);
            float wb = (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
            float d = b - here;
            float w = wb * (exp(-d * d / (2.0 * 1.2 * 1.2)) + 0.02);
            sum += b * w;
            wsum += w;
        }
    return sum / max(wsum, 1e-5);
}
// How many stops to move this pixel: its base's distance from middle grey,
// squeezed by the highlight or shadow contrast; the detail on top scaled.
float localExposureStops(vec3 c, float mid)
{
    float here = log2(clamp(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-4, 6.0e4));
    float base = localBase(vUv, here);
    float e = base - mid;
    float k = e > 0.0 ? uLocal.x : uLocal.y;
    return clamp(e * (k - 1.0), -3.0, 3.0) + (here - base) * (uLocal.w - 1.0);
}
uniform int uLens;              // lens dirt, colour fringing, ghosts (Renderer::lensEffects)
uniform vec2 uAspect;           // width / height, 1
// Lens dirt and ghosts: see lensDirtAndGhosts (Direct3D 12).
float lensDirt(vec2 uv)
{
    vec2 p = uv * uAspect * 7.0;
    float d = 0.0;
    for (int k = 0; k < 3; ++k) {
        vec2 cell = floor(p), f = fract(p) - 0.5;
        vec2 h = vec2(hash12(cell + float(k) * 17.0), hash12(cell.yx + float(k) * 31.0)) - 0.5;
        float r = 0.12 + 0.3 * hash12(cell + 5.3 + float(k));
        d += smoothstep(r, r * 0.25, length(f - h * 0.6)) * (0.35 + 0.65 * hash12(cell * 1.7 + float(k)));
        p = p * 2.1 + 3.7;
    }
    return 0.25 + d * 0.6 * (0.6 + 0.4 * valueNoise(uv * 9.0));
}
vec3 lensDirtAndGhosts(vec2 uv, vec3 bloom)
{
    vec3 c = bloom * lensDirt(uv) * 0.35 * uBloomStrength;
    vec2 mirrored = 1.0 - uv;
    vec2 toCentre = 0.5 - mirrored;
    vec3 ghosts = vec3(0.0);
    for (int k = 0; k < 3; ++k) {
        vec2 g = fract(mirrored + toCentre * (0.45 + 0.35 * float(k)));
        float w = pow(1.0 - clamp(length(0.5 - g) / 0.7071, 0.0, 1.0), 6.0);
        // A ghost is an out-of-focus image of a big bright source (the sun, a headlight up
        // close). Taking the dimmest of 9 taps across a disc keeps only sources wider than
        // the disc: a city's carpet of street lamps (bright dots with dark between) makes
        // no ghost at all, instead of a mirrored map of orange speckles on the sky.
        vec3 s = texture(uBloom, g).rgb;
        for (int j = 0; j < 8; ++j) {
            float a = float(j) * 0.7854 + float(k);
            s = min(s, texture(uBloom, g + vec2(cos(a), sin(a) * 1.78) * 0.045).rgb);
        }
        s /= 6.0;
        ghosts += max(s - 1.5, vec3(0.0)) * w * (k == 1 ? vec3(0.5, 0.7, 1.0) : vec3(1.0, 0.7, 0.45));
    }
    return c + ghosts * 0.04;
}
uniform vec4 uDisplay;    // gamma, film grain, colour-blind filter (0-3), its strength
uniform float uGrainSeed;
// How the player feels (ScreenEffects): A blur, double vision, wobble, vignette;
// Water on the lens or windscreen (clouds C4; ScreenEffects::lensWater): beads of water that
// cling and, the faster you go (lensStreak), run back across the glass in streaks. Each drop is
// a tiny lens: the picture through it upside down and pulled in, with a darker rim.
float lensHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
vec2 lensDrops(vec2 uv, float aspect, float t, float water, float streak, float upY, out float rim)
{
    rim = 0.0;
    vec2 offs = vec2(0.0);
    for (int layer = 0; layer < 2; ++layer) {
        float size = layer == 0 ? 0.05 : 0.024;
        float stretch = 1.0 + streak * 3.0;
        vec2 p = vec2(uv.x * aspect, uv.y * upY) / size;
        p.y = p.y / stretch - t * streak * (layer == 0 ? 2.5 : 4.0); // run "up" the screen: back over the glass
        vec2 cell = floor(p), f = fract(p) - 0.5;
        float h = lensHash(cell + float(layer) * 17.0);
        if (h > water * (layer == 0 ? 0.32 : 0.45)) continue;
        vec2 c = (vec2(lensHash(cell + 3.1), lensHash(cell + 7.7)) - 0.5) * 0.45;
        float r = mix(0.12, 0.28, lensHash(cell + 11.3));
        vec2 d = f - c;
        float dist = length(d) / r;
        if (dist < 1.0) {
            float bulge = sqrt(1.0 - dist * dist);
            offs += -d * size * 2.2 * bulge * vec2(1.0 / aspect, stretch * upY);
            rim = max(rim, smoothstep(0.8, 1.0, dist) * (0.6 + 0.4 * d.y / max(length(d), 1e-4) * sign(upY))); // darker on one side: lit from above
        }
    }
    return offs;
}
// B desaturate, hue shift, pulse, blackout; C tint rgb, amount; D time, fringe, flash, backdrop; E lens water, lens streak.
uniform vec4 uFxA;
uniform vec4 uFxB;
uniform vec4 uFxC;
uniform vec4 uFxD;
uniform vec4 uFxE;
out vec4 fragColor;
vec3 sceneAt(vec2 uv)
{
    vec3 c = texture(uScene, uv).rgb;
    if (uBloomStrength > 0.0)
        c = mix(c, texture(uBloom, uv).rgb / 6.0, uBloomStrength);
    return c;
}
void main()
{
    vec2 uv = vUv;
    vec3 c;
    if (uFxA != vec4(0.0) || uFxB != vec4(0.0) || uFxC.w > 0.0 || uFxD.yzw != vec3(0.0)) {
        float t = uFxD.x;
        // Wobble: the picture sways and swims.
        uv += uFxA.z * 0.012 * vec2(sin(t * 0.9 + uv.y * 6.0), cos(t * 0.7 + uv.x * 5.0));
        vec2 px = 1.0 / vec2(textureSize(uScene, 0));
        // Blur: three rings of taps, each turned against the last, 6 px wide per unit at 1080p
        // (1 = a few pixels for a groggy head; ~3.3 = the 20 px behind the vehicle menu).
        c = sceneAt(uv);
        // Backdrop: a heavy blur behind a menu (two rings of taps, about 20 px at 1080p).
        if (uFxD.w > 0.0) {
            float r = uFxD.w * 20.0 * float(textureSize(uScene, 0).y) / 1080.0;
            vec3 sum = c;
            for (int k = 0; k < 12; ++k) {
                float a = float(k) * 0.5235988;
                vec2 o = vec2(cos(a), sin(a)) * px;
                sum += sceneAt(uv + o * r) + sceneAt(uv + o.yx * vec2(-1.0, 1.0) * r * 0.5);
            }
            c = sum / 25.0;
        }
        // Fringe: red and blue pulled apart and the picture smeared out from the centre.
        if (uFxD.y > 0.0) {
            vec2 dir = uv - 0.5;
            vec3 sum = vec3(0.0);
            for (int k = 0; k < 6; ++k) {
                float s = 1.0 - uFxD.y * 0.045 * float(k) / 5.0;
                vec2 u2 = 0.5 + dir * s;
                vec2 ca = dir * uFxD.y * 0.018;
                sum += vec3(sceneAt(u2 - ca).r, sceneAt(u2).g, sceneAt(u2 + ca).b);
            }
            c = mix(c, sum / 6.0, min(uFxD.y * 2.0, 1.0));
        }
        // Blur: a soft ring of taps (a few pixels wide).
        if (uFxA.x > 0.0) {
            float r = uFxA.x * 6.0 * float(textureSize(uScene, 0).y) / 1080.0;
            vec3 sum = c;
            // Each pixel turns the pattern by its own amount (interleaved gradient noise), so bright
            // lights spread into a soft disc instead of a ring of dots.
            float spin = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            for (int ring = 0; ring < 3; ++ring) {
                float rr = r * (1.0 - 0.34 * float(ring));
                for (int k = 0; k < 8; ++k) {
                    float a = float(k) * 0.7853982 + spin + float(ring) * 0.26;
                    sum += sceneAt(uv + vec2(cos(a), sin(a)) * px * rr);
                }
            }
            c = sum / 25.0;
        }
        // Double vision: a ghost of the picture drifts off to one side.
        if (uFxA.y > 0.0) {
            vec2 off = uFxA.y * 0.025 * vec2(sin(t * 0.6), 0.35 * cos(t * 0.45));
            c = mix(c, sceneAt(uv + off), 0.45 * min(uFxA.y * 2.0, 1.0));
        }
    } else {
        c = sceneAt(uv);
        if (uLens != 0) {
            vec2 off = (uv - 0.5) * dot(uv - 0.5, uv - 0.5) * 0.004;
            c.r = sceneAt(uv - off).r;
            c.b = sceneAt(uv + off).b;
            if (uBloomStrength > 0.0)
                c += lensDirtAndGhosts(uv, texture(uBloom, uv).rgb / 6.0);
        }
    }
    if (uFxE.x > 0.0) {
        float rim;
        vec2 size = vec2(textureSize(uScene, 0));
        vec2 o = lensDrops(uv, size.x / size.y, uFxD.x, uFxE.x, uFxE.y, 1.0, rim);
        if (o != vec2(0.0) || rim > 0.0)
            c = sceneAt(uv + o) * (1.0 - 0.22 * rim) + 0.015 * (1.0 - rim);
    }
    float localStops = 0.0;
    if (uLocalInfo.x > 0.0) {
        float mid = uAutoExposure != 0 ? texelFetch(uExposureTex, ivec2(0), 0).g : uLocalInfo.y;
        localStops = localExposureStops(c, mid);
        c *= exp2(localStops);
    }
    c *= uAutoExposure != 0 ? texelFetch(uExposureTex, ivec2(0), 0).r : uExposure;
    if (uLocalInfo.z > 0.0) // dev view: blue = lifted, red = pulled down, grey = left alone
        c = mix(vec3(0.18), localStops > 0.0 ? vec3(0.1, 0.35, 1.0) : vec3(1.0, 0.25, 0.1), min(abs(localStops), 1.0));
    vec2 d = vUv - 0.5;
    c *= 1.0 - dot(d, d) * 0.35; // a gentle vignette, like a real lens
    c = toneMapAndGrade(c);
    if (uFxA.w > 0.0 || uFxB != vec4(0.0) || uFxC.w > 0.0 || uFxD.z > 0.0) {
        float t = uFxD.x;
        float edge = smoothstep(0.12, 0.55, length(d * vec2(1.3, 1.0)));
        // Tint, then grey or extra colour.
        c = mix(c, c * uFxC.rgb, uFxC.w);
        float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
        c = clamp(mix(c, vec3(l), uFxB.x), 0.0, 1.0);
        // Hue shift: rotate the colours around the grey axis.
        if (uFxB.y > 0.0) {
            float a = uFxB.y * 3.0 * sin(t * 0.5 + d.x * 2.0);
            vec3 k = vec3(0.57735);
            c = c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
        }
        // Dark edges, a red heartbeat, and the fade to black.
        c *= 1.0 - uFxA.w * edge * 0.85;
        float beat = pow(max(sin(t * 7.5), 0.0), 8.0) + 0.6 * pow(max(sin(t * 7.5 - 0.9), 0.0), 8.0);
        c = mix(c, vec3(0.45, 0.0, 0.02), uFxB.z * edge * (0.35 + 0.45 * beat));
        // Flash: blown out toward a pale cyan-white (screen blend), stronger in the middle.
        c = 1.0 - (1.0 - c) * (1.0 - uFxD.z * vec3(0.7, 0.97, 1.0) * (1.0 - 0.35 * edge));
        c *= 1.0 - uFxB.w;
        c = clamp(c, 0.0, 1.0);
    }
    c = displayAdjust(c, uDisplay, gl_FragCoord.xy, uGrainSeed);
    c += (hash12(gl_FragCoord.xy) - 0.5) / 255.0; // dither: no banding in the sky
    fragColor = vec4(c, sqrt(dot(clamp(c, 0.0, 1.0), vec3(0.2126, 0.7152, 0.0722))));
}
)GLSL";

// Depth of field and motion blur: see DofPS / MotionBlurPS (Direct3D 12).
// uSurface.w = distance from the camera (0 = sky).
constexpr const char* kDofFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uScene;
uniform sampler2D uSurface;
uniform vec4 uFocus;  // focus distance, aperture (pixels at 1080p), near scale
uniform vec2 uTexel;
out vec4 fragColor;
float cocAt(float dist)
{
    float h = 1.0 / uTexel.y;
    if (dist <= 0.0) dist = 1e5;
    float coc = uFocus.y * (h / 1080.0) * (1.0 - uFocus.x / max(dist, 0.01));
    if (coc < 0.0) coc *= uFocus.z;
    return clamp(abs(coc), 0.0, 18.0 * h / 1080.0);
}
void main()
{
    float distC = texture(uSurface, vUv).w;
    float centreCoc = cocAt(distC);
    vec3 sum = texture(uScene, vUv).rgb;
    float total = 1.0;
    float maxR = 18.0 / (uTexel.y * 1080.0);
    for (int k = 1; k < 32; ++k) {
        float r = sqrt(float(k) / 31.0) * maxR;
        float a = float(k) * 2.39996;
        vec2 uv = vUv + vec2(cos(a), sin(a)) * r * uTexel;
        float d = texture(uSurface, uv).w;
        float coc = cocAt(d);
        bool behind = (d <= 0.0 ? 1e5 : d) > (distC <= 0.0 ? 1e5 : distC);
        float reach = behind ? min(coc, centreCoc) : coc;
        float w = clamp(reach - r + 1.0, 0.0, 1.0);
        sum += texture(uScene, uv).rgb * w;
        total += w;
    }
    fragColor = vec4(sum / total, 1.0);
}
)GLSL";

constexpr const char* kMotionBlurFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uScene;
uniform sampler2D uSurface;
uniform sampler2D uMotion;
uniform mat4 uInvViewProj;
uniform mat4 uViewProjNoJitter;
uniform mat4 uPrevViewProj;
uniform vec3 uCameraPos;
uniform vec2 uTexel;
uniform vec2 uParams; // strength, max length (pixels)
uniform float uTime;
out vec4 fragColor;
vec2 motionAt(vec2 uv, float dist)
{
    if (dist > 0.0)
        return texture(uMotion, uv).rg;
    vec4 f = uInvViewProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(f.xyz / f.w - uCameraPos);
    vec4 cur = uViewProjNoJitter * vec4(dir, 0.0);
    vec4 prev = uPrevViewProj * vec4(dir, 0.0);
    return (cur.xy / cur.w - prev.xy / prev.w) * 0.5;
}
void main()
{
    vec3 centre = texture(uScene, vUv).rgb;
    float distC = texture(uSurface, vUv).w;
    vec2 size = 1.0 / uTexel;
    vec2 v = motionAt(vUv, distC) * size * uParams.x;
    float len = length(v);
    if (len < 0.5) {
        fragColor = vec4(centre, 1.0);
        return;
    }
    if (len > uParams.y) {
        v *= uParams.y / len;
        len = uParams.y;
    }
    vec3 sum = centre;
    float total = 1.0;
    float jitter = hash12(gl_FragCoord.xy + uTime) - 0.5;
    float zc = distC <= 0.0 ? 1e5 : distC;
    for (int k = 0; k < 12; ++k) {
        float t = ((float(k) + 0.5 + jitter) / 12.0) - 0.5;
        vec2 uv = vUv + v * t * uTexel;
        float ds = texture(uSurface, uv).w;
        float lenS = length(motionAt(uv, ds) * size * uParams.x);
        float d = abs(t) * len;
        float zs = ds <= 0.0 ? 1e5 : ds;
        float front = clamp((zc - zs) / max(zc * 0.05, 0.05) + 0.5, 0.0, 1.0); // the tap is nearer than us
        float w = front * clamp(1.0 - d / max(lenS, 1e-3) + 0.5, 0.0, 1.0) + (1.0 - front) * clamp(1.0 - d / len + 0.5, 0.0, 1.0);
        sum += texture(uScene, uv).rgb * w;
        total += w;
    }
    fragColor = vec4(sum / total, 1.0);
}
)GLSL";

// Auto exposure, 1: the brightness of 32 x 16 patches of the screen, each
// the average of 16 taps (log2 of luminance). See LuminancePS (Direct3D 12).
constexpr const char* kLuminanceFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uScene;
out vec4 fragColor;
void main()
{
    vec2 cell = vec2(1.0 / 32.0, 1.0 / 16.0);
    vec2 base = vUv - 0.5 * cell;
    float sum = 0.0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            vec3 c = texture(uScene, base + (vec2(x, y) + 0.5) * 0.25 * cell).rgb;
            sum += log2(clamp(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-4, 6.0e4));
        }
    fragColor = vec4(sum / 16.0, 0.0, 0.0, 1.0);
}
)GLSL";

// Local exposure, 1: log2 brightness of 16 x 16 pixel blocks (16 bilinear
// taps each: a geometric mean, so one lamp doesn't light the whole block).
// Writes it to r and g: r becomes the edge-aware base, g the plain blur.
// See LocalLumPS (Direct3D 12).
constexpr const char* kLocalLumFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uScene;
uniform vec2 uTexel; // one scene pixel in uv
out vec4 fragColor;
void main()
{
    float sum = 0.0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            vec3 c = texture(uScene, vUv + (vec2(x, y) * 4.0 - 6.0) * uTexel).rgb;
            sum += log2(clamp(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-4, 6.0e4));
        }
    fragColor = vec4(vec2(sum / 16.0), 0.0, 1.0);
}
)GLSL";

// Local exposure, 2 and 3: a separable blur along uStep, run across then
// down. r: edge-aware (bilateral: a neighbour more than about a stop away
// counts for little, so a bright sky doesn't bleed into the buildings in
// front of it). g: a plain Gaussian, which keeps the base smooth where the
// bilateral blur would ring. See LocalBlurPS (Direct3D 12).
constexpr const char* kLocalBlurFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uSource;
uniform vec2 uStep; // one texel of the source along the blur, in uv
out vec4 fragColor;
void main()
{
    vec2 c = texture(uSource, vUv).rg;
    float sumR = c.r, wR = 1.0, sumG = c.g, wG = 1.0;
    for (int k = 1; k <= 7; ++k) {
        float g = exp(-float(k * k) / (2.0 * 3.2 * 3.2));
        for (int s = -1; s <= 1; s += 2) {
            vec2 n = texture(uSource, vUv + uStep * float(k * s)).rg;
            float d = n.r - c.r;
            float wb = g * exp(-d * d / (2.0 * 0.9 * 0.9));
            sumR += n.r * wb;
            wR += wb;
            sumG += n.g * g;
            wG += g;
        }
    }
    fragColor = vec4(sumR / wR, sumG / wG, 0.0, 1.0);
}
)GLSL";

// Auto exposure, 2: one pixel; see ExposurePS (Direct3D 12). uParams: x key,
// y strength, z range (stops), w the time of day's own exposure.
constexpr const char* kExposureFragment = R"GLSL(
uniform sampler2D uLuminance;
uniform vec4 uParams;
out vec4 fragColor;
float weightAt(int x, int y)
{
    vec2 d = (vec2(x, y) + 0.5) / vec2(32.0, 16.0) - 0.5;
    return 1.0 + 3.0 * clamp(1.0 - length(d * vec2(1.6, 2.0)) * 1.4, 0.0, 1.0);
}
void main()
{
    float sumW = 0.0, sumL = 0.0;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 32; ++x) {
            float w = weightAt(x, y);
            sumW += w;
            sumL += w * texelFetch(uLuminance, ivec2(x, y), 0).r;
        }
    float mean = sumL / sumW;
    float tW = 0.0, tL = 0.0;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 32; ++x) {
            float l = texelFetch(uLuminance, ivec2(x, y), 0).r;
            float w = weightAt(x, y) * (1.0 - smoothstep(1.5, 3.0, abs(l - mean)));
            tW += w;
            tL += w * l;
        }
    float avg = tW > 0.01 ? tL / tW : mean;
    float base = uParams.w;
    float ev = clamp(uParams.y * (log2(uParams.x) - (avg + log2(base))), -uParams.z, uParams.z);
    fragColor = vec4(base * exp2(ev), avg, 0.0, 1.0);
}
)GLSL";

// FXAA: finds jagged edges by their brightness and blends along them.
// Temporal anti-aliasing: this frame (drawn shifted by a sub-pixel jitter)
// blended with the history (last frames' result), found where each pixel
// was last frame: from its distance and the camera's movement. History that
// doesn't fit this frame's 3x3 neighbourhood (something moved, or came out
// from behind something) is pulled back into its colour range (variance
// clipping in YCoCg), so it doesn't smear.
constexpr const char* kTaaFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uCurrent; // this frame, HDR
uniform sampler2D uHistory; // last frame's result, HDR
uniform sampler2D uSurface; // w = distance from the camera (0 = sky)
uniform mat4 uInvViewProj;  // this frame, with the jitter
uniform mat4 uPrevViewProj; // last frame, without
uniform vec3 uCameraPos;
uniform vec2 uTexel;
uniform float uHistoryValid;
out vec4 fragColor;

vec3 toYCoCg(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 fromYCoCg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
// Squash bright HDR values while blending, so one hot pixel can't dominate.
vec3 squash(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 unsquash(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-4); }

// Sharp history: Catmull-Rom from 5 bilinear taps.
vec3 historyAt(vec2 uv)
{
    vec2 size = 1.0 / uTexel;
    vec2 pos = uv * size;
    vec2 c = floor(pos - 0.5) + 0.5;
    vec2 f = pos - c;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 t0 = (c - 1.0) * uTexel, t3 = (c + 2.0) * uTexel, t12 = (c + w2 / w12) * uTexel;
    vec3 r = texture(uHistory, vec2(t12.x, t0.y)).rgb * w12.x * w0.y
           + texture(uHistory, vec2(t0.x, t12.y)).rgb * w0.x * w12.y
           + texture(uHistory, t12).rgb * w12.x * w12.y
           + texture(uHistory, vec2(t3.x, t12.y)).rgb * w3.x * w12.y
           + texture(uHistory, vec2(t12.x, t3.y)).rgb * w12.x * w3.y;
    float w = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / w, vec3(0.0));
}

void main()
{
    vec3 current = texture(uCurrent, vUv).rgb;
    vec3 m1 = vec3(0.0), m2 = vec3(0.0);
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            vec3 s = toYCoCg(squash(texture(uCurrent, vUv + vec2(x, y) * uTexel).rgb));
            m1 += s;
            m2 += s * s;
        }
    vec3 mean = m1 / 9.0;
    vec3 sigma = sqrt(max(m2 / 9.0 - mean * mean, vec3(0.0)));
    vec3 lo = mean - 1.25 * sigma, hi = mean + 1.25 * sigma;

    // Where this pixel was last frame.
    float dist = texture(uSurface, vUv).w;
    vec4 f = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(f.xyz / f.w - uCameraPos);
    vec4 prev = dist > 0.0 ? uPrevViewProj * vec4(uCameraPos + dir * dist, 1.0) : uPrevViewProj * vec4(dir, 0.0);
    vec2 prevUv = prev.xy / prev.w * 0.5 + 0.5;
    if (uHistoryValid < 0.5 || prev.w <= 0.0 || prevUv.x < 0.0 || prevUv.y < 0.0 || prevUv.x > 1.0 || prevUv.y > 1.0) {
        fragColor = vec4(current, 1.0);
        return;
    }
    vec3 history = toYCoCg(squash(historyAt(prevUv)));
    // Clip towards the mean, into the neighbourhood's box.
    vec3 d = history - mean;
    vec3 ext = max(hi - mean, vec3(1e-5));
    vec3 a = abs(d / ext);
    float m = max(a.x, max(a.y, a.z));
    if (m > 1.0)
        history = mean + d / m;
    // Moving fast across the screen: trust this frame a little more.
    float motion = length((prevUv - vUv) / uTexel);
    float keep = mix(0.9, 0.8, clamp(motion / 8.0, 0.0, 1.0));
    vec3 result = mix(squash(current), fromYCoCg(history), keep);
    // Blending frames softens a little: give back some of this frame's fine detail, but only
    // detail the history agrees with. Noise that changes every frame (the bounce light's rays)
    // differs from the history, and giving it back would keep it on screen forever as grain.
    float agree = 1.0 - smoothstep(0.015, 0.06, length(squash(current) - fromYCoCg(history)));
    result = clamp(result + 0.25 * agree * (squash(current) - fromYCoCg(mean)), vec3(0.0), vec3(0.999));
    fragColor = vec4(unsquash(result), 1.0);
}
)GLSL";

constexpr const char* kFxaaFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uImage;
uniform vec2 uTexel;
out vec4 fragColor;
void main()
{
    vec2 t = uTexel;
    vec2 uv = vUv;
    float lNW = texture(uImage, uv + vec2(-1, -1) * t).a;
    float lNE = texture(uImage, uv + vec2(1, -1) * t).a;
    float lSW = texture(uImage, uv + vec2(-1, 1) * t).a;
    float lSE = texture(uImage, uv + vec2(1, 1) * t).a;
    vec4 m = texture(uImage, uv);
    float lM = m.a;
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) { fragColor = vec4(m.rgb, 1.0); return; }
    vec2 dir;
    dir.x = -((lNW + lNE) - (lSW + lSE));
    dir.y = ((lNW + lSW) - (lNE + lSE));
    float dirReduce = max((lNW + lNE + lSW + lSE) * (0.25 * 0.125), 1.0 / 128.0);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, -8.0, 8.0) * t;
    vec3 a = 0.5 * (texture(uImage, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uImage, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uImage, uv + dir * -0.5).rgb + texture(uImage, uv + dir * 0.5).rgb);
    float lB = sqrt(dot(clamp(b, 0.0, 1.0), vec3(0.2126, 0.7152, 0.0722)));
    fragColor = vec4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
)GLSL";

// Upscaling (look step 1b): the tone-mapped picture, drawn at fewer pixels,
// rebuilt at the window's size: a Catmull-Rom filter (sharper than bilinear,
// 9 bilinear taps), then contrast-adaptive sharpening that lifts detail more
// where the neighbourhood is flat and less on edges (no halos).
constexpr const char* kUpscaleFragment = R"GLSL(
in vec2 vUv;
uniform sampler2D uImage;   // the low-resolution picture (bilinear filtered)
uniform vec2 uSourceSize;   // its size in pixels
uniform float uSharpness;   // 0 soft .. 1 crisp
out vec4 fragColor;
vec3 catmullRom(vec2 uv)
{
    vec2 pos = uv * uSourceSize;
    vec2 t1 = floor(pos - 0.5) + 0.5;
    vec2 f = pos - t1;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 t0 = (t1 - 1.0) / uSourceSize, t3 = (t1 + 2.0) / uSourceSize, t12 = (t1 + w2 / w12) / uSourceSize;
    vec3 c = vec3(0.0);
    c += texture(uImage, vec2(t0.x, t0.y)).rgb * w0.x * w0.y;
    c += texture(uImage, vec2(t12.x, t0.y)).rgb * w12.x * w0.y;
    c += texture(uImage, vec2(t3.x, t0.y)).rgb * w3.x * w0.y;
    c += texture(uImage, vec2(t0.x, t12.y)).rgb * w0.x * w12.y;
    c += texture(uImage, vec2(t12.x, t12.y)).rgb * w12.x * w12.y;
    c += texture(uImage, vec2(t3.x, t12.y)).rgb * w3.x * w12.y;
    c += texture(uImage, vec2(t0.x, t3.y)).rgb * w0.x * w3.y;
    c += texture(uImage, vec2(t12.x, t3.y)).rgb * w12.x * w3.y;
    c += texture(uImage, vec2(t3.x, t3.y)).rgb * w3.x * w3.y;
    return max(c, vec3(0.0));
}
void main()
{
    vec2 t = 1.0 / uSourceSize;
    vec3 c = catmullRom(vUv);
    vec3 n = texture(uImage, vUv + vec2(0.0, -t.y)).rgb, s = texture(uImage, vUv + vec2(0.0, t.y)).rgb;
    vec3 e = texture(uImage, vUv + vec2(t.x, 0.0)).rgb, w = texture(uImage, vUv + vec2(-t.x, 0.0)).rgb;
    vec3 mn = min(c, min(min(n, s), min(e, w))), mx = max(c, max(max(n, s), max(e, w)));
    vec3 amp = sqrt(clamp(min(mn, 1.0 - mx) / max(mx, vec3(1e-4)), 0.0, 1.0));
    vec3 wt = amp * (-1.0 / mix(8.0, 5.0, clamp(uSharpness, 0.0, 1.0)));
    vec3 o = (c + (n + s + e + w) * wt) / (1.0 + 4.0 * wt);
    fragColor = vec4(clamp(o, 0.0, 1.0), 1.0);
}
)GLSL";

// The 2D overlay (HUD): pixels in, straight to the screen, already in sRGB.
constexpr const char* kOverlayVertex = R"GLSL(
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;
uniform vec4 uOverlayScreen; // 2 / width, 2 / height
out vec2 vUv;
out vec4 vColor;
void main()
{
    vUv = aUv;
    vColor = aColor;
    gl_Position = vec4(aPos.x * uOverlayScreen.x - 1.0, 1.0 - aPos.y * uOverlayScreen.y, 0.0, 1.0);
}
)GLSL";

constexpr const char* kOverlayFragment = R"GLSL(
in vec2 vUv;
in vec4 vColor;
uniform sampler2D uOverlayImage;
uniform sampler2D uOverlayPictures; // full-colour pictures (uv.x >= 2)
out vec4 fragColor;
void main()
{
    if (vUv.x >= 2.0)
        fragColor = vec4(texture(uOverlayPictures, vec2(vUv.x - 2.0, vUv.y)).rgb * vColor.rgb, vColor.a);
    else
        fragColor = vColor * texture(uOverlayImage, vUv).r;
}
)GLSL";

} // namespace redline::shaders
