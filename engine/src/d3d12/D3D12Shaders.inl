// HLSL shader sources for the Direct3D 12 renderer, compiled when the game
// starts (by d3dcompiler_47.dll, which ships with Windows). Included only by
// D3D12Renderer.cpp.
//
// Conventions
//   * Positions are camera-relative ("rel" = world - camera), which keeps
//     numbers small and precise anywhere on a big map.
//   * Depth is reversed: 1 at the near plane, 0 at infinity. Much more
//     precise far away than the usual 0..1, so distant buildings don't flicker.
//   * Matrices come straight from glm (column-major), used as mul(M, v).

namespace redline::d3d12shaders {

// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kCommon = std::string(R"HLSL(
#define PI 3.14159265

struct TextureLayerParams
{
    float uvScale;        // texture repeats per metre (world) or 1 (models)
    float normalStrength;
    float roughness;
    float metalness;
};

cbuffer FrameConstants : register(b0)
{
    float4x4 gViewProj;        // camera-relative, reversed-Z
    float4x4 gInvViewProj;
    float4x4 gPrevViewProj;    // temporal AA: last frame's view-projection, from this frame's camera-relative positions
    float4x4 gLightViewProj[5]; // per shadow cascade, camera-relative (0: the close one round the camera)
    float4 gCascadeSplits;      // far end of cascades 0-3 (metres along the view direction)
    float4 gCascadeTexel;       // size of one shadow-map pixel in metres, cascades 0-3
    float4 gCascadeLast;        // cascade 4: x far end (the shadow distance), y its texel; z the blend share
    float3 gCameraPos;   float gTime;
    float3 gSunDir;      float gSunIntensity;
    float3 gSunColor;    float gAmbientIntensity;
    float3 gSkyZenith;   float gExposure;
    float3 gSkyHorizon;  float gFogDensity;
    float3 gGroundBounce; float gFogFalloff;
    float3 gCameraForward; float gFogEnd;
    float2 gScreenSize;  float2 gInvScreenSize;
    float gShadowsEnabled; float gShadowTexel; float gWetness; float gNightLights;
    float gNearPlane; float gReflections; float gBloomStrength; float gAoEnabled;
    float4 gDisplay;         // gamma, film grain, colour-blind filter (0-3), its strength
    float gCloudCover; float gCloudDensity; float gAurora; float gProbeOn; // gProbeOn: the scene probe holds the world (1) or nothing yet (0)
    float4 gGradeCurve;      // filmic curve: contrast, shoulder, b, c (ColorGrade::curve)
    float4 gGradeBalance;    // rgb white balance, w saturation
    float4 gGradeShadows;    // rgb tint at black, w S-curve amount
    float4 gGradeHighlights; // rgb tint at white, w 1 = auto exposure (read from the 1x1 exposure texture)
    float4x4 gViewProjNoJitter; // this frame's view-projection without TAA's jitter (motion vectors)
    float4 gCamera;          // motion blur: x strength (0 = off), y max length (pixels), z 1 = last frame reprojects; w lens effects
    float4 gFocus;           // depth of field: x focus distance (m), y aperture (pixels), z near scale, w 1 = on
    float4 gBounce;          // x: bounce light strength (0 = off), y: grime masks layer (-1 = off), z: grime strength, w: the first spare texture layer
    float4 gVolume;          // volumetric light: x sun strength (0 = off), y lamp strength, z how far (m), w haze forward scatter
    float4 gWind;            // weather (look step 12): xy wind over the ground (m/s), z rain 0..1, w grass cards' texture layer
    float4 gStorm;           // weather here: x storm severity, y towering cloud, z stratus deck, w lightning flash
    float4 gRainFx;          // x rain rate (mm/h), y cloud base (m), z puddles 0..1, w road water film (mm)
    float4 gSnow;            // winter S1: x snowfall (mm/h of water), y snow on open ground (m), z fresh 0..1, w snow share of what falls
    float4 gWinter;          // winter S1: x snow on the roads 0..1, y slush 0..1, z black ice 0..1, w snow line (m)
    float4 gWetFx;           // wetness W5: x porous things soaked 0..1, y drops on glass and paint 0..1, z evaporation mm/h, w humidity
    float4 gSeason;          // winter S7: x grass green 0..1 (0 dormant), y hoar frost 0..1, z frozen puddles 0..1, w mud 0..1 (spring S9)
    float4 gSummer;          // summer S10: x road heat (mirage) 0..1, y shimmer 0..1, z sweat/heat 0..1, w humidity haze 0..1
    float4 gAutumn;          // seasons S11: x fallen leaves 0..1, y how fresh their colour 0..1, z wet 0..1, w falling now 0..1
    float4 gGreenRiver;      // seasons S12: x the green river 0..1, y its half width (m)
    float4 gGreenSeg;        // seasons S12: the dyed stretch, from xy to zw (world x,z)
    float4 gCityGrid;        // winter look: the street grid: xy origin (world x,z), z pitch, w street width (0 none)
    float4 gIndoorMin[16];   // rooms with their lights on (camera-relative boxes)
    float4 gIndoorMax[16];
    float4 gIndoorLight[16];
    float4 gIndoorInfo;      // x: how many rooms, y: surface textures loaded, z: ground occluders, w: local lights
    float4 gOccluderA[24];   // cars' footprints: xyz centre at ground height (camera-relative), w yaw
    float4 gOccluderB[24];   // xy half width and length, z strength
    float4 gLightGrid;       // clustered lights (Renderer::LightGrid): header row, index row, slice scale, 1 = any
    float4 gBlackout[8];     // districts without power: xy min corner, zw max corner (world X/Z)
    float4 gBlackoutLevel[2]; // how dark each one is (0 none .. 1 out)
    float4 gWaves[16];       // water milestone 1: per wave direction (rad), k, amplitude (m), phase at the grid origin
    float4 gWaveInfo;        // x waves, y steepness Q, z seconds ahead of the phases, w 1 = wave patch drawn
    float4 gWaveGrid[25];    // 10 x 10 cells: how much of the sea reaches each (0..1), four to a row
    float4 gWaveGridInfo;    // xy grid origin (world X/Z), z 1 / cell size, w sum of k * amplitude
    float4 gWaveLook;        // x whitecap cover, y rough-sea murk, z lamp halo reach (share of each light's reach), w wind direction (rad)
    float4 gWakes[120];       // water milestone 3: boats' wakes, three rows a ring: (x, z, k, seconds since), (height, height 2, k2, 0), (back x, back z, foam, foam half width)
    float4 gWakeInfo;        // x rings
    float4 gUpscale;         // x texture mip bias (DLSS: < 0 so textures keep the window's detail), y debug view (1 PBR range), z film curve 0..1, w water on the lens (lensDrops)
    float4 gCloudMapInfo;    // volumetric clouds (Clouds.h): xy weather map corner (world X/Z), z its size (m), w 1 / cloud pass width
    float4 gCloudSky;        // xy cloud drift (m), z the sun above the clouds, w frame number
    float4 gCloudMarch;      // x lowest base, y highest top (m), z steps, w 1 = last frame's clouds can be reused
    float4 gCloudPass;       // x 1 = the cloud pass ran (the sky skips its flat layer), y 1 = the game's weather map is bound, z 1 = high cloud quality (gap scraps)
    float4 gCloudEnv;        // the camera's weather as one map texel (cover, type, base, water) when there is no map
    float4 gCloudGlow;       // rgb the city's light on the cloud base at night, a cirrus amount
    float4 gCloudShadowInfo; // cloud shadow map (clouds C2): xy corner (world X/Z), z size (m; 0 = none), w the plane it is drawn at (m)
    float4 gTwilight;        // xyz the horizon direction the sun set toward, w the warm band's strength (blue hour)
    float4 gScreenFx;        // ScreenEffects: x fringe, y flash, z backdrop
    float4 gCloudStorms[4];  // thunderheads: tower centre x/z, radius, base (m) + strength (clouds C3)
    float4 gCloudAloft;      // xy the wind aloft's direction (anvils stream out along it)
    float4 gSmokeInfo;       // smoke volumes (round 8): x volumes, y steps, z frame number, w sun light march on
    float4 gSmokeA[16];      // centre (world), radius (m)
    float4 gSmokeB[16];      // albedo (linear), density
    float4 gSmokeC[16];      // heat, stretch, seed, glow from flames under it
    float4 gSmokeD[16];      // x edge (-1 soft .. 1 firm)
    TextureLayerParams gLayers[256]; // TextureLibrary::kMaxLayers
    float4 gLayerMinLod[64];         // per layer (4 a row): the finest mip it may read (texture streaming: 0 = all)
};

// The five sun cascades (shared by the scene's lighting and the post passes' fog shafts).
float cascadeSplit(uint c) { return c < 4 ? gCascadeSplits[c] : gCascadeLast.x; }
float cascadeTexel(uint c) { return c < 4 ? gCascadeTexel[c] : gCascadeLast.y; }
uint cascadeOf(float viewDepth)
{
    uint c = 0;
    [unroll] for (uint k = 0; k < 4; ++k)
        if (viewDepth > cascadeSplit(k)) c = k + 1;
    return c;
}


cbuffer DrawConstants : register(b1)
{
    float3 gMeshOrigin; // camera-relative position of the mesh's (0,0,0)
    uint gDrawIndex;    // shadow cascade, or a pass-specific number
    float4 gDrawParams;
    float4 gMeshRot0;   // the mesh's rotation, row by row (identity for the static world)
    float4 gMeshRot1;
    float4 gMeshRot2;
};
)HLSL") +
R"HLSL(

float3 meshRotate(float3 v)
{
    return float3(dot(gMeshRot0.xyz, v), dot(gMeshRot1.xyz, v), dot(gMeshRot2.xyz, v));
}

Texture2D tSrc0 : register(t0);
Texture2D tSrc1 : register(t1);
Texture2D tSrc2 : register(t2);
Texture2D tSrc3 : register(t7);  // more inputs for the full-screen passes (slots 3-6 hold
Texture2D tSrc4 : register(t8);  // the shadow map and surface textures)
Texture2DArray tShadowMap : register(t3);
Texture2DArray tAlbedo : register(t4);    // surface textures, one layer per texture set
Texture2DArray tNormalMap : register(t5);
Texture2DArray tArm : register(t6);       // ambient occlusion, roughness, metalness
// The spare layers (from layer gBounce.w on: textures loaded while the game runs), in arrays of their own.
// Only a mesh's own texture can be one, so only the main surface lookup and the shadows' cut-outs ask.
Texture2DArray tSpareAlbedo : register(t10);
Texture2DArray tSpareNormal : register(t11);
Texture2DArray tSpareArm : register(t14);
Texture2DArray tProbe : register(t9);

// Reads of the surface textures, held off mips that aren't there (texture streaming: a set's top mip comes and
// goes; its clamp fades between 1 and 0 so it sharpens and softens instead of popping).
float layerMinLod(float layer)
{
    uint l = (uint)max(layer + 0.5, 0.0);
    return l < 256 ? gLayerMinLod[l >> 2][l & 3] : 0.0;
}
float4 SampleL(Texture2DArray t, SamplerState s, float3 tc) { return t.Sample(s, tc, int2(0, 0), layerMinLod(tc.z)); }
float4 SampleBiasL(Texture2DArray t, SamplerState s, float3 tc, float bias)
{
    return t.SampleBias(s, tc, bias, int2(0, 0), layerMinLod(tc.z));
}
float4 SampleGradL(Texture2DArray t, SamplerState s, float3 tc, float2 gx, float2 gy)
{
    return t.SampleGrad(s, tc, gx, gy, int2(0, 0), layerMinLod(tc.z));
}
float4 SampleLevelL(Texture2DArray t, SamplerState s, float3 tc, float lod)
{
    return t.SampleLevel(s, tc, max(lod, layerMinLod(tc.z)));
}     // the scene probe: one slice per face, with mips (probe-down passes: one face, one mip)

// The cloud shadow map (clouds C2), slot 15 of every table: r the sun's
// transmittance through the cloud layer, g coarse coverage, b base (m), a top (m).
// The box of the room a point is in, from the point; a middling room round it if it isn't in a known one.
void roomAround(float3 rel, out float3 lo, out float3 hi)
{
    lo = float3(-2.6, -1.0, -2.2);
    hi = float3(2.6, 1.8, 2.2);
    uint n = (uint)gIndoorInfo.x;
    [loop] for (uint k = 0; k < n; ++k)
        if (all(rel >= gIndoorMin[k].xyz) && all(rel <= gIndoorMax[k].xyz)) {
            lo = gIndoorMin[k].xyz - rel;
            hi = gIndoorMax[k].xyz - rel;
            break;
        }
}

// What a surface inside a room mirrors: the room itself. The ray is traced to
// the room's box (`lo`/`hi` from the point: its real walls, so the picture
// slides over a table top as you walk past), and the walls, floor and ceiling
// are painted in: rows of light panels overhead, walls brighter near the
// ceiling, one side a tall window. `rough` blurs it all together. 1 = the room's light.
float3 roomReflection(float3 R, float rough, float3 lo, float3 hi)
{
    float3 inv = 1.0 / (abs(R) + 1e-4);
    float3 t3 = float3(R.x > 0.0 ? hi.x : -lo.x, R.y > 0.0 ? hi.y : -lo.y, R.z > 0.0 ? hi.z : -lo.z);
    t3 = max(t3, float3(0.02, 0.02, 0.02)) * inv;
    float t = min(t3.x, min(t3.y, t3.z));
    float3 q = R * t;                                       // where it lands, from the point
    float soft = 0.04 + rough * (0.25 + 0.5 * min(t, 4.0)); // the blur's reach there, metres
    float high = clamp((q.y - lo.y) / max(hi.y - lo.y, 0.5), 0.0, 1.0);
    // Walls, floor, ceiling, running into each other as the blur grows.
    float3 wall = lerp(float3(0.33, 0.32, 0.31), float3(0.62, 0.605, 0.585), high);
    // What stands along the walls, or polished chrome (whose upright parts see nothing else) turns flat grey: each wall
    // has its own light (the window's is the darkest), corners are dim, there is a dark doorway opposite the window and
    // tall dark things and low furniture along the others.
    {
        bool side = t3.x < t3.z;
        float along = side ? q.z - (lo.z + hi.z) * 0.5 : q.x - (lo.x + hi.x) * 0.5;
        float halfWide = (side ? hi.z - lo.z : hi.x - lo.x) * 0.5;
        float up = q.y - lo.y;
        float turn = saturate(0.5 + (t3.z - t3.x) / ((t3.x + t3.z) * (0.02 + rough * 1.5))); // (a dull surface sees both walls at a corner)
        wall *= lerp(R.z > 0.0 ? 0.98 : 0.84, R.x > 0.0 ? 0.72 : 1.12, turn);
        wall *= lerp(0.62, 1.0, smoothstep(0.0, 0.5 + soft, halfWide - abs(along)));
        float tall = 1.0 - smoothstep(-soft, soft, max(abs(along - halfWide * (side ? -0.35 : 0.4)) - 0.45, up - 2.05));
        float stands = side && R.x > 0.0 ? 0.0 : tall / (1.0 + soft * soft * 4.0);
        wall = lerp(wall, float3(0.055, 0.05, 0.045), stands * 0.9);
        float low = (1.0 - smoothstep(-soft, soft, up - 0.78)) * smoothstep(-soft, soft, 0.34 - abs(frac(along / 1.9 + 0.2) - 0.5));
        wall *= 1.0 - 0.6 * low / (1.0 + soft * soft * 4.0);
    }
    float3 c = wall;
    float edge = 0.02 + rough * 0.35;
    c = lerp(c, float3(0.11, 0.096, 0.085), 1.0 - smoothstep(0.0, 2.0 * edge, high));
    c = lerp(c, float3(0.60, 0.58, 0.55), smoothstep(1.0 - edge, 1.0 + edge, high + edge * 0.5));
    // Light panels, 0.6 m square every 2.4 m, counted from the room's middle.
    if (R.y > 0.0) {
        float up = hi.y * inv.y;
        float2 p = R.xz * up - (lo.xz + hi.xz) * 0.5;
        float2 g = abs(p - floor(p / 2.4 + 0.5) * 2.4) - 0.3;
        float d = max(g.x, g.y);
        float cover = (1.0 - smoothstep(-soft, soft, d)) * 0.7 / (0.7 + soft * soft * 6.0);
        float inside = up <= min(t3.x, t3.z) * 1.02 ? 1.0 : 0.0;
        c += float3(1.0, 0.95, 0.86) * 7.0 * cover * inside;
        c += float3(1.0, 0.95, 0.86) * 0.15 * rough * R.y; // very rough: just "bright above"
    }
    // The window side: 1.4 m wide, 0.9 to 2.2 m up, on the +X wall.
    if (R.x > 0.0) {
        float3 w = R * (max(hi.x, 0.02) * inv.x);
        float2 g = abs(float2(w.z - (lo.z + hi.z) * 0.5, w.y - lo.y - 1.55)) - float2(0.7, 0.65);
        float d = max(g.x, g.y);
        float bars = smoothstep(0.015, 0.03 + soft, abs(w.z - (lo.z + hi.z) * 0.5));
        c += float3(0.78, 0.88, 1.0) * 2.6 * (1.0 - smoothstep(-soft, soft, d)) * lerp(bars, 1.0, clamp(rough * 2.0, 0.0, 1.0)) / (1.0 + soft * soft * 3.0);
    }
    return c;
}

// One cloud density for the ground, fog, reflections and sky light (Bauer 2019).
Texture2D tCloudShadow : register(t15);

SamplerState sLinear : register(s0);
SamplerState sPoint : register(s1);
SamplerComparisonState sShadow : register(s2);
SamplerState sAniso : register(s3);

float3 cloudShadowSun()
{
    float3 s = normalize(gSunDir);
    return normalize(float3(s.x, max(s.y, 0.08), s.z)); // a low sun: the map can't follow its shadows across the island
}
// How much sunlight reaches world position p past the clouds (1 = clear sky).
float cloudShadow(float3 p)
{
    if (gCloudShadowInfo.z <= 0.0) return 1.0;
    float3 sd = cloudShadowSun();
    float3 q = p + sd * ((gCloudShadowInfo.w - p.y) / sd.y);
    float2 uv = (q.xz - gCloudShadowInfo.xy) / gCloudShadowInfo.z;
    if (any(uv < 0.0) || any(uv > 1.0)) return 1.0;
    float T = tCloudShadow.SampleLevel(sLinear, uv, 0).r;
    float edge = smoothstep(0.5, 0.45, max(abs(uv.x - 0.5), abs(uv.y - 0.5)));
    return lerp(1.0, T, edge);
}
// Coarse cloud density at world position p (0 clear .. ~1 in a solid deck): fog that agrees with the clouds.
float cloudDensity(float3 p)
{
    if (gCloudShadowInfo.z <= 0.0) return 0.0;
    float2 uv = (p.xz - gCloudShadowInfo.xy) / gCloudShadowInfo.z;
    if (any(uv < 0.0) || any(uv > 1.0)) return 0.0;
    float4 c = tCloudShadow.SampleLevel(sLinear, uv, 0);
    float h = (p.y - c.b) / max(c.a - c.b, 1.0);
    return c.g * smoothstep(0.0, 0.1, h) * (1.0 - smoothstep(0.7, 1.0, h));
}


// The light of the room this camera-relative point is in (0 = not in one): the lit shader, and
// the composite (no sun contact shadows indoors).
float3 indoorLight(float3 rel)
{
    float3 light = 0.0;
    uint n = (uint)gIndoorInfo.x;
    [loop] for (uint k = 0; k < n; ++k) {
        if (all(rel >= gIndoorMin[k].xyz) && all(rel <= gIndoorMax[k].xyz)) {
            light = gIndoorLight[k].rgb;
            break;
        }
    }
)HLSL" +
R"HLSL(    return light;
}

// The clustered light grid (Renderer::LightGrid, root SRV t17): street
// lamps, headlights, signs... Each cluster lists the lights that can reach
// it. Light rows hold float bits; positions are camera-relative.
StructuredBuffer<uint4> gLights : register(t17);
uint gridUint(uint at, uint base) { return gLights[base + at / 4u][at % 4u]; }
// (first index, count) of the cluster at this pixel and distance along the view.
uint2 lightCluster(float depth, float2 pixel)
{
    uint x = min((uint)(pixel.x * gInvScreenSize.x * 16.0), 15u);
    uint y = min((uint)((1.0 - pixel.y * gInvScreenSize.y) * 9.0), 8u);
    uint z = depth < 1.0 ? 0u : min(1u + (uint)floor(log(depth) * gLightGrid.z), 23u);
    uint h = gridUint((z * 9u + y) * 16u + x, (uint)gLightGrid.x);
    return uint2(h >> 12, h & 4095u);
}
// Light `li` arriving at rel: colour x brightness (0 outside its reach or cone); L toward it.
// Line lights (neon tubes, Renderer LocalLight::lineHalf): row 1 w = -3, row 2 xyz =
// half the tube's length along it. The nearest point of the segment c +- h to p:
float3 segmentPoint(float3 c, float3 h, float3 p)
{
    return c + h * clamp(dot(p - c, h) / max(dot(h, h), 1e-8), -1.0, 1.0);
}
// ... and the point of it nearest the ray o + dir * s (dir unit length): where a
// reflection (or the eye looking through haze) meets the tube.
float3 segmentNearRay(float3 c, float3 h, float3 o, float3 dir)
{
    float3 w = c - o;
    float dh = dot(dir, h);
    float t = (dot(dir, w) * dh - dot(h, w)) / max(dot(h, h) - dh * dh, 1e-8);
    return c + h * clamp(t, -1.0, 1.0);
}
float3 lightAt(uint li, float3 rel, out float3 L)
{
    float4 P = asfloat(gLights[li * 3u]);
    float4 C = asfloat(gLights[li * 3u + 1u]);
    if (C.w < -2.5)
        P.xyz = segmentPoint(P.xyz, asfloat(gLights[li * 3u + 2u]).xyz, rel);
    float3 Lv = P.xyz - rel;
    float d2 = dot(Lv, Lv);
    L = Lv * rsqrt(max(d2, 1e-6));
    if (d2 >= P.w * P.w)
        return 0.0;
    float fall = 1.0 - d2 / (P.w * P.w);
    // A tube is a long, dim source: softer up close than a lamp's point (its own sign isn't scorched).
    float atten = fall * fall / (d2 + (C.w < -2.5 ? 4.0 : 0.5));
    if (C.w > -1.5) {
        float4 D = asfloat(gLights[li * 3u + 2u]);
        atten *= smoothstep(C.w, D.w, dot(-L, D.xyz));
    }
    return C.rgb * atten;
}

// Light `li` scattered toward the eye by the air along the ray dir * s
// (camera-relative), a <= s <= b: the 1 / distance^2 integral in closed form
// (no noise), with the light's reach and cone taken where the ray passes closest.
// A room's lamp (LocalLight cosInner below -4): it lights indoor surfaces only,
// and the street's lights only outdoor ones (walls don't stop local lights).
bool indoorLamp(uint li) { return asfloat(gLights[li * 3u + 2u]).w < -4.0; }

float3 lightHalo(uint li, float3 dir, float a, float b)
{
    if (indoorLamp(li))
        return 0.0; // no glow in the street's haze from a lamp behind a wall
    float4 P = asfloat(gLights[li * 3u]);
    float4 C = asfloat(gLights[li * 3u + 1u]);
    if (C.w < -2.5)
        P.xyz = segmentNearRay(P.xyz, asfloat(gLights[li * 3u + 2u]).xyz, 0.0, dir);
    float tc = dot(P.xyz, dir);
    float h2 = max(dot(P.xyz, P.xyz) - tc * tc, 0.0) + 0.15; // a soft core (a lamp seen through the haze is a glow, not a hard disc)
    float h = sqrt(h2);
    float sc = clamp(tc, a, b);
    float3 Lv = P.xyz - dir * sc;
    float d2 = dot(Lv, Lv);
    float r2 = P.w * P.w * gWaveLook.z * gWaveLook.z; // the glow keeps to the inner part of the light's reach (half; less on a clear night)
    if (d2 >= r2)
        return 0.0;
    float fall = 1.0 - d2 / r2;
    float k = fall * fall * (atan((b - tc) / h) - atan((a - tc) / h)) / h;
    if (C.w > -1.5) {
        float4 D = asfloat(gLights[li * 3u + 2u]);
        k *= smoothstep(C.w, D.w, dot(-Lv * rsqrt(max(d2, 1e-6)), D.xyz));
    } else if (C.w > -2.5) {
        k *= asfloat(gLights[li * 3u + 2u]).x; // a point light's own halo strength (LocalLight::halo)
    }
    return C.rgb * k;
}

// The sky's shape from single scattering: air (Rayleigh, blue, even all
// round) and haze (Mie, white, bright toward the sun), relative to the same
// height 90 degrees round from the sun (see the OpenGL skyColor).
float3 skyScatter(float c)
{
    const float3 tauR = float3(0.0464, 0.108, 0.265);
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
float3 pbrRangeColor(float3 albedo, float metal)
{
    float y = dot(albedo, float3(0.2126, 0.7152, 0.0722));
    if (metal > 0.5)
        return max(max(albedo.r, albedo.g), albedo.b) < 0.491 ? float3(1.0, 0.0, 1.0) : float3(0.75, 0.75, 0.8) * y;
    if (y < 0.0122) return float3(1.0, 0.0, 0.0);
    if (y < 0.0319) return float3(1.0, 0.85, 0.0);
    if (y > 0.896) return float3(0.0, 0.35, 1.0);
    return float3(y, y, y);
}

float3 skyColor(float3 dir)
{
    float up = saturate(dir.y);
    float3 sky = lerp(gSkyHorizon, gSkyZenith, pow(up, 0.55));
    float down = saturate(-dir.y * 4.0);
    sky = lerp(sky, gSkyHorizon * 0.75 + gGroundBounce * 0.25, down);
    float3 sd = normalize(gSunDir);
    float3 shape = pow(skyScatter(dot(dir, sd)) / skyScatter(max(dir.y, 0.0) * sd.y), 0.35) * 0.85;
    sky *= lerp(float3(1.0, 1.0, 1.0), shape, (1.0 - 0.8 * gCloudCover) * saturate(gSunIntensity));
    float s = max(dot(dir, sd), 0.0);
    sky += gSunColor * pow(s, 64.0) * 0.4 * min(gSunIntensity, 1.0); // the moon: a much smaller glow
    // Twilight: a thin warm band low over where the sun set, and opposite it the pink
    // Belt of Venus over the Earth's blue-grey shadow; the deep blue above is the zenith colour.
    float dusky = gTwilight.w * (1.0 - 0.85 * gCloudCover); // hidden under an overcast
    if (dusky > 0.0) {
        float2 hz = normalize(dir.xz + float2(1e-5, 0.0));
        float toward = dot(hz, gTwilight.xz);
        float low = exp(-up * 14.0) * (1.0 - down);
        sky += float3(1.0, 0.40, 0.12) * low * pow(max(toward, 0.0), 3.0) * dusky * 0.7;
        float belt = exp(-pow((up - 0.05) / 0.045, 2.0)) * pow(max(-toward, 0.0), 2.0);
        sky += float3(0.42, 0.26, 0.34) * belt * dusky * 0.06;
    }
    return sky;
}

float hash12(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

// Neon (Material 29, redline/Neon.h): how lit a tube is at time t, 0..1: its
// group's blink, then its state's flicker. The same sums as neon::level() on the
// CPU (which flickers the tube's line light along with it).
float neonHash(float p)
{
    p = frac(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return frac(p);
}
float neonLevel(float code, float blink, float time)
{
    float t = fmod(max(time, 0.0), 3600.0);
    float state = fmod(floor(code), 8.0);
    float seed = frac(code) * 1000.0;
    float lvl = 1.0;
    if (blink >= 1.0) {
        float period = floor(blink / 256.0) / 20.0;
        float duty = (fmod(floor(blink / 16.0), 16.0) + 1.0) / 16.0;
        float phase = fmod(floor(blink), 16.0) / 16.0;
        if (period > 0.0 && frac(t / period + phase) >= duty)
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

float valueNoise(float2 p)
{
    float2 i = floor(p), f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(hash12(i), hash12(i + float2(1, 0)), u.x),
                lerp(hash12(i + float2(0, 1)), hash12(i + float2(1, 1)), u.x), u.y);
}

float fbm(float2 p)
{
    float sum = 0.0, amp = 0.5;
    [unroll] for (int i = 0; i < 5; ++i) {
        sum += amp * valueNoise(p);
        p = p * 2.03 + float2(17.1, 9.2);
        amp *= 0.5;
    }
    return sum;
}

// The sky with a layer of fair-weather clouds drifting over it, lit by the
// sun (bright on top and toward the sun, grey underneath). For the sky
// itself and for mirror-like reflections; fog uses the plain skyColor.
float3 skyWithClouds(float3 dir)
{
    float3 sky = skyColor(dir);
    if (dir.y <= 0.0) return sky;
    // A flat layer of cloud high overhead, seen in perspective.
    float2 p = dir.xz / (dir.y + 0.06) * 1.3 + float2(gTime * 0.0035, gTime * 0.0012);
    float n = fbm(p);
    float detail = valueNoise(p * 9.0) * 0.08;
    float cover = smoothstep(1.0 - gCloudCover * 1.1, 1.28 - gCloudCover * 1.1, n + detail);
    // Thicker cloud is darker underneath: compare with a step toward the sun.
    float n2 = fbm(p + normalize(gSunDir.xz + 1e-4) * 0.12);
    float lit = clamp(0.62 + (n - n2) * 4.0, 0.3, 1.0);
    float sunAbove = saturate(gSunDir.y * 3.0);
    float3 cloud = gSunColor * gSunIntensity * (0.16 + 0.30 * lit) * lerp(0.4, 1.0, sunAbove)
                 + lerp(gSkyHorizon, gSkyZenith, 0.3) * 0.55;
    float s = max(dot(dir, gSunDir), 0.0);
    cloud += gSunColor * gSunIntensity * pow(s, 12.0) * (1.0 - cover) * 0.6 * cover * 4.0; // silver lining
    float fade = smoothstep(0.0, 0.22, dir.y);
    return lerp(sky, lerp(cloud, sky, 1.0 - fade), cover * fade * 0.92);
}

// The scene probe (Renderer::sceneProbe): six square faces of the world
// around the camera, with mips for rough surfaces. Face f looks along
// kProbeFwd[f] with kProbeUp[f] up (Renderer::kProbeFaces). Rows run top
// down here (v = 0 is the face's top), the other way round from OpenGL.
static const float3 kProbeFwd[6] = {float3(1, 0, 0), float3(-1, 0, 0), float3(0, 1, 0), float3(0, -1, 0), float3(0, 0, 1), float3(0, 0, -1)};
static const float3 kProbeUp[6] = {float3(0, 1, 0), float3(0, 1, 0), float3(0, 0, 1), float3(0, 0, -1), float3(0, 1, 0), float3(0, 1, 0)};
float3 probeLookup(float3 d, float lod)
{
    float3 a = abs(d);
    int f = (a.x >= a.y && a.x >= a.z) ? (d.x > 0.0 ? 0 : 1) : (a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5));
    float3 F = kProbeFwd[f], U = kProbeUp[f];
    float2 ndc = float2(dot(d, cross(F, U)), dot(d, U)) / max(dot(d, F), 1e-4);
    return tProbe.SampleLevel(sLinear, float3(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5, float(f)), lod).rgb;
}

// The surroundings as a satin surface (roughness 0.3..0.7) mirrors them: its
// highlight is a cone tens of degrees wide, far wider than one texel of the
// probe's small levels, so five looks across the cone are averaged.
float3 probeSatin(float3 R, float roughness)
{
    float3 T = normalize(cross(R, abs(R.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0)));
    float3 B = cross(R, T);
    float w = roughness * roughness * 1.6, lod = clamp(roughness * 7.0, 2.0, 4.0);
)HLSL" +
R"HLSL(    return probeLookup(R, lod) * 0.28 + 0.18 * (probeLookup(normalize(R + T * w), lod) + probeLookup(normalize(R - T * w), lod) +
                                                probeLookup(normalize(R + B * w), lod) + probeLookup(normalize(R - B * w), lod));
}

// The surroundings as cloth takes them: a broad wash, the middle of each face weighed by how far R turns to it. One look into a
// small level drew the edges between faces and texels as pale lines down a smooth sleeve.
float3 probeCloth(float3 R)
{
    float3 w = R * R, sum = 0.0;
    [unroll] for (int k = 0; k < 3; ++k)
        sum += w[k] * tProbe.SampleLevel(sLinear, float3(0.5, 0.5, float(k * 2 + (R[k] > 0.0 ? 0 : 1))), 16.0).rgb;
    return sum;
}

// What a mirror sees in direction R when the screen doesn't show it.
float3 skyReflection(float3 R)
{
    float3 refl = skyWithClouds(R);
    return lerp(refl, gGroundBounce * 0.5, smoothstep(0.05, -0.3, R.y));
}

// The player's screen settings, after tone mapping: gamma, film grain, and a
// colour-blindness filter (daltonize: works out what a protan, deutan or
// tritan eye would lose and moves that difference into colours it can tell apart).
float3 displayAdjust(float3 c, float4 settings, float2 pixel, float seed)
{
    int mode = int(settings.z + 0.5);
    if (mode > 0) {
        float3 lin = pow(saturate(c), 2.2);
        float L = 17.8824 * lin.r + 43.5161 * lin.g + 4.11935 * lin.b;
        float M = 3.45565 * lin.r + 27.1554 * lin.g + 3.86714 * lin.b;
        float S = 0.0299566 * lin.r + 0.184309 * lin.g + 1.46709 * lin.b;
        if (mode == 1) L = 2.02344 * M - 2.52581 * S;
        else if (mode == 2) M = 0.494207 * L + 1.24827 * S;
        else S = -0.395913 * L + 0.801109 * M;
        float3 sim = float3(0.0809444479 * L - 0.130504409 * M + 0.116721066 * S,
                        -0.0102485335 * L + 0.0540193266 * M - 0.113614708 * S,
                        -0.000365296938 * L - 0.00412161469 * M + 0.693511405 * S);
        float3 e = lin - sim;
        float3 shift = mode == 3 ? float3(e.r + 0.7 * e.b, e.g + 0.7 * e.b, 0.0) : float3(0.0, 0.7 * e.r + e.g, 0.7 * e.r + e.b);
        lin = clamp(lin + shift * settings.w, 0.0, 1.0);
        c = pow(lin, 1.0 / 2.2);
    }
    c = pow(saturate(c), 1.0 / max(settings.x, 0.2));
    if (settings.y > 0.0) {
        float l = dot(c, float3(0.2126, 0.7152, 0.0722));
        float n = hash12(pixel + float2(frac(seed * 0.618) * 913.0, frac(seed * 0.381) * 577.0)) - 0.5;
        c += n * settings.y * 0.16 * (1.0 - 0.6 * l);
    }
    return c;
}

// ---- Volumetric clouds, stars and the northern lights (the sky pass) ----
// A layer of cumulus between 1.5 and 3.4 km up, ray-marched: each step
// samples the cloud's density (a drifting "weather map" of where clouds
// form, shaped into rounded bottoms and towering tops, eroded by 3D noise),
// and a few steps toward the sun tell how much sunlight reaches it.
// gCloudCover (0 clear .. 1 overcast) and gCloudDensity come from the game,
// which sets them for wherever the camera is (so weather can differ across
// the island).
// The cloud base comes down in wet weather (gRainFx.y, ~300 m under a storm) and
// storm towers reach 7+ km (gStorm.y).
float cloudBottom() { return clamp(gRainFx.y, 250.0, 1500.0); }
float cloudTop() { return cloudBottom() + lerp(1900.0, 7000.0, saturate(gStorm.y)); }

// Rain murk: Shipley's extinction for rain, 0.16 R^0.74 per km, times 1.25 for
// the mist and spray a downpour throws up (a 50 mm/h storm hides things past
// ~800 m). Grey: drops are far bigger than light's wavelengths.
// Snow (winter S1) hides far more for the same water: heavy snow (~2.5 mm/h
// of water) leaves under ~400 m of sight. Fitted: 0.0035 S^0.82 per metre.
float rainSigma()
{
    float s = gRainFx.x > 0.05 ? 0.0002 * pow(gRainFx.x, 0.74) : 0.0;
    if (gSnow.x > 0.02) s += 0.0035 * pow(gSnow.x, 0.82);
    return s;
}

// Rain sheets: a downpour comes in curtains of heavier and lighter rain that
// the wind sweeps past (the "sheets" you see crossing a road or a field). The
// rain murk's optical depth along a view ray: Shipley's rainSigma, made uneven
// by drifting sheets sampled at a few distances (25, 75, 225, 675 m).
float rainMurkDepth(float3 cam, float3 dir, float dist, float time)
{
    float s = rainSigma();
    if (s <= 0.0) return 0.0;
    float2 drift = gWind.xy * time * 1.2;
    float od = 0.0, prev = 0.0;
    for (int k = 0; k < 4; ++k) {
        float t = min(dist, 25.0 * pow(3.0, float(k)));
        float3 p = cam + dir * t;
        float2 q = (p.xz - drift) / (45.0 + 30.0 * float(k));
        float sheet = valueNoise(q) * 0.65 + valueNoise(q * 2.3 + float2(time * 0.07, 3.1)) * 0.35;
        od += s * (t - prev) * (0.45 + 1.1 * smoothstep(0.3, 0.75, sheet));
        prev = t;
    }
    return od + s * max(dist - prev, 0.0);
}

float hash13(float3 p)
{
    p = frac(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}

// Winter look: tyre ruts in a snowy or slushy street (see the GL shader's notes).
float laneRuts(float a, float along, float rw)
{
    float lw = rw * 0.25, r = 0.0;
    float wob = 0.22 * sin(along * 0.043 + floor(along / 180.0)) + 0.18 * (valueNoise(float2(along * 0.07, a * 0.3)) - 0.5);
    for (int k = 0; k < 4; ++k) {
        float c = (float(k) + 0.5) * lw + wob;
        float w = (k == 0 || k == 3) ? 0.15 : 1.0; // parking lanes: hardly driven
        for (int s = -1; s <= 1; s += 2) {
            float d = a - (c + float(s) * 0.86);
            r = max(r, w * exp(-d * d / 0.075));
        }
    }
    return r;
}
float tyreRuts(float3 P, out float across)
{
    across = -1.0;
    if (gCityGrid.w <= 0.0) return 0.0;
    float2 q = P.xz - gCityGrid.xy;
    float2 l = q - gCityGrid.z * floor(q / gCityGrid.z); // GLSL-style mod
    float rw = gCityGrid.w;
    bool inX = l.y < rw, inZ = l.x < rw;
    if (inX && inZ) {
        across = -2.0;
        return max(laneRuts(l.y, P.x, rw), laneRuts(l.x, P.z, rw)) * 0.8;
    }
    if (inX) { across = l.y; return laneRuts(l.y, P.x, rw); }
    if (inZ) { across = l.x; return laneRuts(l.x, P.z, rw); }
    return 0.0;
}

float valueNoise3(float3 p)
{
    float3 i = floor(p), f = frac(p);
    float3 u = f * f * (3.0 - 2.0 * f);
    float a = lerp(lerp(hash13(i), hash13(i + float3(1.0, 0.0, 0.0)), u.x),
                  lerp(hash13(i + float3(0.0, 1.0, 0.0)), hash13(i + float3(1.0, 1.0, 0.0)), u.x), u.y);
    float b = lerp(lerp(hash13(i + float3(0.0, 0.0, 1.0)), hash13(i + float3(1.0, 0.0, 1.0)), u.x),
                  lerp(hash13(i + float3(0.0, 1.0, 1.0)), hash13(i + float3(1.0, 1.0, 1.0)), u.x), u.y);
    return lerp(a, b, u.z);
}

float cloudDensity(float3 p, float time, bool detail)
{
    float bottom = cloudBottom();
    float h = (p.y - bottom) / (cloudTop() - bottom);
    if (h < 0.0 || h > 1.0) return 0.0;
    float2 wind = float2(time * 7.0, time * 2.5);
    float2 q = (p.xz + wind) * 0.00022;
    float weather = valueNoise(q) * 0.55 + valueNoise(q * 2.7 + float2(3.1, 7.7)) * 0.3 + valueNoise(q * 6.1) * 0.15;
    // Rounded bottoms; where the weather map is strongest, the tops tower higher.
    float shape = smoothstep(0.0, 0.1, h) * (1.0 - smoothstep(0.25, min(1.0, 0.35 + weather * 0.8), h));
    float cover = max(gCloudCover, 0.0);
    float d = clamp((weather * shape - (1.0 - cover) * 0.85) / max(cover * 0.85, 0.05), 0.0, 1.0);
    // A stratus deck (nimbostratus in rain): one low, lumpy sheet over everything.
    float deck = gStorm.z * smoothstep(0.0, 0.03, h) * (1.0 - smoothstep(0.1, 0.25 + 0.5 * gStorm.y, h));
    d = max(d, deck * (0.6 + 0.4 * weather));
    if (detail && d > 0.0) {
        float3 w3 = float3(wind.x, 0.0, wind.y);
        float n = valueNoise3((p + w3) * 0.0011) * 0.65 + valueNoise3((p + w3 * 1.3) * 0.0042) * 0.35;
        d = clamp(d * 1.5 - (1.0 - n) * 0.75, 0.0, 1.0);
    }
    return d * gCloudDensity * (1.0 + 1.5 * gStorm.x); // rain-laden storm cloud is far denser
}

float phaseHG(float c, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5); // times 4 pi: 1 for even scattering
}

float3 starsAndAurora(float3 dir, float time)
{
    float3 c = (float3)0.0;
    if (dir.y <= 0.0) return c;
    // Stars, once the sky is dark.
    float dark = 1.0 - smoothstep(0.015, 0.08, dot(gSkyZenith, float3(0.2126, 0.7152, 0.0722))); // a night sky
    if (dark > 0.0) {
        float3 cell = floor(dir * 300.0);
        float h = hash13(cell);
        float star = step(0.9965, h) * (1.0 - smoothstep(0.0, 0.35, length(frac(dir * 300.0) - 0.5)));
        c += float3(0.8, 0.85, 1.0) * star * (h - 0.9965) * 900.0 * dark * smoothstep(0.0, 0.2, dir.y);
    }
    // The northern lights: curtains of green (pink at the top) over the
    // northern sky (-Z), drifting and rippling.
    if (gAurora > 0.001) {
        float3 acc = (float3)0.0;
        for (int i = 0; i < 20; ++i) {
            float k = float(i) / 20.0;
            float2 p = dir.xz / (dir.y + 0.1) * (0.9 + k * 0.5);
            float wave = valueNoise(float2(p.x * 0.45 + time * 0.012, 1.7)) * 0.7 + valueNoise(float2(p.x * 1.3 - time * 0.02, 5.3)) * 0.3;
            float curtain = 1.0 - smoothstep(0.0, 0.035, abs(p.y * 0.35 + 0.55 + (wave - 0.5) * 1.2));
            float rays = 0.15 + 1.7 * pow(valueNoise(float2(p.x * 22.0 + wave * 10.0, time * 0.25)), 2.5);
            float3 col = lerp(float3(0.12, 1.0, 0.42), float3(0.85, 0.2, 0.75), smoothstep(0.45, 1.0, k));
            acc += col * curtain * rays * (1.0 - k * 0.6);
        }
        float north = smoothstep(-0.2, 0.55, -dir.z);
        c += acc * (3.0 / 20.0) * gAurora * north * smoothstep(0.0, 0.12, dir.y) * dark;
    }
    return c;
}

// flatClouds: the old thin cloud layer (scene probe faces; the main view
// has the volumetric cloud pass instead, applyClouds in the composite).
float3 volumetricSky(float3 dir, float3 cam, float time, float2 pixel, bool flatClouds = true)
{
    float3 sky = skyColor(dir) + starsAndAurora(dir, time);
    if (!flatClouds) return sky;
    if (dir.y < 0.01 || gCloudCover <= 0.001 || gCloudDensity <= 0.0) return sky;
    float bottom = cloudBottom(), top = cloudTop();
    float t0 = max((bottom - cam.y) / dir.y, 0.0);
    float t1 = (top - cam.y) / dir.y;
    if (t1 <= 0.0 || t0 > 60000.0) return sky;
    t1 = min(t1, t0 + 14000.0);
    const int kSteps = 36;
    float stepLen = (t1 - t0) / float(kSteps);
    float jitter = hash12(pixel);
    float cosA = dot(dir, gSunDir);
    float phase = lerp(phaseHG(cosA, 0.65), phaseHG(cosA, -0.2), 0.35);
    float3 sun = gSunColor * gSunIntensity * smoothstep(-0.08, 0.12, gSunDir.y);
    float3 ambient = lerp(gSkyHorizon, gSkyZenith, 0.45);
    float T = 1.0;
    float3 light = (float3)0.0;
    for (int i = 0; i < kSteps; ++i) {
        float3 p = cam + dir * (t0 + (float(i) + jitter) * stepLen);
        float d = cloudDensity(p, time, true);
        if (d < 0.003) continue;
        float toward = 0.0;
        for (int j = 1; j <= 4; ++j)
            toward += cloudDensity(p + gSunDir * (float(j * j) * 70.0), time, false) * float(2 * j - 1) * 70.0;
        float h = (p.y - bottom) / (top - bottom);
        float sunT = exp(-0.012 * toward);
        sunT *= 1.0 - 0.9 * gStorm.x * (1.0 - h * h); // a storm's base sits under kilometres of cloud
        float powder = 1.0 - 0.65 * exp(-d * 5.0);
        float3 scatter = sun * sunT * phase * powder * 0.42 + ambient * (0.35 + 0.65 * h) * 0.6;
        // Storm cloud: deep and full of water, it soaks up the light (a dull blue-grey;
        // the game tints the sky green only under a tornadic supercell); lightning lights it from inside.
        scatter *= lerp((float3)1.0, float3(0.5, 0.54, 0.6), gStorm.x * (1.0 - 0.5 * h));
        scatter += float3(0.75, 0.8, 1.0) * gStorm.w * 4.0 * (0.4 + 0.6 * valueNoise(p.xz * 0.0004 + gStorm.w * 3.0));
        float stepT = exp(-0.018 * d * stepLen);
        light += T * scatter * (1.0 - stepT);
        T *= stepT;
)HLSL" +
R"HLSL(        if (T < 0.02) break;
    }
    float3 c = sky * T + light;
    // Far-off clouds fade into the haze toward the horizon.
    float haze = exp(-t0 * (0.000032 + rainSigma()));
    return lerp(skyColor(dir), c, haze);
}

// Filmic tone mapping (Lottes' curve, see ColorGrade), the colour grade, then gamma.
// Film-style tone curve (Unreal 5.9 study U6; the AgX idea, Sobotka 2022):
// before the curve, the colour is pulled a little toward the other primaries
// ("inset"), the curve is applied per channel, then the inset is undone
// ("outset"). Greys come out exactly as before (the matrices keep neutral
// axis), but very bright saturated light (neon, sodium, tail lights, the sun
// in a sunset) now runs to white the way film and the eye see it instead of
// clipping to a flat, hue-skewed yellow / cyan / magenta. `film` 0 = the
// plain per-channel curve, 1 = full. Matrices: the published AgX Rec.709
// inset and its inverse (Wrensch 2023 "Minimal AgX").
float3 filmCurve(float3 c, float4 curve, float film)
{
    const float3x3 inset = float3x3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                                    0.0784335999999992, 0.878468636469772, 0.0784336,
                                    0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const float3x3 outset = float3x3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                                     -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                                     -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    c = max(c, 0.0);
    c = lerp(c, mul(c, inset), film);
    float a = curve.x, ad = curve.x * curve.y;
    c = pow(c, a) / (pow(c, ad) * curve.z + curve.w);
    c = lerp(c, mul(c, outset), film);
    return saturate(c);
}

// The whole look, linear in, linear display-referred out (0..1 at the curve's
// white): white balance, the film curve (ColorGrade::curve() for any white
// point, so an HDR output can pass its own), saturation, tints, S-curve.
float3 grade(float3 c, float4 curve)
{
    c = max(c * gGradeBalance.rgb, 0.0); // white balance, before the curve like a camera
    c = filmCurve(c, curve, gUpscale.z);
    float l = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = lerp(l.xxx, c, gGradeBalance.w);
    c *= 1.0 + (gGradeShadows.rgb - 1.0) * (1.0 - l);   // tinted shadows
    c *= 1.0 + (gGradeHighlights.rgb - 1.0) * l;        // tinted highlights
    c = saturate(c);
    c = c * c * (3.0 - 2.0 * c) * gGradeShadows.w + c * (1.0 - gGradeShadows.w); // gentle S-curve
    return c;
}

float3 toneMapAndGrade(float3 c)
{
    return pow(grade(c, gGradeCurve), 1.0 / 2.2);
}

float luminance(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

// Camera-relative position of a screen pixel at a given depth.
float3 relFromDepth(float2 uv, float depth)
{
    float4 ndc = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
    float4 p = mul(gInvViewProj, ndc);
    return p.xyz / p.w;
}

// Height fog, integrated along the view ray (thick near the ground, thin up high).
float3 fogAmount(float3 rel, bool horizon = false)
{
    float dist = length(rel);
    float3 P = rel + gCameraPos;
    float rayY = (P.y - gCameraPos.y) / max(dist, 1e-3);
    float k = gFogFalloff;
    float amount = gFogDensity * exp(-k * max(gCameraPos.y, 0.0)) * dist;
    if (abs(rayY * dist * k) > 1e-4)
        amount *= (1.0 - exp(-k * rayY * dist)) / (k * rayY * dist);
    // Aerial perspective: the air scatters blue more than red, so distance
    // goes blue-grey (per channel).
    float3 fog = 1.0 - exp(-amount * float3(0.78, 0.95, 1.25));
    fog = 1.0 - (1.0 - fog) * exp(-rainMurkDepth(gCameraPos, rel / max(dist, 1e-3), dist, gTime)); // rain murk (grey), in sheets
    if (gFogEnd > 0.0 && !horizon) fog = max(fog, smoothstep(gFogEnd * 0.72, gFogEnd, dist));
    return fog;
}

struct FullscreenOut
{
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};

// One triangle that covers the whole screen.
FullscreenOut FullscreenVS(uint id : SV_VertexID)
{
    FullscreenOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.uv = uv;
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

// Trees and grass in their own wind (trees T2). params.w flag 1024: the
// instance carries the wind where it stands (xy, m/s, x east, y south) and
// how deep it is in a storm's gust front (z, 0..1); without it, the camera's
// wind (gWind). Flag 2048 (with 1024): a tree, whose whole shape leans and
// swings about the instance's origin (the foot of its trunk).
uint drawFlags(float4 params) { return (uint)(max(params.w, 0.0) + 0.5); }
float2 localWind(float4 params) { return (drawFlags(params) & 1024u) != 0u ? params.xy : gWind.xy; }

// A tree bending in the wind, like Crysis's "main bend" plus branch bobbing
// (GPU Gems 3, ch. 16): the trunk leans downwind more and more toward the
// top, swings on its own slow beat, gusts roll through the wood as a wave
// moving downwind, and branches bob more toward their tips. Each point is
// pulled back to its distance from the foot of the trunk (bends, no stretch).
// Flag 4096: params.z packs the gust front (fraction) and the snow the
// boughs hold, 0..1, in hundredths above it (trees T8). Laden boughs sag:
// each turns down about the trunk, more the longer it is, and swings less.
float treeGust(float4 params) { return (drawFlags(params) & 4096u) != 0u ? frac(max(params.z, 0.0)) : saturate(params.z); }
float treeSnowLoad(float4 params) { return (drawFlags(params) & 4096u) != 0u ? floor(max(params.z, 0.0)) * 0.01 : 0.0; }
float3 boughSag(float3 p, float3 origin, float load)
{
    float2 radial = p.xz - origin.xz;
    float r = length(radial);
    if (load <= 0.0 || r < 0.25)
        return p;
    float sag = min(load * 0.075 * pow(r, 1.5), r * 0.45); // a 4 m bough fully laden: ~0.6 m at the tip
    float2 inward = radial * (sqrt(max(r * r - sag * sag, 0.0)) / r);
    return float3(origin.x + inward.x, p.y - sag, origin.z + inward.y);
}
float3 treeBend(float3 worldPos, float3 origin, float4 params, float time)
{
    if ((drawFlags(params) & 2048u) == 0u)
        return worldPos;
    float load = treeSnowLoad(params);
    float2 w = params.xy;
    float s = length(w);
    float3 rel = worldPos - origin;
    float len = length(rel);
    if (s < 0.05 || len < 1e-3)
        return boughSag(worldPos, origin, load);
    float2 dir = w / s;
    // Gusts roll downwind at the wind's speed, their gaps growing with it (a gust
    // is a lump of air, ~10 s of wind long), so each tree feels one every ~12 s
    // whatever the speed: a strong wind bends further, not faster. (A fixed 70 m
    // wave had a 25 m/s gale pumping every tree every 2.8 s.)
    float along = dot(origin.xz, dir) / max(s, 4.0) - time; // seconds
    float gust = (0.62 + 0.38 * sin(along * 0.54)) * (0.75 + 0.25 * sin(along * 0.186 + 1.7));
    gust *= (1.0 + 1.5 * treeGust(params)) * (1.0 - 0.35 * load);
    float phase = frac(dot(origin.xz, float2(0.137, 0.071))) * 6.2832;
    float swing = 0.8 + 0.2 * sin(time * 1.25 + phase); // the trunk's own sway: ~5 s
    float h = max(rel.y, 0.0) * 0.1;
    float lean = (0.012 * s + 0.0022 * s * s) * gust * swing * h * h;
    float3 bent = rel + float3(dir.x, 0.0, dir.y) * min(lean, len * 0.35);
    float reach = length(rel.xz);
    float bp = dot(worldPos, float3(0.31, 0.17, 0.23)) + phase;
    float4 waves = sin(float4(1.975, 0.793, 0.375, 0.193) * time * (1.0 + 0.01 * min(s, 30.0)) + bp * float4(1.0, 1.3, 0.7, 1.9));
    bent.y += (waves.x + waves.y + 0.5 * (waves.z + waves.w)) * 0.03 * min(reach * 0.25, 1.0) * min(s / 6.0, 2.5) * gust;
    return boughSag(origin + bent * (len / max(length(bent), 1e-3)), origin, load);
}

// Leaves and grass move in the wind (look step 12): the whole card for tree
// leaves, only the tips for grass (their roots stay put), a slow sway in the
// gusts plus flutter. Works on world positions.
float3 windSway(float3 worldPos, uint material, float layer, float2 uv, float time, float2 wind)
{
    float s = length(wind);
    if (material != 18u || s < 0.05)
        return worldPos;
    bool grass = abs(layer - gWind.w) < 0.5;
    float bend = grass ? saturate(1.0 - frac(uv.y * 2.0) * 1.1) : 1.0;
    float ph = dot(worldPos.xz, float2(0.21, 0.17));
    float2 dir = wind / s;
    // Gusts roll across the grass as waves moving downwind.
    float along = dot(worldPos.xz, dir) - s * time;
    float gust = grass ? 0.5 + 0.5 * sin(along * 0.11) * (0.7 + 0.3 * sin(along * 0.037 + 0.9))
                       : 0.55 + 0.45 * sin(time * 0.6 + dot(worldPos.xz, float2(0.031, 0.027)));
    float sway = (grass ? 0.025 : 0.012) * s * gust * (0.7 + 0.3 * sin(time * 2.1 + ph));
    float3 off = float3(dir.x, 0.0, dir.y) * sway;
    off += float3(sin(time * 7.3 + ph * 3.1), 0.5 * sin(time * 6.1 + ph * 2.3), cos(time * 8.1 + ph * 2.7)) *
           ((grass ? 0.008 : 0.02) * min(s / 6.0, 1.5));
    return worldPos + off * bend;
}

// Rain on standing water: rings spreading from where drops land, one drop per
// 0.6 m cell at a time, two staggered sets. Returns the slope (xz) they add.
float2 rainRipples(float2 p, float time)
{
    float2 g = 0.0;
    [unroll] for (int k = 0; k < 2; ++k) {
        float2 q = p / 0.6 + float(k) * float2(0.37, 0.61);
        float2 c = floor(q);
        float h = hash12(c + float(k) * 17.0);
        float2 centre = c + 0.3 + 0.4 * float2(h, frac(h * 23.7));
        float phase = frac(time * 1.15 + h * 7.0);
        float r = phase * 0.3;
        float2 d = q - centre;
        float len = length(d);
        float x = (len - r) * 26.0;
        float ring = sin(x * 3.1416) * exp(-x * x) * (1.0 - phase);
        g += (len > 1e-4 ? d / len : float2(0.0, 0.0)) * ring;
    }
    return g;
}

// Wetness W5: water standing on glass and car paint (see the OpenGL copy,
// paneDrops): beads, and runnels sliding down steep glass while it rains.
// Returns the tilt in the pane's side/up directions (xy) and the water cover (z).
float wrapMod(float x, float y) { return x - y * floor(x / y); }
float3 paneDrops(float2 q, float amount, float running, float steep, float time, float cell)
{
    float3 r = 0.0;
    float wiped = 0.0;
    if (running > 0.0 && steep > 0.3) {
        float laneW = cell * 4.5;
        float lane = floor(q.x / laneW);
        float hl = hash12(float2(lane, 19.3));
        if (hl < running * steep) {
            float period = 1.1 + 0.9 * hash12(float2(lane, 8.1));
            float speed = (0.04 + 0.22 * hash12(float2(lane, 4.4))) * steep;
            float t = time * speed / period + hl * 13.0;
            float go = t + 0.11 * sin(t * 12.566 + hl * 9.0);
            float y = (1.0 - frac(go)) * period;
            float yl = wrapMod(q.y + hl * 3.7, period);
            float xc = (lane + 0.5) * laneW + cell * 0.7 * sin(q.y * 6.0 + hl * 20.0);
            float2 d = float2((q.x - xc) / (cell * 0.5), (yl - y) / (cell * 0.75));
            float l = length(d);
            if (l < 1.0) {
                r.xy = d * 1.1 / max(sqrt(1.0 - l * l), 0.35);
                r.z = 1.0;
            }
            float above = yl - y;
            if (above > 0.0 && above < 0.5 * period && abs(q.x - xc) < cell * 0.32) {
                wiped = 1.0;
                r.z = max(r.z, 0.5);
            }
        }
    }
    [unroll] for (int k = 0; k < 2; ++k) {
        float cs = cell * (k == 0 ? 1.0 : 0.55);
        float2 g = q / cs + float(k) * float2(0.31, 0.57);
        float2 c = floor(g);
        float2 f = frac(g) - 0.5;
        float h = hash12(c + float(k) * 41.0);
        float2 o = (float2(hash12(c + 3.1), hash12(c + 7.7)) - 0.5) * 0.45;
        float rad = (0.14 + 0.3 * hash12(c + 1.3)) * (0.45 + 0.55 * amount);
        float2 d = (f - o) / rad;
        d.y *= lerp(1.0, 0.8, steep);
        float l = length(d);
        bool here = h <= amount * (k == 0 ? 0.8 : 0.6) && wiped < 0.5;
)HLSL" +
R"HLSL(        if (here && l < 1.0 && r.z < 0.99) {
            r.xy = d * 1.1 / max(sqrt(1.0 - l * l), 0.35);
            r.z = 1.0;
        }
    }
    return r;
}

float3 waterOnPane(float3 objPos, float3 objN, float3 objUp, float3 N, float amount, float running, float time, float cell, float dist,
                   out float cover)
{
    cover = 0.0;
    float fadeOut = 1.0 - smoothstep(cell * 500.0, cell * 900.0, dist);
    if (amount < 0.01 || fadeOut <= 0.0) return N;
    float upness = dot(objN, objUp);
    float steep = 1.0 - abs(upness);
    float3 tO = objUp - objN * upness;
    float3 tW = float3(0.0, 1.0, 0.0) - N * N.y;
    if (dot(tO, tO) < 0.01) {
        tO = abs(objN.x) < 0.9 ? cross(objN, float3(1.0, 0.0, 0.0)) : cross(objN, float3(0.0, 0.0, 1.0));
        tW = abs(N.x) < 0.9 ? cross(N, float3(1.0, 0.0, 0.0)) : cross(N, float3(0.0, 0.0, 1.0));
    }
    tO = normalize(tO);
    tW = normalize(tW);
    float3 sO = cross(tO, objN), sW = cross(tW, N);
    float3 d = paneDrops(float2(dot(objPos, sO), dot(objPos, tO)), amount, running, steep, time, cell);
    cover = d.z * fadeOut;
    return normalize(N + (sW * d.x + tW * d.y) * 0.45 * fadeOut);
}

// Lake and sea waves (water milestone 1): the game's own wave function
// (game/src/water/Waves.cpp displacement()), evaluated the same way here so a
// boat rides exactly the wave you see. gWaves: direction, k, amplitude, phase
// at the grid origin; gWaveGrid: how much of the sea reaches each 80 m cell.
// Returns how far a point on the still surface moves, with the surface normal
// and how near a crest it is (0..1, for whitecaps). `detail` fades waves
// shorter than ~10 m with distance (they would shimmer).
float waveExposure(float2 xz)
{
    float2 g = clamp((xz - gWaveGridInfo.xy) * gWaveGridInfo.z - 0.5, 0.0, 9.0);
    int2 i0 = min((int2)floor(g), int2(8, 8));
    float2 t = g - (float2)i0;
    int n00 = i0.y * 10 + i0.x;
    float a = gWaveGrid[n00 / 4][n00 % 4];
    float b = gWaveGrid[(n00 + 1) / 4][(n00 + 1) % 4];
    float c = gWaveGrid[(n00 + 10) / 4][(n00 + 10) % 4];
    float d = gWaveGrid[(n00 + 11) / 4][(n00 + 11) % 4];
    return lerp(lerp(a, b, t.x), lerp(c, d, t.x), t.y);
}

// Boats' wakes (water milestone 3, game/src/water/Wakes.cpp wakeHeight()).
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

float boatWakes(float2 xz, out float2 slope, out float foam)
{
    float h = 0.0;
    slope = 0.0;
    foam = 0.0;
    int n = (int)(gWakeInfo.x + 0.5);
    [loop] for (int i = 0; i < 40; ++i) {
        if (i >= n)
            break;
        float4 a = gWakes[3 * i], b = gWakes[3 * i + 1], c = gWakes[3 * i + 2];
        float2 d = xz - a.xy;
        float r2 = dot(d, d);
        float r = sqrt(r2) + 1e-3;
        // Churned water: a strip along the track from this sample back to the one before.
        float2 seg = c.xy - a.xy;
        float2 off = d - seg * clamp(dot(d, seg) / max(dot(seg, seg), 1e-4), 0.0, 1.0);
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

float3 lakeWaves(float2 xz, float time, float detail, out float3 normal, out float crest, out float wake)
{
    float e = saturate(waveExposure(xz));
    float slope = gWaveGridInfo.w * e;
    float side = slope > gWaveInfo.y ? gWaveInfo.y / slope : 1.0;
    float2 rel = xz - gWaveGridInfo.xy;
    int count = (int)(gWaveInfo.x + 0.5);
    float3 disp = 0.0;
    float3 n = float3(0.0, 1.0, 0.0);
    float3 jac = 0.0; // how the sideways motion squeezes the surface: dX/dx, dZ/dz, dX/dz
    [loop] for (int i = 0; i < 16; ++i) {
        if (i >= count)
            break;
        float4 w = gWaves[i];
        float2 d = float2(cos(w.x), sin(w.x));
        float a = w.z * e * (w.y > 0.6 ? detail : 1.0);
        float h = a * side;
        float ph = w.y * dot(d, rel) + w.w - sqrt(9.81 * w.y) * gWaveInfo.z;
        float c = cos(ph), sn = sin(ph);
        disp.xz += h * d * c;
        disp.y += a * sn;
        n.xz -= d * w.y * a * c;
        n.y -= w.y * h * sn;
        jac -= w.y * h * sn * float3(d.x * d.x, d.y * d.y, d.x * d.y);
    }
    float2 wakeSlope;
    disp.y += boatWakes(xz, wakeSlope, wake);
    n.xz -= wakeSlope;
    normal = normalize(n);
    // Crests are where the surface bunches up (the Jacobian falls below 1): whitecaps break there.
    float squeeze = 1.0 - ((1.0 + jac.x) * (1.0 + jac.y) - jac.z * jac.z);
    crest = saturate(squeeze * 2.0);
    return disp;
}
)HLSL";

// ---------------------------------------------------------------------------
// Scene geometry: shadow maps and the main lit pass.
// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kScene = std::string(R"HLSL(
struct VSIn
{
    float3 pos : POSITION;
    float4 nrm : NORMAL; // w: a character's own wetness (Mesh.h withOwnWetness), 0 = none
    float4 col : COLOR; // w: skin detail (Mesh.h skinDetailColourW), 1 = none
    float mat : MATERIAL;
    float2 uv : TEXCOORD;
    float layer : LAYER;
    // Per instance (vertex buffer slot 1): where this copy of the mesh is.
    // Rows of its rotation; their w = camera-relative position of the mesh's (0,0,0).
    float4 inst0 : INSTANCE0;
    float4 inst1 : INSTANCE1;
    float4 inst2 : INSTANCE2;
    float4 instParams : INSTANCE3; // MeshInstance::params
    float4 instExtra : INSTANCE4;  // x: first bone in the bone palette (skinned meshes)
    float4 instMotion : INSTANCE5; // xyz: how far this copy moved since last frame
    float3 moved : MOVED;          // how far the vertex itself moved within the mesh since last frame (slot 3)
#ifdef SKINNED
    // Slot 2: which bones bend this vertex, and how much.
    uint4 bones : BONES;
    float4 weights : WEIGHTS;
#endif
};

#ifdef SKINNED
// This frame's bones: three float4 rows (a 3x4 matrix) per bone.
StructuredBuffer<float4> gBones : register(t16); // root SRV (shader model 5.0 has no register spaces)

// Bends the bind-pose vertex by its bones (GPU skinning).
void skinVertex(inout VSIn i)
{
    uint base = (uint)(i.instExtra.x + 0.5);
    float4 r0 = 0.0, r1 = 0.0, r2 = 0.0;
    [unroll] for (uint k = 0; k < 4; ++k) {
        float w = i.weights[k];
        uint at = (base + i.bones[k]) * 3u;
        r0 += gBones[at] * w;
        r1 += gBones[at + 1u] * w;
        r2 += gBones[at + 2u] * w;
    }
    float4 p = float4(i.pos, 1.0);
    i.pos = float3(dot(r0, p), dot(r1, p), dot(r2, p));
    if (i.instExtra.z > 0.5) { // last frame's bones are there too: where this vertex was
        uint was = (uint)(i.instExtra.z - 0.5);
        float3 before = 0.0;
        [unroll] for (uint j = 0; j < 4; ++j) {
            uint at = (was + i.bones[j]) * 3u;
            before += float3(dot(gBones[at], p), dot(gBones[at + 1u], p), dot(gBones[at + 2u], p)) * i.weights[j];
        }
        i.moved = i.pos - before;
    }
    float3 n = float3(dot(r0.xyz, i.nrm.xyz), dot(r1.xyz, i.nrm.xyz), dot(r2.xyz, i.nrm.xyz));
    float len = length(n);
    i.nrm.xyz = len > 1e-6 ? n / len : i.nrm.xyz;
}
#endif

float3 instanceRotate(VSIn i, float3 v)
{
    return float3(dot(i.inst0.xyz, v), dot(i.inst1.xyz, v), dot(i.inst2.xyz, v));
}

float3 instancePlace(VSIn i, float3 v)
{
    return instanceRotate(i, v) + float3(i.inst0.w, i.inst1.w, i.inst2.w);
}

struct ShadowVSOut
{
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation int cutout : LAYER; // texture layer whose outline cuts holes (leaves), or -1
};

ShadowVSOut ShadowVS(VSIn i)
{
    ShadowVSOut o;
#ifdef SKINNED
    skinVertex(i);
#endif
    uint m = (uint)(i.mat + 0.5);
    float3 instOrigin = float3(i.inst0.w, i.inst1.w, i.inst2.w) + gCameraPos;
    float3 placed = treeBend(instancePlace(i, i.pos) + gCameraPos, instOrigin, i.instParams, gTime);
    placed = windSway(placed, m, i.layer, i.uv, gTime, localWind(i.instParams)) - gCameraPos;
    o.pos = mul(gLightViewProj[gDrawIndex], float4(placed, 1.0));
    o.uv = i.uv;
    o.cutout = (m == 18u || m == 19u) ? (int)floor(i.layer + 0.5) : -1;
    if (m == 22u || m == 23u)
        o.pos = float4(2.0, 2.0, 2.0, 1.0); // decals and rain cast no shadow
    return o;
}

// Leaves cast shadows with their gaps: cut out where the outline says so.
void ShadowPS(ShadowVSOut i)
{
    if (i.cutout >= 0 && gIndoorInfo.y > 0.5) {
        float2 uv = i.uv * gLayers[i.cutout].uvScale;
        float shape;
        [branch] if (i.cutout >= int(gBounce.w)) shape = tSpareArm.Sample(sAniso, float3(uv, i.cutout - int(gBounce.w))).r;
        else shape = SampleL(tArm, sAniso, float3(uv, i.cutout)).r;
        if (shape < 0.5) discard;
    }
}

struct LitVSOut
{
    float4 svPos : SV_Position;
    float3 rel : RELPOS;
    float3 local : LOCALPOS; // the vertex in its mesh's own frame (a car's dirt and rust stay put as it drives)
    float3 nrm : NORMAL;
    float3 albedo : COLOR;
    float2 uv : TEXCOORD0;
    float3 rawColor : COLOR1; // the vertex colour as stored (windows keep numbers in it)
    nointerpolation uint mat : MATERIAL;
    nointerpolation int layer : LAYER;
    nointerpolation float4 params : DRAWPARAMS;
    nointerpolation float fade : FADE; // MeshInstance::fade (dithered detail-level cross-fade)
    nointerpolation float noSnow : NOSNOW; // 1: skinned (people): no snow from the ground's cover
    float ownWet : OWNWET;      // > 0: a character's own wetness (CharacterGrime): 0.002 dry .. 1 soaked
    float3 objPos : OBJPOS;     // wetness W5: the point in the mesh's own space (drops stay on a moving car's glass)
    float3 objNrm : OBJNORMAL;
    nointerpolation float3 objUp : OBJUP; // world up, in the mesh's own space
    float2 skinDetail : SKINDETAIL; // skin detail (HF1): x strain -1 stretched .. +1 bunched, y flush; x < -5: none
    float strand : STRAND;      // a strand of hair (HairStrands.h): its share of the drawn ribbon; -1: not one
    float4 curClip : CURCLIP;   // unjittered, this frame (motion vectors)
    float4 prevClip : PREVCLIP; // where this point was on last frame's screen
};

LitVSOut LitVS(VSIn i)
{
    LitVSOut o;
    o.skinDetail = float2(-9.0, 0.0);
    float2 uvOut = i.uv;
    o.noSnow = 0.0;
#ifdef SKINNED
    skinVertex(i);
    o.noSnow = 1.0; // people (skinned) don't wear the ground's snow
#endif
    o.local = i.pos.xyz;
    o.rel = instancePlace(i, i.pos);
    o.nrm = instanceRotate(i, i.nrm.xyz);
    o.ownWet = i.nrm.w;
    if (((uint)(max(i.instParams.w, 0.0) + 0.5) & 32768u) != 0u)
        o.noSnow = 1.0; // a person skinned on the CPU (MeshInstance flag 32768): lit and shadowed as a person
    o.objPos = i.pos;
    o.objNrm = i.nrm.xyz;
    o.objUp = i.inst1.xyz;
    float3 instOrigin = float3(i.inst0.w, i.inst1.w, i.inst2.w) + gCameraPos;
    float3 swayed = treeBend(o.rel + gCameraPos, instOrigin, i.instParams, gTime);
    o.rel = windSway(swayed, (uint)(i.mat + 0.5), i.layer, i.uv, gTime, localWind(i.instParams)) - gCameraPos;
    if ((uint)(i.mat + 0.5) == 27u && (((uint)(max(i.instParams.w, 0.0) + 0.5)) & 8192u) != 0u) {
        // A fur shell (params.w flag 8192, x = how far out, 0..1): the skin pushed out along
        // its normal by that share of the fur's length (layer = -1 - mm), the hairs sagging a
        // little under their own weight toward their tips.
        float furLen = max(-i.layer - 1.0, 0.0) * 0.001 * (i.instParams.y > 0.0 ? i.instParams.y : 1.0); // y: the season's share
        float s = saturate(i.instParams.x);
        o.rel += normalize(o.nrm) * (furLen * s) - float3(0.0, furLen * s * s * 0.3, 0.0);
    }
    if ((uint)(i.mat + 0.5) == 16u && (((uint)(max(i.instParams.w, 0.0) + 0.5)) & 512u) != 0u) {
        // The wave patch round the camera (params.w flag 512): the lake's surface moves,
        // calming to the flat far water at its edge.
        float edge = 1.0 - smoothstep(170.0, 250.0, length(o.rel.xz));
        float3 wn;
        float crest, wake;
        o.rel += lakeWaves(o.rel.xz + gCameraPos.xz, gTime, 1.0, wn, crest, wake) * edge;
    }
    if ((uint)(i.mat + 0.5) == 26u) {
        // Lake ice floats a centimetre or two above the still water: far off, the depth
        // buffer can't tell the two apart, so the ice is lifted a little with distance.
        o.rel.y += max(length(o.rel.xz) - 30.0, 0.0) * 4e-4;
    }
    if ((uint)(i.mat + 0.5) == 23u) {
        // A raindrop: falls with the wind through a box round the camera
        // (wrapping round it), drawn as a thin streak along its fall.
        float boxScale = max(i.instParams.z, 1.0); // winter look: the far flake box (see the GL shader)
        float3 box = float3(36.0, 24.0, 36.0) * boxScale;
        // Winter S1: a share of them (gSnow.w) are snowflakes instead, drifting
        // down at ~1 m/s, tumbling side to side, drawn as soft round flakes.
        bool flake = frac(i.col.r * 97.13 + 0.31) < gSnow.w;
        float3 vel = flake ? float3(gWind.x * 0.9, -1.1, gWind.y * 0.9) : float3(gWind.x * 0.8, -9.5, gWind.y * 0.8);
        float3 seed = i.pos / box + 0.5;
        float3 p = (frac(seed + (vel * gTime - gCameraPos) / box) - 0.5) * box; // camera-relative
        float d = max(length(p), 1e-3);
        float3 toCam = -p / d;
        if (flake) {
            float ph = i.col.r * 61.7;
            p += float3(sin(gTime * 1.3 + ph), 0.0, cos(gTime * 1.1 + ph * 1.7)) * 0.35;
            float3 right = normalize(cross(float3(0.0, 1.0, 0.0), toCam) + float3(1e-4, 0.0, 0.0));
            float3 up = cross(toCam, right);
            float size = 0.016 + 0.012 * frac(ph) + d * 0.0016; // clumped flakes (2-3 cm, blurred by their fall), never under ~2 pixels
            size *= smoothstep(0.5, 1.8, d); // none right on the lens (a flake an inch away fills the screen)
            o.rel = p + (right * i.uv.x + up * (i.uv.y * 2.0 - 1.0)) * size;
            uvOut = float2(i.uv.x, i.uv.y * 2.0 - 1.0 + 10.0); // y > 5 tells the pixel shader it's a flake
        } else {
            float3 dir = normalize(vel);
            float3 side = cross(dir, toCam);
            side = length(side) > 1e-4 ? normalize(side) : float3(1.0, 0.0, 0.0);
            o.rel = p + dir * (0.55 * i.uv.y) + side * (0.006 + d * 0.0012) * smoothstep(0.4, 1.4, d) * i.uv.x;
        }
        o.nrm = toCam;
        if (i.col.r >= gWind.z || (boxScale > 1.0 && (!flake || d < 16.0)))
            o.rel = float3(0.0, -1000.0, 0.0); // not raining this hard (or the far box's rain/near flakes): put away
    } else if ((uint)(i.mat + 0.5) == 21u) {
        // A distant light sprite: a disc facing the camera, never smaller than ~2 pixels.
        float d = max(length(o.rel), 1e-3);
        float3 toCam = -o.rel / d;
        float3 right = normalize(cross(float3(0.0, 1.0, 0.0), toCam));
        float3 up = cross(toCam, right);
        o.rel += (right * i.uv.x + up * i.uv.y) * max(0.6, d * 0.0025);
        o.nrm = toCam;
    } else if ((uint)(i.mat + 0.5) == 29u) {
        // Neon glass: never thinner than ~1.5 pixels across, so a sign down the street
        // stays a line of light instead of breaking up into dots. The glow is spread
        // over the wider tube (same light given off): uv.y's fraction carries the share.
        float r = (-i.layer - 1.0) * 0.1;
        float minR = length(o.rel) * 0.0008;
        float widen = 1.0;
        if (r > 1e-5 && r < minR) {
            o.rel += o.nrm * (minR - r);
            widen = r / minR;
        }
        uvOut.y = floor(uvOut.y + 0.5) + 0.999 * widen;
    } else if ((uint)(i.mat + 0.5) == 22u) {
        // A decal: pulled toward the camera so it never fights the surface under it.
        // A tattoo (on a character: own wetness set) only a hair, so it stays under the clothes.
        float d = length(o.rel);
        o.rel -= o.rel / max(d, 1e-3) * (i.nrm.w > 0.0 ? 0.0006 + d * 0.00025 : 0.01 + d * 0.0012);
    }
    o.strand = -1.0;
    if ((uint)(i.mat + 0.5) == 19u && i.layer < -1.5) {
        // A strand of hair (HairStrands.h): a ribbon along the hair (normal = its
        // direction), turned to face the camera, as wide as a few real hairs (0.22 mm: each drawn strand stands for ~3,
        // thinning to the tip) but never under ~0.7 pixel across; a hair drawn
        // wider than it is keeps only its share of the pixels (see the GL shader).
        float3 T = normalize(o.nrm);
        float3 W = cross(T, -o.rel);
        W = dot(W, W) > 1e-12 ? normalize(W) : float3(0.0, 1.0, 0.0);
        float4 c0 = mul(gViewProj, float4(o.rel, 1.0)), c1 = mul(gViewProj, float4(o.rel + W * 0.001, 1.0));
        float pxPerM = length((c1.xy / max(c1.w, 1e-5) - c0.xy / max(c0.w, 1e-5)) * 0.5 * gScreenSize) * 1000.0;
        float halfW = 0.00011 * abs(i.uv.x) * (1.0 - 0.55 * i.uv.y) * (1.0 - 0.8 * smoothstep(0.65, 1.0, i.uv.y)); // (the last third tapers to a point) // |uv.x|: this strand's width (lashes finer)
        // Far off, scalp hairs are drawn finer still, so more of them stay: a few pixel-wide ones made hard dark chunks.
)HLSL") +
R"HLSL(        float finest = abs(i.uv.x) >= 0.35 ? lerp(0.34, 0.5, smoothstep(600.0, 1800.0, pxPerM)) : 0.5;
        float drawn = max(halfW, finest * (1.0 - 0.45 * i.uv.y) / max(pxPerM, 1e-3)); // still thinning to the tip
        // Thinner than a pixel: whole strands drop out (each by its own number, the
        // shade it was given) so the ones left keep the hair's coverage, as unbroken lines.
        float cover = halfW / drawn * (1.0 - 0.7 * smoothstep(0.85, 1.0, i.uv.y));
        float pick = frac(sin(dot(i.col.rgb, float3(127.1, 311.7, 74.7))) * 43758.5453);
        // Stubble (uv.x under 0.32) leaves far views to the skin's own paint: a few left over would read as specks.
        // Brow hairs (just wider) stay, or his eyebrows vanish from two metres off.
        if (abs(i.uv.x) < 0.32) cover *= smoothstep(700.0, 1700.0, pxPerM);
        // From a few metres off each hair ends at its own length: all ending together, locks showed as hard dark chunks.
        if (abs(i.uv.x) >= 0.35) cover *= 1.0 - 0.55 * i.uv.y * i.uv.y * (1.0 - smoothstep(900.0, 2200.0, pxPerM));
        if (pick > cover * 1.6) drawn = 0.0;
        o.rel += W * (sign(i.uv.x) * drawn);
        uvOut.x = sign(i.uv.x); // -1..1 across, whatever the width
        o.strand = i.layer < -2.25 ? 0.22 : abs(i.uv.x) < 0.35 ? 0.3 : 1.0; // brow and stubble hairs lie on the skin, cropped hair on the skull: less of the sky's sheen reaches them
    }
    o.params = i.instParams;
    o.fade = i.instExtra.y;
    o.albedo = pow(abs(i.col.rgb), 2.2); // sRGB -> linear
    o.rawColor = i.col.rgb;
    // Skin detail (HF1): strain step x 16 + flush step, over 512 above 2 (exact in a half float).
    if (i.col.w > 1.5) {
        float q = floor((i.col.w - 2.0) * 512.0 + 0.5);
        o.skinDetail = float2((floor(q / 16.0) - 31.0) / 31.0, fmod(q, 16.0) / 15.0);
    }
    o.uv = uvOut;
    o.mat = (uint)(i.mat + 0.5);
    o.layer = (int)floor(i.layer + 0.5);
#ifdef PROBE
    // A scene probe face: its view-projection's rows come in the draw constants.
    float4 p = float4(o.rel, 1.0);
    o.svPos = float4(dot(gDrawParams, p), dot(gMeshRot0, p), dot(gMeshRot1, p), dot(gMeshRot2, p));
#else
    o.svPos = mul(gViewProj, float4(o.rel, 1.0));
#endif
    o.curClip = mul(gViewProjNoJitter, float4(o.rel, 1.0));
    o.prevClip = mul(gPrevViewProj, float4(o.rel - i.instMotion.xyz - instanceRotate(i, i.moved), 1.0));
    return o;
}

static const uint MAT_PLAIN = 0, MAT_FACADE = 1, MAT_ASPHALT = 2, MAT_CONCRETE = 3,
                  MAT_FOLIAGE = 4, MAT_GLASS = 5, MAT_EMISSIVE = 6, MAT_INTERIOR = 7,
                  MAT_WINDOW = 8, MAT_SKIN = 9, MAT_HAIR = 10, MAT_PAINT = 11,
                  MAT_METAL = 12, MAT_CARGLASS = 13, MAT_LAMP = 14, MAT_SIGN = 15, MAT_WATER = 16,
                  MAT_TERRAIN = 17, MAT_LEAVES = 18, MAT_STRANDS = 19, MAT_BLOOD = 20, MAT_LIGHTSPRITE = 21, MAT_DECAL = 22, MAT_RAIN = 23, MAT_EYE = 24, MAT_ROCK = 25, MAT_ICE = 26, MAT_FUR = 27, MAT_GEM = 28, MAT_NEON = 29;

// Slope of a smooth noise field (for water waves).
float2 waveGrad(float2 p)
{
    const float e = 0.35;
    return float2(valueNoise(p + float2(e, 0.0)) - valueNoise(p - float2(e, 0.0)),
                  valueNoise(p + float2(0.0, e)) - valueNoise(p - float2(0.0, e))) / (2.0 * e);
}

// Lake ice (winter S5): how close p is to a crack between the ice's plates
// (cells of a jittered grid `scale` metres across; 0 on the crack).
float iceCrack(float2 p, float scale)
{
    float2 g = p / scale;
    float2 c = floor(g);
    float f1 = 9.0, f2 = 9.0;
    for (int j = -1; j <= 1; ++j)
        for (int k = -1; k <= 1; ++k) {
            float2 o = c + float2((float)k, (float)j);
            float2 pt = o + float2(hash12(o), hash12(o + 17.3)) * 0.9 + 0.05;
            float dd = length(g - pt);
            if (dd < f1) { f2 = f1; f1 = dd; } else if (dd < f2) { f2 = dd; }
        }
    return (f2 - f1) * scale;
}

// One texture set sampled at world-space coordinates (metres).
void sampleSet(int layer, float2 uvMetres, out float3 albedo, out float2 nxy, out float3 arm)
{
    TextureLayerParams lp = gLayers[layer];
    float3 tc = float3(uvMetres * lp.uvScale, layer);
    albedo = SampleBiasL(tAlbedo, sAniso, tc, gUpscale.x).rgb;
    nxy = (SampleBiasL(tNormalMap, sAniso, tc, gUpscale.x).xy * 2.0 - 1.0) * lp.normalStrength;
    arm = SampleBiasL(tArm, sAniso, tc, gUpscale.x).rgb;
    arm.g *= lp.roughness;
}

// People's sun shadow (spread > 0, in texels): a wider disc filter (12 taps;
// not turned per pixel, which left a speckled edge wherever temporal AA is off). Up close a
// brow, jaw or lock of hair is only a few shadow-map texels across, so the 3x3
// filter leaves hard stair-stepped patches on faces; light also scatters a few
// millimetres inside skin, which blurs a real shadow's edge.
static const float2 kShadowDisc[12] = {float2(-0.326, -0.406), float2(-0.840, -0.074), float2(-0.696, 0.457), float2(-0.203, 0.621),
                                       float2(0.962, -0.195), float2(0.473, -0.480), float2(0.519, 0.767), float2(0.185, -0.893),
                                       float2(0.507, 0.064), float2(0.896, 0.412), float2(-0.322, -0.933), float2(-0.792, -0.598)};
// The sun's shadow at one point (no filter, no offset): is the far side of a
// thin part lit? (see the GL shader's sunShadowAt).
float sunShadowAt(float3 rel, float viewDepth)
{
    if (gShadowsEnabled < 0.5 || viewDepth > gCascadeLast.x) return 1.0;
    uint c = cascadeOf(viewDepth);
    float4 ls = mul(gLightViewProj[c], float4(rel, 1.0));
    float2 uv = ls.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0)) return 1.0;
    float bias = c == 0 ? 0.00004 : 0.0002;
    float sum = 0.0;
    [unroll] for (int k = 0; k < 4; ++k)
        sum += tShadowMap.SampleCmpLevelZero(sShadow, float3(uv + kShadowDisc[k * 3] * gShadowTexel, c), ls.z - bias);
    return sum * 0.25;
}

// How the surface's position runs across this pixel (set at the top of LitPS;
// zero elsewhere): the receiver plane depth bias for the wide people's filter
// (see the GL shader's receiverPlane: rings of self-shadow on sunlit cheeks).
static float3 gRelDx = float3(0.0, 0.0, 0.0), gRelDy = float3(0.0, 0.0, 0.0);
float receiverPlane(float3 dx, float3 dy, float2 off)
{
    float det = dx.x * dy.y - dx.y * dy.x;
    if (abs(det) < 1e-14) return 0.0;
    float2 dz = float2(dy.y * dx.z - dx.y * dy.z, dx.x * dy.z - dy.x * dx.z) / det;
    return clamp(dot(dz, off), -0.002, 0.002);
}

// One cascade's filtered look-up (3x3, or the people's disc when spread > 0); -1 when the point is off its map.
// plane: tilt the taps with the receiver's slope (skin; not clothes, whose folds jump in slope from
// triangle to triangle and came out in hard-edged patches; see the OpenGL shader)
float cascadeShadow(uint c, float3 rel, float3 N, float spread, bool plane)
{
    // Look the point up a little off the surface, scaled to the cascade's
    // pixel size, to avoid "shadow acne".
    float3 p = rel + N * cascadeTexel(c) * 1.5;
    float4 ls = mul(gLightViewProj[c], float4(p, 1.0));
    float2 uv = ls.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0)) return -1.0;
    // The depth bias: about 12 cm over a cascade's ~700 m depth, but only ~2.5 cm on the close one (its pixels are a centimetre).
    float bias = c == 0 ? 0.00004 : 0.0002;
    float sum = 0.0;
    if (spread > 0.0) {
        // The light's projection is orthographic: screen-space steps map straight through it.
        float3 dx = mul((float3x3)gLightViewProj[c], gRelDx), dy = mul((float3x3)gLightViewProj[c], gRelDy);
        dx.xy *= float2(0.5, -0.5);
        dy.xy *= float2(0.5, -0.5);
        [unroll] for (int k = 0; k < 12; ++k) {
            float2 off = kShadowDisc[k] * spread * gShadowTexel;
            sum += tShadowMap.SampleCmpLevelZero(sShadow, float3(uv + off, c), ls.z + (plane ? receiverPlane(dx, dy, off) : 0.0) - bias);
        }
        return sum / 12.0;
    }
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
            sum += tShadowMap.SampleCmpLevelZero(sShadow, float3(uv + float2(x, y) * gShadowTexel, c), ls.z - bias);
    return sum / 9.0;
}

float sunShadow(float3 rel, float3 N, float viewDepth, float spread = 0.0, bool plane = true)
{
    if (gShadowsEnabled < 0.5 || viewDepth > gCascadeLast.x) return 1.0;
    uint c = cascadeOf(viewDepth);
    float s = cascadeShadow(c, rel, N, spread, plane);
    // Over the last part of a slice, fade into the next cascade, so no line shows where they meet.
    float n0 = c == 0 ? 0.0 : cascadeSplit(c - 1), f0 = cascadeSplit(c);
    float t = c < 4 ? saturate((viewDepth - lerp(n0, f0, 1.0 - gCascadeLast.z)) / max((f0 - n0) * gCascadeLast.z, 1e-3)) : 0.0;
    if (t > 0.0) {
        float s2 = cascadeShadow(c + 1, rel, N, spread, plane);
        if (s2 >= 0.0) s = s < 0.0 ? s2 : lerp(s, s2, t);
    }
    if (s < 0.0) return 1.0;
    float fade = saturate((viewDepth - gCascadeLast.x * 0.85) / (gCascadeLast.x * 0.15));
    return lerp(s, 1.0, fade);
}

// Physically based light: GGX microfacet specular + Lambert diffuse.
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

float3 fresnelSchlick3(float3 f0, float cosTheta)
{
    return f0 + (1.0 - f0) * pow(1.0 - saturate(cosTheta), 5.0);
}

float fresnelSchlick(float f0, float cosTheta)
{
    return f0 + (1.0 - f0) * pow(1.0 - saturate(cosTheta), 5.0);
}

// How much of the surroundings a surface mirrors, averaged over its
// roughness (an analytic fit of the usual pre-computed table).
// An eyeball's colour at e (across, up; in eyeball radii, seen from the
// front): pupil, a fibrous iris with a lighter ring round the pupil and a
// dark limbal ring at its edge, then the white, pinker toward the corners.
// occ: how much light the lids and the socket let reach it.
float3 eyeAlbedo(float2 e, float3 irisColor, out float occ)
{
    float r = length(e) * 1.15; // iris radius 0.43 of the eyeball's (6 of 14 mm with the cornea)
    float ang = atan2(e.y, e.x);
    float fib = valueNoise(float2(ang * 9.0, r * 5.0)) * 0.55 + valueNoise(float2(ang * 31.0, r * 14.0)) * 0.45;
    float3 iris = irisColor * (0.55 + 0.9 * fib);
    iris *= lerp(1.45, 1.0, smoothstep(0.17, 0.3, r));                          // the lighter ring round the pupil
    iris *= lerp(1.0, 0.35, smoothstep(0.36, 0.48, r));                         // the limbal ring
    iris = lerp(float3(0.008, 0.008, 0.008), iris, smoothstep(0.14, 0.165, r)); // the pupil
    float corner = smoothstep(0.45, 0.95, abs(e.x));
    float veins = smoothstep(0.62, 0.8, valueNoise(e * 23.0)) * corner;
    float3 white = lerp(float3(0.80, 0.77, 0.73), float3(0.78, 0.58, 0.55), corner * 0.45 + veins * 0.4);
    occ = (1.0 - 0.6 * smoothstep(-0.05, 0.55, e.y)) * (1.0 - 0.3 * smoothstep(0.45, 0.85, abs(e.x))) *
          (1.0 - 0.15 * smoothstep(-0.2, -0.6, e.y));
    return lerp(iris, white, smoothstep(0.47, 0.51, r)) * occ;
}

// Skin's diffuse light (a cheap stand-in for pre-integrated subsurface
// scattering): each colour wraps past the shadow line by how far it travels
)HLSL" +
R"HLSL(// in skin, and red and green see a smoother normal (the bumps blur in them).
// Fur (Material 27): see furCoverage in the OpenGL shaders (the same hairs).
float furCoverage(float2 uv, float len, float h, float wet, float dist, out float shade, out float tone)
{
    float cell = lerp(0.0017, 0.0045, saturate(len / 0.09)); // hair spacing grows with length
    float2 q = uv / cell;
    q.x -= h * len * 0.45 / cell;                              // tips lie back along the coat
    float2 sway = float2(valueNoise(uv / (cell * 3.0) + 7.1), valueNoise(uv / (cell * 3.0) + 3.7)) - 0.5;
    q += sway * ((1.0 + 2.6 * wet) * h * 2.0);                 // wavy, clumping when wet
    float clump = valueNoise(uv / (cell * 6.0));
    float2 id = floor(q);
    float2 f = frac(q) - 0.5;
    float2 off = (float2(hash12(id), hash12(id + 17.31)) - 0.5) * 0.45;
    float hairLen = lerp(0.5, 1.0, hash12(id + 5.13)) * lerp(0.7, 1.0, clump) * lerp(1.0, 0.72, wet);
    // Hairs finer than ~2 pixels would shimmer into moire: their tones blend to the average.
    float2 px = fwidth(uv) / cell;
    float fine = smoothstep(0.3, 0.8, max(px.x, px.y));
    tone = lerp(0.8 + 0.38 * hash12(id + 9.71), 1.0, max(fine, smoothstep(6.0, 22.0, dist)));
    float nearCoat = 1.0 - smoothstep(14.0, 24.0, dist);       // shells are only drawn close up
    shade = h > 0.0 ? lerp(0.42, 1.0, h) : lerp(1.0, 0.5, nearCoat);
    if (h <= 0.0) return 1.0;
    float r = 0.4 * (1.0 - h / max(hairLen, 1e-3)) * lerp(1.0, 0.75, wet);
    return smoothstep(-0.06, 0.06, r - length(f - off)) * step(h, hairLen);
}

float3 skinScatter(float3 Ngeo, float3 N, float3 L)
{
    float nlBump = dot(N, L), nlGeo = dot(Ngeo, L);
    float3 nl = float3(lerp(nlGeo, nlBump, 0.35), lerp(nlGeo, nlBump, 0.75), nlBump);
    float3 w = float3(0.21, 0.15, 0.125); // red wraps furthest; kept short, or a backlit face glows red at the hairline and under the eyes (a neck in part shade shows only a faint warm edge)
    float3 d = saturate((nl + w) / (1.0 + w));
    d *= d; // squared wrap: 1 facing the sun (no ruddy overbright on the lit side)
    float edge = saturate(1.0 - abs(nlGeo) * 2.2);
    return d + float3(0.009, 0.003, 0.0) * edge; // a faint warm band at the shadow line
}

// Light through thin skin (Jimenez, Whelan, Sundstedt and Gutierrez, "Real-Time
// Realistic Skin Translucency", 2010): skin's diffusion profile as a sum of six
// Gaussians, evaluated at s (distance through the skin, scaled). Red goes
// furthest, so the glow through an ear is deep red-orange.
// Hair (HF6): Marschner's R / TT / TRT lobes in Karis's fitted form (see the GL shader).
float hairGauss(float b, float x) { return exp(-0.5 * x * x / (b * b)) / (2.5066283 * b); }
float hairFresnel(float c) { float f0 = 0.046; float m = 1.0 - c; return f0 + (1.0 - f0) * m * m * m * m * m; }
float3 hairLobes(float3 T, float3 V, float3 L, float3 absorb, float rough, out float3 scatter)
{
    float sinI = clamp(dot(L, T), -1.0, 1.0), sinO = clamp(dot(V, T), -1.0, 1.0);
    float3 Lp = L - sinI * T, Vp = V - sinO * T;
    float cosPhi = dot(Lp, Vp) * rsqrt(dot(Lp, Lp) * dot(Vp, Vp) + 1e-4);
    float cosHalfPhi = sqrt(saturate(0.5 + 0.5 * cosPhi));
    float cosThetaD = max(cos(0.5 * abs(asin(sinI) - asin(sinO))), 0.05);
    float shift = 0.035, b = rough * rough;
    float th = sinI + sinO;
    float3 S = hairGauss(b, th + 2.0 * shift) * 0.25 * cosHalfPhi * min(hairFresnel(sqrt(saturate(0.5 + 0.5 * dot(L, V)))), 0.08); // (uncapped, brown hair went white against the sun; at 0.045 near-black hair lost its glint)
    float a = 1.0 / (1.19 / cosThetaD + 0.36 * cosThetaD);
    float h = cosHalfPhi * (1.0 + a * (0.6 - 0.8 * cosPhi));
    float f = hairFresnel(cosThetaD * sqrt(saturate(1.0 - h * h)));
    float3 Tp = pow(max(absorb, 1e-4), sqrt(saturate(1.0 - h * h * a * a)) / cosThetaD); // dark hair passes next to nothing
    S += hairGauss(0.5 * b, th - shift) * exp(-3.65 * cosPhi - 3.98) * (1.0 - f) * (1.0 - f) * Tp;
    f = hairFresnel(cosThetaD * 0.5);
    Tp = pow(max(absorb, 1e-4), 1.6 / cosThetaD);
    S += hairGauss(2.0 * b, th - 4.0 * shift) * exp(17.0 * cosPhi - 16.78) * (1.0 - f) * (1.0 - f) * f * Tp;
    float3 Nf = normalize(V - T * sinO + float3(0.0, 1e-5, 0.0));
    float wrapL = saturate((dot(Nf, L) + 1.0) * 0.25);
    float kajiya = 1.0 - abs(sinI);
    scatter = absorb * (lerp(wrapL, kajiya, 0.33) * 1.3 / PI);
    return S;
}

float3 skinTransmittance(float s)
{
    float dd = -s * s;
    return float3(0.233, 0.455, 0.649) * exp(dd / 0.0064) + float3(0.1, 0.336, 0.344) * exp(dd / 0.0484) +
           float3(0.118, 0.198, 0.0) * exp(dd / 0.187) + float3(0.113, 0.007, 0.007) * exp(dd / 0.567) +
           float3(0.358, 0.004, 0.0) * exp(dd / 1.99) + float3(0.078, 0.0, 0.0) * exp(dd / 7.41);
}

// Specular occlusion from ambient occlusion (Lagarde and de Rousiers, "Moving
// Frostbite to PBR", 2014): no shine deep in a crease or pore.
float specOcclusion(float NdotV, float ao, float roughness)
{
    return saturate(pow(max(NdotV + ao, 1e-4), exp2(-16.0 * roughness - 1.0)) - 1.0 + ao);
}

float2 envBRDF(float NdotV, float roughness)
{
    const float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// Bends the surface normal by a normal map, building the tangent frame from
// screen-space derivatives (no tangents needed in the vertices).
// Normal maps use the OpenGL convention (green = up = toward smaller v).
// ddy runs down the screen here (up it in GL), which turns both crosses round:
// without the minus signs every dent is lit as a bump.
float3 perturbNormalD(float3 N, float3 dp1, float3 dp2, float2 duv1, float2 duv2, float3 tn)
{
    float3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    float3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    float3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float m = max(dot(T, T), dot(B, B));
    if (m < 1e-20) return N;
    float invmax = rsqrt(m);
    return normalize(-tn.x * T * invmax + tn.y * B * invmax + tn.z * N);
}
float3 perturbNormal(float3 N, float3 p, float2 uv, float3 tn)
{
    return perturbNormalD(N, ddx(p), ddy(p), ddx(uv), ddy(uv), tn);
}

// The folds of bunched cloth, 0 in a crease .. 1 on a ridge; m = metres on the fabric, folds running
// across it (u), 3-4 cm apart, never straight and none going all the way round.
float clothFold(float2 m)
{
    // Long waves across the cloth, bent by slow noise but never enough to close into rings, each fading out along its length.
    float2 t = float2(0.88 * m.x + 0.47 * m.y, 0.88 * m.y - 0.47 * m.x);
    float bend = valueNoise(t * 7.0 + 3.7), sway = valueNoise(t.yx * 13.0 + 11.3);
    // (The bend never multiplies m.x: that wound the waves tighter the further along the texture they lay, into swirls on the sleeves.)
    float phase = m.y * 17.0 + 2.5 * m.x + 1.7 * bend + 0.5 * sway;
    float wave = 0.5 + 0.5 * cos(6.2832 * phase);
    // Each crease starts, stops and stands as high as it likes: side by side and all alike, they were ribs.
    // (Which crease changes over in the trough between two, where there is nothing to see.)
    float which = floor(phase + 0.5);
    float there = smoothstep(0.46, 0.86, valueNoise(float2(t.x * 8.0 + which * 5.37, which * 2.71 + 23.1)));
    return saturate(wave * sqrt(wave) * there);
}

// A room behind a window pane ("interior mapping"): the view ray is traced
// into a box behind the glass, so you see walls, floor and ceiling with
// real perspective, from any angle, at the cost of a few instructions.
// uv: 0..1 across the pane (v down). seed: 0..1. size: pane width/height (m).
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
    float ia = floor(a) * (e1 - e0) + clamp(frac(a) - e0, 0.0, e1 - e0);
    float ib = floor(b) * (e1 - e0) + clamp(frac(b) - e0, 0.0, e1 - e0);
    return clamp((ib - ia) / dx, 0.0, 1.0);
}

float4 windowLight(float building, float2 cell, float night, float t)
{
    bool office = frac(building * 5.31) > 0.62;
    float rnd = hash12(cell + float2(building * 71.0, building * 29.0));
    float period = 180.0 + 420.0 * frac(rnd * 31.7);
    float flip = hash12(float2(rnd * 97.0, floor(t / period + frac(rnd * 3.1))));
    float on;
    if (office) {
        float occ = lerp(0.75, 0.32, night) * lerp(0.7, 1.3, frac(building * 9.73));
        on = step(hash12(float2(cell.y, building * 113.0)), occ) * step(0.1, frac(rnd * 17.3));
        on = max(on, step(0.985, lerp(rnd, flip, 0.5)));
    } else {
        float occ = lerp(0.08, 0.5, night) * lerp(0.6, 1.4, frac(building * 9.73));
        on = step(lerp(rnd, flip, 0.3), occ);
    }
    on = max(on, step(0.94, hash12(float2(cell.x, building * 7.0))) * step(0.5, night)); // the stairwell
    float p = frac(rnd * 37.0 + building * 3.3);
    float3 c;
    if (office)
        c = p < 0.55 ? float3(0.80, 0.90, 1.0) : (p < 0.85 ? float3(0.96, 0.95, 0.90) : float3(1.0, 0.82, 0.60));
    else if (p < 0.42) c = float3(1.0, 0.62, 0.32);
    else if (p < 0.70) c = float3(1.0, 0.78, 0.52);
    else if (p < 0.84) c = float3(0.95, 0.93, 0.86);
    else if (p < 0.93) c = float3(0.78, 0.88, 1.0);
    else if (p < 0.975) c = float3(0.30, 0.45, 1.0) * (0.6 + 0.4 * sin(t * 7.0 + rnd * 40.0) * sin(t * 2.3 + rnd * 9.0)); // a TV
    else c = frac(rnd * 7.7) < 0.5 ? float3(0.9, 0.3, 1.0) : float3(1.0, 0.3, 0.4);
    return float4(c * (0.35 + 0.65 * frac(rnd * 13.0)) * on, on);
}

float3 fakeRoom(float3 P, float3 V, float3 N, float2 uv, float seed, float2 size, float night, out float lit)
{
    // The room kind rides in the seed's whole part (see buildings::roomCode):
    // 0 a flat, 1 offices, 2 a shop, 3 a warehouse, 4 a hotel room, 5 a loft.
    float kind = floor(seed);
    seed = frac(seed);
    float3 dp1 = ddx(P), dp2 = ddy(P);
    float2 duv1 = ddx(uv), duv2 = ddy(uv);
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    float3 Tu = (dp1 * duv2.y - dp2 * duv1.y) / det; // metres per unit u
    float3 Tv = (dp2 * duv1.x - dp1 * duv2.x) / det; // metres per unit v
    float3 right = normalize(Tu), down = normalize(Tv);
    float3 d = -V; // into the room
    float depth = 3.5 + 2.5 * frac(seed * 7.13);
    if (kind == 1.0) depth = 6.0 + 4.0 * frac(seed * 7.13);      // open-plan floors run deep
    else if (kind == 3.0) depth = 10.0 + 8.0 * frac(seed * 7.13); // warehouse halls deeper still
    else if (kind == 5.0) depth = 6.0 + 3.0 * frac(seed * 7.13);
    float3 rd = float3(dot(d, right) / size.x, dot(d, down) / size.y, dot(d, -N) / depth);
    float3 ro = float3(saturate(uv), 0.0);
    // Exit point of the unit box [0,1]^3.
    float3 tExit = ((rd > 0.0 ? 1.0 : 0.0) - ro) / (abs(rd) > 1e-5 ? rd : 1e-5);
    float t = min(min(tExit.x, tExit.y), tExit.z);
    float3 h = ro + rd * t;

    // Which surface was hit.
)HLSL" +
R"HLSL(    float3 wallTint = lerp(float3(0.75, 0.72, 0.66), float3(0.62, 0.66, 0.70), frac(seed * 3.7));
    wallTint = lerp(wallTint, float3(0.72, 0.60, 0.50), step(0.75, frac(seed * 11.3)));
    float3 c;
    float shade;
    if (t == tExit.z) {            // back wall
        c = wallTint;
        shade = 0.85;
        // a picture frame, or a doorway
        float2 q = h.xy;
        if (frac(seed * 5.1) > 0.5 && abs(q.x - 0.5) < 0.15 && q.y > 0.3 && q.y < 0.55) c = float3(0.3, 0.25, 0.2);
        else if (frac(seed * 5.1) < 0.3 && abs(q.x - 0.25) < 0.1 && q.y > 0.3) c = wallTint * 0.45;
    } else if (t == tExit.y) {
        if (rd.y > 0.0) {          // floor (v grows downward)
            float boards = frac(h.x * 6.0 * size.x);
            c = lerp(float3(0.36, 0.24, 0.15), float3(0.45, 0.42, 0.38), step(0.6, frac(seed * 2.3)));
            c *= 0.85 + 0.15 * step(0.05, boards);
            shade = 0.7;
        } else {                   // ceiling, with a lamp
            c = float3(0.85, 0.84, 0.80);
            shade = 1.0;
        }
    } else {                       // side walls
        c = wallTint * 0.9;
        shade = 0.75;
        // furniture silhouette near the floor on one side
        if (h.y > 0.6 && h.z > 0.3 && h.z < 0.8 && frac(seed * 9.7) > 0.4) c = float3(0.25, 0.2, 0.18);
    }
    // Each kind of room dressed its own way (h: where the view ray leaves the room box,
    // x across, y down from the top of the window, z into the room).
    float3 lampTint = (1.0).xxx;
    if (kind == 1.0) {          // offices: pale walls, grey carpet, ceiling panels, desks and screens
        lampTint = float3(0.86, 0.94, 1.08) * 0.45; // many panels, each dim: no blown-out glare
        if (t == tExit.z) {
            c = float3(0.80, 0.81, 0.80);
            float cell = frac(h.x * size.x * 0.6);
            if (h.y > 0.62 && h.y < 0.8) c = float3(0.42, 0.44, 0.47);                      // partitions
            if (h.y > 0.55 && h.y < 0.64 && cell > 0.2 && cell < 0.5) c = float3(0.05, 0.06, 0.08); // screens
        } else if (t == tExit.y && rd.y > 0.0) {
            c = lerp(float3(0.30, 0.32, 0.36), float3(0.38, 0.35, 0.30), step(0.6, frac(seed * 2.3)));
            c *= 0.92 + 0.08 * step(0.5, frac(h.x * size.x * 2.0 + floor(h.z * 8.0) * 0.5));
        } else if (t == tExit.y) {
            float2 g = frac(float2(h.x * size.x / 1.2, h.z * 6.0));
            c = (g.x > 0.15 && g.x < 0.85 && g.y > 0.3 && g.y < 0.7) ? float3(1.6, 1.65, 1.7) : float3(0.82, 0.82, 0.82);
        } else {
            c = float3(0.76, 0.77, 0.76);
            if (h.y > 0.62 && frac(h.z * 4.0) < 0.7) c = float3(0.42, 0.44, 0.47);
        }
    } else if (kind == 2.0) {   // a shop: bright, shelves of stock on the back wall
        lampTint = float3(1.05, 1.03, 0.98) * 0.5;
        if (t == tExit.z || (t != tExit.y && h.z > 0.6)) {
            float shelf = frac(h.y * 5.0);
            float3 stock = float3(frac(floor(h.x * size.x * 3.0) * 0.37 + seed), frac(floor(h.x * size.x * 3.0) * 0.61 + seed * 2.0), 0.5);
            c = shelf < 0.12 ? (0.85).xxx : lerp(float3(0.75, 0.3, 0.2), float3(0.2, 0.45, 0.75), stock.x) * (0.6 + 0.5 * stock.y);
            if (h.y < 0.25) c = float3(0.92, 0.92, 0.9);
        } else if (t == tExit.y && rd.y > 0.0) {
            float2 g = frac(float2(h.x * size.x, h.z * 4.0));
            c = float3(0.78, 0.77, 0.74) * (0.9 + 0.1 * step(0.04, min(g.x, g.y)));
        } else if (t == tExit.y) {
            c = frac(h.z * 3.0) < 0.2 ? (1.7).xxx : (0.9).xxx;
        } else {
            c = float3(0.9, 0.9, 0.88);
        }
    } else if (kind == 3.0) {   // a warehouse: concrete, steel racking, sodium high-bays
        lampTint = float3(1.1, 0.85, 0.55);
        if (t == tExit.z) {
            c = float3(0.36, 0.27, 0.22);
            float bay = frac(h.x * size.x / 2.7);
            if (h.y > 0.2) c = bay < 0.06 ? float3(0.8, 0.35, 0.08) : (frac(h.y * 4.0) < 0.1 ? float3(0.2, 0.35, 0.6) : float3(0.5, 0.38, 0.24) * (0.7 + 0.3 * frac(bay * 7.0)));
        } else if (t == tExit.y && rd.y > 0.0) {
            c = float3(0.48, 0.47, 0.45);
            if (abs(h.x - 0.5) < 0.04) c = float3(0.7, 0.6, 0.1); // a painted aisle line
        } else if (t == tExit.y) {
            c = frac(h.z * 3.0) < 0.12 ? (0.15).xxx : float3(0.32, 0.31, 0.3);
        } else {
            c = float3(0.34, 0.33, 0.32);
        }
    } else if (kind == 4.0) {   // a hotel room: wallpaper, carpet, the bed against the back wall
        lampTint = float3(1.1, 0.92, 0.72);
        float3 paper = lerp(float3(0.72, 0.62, 0.46), float3(0.55, 0.6, 0.58), step(0.5, frac(seed * 3.7)));
        if (t == tExit.z) {
            c = paper * (0.92 + 0.08 * step(0.5, frac(h.x * size.x * 4.0)));
            if (abs(h.x - 0.5) < 0.32 && h.y > 0.5 && h.y < 0.68) c = float3(0.25, 0.16, 0.1); // headboard
            if (abs(h.x - 0.5) < 0.3 && h.y >= 0.68) c = float3(0.92, 0.9, 0.86);               // bedding
        } else if (t == tExit.y && rd.y > 0.0) {
            c = lerp(float3(0.42, 0.12, 0.12), float3(0.18, 0.2, 0.32), step(0.6, frac(seed * 2.3)));
            if (h.z > 0.55 && abs(h.x - 0.5) < 0.3) c = float3(0.9, 0.88, 0.84);
        } else if (t == tExit.y) {
            c = float3(0.86, 0.84, 0.8);
        } else {
            c = paper * 0.9;
            if (h.y > 0.72 && h.z > 0.6) c = float3(0.3, 0.2, 0.12); // a bedside table
        }
    } else if (kind == 5.0) {   // a loft: bare brick, old timber floor, beams overhead
        lampTint = float3(1.15, 0.9, 0.62);
        if (t == tExit.z || t != tExit.y) {
            float2 b = float2(h.x * size.x * 4.0 + (t == tExit.z ? 0.0 : h.z * 6.0), h.y * size.y * 13.0);
            b.x += 0.5 * fmod(floor(b.y), 2.0);
            c = float3(0.52, 0.26, 0.18) * (0.85 + 0.25 * frac(sin(dot(floor(b), float2(12.9, 78.2))) * 43758.5));
            if (frac(b.x) < 0.06 || frac(b.y) < 0.1) c = float3(0.62, 0.6, 0.55);
        } else if (rd.y > 0.0) {
            c = float3(0.42, 0.28, 0.17) * (0.85 + 0.15 * step(0.06, frac(h.x * 5.0 * size.x)));
        } else {
            c = frac(h.z * 4.0) < 0.25 ? float3(0.22, 0.15, 0.1) : float3(0.75, 0.72, 0.66);
        }
    }
    // Light: lamps on in some rooms (more at night); daylight from the window otherwise.
    float qs = floor(seed * 4096.0 + 0.5) / 4096.0; // steady across the pane (the colour is interpolated)
    float4 wl = windowLight(frac(qs * 3.7), float2(floor(frac(qs * 517.0) * 64.0), floor(P.y / 3.6)), night, gTime);
    lit = wl.a;
    if (kind == 2.0) lit = max(lit, 0.85);     // shops keep their lights on
    else if (kind == 1.0) lit = max(lit, (1.0 - night) * 0.8); // offices lit through the working day
    float3 lamp = wl.rgb * 1.3 * lampTint;
    if (kind > 0.5) lamp *= lerp(1.0, 0.3, night); // whole rooms you can read at night, not glare
    float lampFall = 1.0 / (1.0 + 2.0 * dot(h.xz - float2(0.5, 0.4), h.xz - float2(0.5, 0.4)));
    float3 daylight = (gSkyHorizon * 0.6 + gSkyZenith * 0.4) * gAmbientIntensity * 0.55 * (1.0 - h.z * 0.6);
    float3 light = daylight + lamp * lit * lerp(0.9, 2.2, night) * lampFall;
    // Blinds pulled part-way down.
    float blind = frac(seed * 23.9) * 0.6;
    if (kind == 2.0 || kind == 3.0) blind = 0.0;
    if (kind == 4.0 && (uv.x < 0.14 || uv.x > 0.86)) {
        // Heavy hotel curtains drawn to the sides.
        float fold = 0.8 + 0.2 * sin(uv.x * 90.0);
        return lerp(float3(0.45, 0.1, 0.1), float3(0.6, 0.5, 0.3), step(0.5, frac(seed * 5.3))) * fold * (daylight * 1.2 + lamp * lit * 0.7);
    }
    if (uv.y < blind) {
        c = lerp(float3(0.82, 0.78, 0.68), float3(0.55, 0.58, 0.6), step(0.5, frac(seed * 3.3)));
        shade = 1.0;
        light = daylight * 1.4 + lamp * lit * lerp(0.6, 1.5, night) * 0.6;
    }
    return c * shade * light;
}

struct LitOut
{
    float4 color : SV_Target0;   // lit colour (HDR), without mirror reflections
#ifndef PROBE // a scene probe face has only the colour
    float4 surface : SV_Target1; // xyz: normal, w: how much reflection the composite pass adds
    float4 ambient : SV_Target2; // the part of color that is sky / bounce light (ambient occlusion darkens it)
#endif
    float4 motion : SV_Target3;  // xy: screen motion since last frame (uv units); z: 1 = inside a mouth, or an eye (TaaPS)
};

// Is this point inside a lit room? Returns the room's light (0 outside).
// Soft darkening of the ground under cars (see Renderer::groundOccluders).
float groundOcclusion(float3 rel, float3 N)
{
    float occ = 1.0;
    float up = smoothstep(0.4, 0.8, N.y); // eased in: a hard limit drew outlines round every fold it crossed
    if (up <= 0.0) return occ;
    int count = int(gIndoorInfo.z + 0.5);
    for (int k = 0; k < count; ++k) {
        float4 A = gOccluderA[k], B = gOccluderB[k];
        float h = rel.y - A.y;
        if (h < -0.4 || h > 0.6) continue;
        float2 d = rel.xz - A.xz;
        float c = cos(A.w), s = sin(A.w);
        float2 q = abs(float2(c * d.x - s * d.y, s * d.x + c * d.y)) - B.xy;
        float sd = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        float under = 1.0 - smoothstep(-0.8, 0.7, sd);
        occ *= 1.0 - B.z * up * under * (1.0 - smoothstep(0.05, 0.6, h));
    }
    return occ;
}

// Street lamps, headlights, signs... (Renderer::localLights), read from the
// clustered light grid (Renderer::LightGrid, root SRV t17): this pixel's
// cluster lists the lights that can reach it. Light rows hold float bits.

#ifdef PROBE
static const bool kNoLocalLights = true; // the grid's cells are the main camera's screen tiles
#else
static const bool kNoLocalLights = false;
#endif
// Lamps are not points: a bulb behind a lens is ~20 cm across, so a mirror-
// smooth surface shows a small disc, not a needle-bright dot. Widening the
// highlight by the lamp's size over its distance (Karis 2013, "representative
// point" sphere lights: alpha' = alpha + radius / (3 * distance)) keeps the
// energy but lowers the peak, which is what made glass and wet streets glare.
static const float kLampRadius = 0.2;

// A lamp in a room (LocalLight::kRoomLamp) lights that room only; the rest light the world outside.
static bool gInRoom = false;
static float3 gRoomLo = 0.0, gRoomHi = 0.0; // the room's box, from the point
bool lightReaches(uint li, float3 rel)
{
    if (indoorLamp(li)) return true; // a room's own ceiling lamp (only ever asked for indoors)
    float mark = asfloat(gLights[li * 3u + 1u]).w;
    bool lamp = mark < -2.1 && mark > -2.4;
    if (lamp != gInRoom) return false;
    float3 to = asfloat(gLights[li * 3u]).xyz - rel;
    return !lamp || (all(to > gRoomLo - 0.05) && all(to < gRoomHi + 0.05));
}

float3 localLightsOf(float3 rel, float2 pixel, float3 N, float3 V, float3 diffuseColor, float3 f0, float a, float NdotV, bool indoor)
{
    float3 sum = 0.0;
    if (kNoLocalLights || gLightGrid.w < 0.5)
        return sum;
    uint2 cl = lightCluster(dot(rel, gCameraForward), pixel);
    for (uint k = 0; k < cl.y; ++k) {
        float3 L;
        uint li = gridUint(cl.x + k, (uint)gLightGrid.y);
        if (indoorLamp(li) != indoor)
            continue;
        if (!lightReaches(li, rel)) continue;
        float3 radiance = lightAt(li, rel, L);
        float NdotL = dot(N, L);
        if (NdotL <= 0.0 || radiance.r + radiance.g + radiance.b <= 0.0)
            continue;
        // A tube's highlight comes from the point along it nearest the reflection:
        // a long streak on wet ground, a line of light along a car's side.
        float3 Ls = L;
        float4 P = asfloat(gLights[li * 3u]);
        if (asfloat(gLights[li * 3u + 1u].w) < -2.5)
            Ls = normalize(segmentNearRay(P.xyz, asfloat(gLights[li * 3u + 2u]).xyz, rel, reflect(-V, N)) - rel);
        float3 H = normalize(Ls + V);
        float3 F = fresnelSchlick3(f0, saturate(dot(V, H)));
        float dist = length(P.xyz - rel);
        float aL = min(a + kLampRadius / (3.0 * max(dist, 0.01)), 1.0);
        float NdotLs = saturate(dot(N, Ls));
        float3 spec = D_GGX(saturate(dot(N, H)), aL) * V_SmithGGX(NdotV, max(NdotLs, 1e-4), a) * F;
        sum += (diffuseColor / PI * (1.0 - F) * NdotL + spec * NdotLs) * radiance;
    }
    return sum;
}
float3 localLights(float3 rel, float2 pixel, float3 N, float3 V, float3 diffuseColor, float3 f0, float a, float NdotV)
{
    return localLightsOf(rel, pixel, N, V, diffuseColor, f0, a, NdotV, false);
}

// How much power the grid gives this spot (0 blacked out .. 1 normal).
float gridPower(float2 p)
{
    float power = 1.0;
    [loop] for (uint k = 0; k < 8; ++k) {
        float l = gBlackoutLevel[k >> 2][k & 3];
)HLSL" +
R"HLSL(        if (l <= 0.0) continue;
        float2 d = max(gBlackout[k].xy - p, p - gBlackout[k].zw);
        float inside = 1.0 - smoothstep(-4.0, 4.0, max(d.x, d.y));
        power = min(power, 1.0 - l * inside);
    }
    return power;
}

// Weathering (look step 10): one tileable set of masks baked in Blender
// (tools/blender/bake_grime.py): R rain streaks, G stains, B grit.
// gBounce.y is the masks' texture layer (-1 = off), gBounce.z the strength.
float3 grimeMasks(float2 uv) { return SampleL(tArm, sAniso, float3(uv, gBounce.y)).rgb; }

// Outside walls: dirt washed down in streaks, soot stains, grit, and the
// grime splashed up from the street along the bottom metre.
float wallGrime(float3 P, float across, float amount)
{
    if (gBounce.y < 0.0 || amount <= 0.0) return 0.0;
    float3 big = grimeMasks(float2(across, P.y) / 11.0);
    float3 str = grimeMasks(float2(across / 14.0, P.y / 30.0 + 0.37));
    float3 fine = grimeMasks(float2(across, P.y) / 1.9);
    float splash = P.y > -0.5 ? (1.0 - smoothstep(0.1, 1.3, P.y + big.g * 0.4)) * (0.55 + 0.45 * fine.g) : 0.0;
    // Thresholded, so most of a wall stays clean and the dirt gathers in places
    // (a uniform darkening would just be undone by auto exposure).
    float stain = smoothstep(0.42, 0.85, big.g);
    float streak = smoothstep(0.18, 0.6, str.r) * (0.35 + 0.65 * smoothstep(0.25, 0.6, big.g));
    float g = amount * (0.55 * stain + 0.9 * streak) + splash * 0.9 + smoothstep(0.4, 1.0, fine.b) * 0.3;
    return clamp(g * 2.2 * gBounce.z, 0.0, 0.9);
}

// Pavement: broad stains and grit (the decals add the oil and cracks).
float groundGrime(float3 P)
{
    if (gBounce.y < 0.0) return 0.0;
    float3 big = grimeMasks(P.xz / 13.0);
    float3 fine = grimeMasks(P.xz / 2.3 + 0.5);
    return clamp((0.5 * smoothstep(0.45, 0.9, big.g) + 0.3 * smoothstep(0.3, 1.0, fine.b)) * 1.6 * gBounce.z, 0.0, 0.6);
}

void applyGrime(inout float3 albedo, inout float roughness, float g)
{
    albedo *= lerp(float3(1.0, 1.0, 1.0), float3(0.26, 0.23, 0.19), g);
    roughness = lerp(roughness, 0.95, g * 0.35);
}


// Gemstones (GemProject G1): see gemFire in GLShaders.inl, the same here.
float3 gemHash3(float3 p)
{
    p = frac(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return frac((p.xxy + p.yxx) * p.zyx);
}
float3 gemFire(float3 Nf, float3 V, float ior, float3 keyDir, float3 facetId)
{
    float disp = clamp((ior - 1.38) * 0.045, 0.004, 0.06);
    float3 tilt = gemHash3(facetId) - 0.5;
    float3 pav = normalize(-Nf + tilt * 0.95);
    float3 col = 0.0;
    [unroll] for (int c = 0; c < 3; ++c) {
        float n = ior + (float(c) - 1.0) * disp * 3.0;
        float3 t = refract(-V, Nf, 1.0 / n);
        float3 r = reflect(t, pav);
        float3 o = refract(r, -Nf, n);
        if (dot(o, o) < 1e-4) o = reflect(r, -Nf);
        o = normalize(o);
        float key = pow(saturate(dot(o, keyDir)), 48.0) * 9.0;
        float lamps = step(0.955, gemHash3(floor(o * 7.0) + 17.0).x) * 2.2;
        float room = 0.18 + 0.25 * saturate(o.y);
        col[c] = key + lamps + room;
    }
    return col;
}



LitOut LitPS(LitVSOut i)
{
    float4 drawParams = i.params; // this instance's MeshInstance::params
    gRelDx = ddx(i.rel);
    gRelDy = ddy(i.rel);
    float localFootprint = length(fwidth(i.local)); // metres of the mesh's own frame across a pixel (car stone chips)
    float3 N = normalize(i.nrm);
    float dist = length(i.rel);
    float3 V = -i.rel / max(dist, 1e-4);
    float3 L = normalize(gSunDir);
    float3 P = i.rel + gCameraPos;
    // Horizon meshes (distant land) step aside where the detailed world is loaded.
    bool horizon = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 16u) != 0u;
    if (horizon && drawParams.x > 0.0 && dist < drawParams.x) discard;
    // A window with a real room behind it (interiors/: room code + 8): close up
    // the glass steps aside and you see the room itself.
    float windowSeed = i.rawColor.r;
    if (i.mat == MAT_WINDOW && windowSeed >= 8.0) {
        if (dist < 105.0) discard;
        windowSeed -= 8.0;
    }
    if (i.fade != 0.0) {
        // 4x4 ordered dither: the copy fading in takes the pixels under t, the one fading out the rest.
        static const float kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        uint2 q = uint2(i.svPos.xy) & 3u;
        float b = (kBayer[q.y * 4u + q.x] + 0.5) / 16.0;
        if (i.fade > 0.0 ? b >= i.fade : b < -i.fade) discard;
    }
    bool grassDraw = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 128u) != 0u;
    // Wild grass (params.w flag 128) thins out with distance instead of ending in a line.
    if (grassDraw &&
        hash12(floor(i.svPos.xy)) < smoothstep(40.0, 62.0, dist)) discard;
    // See-through glass (params.w flag 32): drawn last, blended over what is behind it.
    bool pane = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 32u) != 0u;
    float paneAlpha = 1.0;
    // Fur: the undercoat, or a shell showing only the hairs that reach its height.
    bool fur = i.mat == 27u;
    float furH = 0.0, furShade = 1.0, furTone = 1.0;
    if (fur) {
        furH = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 8192u) != 0u ? saturate(drawParams.x) : 0.0;
        // Each pixel tests a slightly different height (z = the gap between shells), so the
        // layers' edges blur into one another under temporal AA instead of showing as terraces.
        float furTest = furH > 0.0 ? max(furH + (hash12(i.svPos.xy + frac(gTime * 7.3) * 61.0) - 0.5) * 2.0 * drawParams.z, 0.001) : 0.0;
        float cov = furCoverage(i.uv, max((float)(-i.layer - 1), 0.0) * 0.001, furTest, gWetness, dist, furShade, furTone);
        if (cov < 0.5) discard;
    }

    float3 albedo = i.albedo;
    float roughness = 0.75;
    float metal = 0.0;
    float f0s = 0.04;
    float mirror = 0.0;      // 0..1: extra mirror-like reflection (glass, puddles)
    float eyeOcc = 1.0;      // an eye: how much of the sky its brow and lids leave the cornea
    float paintFlake = 0.0;  // car paint: how metallic its flake (glints in the sun, below)
    float3 emissive = 0.0;
    float texAO = 1.0;
    float3 gemBody = 0.0; // gems: body colour; zero for everything else
    float gemIor = 1.55, gemClear = 0.0, gemSun = 1.0;
    float3 gemNf = N;
    bool wall = abs(N.y) < 0.5;
    float across = abs(N.x) > 0.5 ? P.z : P.x;
    // Rain: water sits on flat ground, and darkens and smooths everything.
    float wet = gWetness * (wall ? 0.35 : 1.0);
    // Characters carry their own wetness (soaked by rain where it hits them, sweat,
    // fresh blood, a swim), in place of the street's.
    bool ownWet = i.ownWet > 0.001;
    if (ownWet) wet = saturate((i.ownWet - 0.002) / 0.998);
    else if (i.mat == MAT_INTERIOR || any(indoorLight(i.rel) > 0.0)) wet = 0.0; // the rain stays outside
    // Tattoo ink sits in the skin: lit as skin.
    bool skinLit = i.mat == MAT_SKIN || (i.mat == MAT_DECAL && ownWet);

    // --- Surface textures ---
    bool textured = i.layer >= 0 && gIndoorInfo.y > 0.5 && i.mat != MAT_TERRAIN && i.mat != MAT_ROCK;
    bool leaves = i.mat == MAT_LEAVES;
    bool strands = i.mat == MAT_STRANDS;
    float texDetail = 1.0;
    // Which way the texture's v runs across the surface (hair strands run along it).
    float3 strandT;
    {
        float3 dp1 = ddx(i.rel), dp2 = ddy(i.rel);
        float2 du1 = ddx(i.uv), du2 = ddy(i.uv);
        strandT = cross(dp2, N) * du1.y + cross(N, dp1) * du2.y;
        if (i.mat == 27u) // fur: the hair lies along u, not v
            strandT = cross(dp2, N) * du1.x + cross(N, dp1) * du2.x;
    }
    // A strand of hair (HairStrands.h): its direction came as the normal; the
    // surface is the round fibre seen side on (uv.x runs across it, -1..1).
    bool strandRibbon = i.strand > -0.5;
    float strandShade = 1.0; // how far down in the hair this strand lies (see the GL shader)
    if (strandRibbon) {
        strandT = N;
        float3 B = cross(strandT, V);
        B = dot(B, B) > 1e-10 ? normalize(B) : float3(0.0, 1.0, 0.0);
        float3 front = cross(B, strandT);
        float s = clamp(i.uv.x, -1.0, 1.0);
        N = normalize(front * sqrt(1.0 - s * s) + B * s);
        // No hair runs dead straight: each strand tilts its own way and waves a little (see the GL shader).
        float strandOwn = frac(sin(dot(i.rawColor, float3(127.1, 311.7, 74.7))) * 43758.5453);
        // A lock (groomScalp gives its strands one colour, give or take less than a 64th) shades mostly as one, each strand a little its own way.
        float lockOwn = frac(sin(dot(floor(i.rawColor * 64.0), float3(127.1, 311.7, 74.7))) * 43758.5453);
        float own = lerp(lockOwn, strandOwn, 0.35);
        strandT = normalize(strandT + front * ((own - 0.5) * 0.16 + 0.05 * sin(i.uv.y * 5.0 + own * 40.0))); // (as GL: a glint along the locks, no single bright pixels)
        // Hair shades itself: dark strands under lit ones on top, not one even grey sheet.
        strandShade = own * (0.84 + 0.16 * sin(i.uv.y * 3.0 + strandOwn * 31.0)); // (varies slowly along each strand, and from strand to strand inside a lock: a faster swing lit each short hair at the crown as its own dash) // 0 deep in, 1 on top (made a shade below)
    }
    // Skin detail (HF1): a pack's skin reads its detail layer (the next layer):
    // wrinkle normals that show only where the face bunches up (Jimenez et al.,
    // "Practical and Realistic Facial Wrinkles Animation"), blood under the skin
    // (flushed folds, pale stretched skin, effort and anger), how thin it is
    // (light through ears and nostrils) and its cavities (no shine in pores).
    bool skinDetail = textured && i.mat == MAT_SKIN && i.skinDetail.x > -5.0 && i.layer + 1 < 256;
    float skinThin = 0.0, skinCavity = 1.0, skinFold = 1.0;
    // A car cabin's trim scan, laid on in the car's own frame from three sides (see the OpenGL lit shader).
    bool carTrim = i.mat == MAT_PLAIN && abs(i.uv.y + 1.0) < 2e-3 && i.uv.x > 0.5 && i.uv.x < 11.5 &&
                   abs(i.uv.x - floor(i.uv.x + 0.5)) < 2e-3;
    bool carpetPile = carTrim && abs(i.uv.x - 4.0) < 2e-3;
    if (textured && carTrim && !carpetPile) {
        TextureLayerParams lp = gLayers[i.layer];
        float3 Lp = i.local * lp.uvScale;
        float gs = exp2(gUpscale.x); // the upscaler's mip bias, as gradients
        float3 dLx = ddx(Lp) * gs, dLy = ddy(Lp) * gs;
        // which way the surface faces, from its smooth normal (the derivatives' face normal is flat per triangle: a
        // seat's long thin strips each blended the planes their own way and read as brushed streaks, round 10)
        float3 nl = i.objNrm;
        float3 w = pow(abs(nl) / max(length(nl), 1e-12), 4.0);
        w /= max(w.x + w.y + w.z, 1e-6);
        float meanL = max(dot(SampleLevelL(tAlbedo, sLinear, float3(0.5, 0.5, i.layer), 14.0).rgb, float3(0.2126, 0.7152, 0.0722)), 0.02);
        float detail = 0.0;
        float3 arm = 0.0, Nt = 0.0;
        float nearK = 1.0 - smoothstep(0.9, 2.5, length(i.rel)); // within arm's reach the grain stands out more
        [unroll] for (int a = 0; a < 3; ++a) {
            float wa = a == 0 ? w.x : a == 1 ? w.y : w.z;
            float2 tuv = a == 0 ? Lp.zy : a == 1 ? Lp.xz : Lp.xy;
            float2 gx = a == 0 ? dLx.zy : a == 1 ? dLx.xz : dLx.xy;
            float2 gy = a == 0 ? dLy.zy : a == 1 ? dLy.xz : dLy.xy;
            float3 tc = float3(tuv, i.layer);
            detail += wa * dot(SampleGradL(tAlbedo, sAniso, tc, gx, gy).rgb, float3(0.2126, 0.7152, 0.0722));
            float2 nxy = (SampleGradL(tNormalMap, sAniso, tc, gx, gy).xy * 2.0 - 1.0) * lp.normalStrength * (1.0 + 0.5 * nearK);
            float3 tn = normalize(float3(nxy, 1.0)); // (scaled up, a unit z would clip: steep grain went flat and streaky)
            Nt += wa * perturbNormal(N, P, tuv, tn);
            arm += wa * SampleGradL(tArm, sAniso, tc, gx, gy).rgb;
        }
        albedo *= clamp(1.0 + (1.6 + 0.8 * nearK) * (detail / meanL - 1.0), 0.35, 1.8);
        N = normalize(Nt);
        if (abs(i.uv.x - 3.0) > 0.5 && abs(i.uv.x - 6.0) > 0.5) {
            // Fine creases where the hide has been sat in and bent: thin ridged lines a few centimetres long running
)HLSL" +
R"HLSL(            // every which way, in the bump and a shade darker in their folds; gone past a couple of metres.
            float cf = 1.0 - smoothstep(1.2, 2.8, length(i.rel));
            // (no direction to them: stretched noise read as brushed streaks, round 10)
            float r1_ = 1.0 - abs(2.0 * valueNoise3(i.local * 70.0) - 1.0);
            float r2_ = 1.0 - abs(2.0 * valueNoise3(i.local * 125.0 + 7.3) - 1.0);
            float cr = max(pow(r1_, 10.0), pow(r2_, 12.0)) * smoothstep(0.55, 0.85, valueNoise3(i.local * 5.0));
            // and the hide's own pebble, round and even, a millimetre across, within arm's reach
            float pebL = 1.0 - abs(2.0 * valueNoise3(i.local * 1100.0) - 1.0);
            float hc = cr * 0.00022 * cf + pebL * 0.00005 * nearK;
            float3 cpx = ddx(P), cpy = ddy(P);
            float3 q1 = cross(cpy, N), q2 = cross(N, cpx);
            float cdet = dot(cpx, q1);
            if (abs(cdet) > 1e-14)
                N = normalize(abs(cdet) * N - sign(cdet) * (ddx(hc) * q1 + ddy(hc) * q2));
            albedo *= 1.0 - 0.08 * cr * cf;
        }
        texAO = lerp(1.0, arm.r, 0.8);
        roughness = (saturate(arm.g * lp.roughness)) * (0.80 + 0.32 * valueNoise3(i.local * 4.0)); // rubbed a little shinier in patches
        // hand polish: the code's fraction (0-0.0018) says how much hands have worn it there (a wheel's rim at ten to two):
        // smoother, a touch darker, shinier
        float handWear = clamp((i.uv.x - floor(i.uv.x + 0.5)) / 0.0018, 0.0, 1.0);
        roughness *= 1.0 - 0.6 * handWear;
        albedo *= 1.0 - 0.18 * handWear;
        metal = 0.0;
        textured = false; // done here
    } else if (carpetPile) {
        // Car carpet: a dense, even cut pile (see the OpenGL lit shader).
        float fade = 1.0 - smoothstep(0.8, 2.5, length(i.rel));
        float tuft = valueNoise3(i.local * 650.0) * 0.6 + valueNoise3(i.local * 1500.0) * 0.4;
        float nap = valueNoise3(i.local * 11.0) * 0.6 + valueNoise3(i.local * 37.0) * 0.4;
        float h = tuft * 0.00025 * fade;
        float3 dpx = ddx(P), dpy = ddy(P);
        float3 r1 = cross(dpy, N), r2 = cross(N, dpx);
        float det = dot(dpx, r1);
        float3 g = sign(det) * (ddx(h) * r1 + ddy(h) * r2);
        if (abs(det) > 1e-14)
            N = normalize(abs(det) * N - g);
        float graze = 1.0 - saturate(abs(dot(N, normalize(-i.rel))));
        albedo *= (0.95 + 0.10 * (nap - 0.5)) * (1.0 + 0.08 * (tuft - 0.5) * fade) * (1.0 + 0.30 * graze * graze);
        roughness = 0.97;
        metal = 0.0;
        texAO = 0.92 + 0.08 * tuft;
    } else if (carTrim && abs(i.uv.x - 7.0) < 2e-3) {
        // Hard moulded plastic: a fine stipple bump, matt with a faint uneven sheen, gone past a couple of metres.
        float fade = 1.0 - smoothstep(1.2, 3.0, length(i.rel));
        float h = (valueNoise3(i.local * 900.0) * 0.7 + valueNoise3(i.local * 260.0) * 0.3) * 0.00012 * fade;
        float3 dpx = ddx(P), dpy = ddy(P);
        float3 r1 = cross(dpy, N), r2 = cross(N, dpx);
        float det = dot(dpx, r1);
        float3 g = sign(det) * (ddx(h) * r1 + ddy(h) * r2);
        if (abs(det) > 1e-14)
            N = normalize(abs(det) * N - g);
        roughness = 0.62 + 0.1 * valueNoise3(i.local * 31.0);
            // scuffed by shoes low down (kick panels, sills, seat bases): paler, smoother scrapes
        float scuff = smoothstep(0.50, 0.30, i.local.y) * smoothstep(0.55, 0.85, valueNoise3(i.local * float3(26.0, 7.0, 26.0)) * 0.7 + valueNoise3(i.local * 140.0) * 0.3);
        albedo *= 1.0 + 0.45 * scuff;
        roughness -= 0.2 * scuff;
        // a little dust settled on the ledges that face up (the console's flats, the dash's lower shelf), thicker in
        // drifts, never on the panels that face the seats
        float dustUp = smoothstep(0.55, 0.92, normalize(i.objNrm).y);
        float dust = dustUp * (0.15 + 0.6 * smoothstep(0.45, 0.80, valueNoise3(i.local * 9.0)));
        albedo = lerp(albedo, float3(0.20, 0.19, 0.17), 0.35 * dust);
        roughness = lerp(roughness, 0.92, 0.5 * dust);
    } else if (carTrim && abs(i.uv.x - 8.0) < 2e-3) {
        // Soft-touch (padded dash tops, knee pads, door tops): a pebbled grain half a millimetre across, like a
        // moulded skin over foam, a softer sheen than hard plastic that varies a little across the panel; the grain
        // fades out past a couple of metres (no shimmer at road distance).
        float fade = 1.0 - smoothstep(1.0, 2.6, length(i.rel));
        float pa = valueNoise3(i.local * 1400.0), pb = valueNoise3(i.local * 420.0);
        float peb = 1.0 - abs(2.0 * pa - 1.0);
        float h = (peb * 0.65 + pb * 0.35) * 0.00009 * fade;
        float3 dpx = ddx(P), dpy = ddy(P);
        float3 r1 = cross(dpy, N), r2 = cross(N, dpx);
        float det = dot(dpx, r1);
        float3 g = sign(det) * (ddx(h) * r1 + ddy(h) * r2);
        if (abs(det) > 1e-14)
            N = normalize(abs(det) * N - g);
        albedo *= 1.0 + 0.05 * (pb - 0.5) * fade;
        roughness = 0.74 + 0.08 * valueNoise3(i.local * 23.0);
        metal = 0.0;
    } else if (carTrim && abs(i.uv.x - 9.0) < 2e-3) {
        // Brushed aluminium trim (dash and door strips, pedal faces, spokes): fine lines along the car's width,
        // their light and dark streaks in the colour and the shine; the lines blend into an even satin once they
        // get finer than a pixel.
        float fine = 1.0 - smoothstep(0.25, 1.0, length(fwidth(i.local)) * 1800.0);
        float st = valueNoise3(i.local * float3(7.0, 1800.0, 1800.0)) * 0.6 + valueNoise3(i.local * float3(2.0, 520.0, 520.0)) * 0.4;
        albedo *= 1.0 + 0.16 * (st - 0.5) * fine;
        roughness = 0.30 + 0.10 * (st - 0.5) * fine;
        metal = 1.0;
    } else if (carTrim && abs(i.uv.x - 10.0) < 2e-3) {
        // Perforated speaker grille: round holes 1.2 mm across on a 2 mm grid, laid on the plane the grille faces,
        // dark inside; they blend into an even grey once they get finer than a pixel.
        float3 an = abs(cross(ddx(i.local), ddy(i.local))); // which way it faces in the car's own frame
        float2 g2 = an.x > an.y && an.x > an.z ? i.local.zy : an.y > an.z ? i.local.xz : i.local.xy;
        float2 cell = frac(g2 * 500.0) - 0.5;
        float px = length(fwidth(g2)) * 500.0;
        float hole = (1.0 - smoothstep(0.30 - px, 0.30 + px, length(cell))) * (1.0 - smoothstep(0.3, 0.9, px));
        albedo *= lerp(1.0 - 0.25 * smoothstep(0.3, 0.9, px), 0.15, hole);
        roughness = 0.6;
        metal = 0.0;
    } else if (carTrim && abs(i.uv.x - 11.0) < 2e-3) {
        // Carbon fibre in its clear coat: a 2x2 twill of 3 mm tows (see the OpenGL lit shader).
        float3 an = abs(normalize(i.objNrm));
        float2 g2 = (an.x > an.y && an.x > an.z ? i.local.zy : an.y > an.z ? i.local.xz : i.local.xy) / 0.003;
        float2 cell = floor(g2), f = frac(g2);
        bool warp = fmod(cell.x + cell.y + 4096.0, 4.0) < 2.0;
        float crown = sin(3.14159 * (warp ? f.y : f.x));
        float px = length(fwidth(g2));
        // Which way the warp's fibres run on screen: a tow along the view shines, across it stays dark (the flip).
        float3 cp1 = ddx(P), cp2 = ddy(P);
        float2 cg1 = ddx(g2), cg2 = ddy(g2);
        float3 Tw = cross(cp2, N) * cg1.x + cross(N, cp1) * cg2.x;
        float3 Vp = V - N * dot(V, N);
        float along = dot(Tw, Tw) > 1e-20 && dot(Vp, Vp) > 1e-8 ? abs(dot(normalize(Tw), normalize(Vp))) : 0.5;
        float lit = warp ? along : 1.0 - along;
        float weave = lerp(0.42, 1.0, lit) * (0.55 + 0.45 * crown);
        weave = lerp(weave, 0.62, smoothstep(0.6, 1.4, px));
        albedo *= 0.45 + 0.9 * weave;
        roughness = lerp(0.06, 0.14, 1.0 - crown);
        metal = 0.0;
    }
    if (textured) {
        TextureLayerParams lp = gLayers[i.layer];
        float2 tuv = i.uv * lp.uvScale;
        // Leaf, needle and grass cards: the cut-out is read first, and the gaps (about half of
        // every card) are dropped before their colour and normal are read (see the GL shader).
        // The slopes are taken before the cut (times the upscaler's mip bias, as SampleBias
        // would apply it), so the reads after it pick the same mip and the normal the same tilt.
        // A spare layer (from gBounce.w on: the hand-built furniture's) is read from the spare arrays.
        float2 tdx = ddx(tuv), tdy = ddy(tuv);
        float3 pdx = ddx(P), pdy = ddy(P);
        float gs = exp2(gUpscale.x);
        float3 tc = float3(tuv, i.layer);
        float3 a, arm; // a: BC1 sRGB, already linear here
        float2 nxy;
        [branch] if (i.layer >= int(gBounce.w)) {
            float3 sc = float3(tuv, i.layer - int(gBounce.w));
            arm = tSpareArm.SampleBias(sAniso, sc, gUpscale.x).rgb;
            if (leaves && arm.r < 0.5) discard;
            a = tSpareAlbedo.SampleGrad(sAniso, sc, tdx * gs, tdy * gs).rgb;
            nxy = tSpareNormal.SampleGrad(sAniso, sc, tdx * gs, tdy * gs).xy * 2.0 - 1.0;
        } else {
            arm = SampleBiasL(tArm, sAniso, tc, gUpscale.x).rgb;
            if (leaves && arm.r < 0.5) discard;
            a = SampleGradL(tAlbedo, sAniso, tc, tdx * gs, tdy * gs).rgb;
            nxy = SampleGradL(tNormalMap, sAniso, tc, tdx * gs, tdy * gs).xy * 2.0 - 1.0;
        }
        albedo *= a;
        nxy *= lp.normalStrength;
        if (skinDetail) {
            float3 dc = float3(tuv, i.layer + 1);
            float3 dm = SampleBiasL(tAlbedo, sAniso, dc, gUpscale.x).rgb; // r blood, g thin, b cavity (stored gamma-encoded: reads back linear)
            float2 wn = SampleBiasL(tNormalMap, sAniso, dc, gUpscale.x).xy * 2.0 - 1.0;
            float strain = i.skinDetail.x;
            float crease = smoothstep(0.03, 0.45, strain);
            float smooth_ = saturate(-strain);
            nxy = nxy * (1.0 - 0.45 * smooth_) + wn * crease; // stretched skin: pores and lines pulled flatter
            float vasc = dm.r;
            float flushed = vasc * saturate(0.15 * max(strain, 0.0) + 0.65 * i.skinDetail.y);
            float pale = vasc * smooth_ * 0.7;
            albedo *= lerp(float3(1.0, 1.0, 1.0), float3(1.10, 0.90, 0.91), flushed);  // haemoglobin: more red, less green and blue
            albedo *= lerp(float3(1.0, 1.0, 1.0), float3(0.97, 1.02, 1.03) * 1.05, pale); // blood pushed out: lighter, less red
            skinThin = dm.g;
            float fold = SampleBiasL(tArm, sAniso, dc, gUpscale.x).r; // detail ARM red: 1 open skin, 0 deepest part of a fold
            skinFold = lerp(1.0, fold, 0.35 * crease); // a fold shades its own crease (grey: ambient only, see ao3)
            skinCavity = lerp(1.0, dm.b, 0.85) * (1.0 - 0.5 * crease * (1.0 - dm.b)) * skinFold;
        }
        float3 tn = float3(nxy, sqrt(saturate(1.0 - dot(nxy, nxy))));
        N = perturbNormalD(N, pdx, pdy, tdx, tdy, tn);
        texAO = lerp(1.0, arm.r, 0.8);
        roughness = saturate(arm.g * lp.roughness);
        metal = saturate(arm.b * lp.metalness);
        if (leaves || strands) {
            // The gaps between the leaves (or strands). Hair (cards, lashes,
            // brows): an anti-aliased alpha test (Golus 2017). Coverage is
            // boosted as the texture shrinks (else thin strands vanish in the
            // mips), then sharpened to a one-pixel edge, and only that edge is
            // dithered (temporal AA blends it). The old wide dither band broke
            // thin lashes and brow hairs into speckles up close.
            if (strands) {
                float tw, th, tl;
                tArm.GetDimensions(tw, th, tl);
                float2 du = ddx(tuv) * float2(tw, th), dv = ddy(tuv) * float2(tw, th);
                float lod = max(0.5 * log2(max(max(dot(du, du), dot(dv, dv)), 1e-8)), 0.0);
                // A lash or brow hair is narrower than a pixel up close: thicken each
                // strand with its own blurred coverage (a mip up), so
                // the row reads as hairs in a soft band rather than scattered dots.
                float soft = i.layer >= int(gBounce.w)
                                 ? tSpareArm.SampleBias(sAniso, float3(tuv, i.layer - int(gBounce.w)), gUpscale.x + 1.0).r
                                 : SampleBiasL(tArm, sAniso, tc, gUpscale.x + 1.0).r;
                float a = max(arm.r, soft * 1.15) * (1.0 + 0.25 * lod);
                float cov = saturate((a - 0.5) / max(fwidth(a), 1e-4) + 0.5);
                if (cov <= 0.02 + 0.96 * hash12(i.svPos.xy + frac(gTime * 13.7) * 97.0)) discard;
            }
            texAO = 1.0;
        }
        if (i.mat == MAT_DECAL) {
)HLSL" +
R"HLSL(            // Soft edges: dithered against how much shows (temporal AA smooths it), fading far off.
            float show = arm.r * (1.0 - smoothstep(80.0, 120.0, length(i.rel)));
            // Filled in (snow tracks): the whole part of u, 0..15 sixteenths (the atlas wraps).
            show *= 1.0 - saturate(floor(i.uv.x) / 16.0);
            if (show <= hash12(i.svPos.xy + frac(gTime * 13.7) * 97.0) * 0.98 + 0.01) discard;
            texAO = 1.0;
        }
    }

    if (i.mat == MAT_FACADE && wall) {
        // Each building its own rhythm (picked from its colour): storey height,
        // bay width, and punched, tall or ribbon windows.
        float sty = hash12(floor(i.rawColor.rg * 255.0 + 0.5) + floor(i.rawColor.b * 255.0 + 0.5) * 0.37);
        float floorH = lerp(3.2, 4.0, frac(sty * 7.13));
        float bayW = frac(sty * 3.71) < 0.3 ? 1.7 : lerp(2.6, 3.8, frac(sty * 11.3));
        float wx0 = 0.14, wx1 = 0.86, wy0 = 0.24, wy1 = 0.88;
        if (sty > 0.78) { wx0 = 0.02; wx1 = 0.98; wy0 = 0.3; wy1 = 0.82; }      // ribbon windows
        else if (sty < 0.25) { wx0 = 0.2; wx1 = 0.8; wy0 = 0.14; wy1 = 0.92; } // tall, narrow
        float2 cell = float2(across / bayW, P.y / floorH);
        float2 f = frac(cell);
        float2 id = floor(cell);
        bool storefront = P.y < 4.2;
        bool window = storefront
            ? (f.x > 0.06 && f.x < 0.94 && P.y > 0.55 && P.y < 3.5)
            : (f.x > wx0 && f.x < wx1 && f.y > wy0 && f.y < wy1);
        if (!storefront && f.y < 0.05) albedo *= 0.72;
        float3 wallColor = textured ? albedo : albedo * (0.92 + 0.16 * valueNoise(float2(across, P.y) * 1.7));
        {
            // Each building weathered its own amount; dirt runs down from every sill.
            float g = wallGrime(P, across, lerp(0.3, 1.0, frac(sty * 5.71)));
            if (!storefront && gBounce.y >= 0.0) {
                float under = smoothstep(wx0 - 0.02, wx0 + 0.06, f.x) * (1.0 - smoothstep(wx1 - 0.06, wx1 + 0.02, f.x));
                float drip = grimeMasks(float2(across / 6.0, P.y / 12.0 + 0.11)).r;
                g = max(g, under * step(f.y, wy0) * (f.y / max(wy0, 0.01)) * drip * 1.1 * gBounce.z);
            }
            applyGrime(wallColor, roughness, g);
        }
        float rnd = hash12(id + float2(N.x * 7.0, N.z * 13.0));
        float3 glassColor = lerp(float3(0.025, 0.035, 0.05), float3(0.07, 0.06, 0.05), rnd);
        float2 fw = fwidth(cell);
        float detail = 1.0 - smoothstep(0.25, 0.6, max(fw.x, fw.y));
        // The glass sits 22 cm back in the wall: seen at an angle, each opening
        // shows its reveal (lit by the sun as its own little surface), with a
        // stone sill below, a mullion down the middle and some blinds drawn.
        bool glass = window;
        if (!storefront && window && detail > 0.01) {
            float3 T = abs(N.x) > 0.5 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
            float vn = max(abs(dot(V, N)), 0.25);
            float2 g = f - float2(dot(V, T) / bayW, V.y / floorH) * (0.22 / vn);
            glass = g.x > wx0 && g.x < wx1 && g.y > wy0 && g.y < wy1;
            if (!glass && detail > 0.5) {
                float3 Nr = g.x <= wx0 ? T : (g.x >= wx1 ? -T : (g.y <= wy0 ? float3(0.0, 1.0, 0.0) : float3(0.0, -1.0, 0.0)));
                N = Nr;
                wallColor *= 0.85;
            } else if (glass) {
                float blinds = step(0.55, frac(rnd * 91.7)) * frac(rnd * 53.3) * 0.64;
                if (g.y > wy1 - (wy1 - wy0) * blinds)
                    glassColor = float3(0.42, 0.40, 0.37) * (0.8 + 0.4 * frac(rnd * 17.1));
                if (abs(g.x - 0.5) < 0.012)
                    glassColor = float3(0.06, 0.06, 0.06);
            }
        }
        if (!storefront && !window && f.y > wy0 - 0.05 && f.y <= wy0 && f.x > wx0 - 0.03 && f.x < wx1 + 0.03)
            wallColor = lerp(wallColor, float3(0.62, 0.6, 0.55), 0.6 * detail); // the sill
        // Past where single windows hold, the openings' real share of each pixel (rows and floors
        // stay as stripes while they're a couple of pixels apart), never a flat 35% wash.
        float cover = storefront ? 0.6 : pulseCover(cell.x, fw.x, wx0, wx1) * pulseCover(cell.y, fw.y, wy0, wy1);
        float w = lerp(cover, glass ? 1.0 : 0.0, detail);
        albedo = lerp(wallColor, glassColor, w);
        roughness = lerp(textured ? roughness : 0.85, 0.06, w);
        metal *= 1.0 - w;
        mirror = w * (0.2 + 0.35 * frac(rnd * 7.31)); // some panes catch the sky, some show the room
        // Lights on inside: a few by day, most at night, warm or cool.
        float4 wl = windowLight(sty + round(N.x) * 0.37 + round(N.z) * 0.73, id, gNightLights, gTime);
        float3 lamp = wl.rgb;
        if (storefront) lamp = window ? float3(1.0, 0.78, 0.55) * lerp(0.15, 1.0, gNightLights) : float3(0.0, 0.0, 0.0);
        else lamp *= lerp(cover, window ? 1.0 : 0.0, detail); // far away: lit by how much of the pixel is window
        emissive = lamp * lerp(0.05, 0.45, gNightLights);
        emissive += float3(1.0, 0.8, 0.6) * w * (1.0 - detail) * gNightLights * 0.1; // far away: the average glow
    } else if (i.mat == MAT_WINDOW) {
        // Real glass with a room behind it. The vertex colour holds
        // (room seed, pane width / 4 m, pane height / 4 m).
        float lit;
        float3 room = fakeRoom(P, V, N, i.uv, windowSeed, max(i.rawColor.gb * 4.0, 0.2), gNightLights, lit);
        albedo = float3(0.02, 0.025, 0.03);
        roughness = 0.04;
        mirror = 0.85;
        emissive = room * (1.0 - fresnelSchlick(0.04, saturate(dot(N, V))) * 0.6);
        textured = false;
    } else if (i.mat == MAT_GLASS && wall && !pane) {
        // Curtain wall: mullions every 1.6 m, transoms every floor (3.4 m). Each pixel
        // takes the frame's real share of it (box-filtered, see pulseCover), so far
        // towers don't break the frame lines into a grid of dots (12-25 PC stills).
        float2 gc = float2(across / 1.6, P.y / 3.4);
        float2 fw = fwidth(gc);
        float cx = pulseCover(gc.x, fw.x, 0.0, 0.05), cy = pulseCover(gc.y, fw.y, 0.0, 0.04);
        float frame = 1.0 - (1.0 - cx) * (1.0 - cy);
        albedo = lerp(i.albedo * 0.25, float3(0.12, 0.12, 0.12), frame);
        roughness = lerp(0.03, 0.4, frame);
        mirror = 1.0 - frame;
        float tower = hash12(floor(i.albedo.rg * 255.0 + 0.5) + round(N.xz) * 5.0) * 0.068 + 0.119; // x 5.31 lands in (0.63, 0.99): glass towers are offices
        float2 lc = float2(across / 4.8, P.y / 3.4);
        float4 wl = windowLight(tower, floor(lc), gNightLights, gTime);
        // Offices smaller than a pixel: their average glow (windowLight's odds of a lit
        // office, its mean brightness and colour) instead of one office's, picked at random.
        float2 lfw = fwidth(lc);
        float tiny = smoothstep(0.5, 1.5, max(lfw.x, lfw.y));
        float occ = lerp(0.75, 0.32, gNightLights) * lerp(0.7, 1.3, frac(tower * 9.73)) * 0.9 + 0.06 * step(0.5, gNightLights);
        float3 avgLit = min(occ, 1.0) * 0.675 * float3(0.88, 0.90, 0.92);
        emissive = lerp(wl.rgb, avgLit, tiny) * gNightLights * 0.2 * (1.0 - frame);
    } else if (i.mat == MAT_SIGN) {
        // Shop signs: printed, and lit from inside after dark.
        emissive = albedo * lerp(0.3, 2.4, gNightLights);
        roughness = 0.3;
    } else if (i.mat == MAT_WATER && (drawFlags(drawParams) & 16384u) != 0u) {
        // Flood water (storm damage SD4): shallow, brown with silt and running. Colour r
        // = silt (0 clear .. 1 thick brown), g = depth (m, to 1); uv = the flow (m/s).
        float silt = saturate(i.rawColor.r);
        float deep = saturate(i.rawColor.g);
        float2 flow = i.uv;
        float spd = length(flow);
        float fade = 1.0 / (1.0 + dist * 0.012);
        // Ripples carried along by the current: two copies a half cycle apart, each
        // dragged downstream and faded out before it has gone far (a flow map).
        float ph1 = frac(gTime * 0.35), ph2 = frac(gTime * 0.35 + 0.5);
        float w1 = 1.0 - abs(ph1 * 2.0 - 1.0);
        float2 g1 = waveGrad(P.xz * 0.8 - flow * ph1 * 2.2);
        float2 g2 = waveGrad(P.xz * 0.8 - flow * ph2 * 2.2 + 13.7);
        float2 g = lerp(g2, g1, w1) * (0.06 + 0.22 * min(spd, 2.5)) +
                   waveGrad(P.xz * 0.21 + float2(gTime * 0.04, -gTime * 0.03)) * 0.05;
        // Standing waves and boils where it runs fast and deep.
        g += waveGrad(P.xz * 2.3 - flow * gTime * 0.6) * 0.12 * smoothstep(1.0, 3.0, spd) * fade;
        N = normalize(float3(-g.x * fade, 1.0, -g.y * fade));
        // Floodwater is opaque with what it carries: a few cm reads dark (the wet road under
        // a skin of silt), from ~25 cm it's the khaki-brown of a river in spate.
        float3 mud = lerp(float3(0.085, 0.075, 0.055), float3(0.230, 0.170, 0.095), silt);
        albedo = lerp(float3(0.040, 0.037, 0.032), mud, smoothstep(0.03, 0.25, deep));
        // Foam and scum in streaks along the current (stretched with it), denser in fast water.
        float2 dir = spd > 0.05 ? flow / spd : float2(1.0, 0.0);
        float2 fq = float2(dot(P.xz, dir) - gTime * spd * 0.9, dot(P.xz, float2(-dir.y, dir.x)));
        float streak = valueNoise(float2(fq.x * 0.35, fq.y * 2.6)) * 0.65 + valueNoise(fq * float2(1.3, 6.0)) * 0.35;
        float foam = smoothstep(0.62, 0.82, streak) * smoothstep(0.5, 2.2, spd) * (0.4 + 0.6 * silt);
        albedo = lerp(albedo, float3(0.42, 0.38, 0.31), foam * 0.8);
        roughness = lerp(0.03 + 0.04 * min(spd, 2.0), 0.6, foam);
        metal = 0.0;
        f0s = 0.02;
        mirror = 0.45 * (1.0 - foam); // muddy water: the sky's glare at a low angle, not a lake's mirror
        textured = false;
    } else if (i.mat == MAT_NEON) {
        // A neon tube (redline/Neon.h): the gas glows through the glass. Off, clear glass
        // (neon, argon) shows clear and a phosphor coat shows its chalky white; the
        // blockout paint on the jumps between letters is black, with a few pinholes.
        float code = i.uv.x;
        bool paintedRun = fmod(floor(code / 8.0), 2.0) > 0.5;
        bool coated = code >= 16.0;
        float widen = saturate(frac(i.uv.y) / 0.999);
        float lvl = neonLevel(code, floor(i.uv.y), gTime) * saturate(drawParams.x) * widen;
        float3 glow = max(i.rawColor, 0.0);
        float peak = max(max(glow.r, glow.g), max(glow.b, 1e-3));
        float facing = saturate(dot(N, V));
        textured = false;
        if (paintedRun) {
            albedo = float3(0.018, 0.018, 0.02);
            roughness = 0.5;
            emissive = glow * lvl * 0.08;
        } else {
            albedo = coated ? lerp(float3(0.12, 0.12, 0.115), glow / peak * 0.25, 0.2) : float3(0.03, 0.03, 0.035);
            roughness = 0.06;
            mirror = coated ? 0.12 : 0.5;
            // The glowing column fills a clear tube's middle (softer toward the glass
            // edges); a phosphor coat glows more evenly. The brightest part of the core
            // runs toward white, as the eye (and a camera) sees a bright neon tube.
            float profile = coated ? 0.8 + 0.3 * facing : 0.4 + 0.9 * facing * facing;
            emissive = (glow * profile + peak * 0.15 * pow(facing, 8.0)) * 4.0 * lvl;
        }
    } else if (i.mat == MAT_WATER) {
        // The flat far water gives way to the moving wave patch round the camera
        // (troughs reach below the still level now the waves are real size).
        if (gWaveInfo.w > 0.5 && (((uint)(max(drawParams.w, 0.0) + 0.5)) & 512u) == 0u && P.y < -0.9 &&
            length(i.rel.xz) < 250.0)
            discard;
        // Three sets of moving ripples, calmer in the distance (where they would shimmer).
        float fade = 1.0 / (1.0 + dist * 0.006);
        float2 q = P.xz;
        float2 g = waveGrad(q * 0.045 + float2(gTime * 0.021, gTime * 0.013)) * 0.9
)HLSL" +
R"HLSL(                 + waveGrad(q * 0.16 + float2(-gTime * 0.05, gTime * 0.034)) * 0.45
                 + waveGrad(q * 0.55 + float2(gTime * 0.09, -gTime * 0.07)) * 0.25 * fade;
        float3 ripple = float3(-g.x * (0.08 + 0.3 * fade), 1.0, -g.y * (0.08 + 0.3 * fade));
        // The wind's waves underneath (look step 13), the ripples riding on them.
        float3 wn;
        float crest, wake;
        lakeWaves(P.xz, gTime, 1.0 - smoothstep(60.0, 200.0, dist), wn, crest, wake);
        float waveFade = 1.0 - smoothstep(300.0, 1500.0, dist);
        wn = normalize(lerp(float3(0.0, 1.0, 0.0), wn, waveFade));
        N = normalize(wn + float3(ripple.x, 0.0, ripple.z));
        // Rough water is churned full of bubbles and silt: lighter, greener.
        albedo = lerp(float3(0.010, 0.030, 0.040), float3(0.030, 0.055, 0.050), gWaveLook.y);
        roughness = 0.05 + 0.1 * gWaveLook.y;
        metal = 0.0;
        f0s = 0.02;
        mirror = 1.0;
        // Whitecaps (water milestone 1): cover from the wind over the water (Monahan's law),
        // on the crests where the surface bunches up, broken up.
        float cover = gWaveLook.x;
        float top = 1.0 - clamp(cover * 3.0, 0.0, 0.55);
        float foam = smoothstep(top - 0.05, top + 0.2, crest) * min(cover * 25.0, 1.0) * waveFade *
                     smoothstep(0.45, 0.75, valueNoise(P.xz * 0.35 + float2(gTime * 0.2, -gTime * 0.15)));
        // A boat's wake: white churned water along its track, breaking up as it spreads.
        // Dense white right behind the hull; further back it thins to a lace of streaks and
        // patches (two scales of noise, stretched a little along the drift) before it's gone.
        float lace = 0.6 * valueNoise(P.xz * 0.55 + float2(gTime * 0.3, -gTime * 0.2)) +
                     0.4 * valueNoise(P.xz * float2(2.1, 1.6) + float2(-gTime * 0.25, gTime * 0.35));
        float churn = clamp(wake, 0.0, 1.0);
        foam = max(foam, smoothstep(1.1 - 0.75 * churn, 1.3 - 0.75 * churn, lace + 0.1 * churn) * (0.5 + 0.4 * churn) * waveFade);
        albedo = lerp(albedo, float3(0.75, 0.78, 0.78), foam);
        roughness = lerp(roughness, 0.7, foam);
        mirror *= 1.0 - foam;
        wet = 0.0;
        // Seasons S12: the St. Patrick's green river. The parade Saturday morning
        // a few boats churn vegetable dye into the main stem and it turns an
        // opaque emerald, brightest that afternoon, swirled where the dye mixes,
        // paling over the next day as the river carries it out to the lake.
        if (gGreenRiver.x > 0.001) {
            float2 sa = gGreenSeg.xy, sb = gGreenSeg.zw;
            float2 sd = sb - sa;
            float st = clamp(dot(P.xz - sa, sd) / max(dot(sd, sd), 1.0), 0.0, 1.0);
            float sdist = length(P.xz - (sa + sd * st));
            float swirl = valueNoise(P.xz * 0.06 + float2(gTime * 0.01, 0.0)) * 0.6 + valueNoise(P.xz * 0.25 - float2(gTime * 0.03, 0.0)) * 0.4;
            float dye = gGreenRiver.x * (1.0 - smoothstep(gGreenRiver.y - 6.0, gGreenRiver.y + 4.0, sdist)) *
                        smoothstep(0.0, 0.08, st) * smoothstep(0.0, 0.08, 1.0 - st) * (0.75 + 0.35 * swirl);
            dye = clamp(dye, 0.0, 1.0);
            albedo = lerp(albedo, lerp(float3(0.012, 0.19, 0.03), float3(0.035, 0.32, 0.06), swirl), dye);
            mirror *= 1.0 - 0.45 * dye;
        }
        textured = false;
    } else if (i.mat == MAT_ICE) {
        // Ice on the water (winter S5): as the OpenGL shader. Clear "black" ice
        // with frozen bubbles and white crack planes, mottled white ice, snow
        // drifted in wind streaks, thawing ice grey and pooled.
        float snowC = saturate(i.rawColor.r);
        float whiteC = saturate(i.rawColor.g);
        float rotC = saturate(i.rawColor.b);
        float thick = max(i.uv.x, 0.0);
        float nearF = 1.0 - smoothstep(40.0, 260.0, dist);
        float2 q = P.xz;
        float3 clearIce = lerp(float3(0.010, 0.018, 0.022), float3(0.030, 0.052, 0.060), smoothstep(0.015, 0.2, thick));
        float mott = valueNoise(q * 0.6) * 0.6 + valueNoise(q * 2.9) * 0.4;
        float3 whiteIce = lerp(float3(0.40, 0.44, 0.46), float3(0.63, 0.67, 0.69), mott);
        albedo = lerp(clearIce, whiteIce, whiteC);
        roughness = lerp(0.05, 0.42, whiteC);
        mirror = lerp(0.55, 0.04, whiteC);
        f0s = 0.02;
        if (dist < 35.0) {
            // Round specks in drifting clusters (the gas came out of the water in streams).
            float2 bc = floor(q * 14.0);
            float2 bp = (bc + float2(hash12(bc), hash12(bc + 5.1)) * 0.8 + 0.1) / 14.0;
            float br = 0.006 + 0.012 * hash12(bc + 9.7);
            float cluster = smoothstep(0.5, 0.8, valueNoise(q * 0.35) * 0.7 + valueNoise(q * 2.0) * 0.3);
            float b = (1.0 - smoothstep(br * 0.6, br, length(q - bp))) * step(0.55, hash12(bc + 3.3)) * cluster;
            albedo = lerp(albedo, float3(0.6, 0.65, 0.67), b * (1.0 - whiteC) * (1.0 - smoothstep(15.0, 35.0, dist)) * 0.85);
        }
        // Cracks wander (warped), come and go along their length, and fade into the distance.
        float2 qw = q + (float2(valueNoise(q * 0.07), valueNoise(q * 0.07 + 31.0)) - 0.5) * 9.0 +
                  (float2(valueNoise(q * 0.6 + 3.0), valueNoise(q * 0.6 + 17.0)) - 0.5) * 0.8;
        float c1 = iceCrack(qw, 31.0), c2 = iceCrack(qw + 7.7, 6.5);
        float crack = (1.0 - smoothstep(0.015, 0.05 + 0.0015 * dist, c1)) * smoothstep(0.3, 0.55, valueNoise(q * 0.05 + 11.0)) *
                          (1.0 - smoothstep(150.0, 700.0, dist)) +
                      (1.0 - smoothstep(0.006, 0.02, c2)) * smoothstep(0.45, 0.7, valueNoise(q * 0.2 + 5.0)) * nearF * 0.6;
        crack = saturate(crack) * (1.0 - 0.7 * whiteC);
        albedo = lerp(albedo, float3(0.62, 0.68, 0.70), crack * 0.75);
        roughness = lerp(roughness, 0.3, crack);
        // Drifts are long along the wind but ragged: warp the field so no two run parallel,
        // and soften their edges with distance (else they comb into stripes from the air).
        float2 qs = q + (float2(valueNoise(q * 0.013 + 41.0), valueNoise(q * 0.013 + 87.0)) - 0.5) * 70.0;
        float streak = valueNoise(float2(qs.x * 0.022, qs.y * 0.07)) * 0.45 + valueNoise(qs * 0.04) * 0.35 +
                       valueNoise(q * 0.5) * 0.2;
        float soft = 0.1 + min(0.0008 * dist, 0.3);
        float snowMask = smoothstep(0.52 - soft, 0.52 + soft, snowC * 0.85 + (streak - 0.5) * 0.75 + 0.18);
        float glint = step(0.986, hash12(floor(q * 160.0) + floor(dot(V, float3(13.1, 7.7, 3.3)) * 3.0)));
        float3 snowCol = float3(0.86, 0.88, 0.92) * (0.93 + 0.07 * valueNoise(q * 4.1));
        albedo = lerp(albedo, snowCol, snowMask);
        roughness = lerp(roughness, lerp(0.75, 0.2, glint), snowMask);
        mirror *= 1.0 - snowMask;
        f0s = lerp(f0s, 0.02 + 0.4 * glint, snowMask);
        // Wind-packed snow lies in low ripples and drifts across the wind (sastrugi).
        // Close up only: far off, ripples this small would shimmer into a false sea.
        float2 sg = (waveGrad(float2(qs.x * 0.06, qs.y * 0.3)) * float2(0.06, 0.3) + waveGrad(q * 0.45) * 0.08) *
                  (1.0 - smoothstep(30.0, 160.0, dist));
        N = normalize(lerp(N, float3(0.0, 1.0, 0.0), 0.3 * snowMask) + float3(-sg.x, 0.0, -sg.y) * snowMask * 0.9);
        albedo *= 1.0 - 0.08 * snowMask * smoothstep(0.0, 0.25, length(sg)); // a touch bluer-grey in the hollows
        float pool = rotC * smoothstep(0.5, 0.7, valueNoise(q * 0.09) * 0.7 + valueNoise(q * 0.7) * 0.3);
        albedo *= 1.0 - 0.3 * rotC;
        albedo = lerp(albedo, float3(0.02, 0.03, 0.035), pool * 0.7);
        roughness = lerp(roughness, 0.03, pool);
        mirror = max(mirror, pool * 0.8);
        wet = max(wet, rotC * 0.6);
        float kind = i.uv.y;
        if (kind > 0.5 && kind < 1.5) {
            float below = saturate((-1.0 - P.y) / max(thick, 0.02));
            albedo = lerp(float3(0.42, 0.55, 0.55), float3(0.03, 0.07, 0.08), below) * (0.85 + 0.3 * valueNoise(q * 3.0 + P.y * 9.0));
            roughness = 0.25;
            mirror = 0.1;
        } else if (kind > 1.5) {
            float rim = saturate(i.rawColor.r);
            albedo = lerp(float3(0.5, 0.55, 0.57), float3(0.8, 0.83, 0.85), rim * 0.6 + 0.3 * valueNoise(q * 5.0));
            roughness = 0.6;
            mirror = 0.05;
        }
        metal = 0.0;
        textured = false;
    } else if (i.mat == MAT_TERRAIN) {
        // Grass (or paving), rock and sand, blended per vertex by height (the
        // rock's high points break through the grass first, sand fills the
        // hollows), a floor of leaves and moss under the woods, snow up high.
        float rockW = saturate(i.uv.y);
        float sandW = saturate(i.rawColor.r);
        float lush = saturate(i.rawColor.g);
        float floorW = saturate(i.rawColor.b);
        int layerPair = (int)(i.uv.x + 0.5);
        int rockL = layerPair % 256, sandL = layerPair / 256;
        float2 guv = P.xz;
        float2 ruv = N.y > 0.7 ? P.xz : (abs(N.x) > abs(N.z) ? P.zy : P.xy);
        float3 gA = float3(0.16, 0.24, 0.08), rA = float3(0.30, 0.29, 0.27), sA = float3(0.62, 0.55, 0.42);
        float2 gN = 0.0, rN = 0.0, sN = 0.0;
        float3 gM = float3(1.0, 0.9, 0.0), rM = float3(1.0, 0.85, 0.0), sM = float3(1.0, 0.9, 0.0);
        if (gIndoorInfo.y > 0.5 && i.layer >= 0) {
            sampleSet(i.layer, guv, gA, gN, gM);
            sampleSet(rockL, ruv, rA, rN, rM);
            sampleSet(sandL, guv, sA, sN, sM);
            // Cliffs: blend all three projections of the rock, so faces that
            // turn between them don't smear or seam.
            if (N.y < 0.9 && rockW > 0.02) {
                float3 bw = pow(abs(N), 4.0);
                bw /= bw.x + bw.y + bw.z;
                float3 aX, aY, aZ, mX, mY, mZ;
                float2 nT;
                sampleSet(rockL, P.zy, aX, nT, mX);
                sampleSet(rockL, P.xz, aY, nT, mY);
                sampleSet(rockL, P.xy, aZ, nT, mZ);
                rA = aX * bw.x + aY * bw.y + aZ * bw.z;
                rM = mX * bw.x + mY * bw.y + mZ * bw.z;
            }
            // A second, much larger repeat of the grass hides the tiling.
            float3 big = SampleL(tAlbedo, sAniso, float3(guv * gLayers[i.layer].uvScale * 0.11, i.layer)).rgb;
            gA *= clamp(luminance(big) / max(luminance(gA), 0.02), 0.6, 1.5) * 0.5 + 0.5;
        }
        float gLum = luminance(gA);
        // The grass photo is a leafy, autumn brown: keep its detail, but
        // colour it summer green (yellower where it's dry).
        gA = lerp(float3(0.15, 0.17, 0.05), float3(0.07, 0.15, 0.035), lush) * clamp(gLum / 0.2, 0.45, 1.7);
        gA *= 0.8 + 0.4 * valueNoise(P.xz * 0.011);
        // Winter S7: the season. Kaskaw's lawns and meadows go dormant after the
        // hard freezes (straw and buff, a little faded green in the low damp
        // spots) and green up again in April (gSeason.x: 0 dormant .. 1 lush).
        {
            float green = clamp(gSeason.x + (valueNoise(P.xz * 0.05) - 0.5) * 0.3 * (1.0 - gSeason.x) * gSeason.x * 4.0, 0.0, 1.0);
            float3 straw = lerp(float3(0.21, 0.17, 0.10), float3(0.15, 0.14, 0.08), lush * 0.6 + valueNoise(P.xz * 0.3) * 0.4) *
                         clamp(gLum / 0.2, 0.5, 1.6);
            gA = lerp(straw, gA, smoothstep(0.0, 1.0, green));
        }
        // The forest floor: brown leaf litter with green moss in the damp,
        // patchy at the wood's edge.
        float fw = floorW * smoothstep(0.2, 0.6, floorW + (valueNoise(P.xz * 0.09) - 0.5) * 0.7);
        if (fw > 0.0) {
            float moss = smoothstep(0.45, 0.8, valueNoise(P.xz * 0.23) * 0.7 + valueNoise(P.xz * 1.7) * 0.3);
            float3 litter = lerp(float3(0.12, 0.085, 0.052), float3(0.06, 0.08, 0.035), moss) * clamp(gLum / 0.2, 0.55, 1.5);
            litter *= 0.85 + 0.3 * valueNoise(P.xz * 0.6);
)HLSL" +
R"HLSL(            // From far off the floor between the (thinned) distant trees would
            // read as bare earth: there it takes the canopy's shaded green.
            litter = lerp(litter, float3(0.045, 0.06, 0.028), smoothstep(250.0, 700.0, length(P - gCameraPos)));
            gA = lerp(gA, litter, fw);
            gM.g = lerp(gM.g, 0.95, fw);
        }
        // Rocky ground is mottled by lichen and weather at a scale the photo can't hold,
        // a far bigger repeat of the rock hides its tiling on the mountainsides,
        // and steep faces show their bedding as faint level bands.
        rA *= 0.82 + 0.36 * valueNoise(P.xz * 0.045 + P.y * 0.03);
        if (gIndoorInfo.y > 0.5 && i.layer >= 0) {
            float3 bigR = SampleL(tAlbedo, sAniso, float3(ruv * gLayers[rockL].uvScale * 0.09 + float2(0.37, 0.11), rockL)).rgb;
            rA *= clamp(luminance(bigR) / max(luminance(rA), 0.02), 0.6, 1.6) * 0.55 + 0.45;
        }
        rA *= 1.0 - 0.14 * (1.0 - smoothstep(0.55, 0.85, N.y)) * smoothstep(0.35, 0.9, sin(P.y * 0.55 + valueNoise(P.xz * 0.02) * 6.0) * 0.5 + 0.5);
        float edge = valueNoise(P.xz * 0.15) * 0.3 - 0.15;
        rockW = saturate(rockW + edge * step(0.02, rockW));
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
        float2 nxy = gN * wG + rN * wR + sN * wS;
        float3 arm = gM * wG + rM * wR + sM * wS;
        texAO = lerp(1.0, arm.r, 0.8);
        roughness = clamp(arm.g, 0.3, 1.0);
        float3 tn = float3(nxy, sqrt(saturate(1.0 - dot(nxy, nxy))));
        N = perturbNormal(N, P, guv, tn);
        // Spring S9: mud season. Over ground still frozen below, the thawed top
        // holds every drop: the sward goes dark and sodden, worn and low spots
        // turn to brown mud, glossy where it's wettest, water standing in the
        // hollows and ruts (gSeason.w: 0 firm .. 1 a quagmire).
        if (gSeason.w > 0.001) {
            float mudN = valueNoise(P.xz * 0.07) * 0.55 + valueNoise(P.xz * 0.6) * 0.3 + valueNoise(P.xz * 3.1) * 0.15;
            float soft = wG * (1.0 - 0.6 * fw) * gSeason.w;
            float bare = smoothstep(0.62 - 0.22 * gSeason.w, 0.7 - 0.2 * gSeason.w, mudN) * soft;
            float3 mudA = lerp(float3(0.075, 0.058, 0.04), float3(0.045, 0.036, 0.026), smoothstep(0.6, 0.9, mudN)) *
                        (0.85 + 0.3 * valueNoise(P.xz * 7.0));
            albedo *= 1.0 - 0.28 * soft;
            albedo = lerp(albedo, mudA, bare);
            roughness = lerp(roughness, lerp(0.45, 0.14, gSeason.w), bare);
            float pool = smoothstep(0.8 - 0.1 * gSeason.w, 0.84 - 0.1 * gSeason.w, mudN) * soft * smoothstep(0.85, 0.95, N.y);
            albedo = lerp(albedo, mudA * 0.45 + float3(0.02, 0.018, 0.012), pool);
            mirror = max(mirror, pool * 0.75);
            roughness = lerp(roughness, 0.03, pool);
            N = normalize(lerp(N, float3(0, 1, 0), max(pool, bare * 0.4)));
        }
        float snow = smoothstep(540.0, 620.0, P.y + (valueNoise(P.xz * 0.01) - 0.5) * 90.0) * smoothstep(0.55, 0.8, N.y);
        albedo = lerp(albedo, float3(0.86, 0.88, 0.92), snow);
        roughness = lerp(roughness, 0.5, snow);
        textured = false;
    } else if (i.mat == MAT_ROCK) {
        // Stone: its texture projected from all three directions in the world
        // (no stretching, no UVs), mottled by weather, lichen-spotted, mossy
        // where it faces up (params.x = how mossy here), darker at its foot
        // (vertex colour).
        float3 bw = pow(abs(N), 4.0);
        bw /= bw.x + bw.y + bw.z;
        float3 rA = float3(0.32, 0.31, 0.29), rM = float3(1.0, 0.85, 0.0);
        float2 rN = float2(0.0, 0.0);
        bool topFace = abs(N.y) > max(abs(N.x), abs(N.z));
        float2 ruv = topFace ? P.xz : (abs(N.x) > abs(N.z) ? P.zy : P.xy);
        if (gIndoorInfo.y > 0.5 && i.layer >= 0) {
            float3 aX, aY, aZ, mX, mY, mZ;
            float2 nX, nY, nZ;
            sampleSet(i.layer, P.zy, aX, nX, mX);
            sampleSet(i.layer, P.xz, aY, nY, mY);
            sampleSet(i.layer, P.xy, aZ, nZ, mZ);
            rA = aX * bw.x + aY * bw.y + aZ * bw.z;
            rM = mX * bw.x + mY * bw.y + mZ * bw.z;
            rN = topFace ? nY : (abs(N.x) > abs(N.z) ? nX : nZ);
        }
        rA *= 0.8 + 0.4 * valueNoise(P.xz * 0.35 + (P.y * 0.5).xx);
        float lichen = smoothstep(0.64, 0.72, valueNoise(P.xz * 2.7 + float2(P.y * 1.9, -P.y * 1.3)));
        rA = lerp(rA, float3(0.46, 0.45, 0.36), lichen * 0.55);
        float moss = smoothstep(0.35, 0.8, N.y + (valueNoise(P.xz * 0.9 + P.yy) - 0.5) * 0.6) * saturate(drawParams.x);
        float3 mossA = lerp(float3(0.05, 0.075, 0.025), float3(0.1, 0.12, 0.04), valueNoise(P.xz * 3.1));
        albedo = i.albedo * lerp(rA, mossA, moss);
        texAO = lerp(1.0, rM.r, 0.85);
        roughness = lerp(clamp(rM.g, 0.45, 1.0), 0.95, moss);
        float3 tn = float3(rN * (1.0 - moss * 0.7), 0.0);
        tn.z = sqrt(clamp(1.0 - dot(tn.xy, tn.xy), 0.0, 1.0));
        N = perturbNormal(N, P, ruv, tn);
        textured = false;
    } else if (i.mat == MAT_ASPHALT) {
        float n = valueNoise(P.xz * 0.35);
        if (!textured) {
            n = valueNoise(P.xz * 3.0) * 0.5 + n * 0.5;
            albedo *= 0.8 + 0.4 * n;
            roughness = 0.82 - 0.12 * n;
        } else {
            albedo *= 0.88 + 0.24 * valueNoise(P.xz * 0.08); // large patches of newer and older tarmac
        }
        // Wetness W5: puddles in the road's real low spots (see the OpenGL copy):
        // the water level fills the relief from the deepest up and falls as it
        // evaporates, each puddle shrinking to its own deepest point inside a damp rim.
        float relief = valueNoise(P.xz * 0.27) * 0.5 + valueNoise(P.xz * 0.83 + 5.7) * 0.32 + valueNoise(P.xz * 3.1) * 0.18;
        float lowMM = smoothstep(0.42, 0.92, relief) * 9.0;
        float level = saturate(gRainFx.z) * 9.0 * smoothstep(0.975, 0.996, normalize(i.nrm).y);
        float waterMM = lowMM - 9.0 + level;
        float puddle = smoothstep(0.0, 0.5, waterMM) * step(0.02, level);
        float damp = smoothstep(-2.5, 0.0, waterMM) * step(0.02, level);
        wet = max(wet, max(puddle, damp * 0.85));
        // In a downpour the whole road runs with a film of water (Gallaway: ~0.8 mm at 50 mm/h).
        float film = smoothstep(0.08, 0.9, gRainFx.w) * gWetness;
        puddle = max(puddle, film * (0.25 + 0.3 * valueNoise(P.xz * 0.6)));
        albedo *= lerp(1.0, 0.75, smoothstep(0.5, 4.0, waterMM) * puddle);
        mirror = max(mirror, puddle * 0.9);
        roughness = lerp(roughness, 0.02, puddle);
        N = normalize(lerp(N, float3(0, 1, 0), puddle));
        // Winter S7: frozen puddles: cloudy grey-white ice in the same low
        // spots, cracked where it's been stepped and driven on, a white rim of
        // air bubbles where it froze in from the edge.
        if (gSeason.z > 0.001) {
            // A puddle frozen over: clear, dark ice in its middle (the asphalt
            // showing through), a white rim where the water drained from under
            // the edge and left air, milky streaks of trapped bubbles, and a few
            // thin cracks where it has been stepped on or driven over.
            float hollow = valueNoise(P.xz * 0.22) * 0.7 + n * 0.3;
            float fz = smoothstep(0.58, 0.62, hollow + gSeason.z * 0.04) * gSeason.z;
            float inner = smoothstep(0.6, 0.68, hollow); // 0 at the edge .. 1 the middle
            float2 qw = P.xz + float2(valueNoise(P.xz * 1.3), valueNoise(P.xz * 1.3 + 5.2)) * 0.5;
            float cr = (1.0 - smoothstep(0.002, 0.009, iceCrack(qw, 0.45))) * smoothstep(0.5, 0.72, valueNoise(P.xz * 0.9 + 3.3));
            float bubbles = smoothstep(0.55, 0.85, valueNoise(float2(P.x * 7.0, P.z * 2.5) + valueNoise(P.xz * 0.7) * 3.0)) * 0.45;
            float white = clamp((1.0 - inner) * 0.85 + bubbles * (1.0 - 0.5 * inner) + cr * 0.8, 0.0, 1.0);
            float3 clearIce = albedo * 0.5 + float3(0.015, 0.018, 0.022);
            float3 iceA = lerp(clearIce, float3(0.70, 0.72, 0.75) * (0.88 + 0.12 * valueNoise(P.xz * 9.0)), white);
            albedo = lerp(albedo, iceA, fz);
            mirror = lerp(mirror, 0.2 * (1.0 - white), fz);
            roughness = lerp(roughness, lerp(0.07, 0.6, white), fz);
            N = normalize(lerp(N, float3(0, 1, 0), fz));
        }
        // Summer S10: a hot road's inferior mirage. A metre-thin layer of
        // superheated air over sun-baked tarmac bends grazing sight lines back
        // up, so the road far ahead "pools" with the sky and the cars on it, and
        // the pools shiver and slide as the hot air boils (ripples of ~0.3-1 m,
        // drifting a few metres a second). Only at grazing angles (under ~1.5
        // degrees) and some tens of metres out, as in life.
        if (gSummer.x > 0.01) {
            float3 toEye = gCameraPos - P;
            float far = length(toEye);
            float sinA = toEye.y / max(far, 0.01);
            float mir = gSummer.x * (1.0 - smoothstep(0.004, 0.022 + 0.012 * gSummer.x, sinA)) * smoothstep(20.0, 55.0, far);
            float boil = valueNoise(float2(P.x * 0.12 + gTime * 0.9, P.z * 0.12 - gTime * 0.7)) * 0.6 +
                         valueNoise(float2(P.x * 0.45 - gTime * 2.3, P.z * 0.45 + gTime * 1.9)) * 0.4;
            mir *= smoothstep(0.25, 0.65, boil) * (0.7 + 0.3 * n);
            float shiver = gSummer.y * mir;
            float3 wob = float3(valueNoise(P.xz * 1.7 + float2(gTime * 3.1, 0.0)) - 0.5, 0.0, valueNoise(P.xz * 1.7 + float2(0.0, gTime * 2.7)) - 0.5);
            mirror = max(mirror, mir * 0.85);
            roughness = lerp(roughness, 0.03, mir);
            N = normalize(lerp(N, float3(0, 1, 0), mir) + wob * 0.08 * shiver);
        }
        // Summer S10: soft tar. Tar-sealed cracks and patches shine and go
        // black on a hot afternoon (bitumen softens from ~50 C surface heat).
        if (gSummer.x > 0.3) {
            float seam = 1.0 - smoothstep(0.0, 0.035, abs(valueNoise(P.xz * 0.5 + float2(13.1, 4.7)) - 0.5));
            float tar = seam * smoothstep(0.3, 0.9, gSummer.x) * smoothstep(0.45, 0.7, valueNoise(P.xz * 0.13 + float2(2.2, 9.1)));
            albedo = lerp(albedo, float3(0.025, 0.025, 0.027), tar * 0.8);
            roughness = lerp(roughness, 0.25, tar);
        }
    } else if (i.mat == MAT_RAIN) {
        // The box of drops goes with the camera: none of it falls inside a lit room (a tower's
        // floor, a place), however near the glass.
        if (any(indoorLight(i.rel) > 0.0))
            discard;
        albedo = i.uv.y > 5.0 ? float3(0.9, 0.92, 0.95) : float3(0.55, 0.58, 0.62); // snowflake or raindrop
        roughness = i.uv.y > 5.0 ? 0.9 : 0.2;
        textured = false;
    } else if (i.mat == MAT_CONCRETE) {
        if (!textured) {
            float2 tile = frac(P.xz / 2.0);
            if (!wall && (tile.x < 0.015 || tile.y < 0.015)) albedo *= 0.75;
            albedo *= 0.92 + 0.12 * valueNoise(P.xz * 4.0);
            roughness = 0.9;
        } else {
            albedo *= 0.9 + 0.2 * valueNoise(P.xz * 0.3); // grime and staining
        }
    } else if (leaves) {
        roughness = grassDraw ? 0.85 : 0.55; // a meadow is matte
)HLSL" +
R"HLSL(        if (grassDraw && gSeason.x < 0.999) {
            // Dormant meadow grass (winter S7): the blades bleach to straw.
            float l = luminance(albedo);
            albedo = lerp(float3(0.58, 0.48, 0.30) * l * 1.7, albedo, smoothstep(0.0, 1.0, gSeason.x));
        }
        f0s = grassDraw ? 0.02 : 0.03;
    } else if (strands) {
        // Hair's sheen comes from the strand highlights below, not the sky.
        // Wet hair (rain) goes darker and glossier.
        albedo *= 1.0 - 0.45 * wet;
        roughness = lerp(0.7, 0.42, wet); // wet hair clumps and shines
        f0s = 0.012;
    } else if (i.mat == MAT_FOLIAGE) {
        if (textured && normalize(i.nrm.xyz).y > 0.92) {
            // A lawn: the grass photo is a leafy autumn brown, and tinting it alone came out neon.
            // Coloured as the open country's grass is, seasons and all.
            float lum = clamp(luminance(albedo) / 0.21, 0.45, 1.7), lush = valueNoise(P.xz * 0.07);
            float3 summer = lerp(float3(0.11, 0.145, 0.045), float3(0.07, 0.13, 0.035), lush);
            float3 straw = lerp(float3(0.21, 0.17, 0.10), float3(0.15, 0.14, 0.08), lush);
            albedo = lerp(straw, summer, smoothstep(0.0, 1.0, gSeason.x)) * lum;
        }
        albedo *= 0.7 + 0.6 * valueNoise(P.xz * 1.3 + P.y * 2.1);
        if (!textured) roughness = 0.7;
    } else if (i.mat == MAT_EMISSIVE) {
        emissive = i.albedo * lerp(4.0, 12.0, gNightLights);
        if ((((uint)(max(drawParams.w, 0.0) + 0.5)) & 4194304u) != 0u) // a lamp or a screen that switches on and off
            emissive = albedo * drawParams.x;
    } else if (i.mat == MAT_LIGHTSPRITE) {
        float r = length(i.uv);
        if (r > 1.0 || gNightLights < 0.02) discard;
        emissive = i.albedo * (1.0 - r) * (1.0 - r) * 40.0 * gNightLights;
        albedo = 0.0;
    } else if (i.mat == MAT_SKIN) {
        // Fine pores and blotchiness that a flat colour lacks.
        float pores = valueNoise(i.uv * 900.0) - 0.5;
        albedo *= 0.94 + 0.12 * valueNoise(i.uv * 60.0);
        // A baked gloss map read straight makes skin look oiled (Teo's averages
        // 0.28): real skin is a soft sheen, 0.4 at the shiny T-zone and lips to
        // ~0.65 on the cheeks and body (the second, sharper lobe is in skinScatter).
        roughness = textured ? 0.4 + 0.25 * roughness + pores * 0.04 : 0.5 + pores * 0.1;
        f0s = 0.028;
        // Summer S10: sweat. In muggy heat skin glistens: a thin film over the
        // brow, cheeks and arms (patchy, beading on the pores), not a wet look.
        if (gSummer.z > 0.01) {
            float film = gSummer.z * smoothstep(0.3, 0.7, valueNoise(i.uv * 25.0)) * (0.7 + 0.6 * max(pores, 0.0));
            roughness = lerp(roughness, 0.22, film);
            albedo *= 1.0 - 0.04 * film;
        }
    } else if (i.mat == MAT_GEM) {
        // A gemstone: see the GL shader for what uv and the colour mean.
        gemBody = any(drawParams.rgb > 0.0) ? drawParams.rgb : i.albedo;
        int optic = int(i.uv.x + 0.5);
        gemIor = i.uv.y > 1.0 ? i.uv.y : 1.55;
        gemNf = normalize(cross(ddx(P), ddy(P)));
        if (dot(gemNf, V) < 0.0) gemNf = -gemNf;
        float r0 = (gemIor - 1.0) / (gemIor + 1.0);
        f0s = r0 * r0;
        metal = 0.0;
        textured = false;
        gemClear = optic == 0 ? 1.0 : optic == 1 ? 0.55 : 0.0;
        albedo = gemBody * (1.0 - gemClear * 0.92);
        roughness = optic <= 1 ? 0.02 : 0.09;
        mirror = optic <= 1 ? 1.0 : 0.7;
        if (optic <= 1) N = gemNf;
        float3 lp = (P - floor(P / 8.0) * 8.0) * 60.0;
        if (optic == 2) {
            albedo *= 0.8 + 0.4 * valueNoise3(lp * 0.7);
        } else if (optic == 3) {
            float cell = valueNoise3(lp * 1.3);
            float hue = frac(cell * 3.0 + dot(V, N) * 1.7 + dot(V, float3(0.3, 0.5, 0.2)));
            float3 spec = saturate(abs(frac(hue + float3(0.0, 0.333, 0.667)) * 6.0 - 3.0) - 1.0);
            emissive += spec * smoothstep(0.55, 0.8, valueNoise3(lp * 2.1 + 5.0)) * 0.6;
            roughness = 0.06;
        } else if (optic == 4 || optic == 5) {
            float3 H0 = normalize(L + V);
            float3 t1 = normalize(cross(N, float3(0.0, 1.0, 0.001)));
            float3 t2 = cross(N, t1);
            float3 h = H0 - N * dot(H0, N);
            float rays = exp(-abs(dot(h, t1)) * 40.0);
            if (optic == 4)
                rays += exp(-abs(dot(h, t1 * 0.5 + t2 * 0.866)) * 40.0) + exp(-abs(dot(h, t1 * 0.5 - t2 * 0.866)) * 40.0);
            emissive += float3(0.95, 0.97, 1.0) * rays * 0.5 * smoothstep(0.0, 0.4, dot(N, H0));
            albedo = gemBody * 0.7;
        } else if (optic == 6) {
            float rim = 1.0 - saturate(dot(N, V));
            albedo = gemBody * (0.85 + 0.15 * valueNoise3(lp * 0.5));
            emissive += lerp(float3(1.0, 0.8, 0.85), float3(0.75, 0.95, 0.85), valueNoise3(lp * 0.3)) * rim * rim * 0.12;
            roughness = 0.2;
            mirror = 0.4;
        } else if (optic == 7) {
            float b = sin(dot(P - floor(P / 8.0) * 8.0, float3(70.0, 23.0, 41.0)) + valueNoise3(lp * 0.25) * 9.0);
            albedo = gemBody * lerp(0.45, 1.25, b * 0.5 + 0.5);
        } else if (optic == 8) {
            float g = step(0.93, gemHash3(floor(lp * 3.0)).x) * pow(saturate(dot(reflect(-V, N), L) * 0.5 + 0.5), 3.0);
            emissive += float3(1.0, 0.85, 0.6) * g * 2.0;
        } else if (optic == 9) {
            float patch = valueNoise3(lp * 0.35);
            float flash = pow(saturate(dot(N, V)), 4.0) * smoothstep(0.45, 0.7, patch);
            emissive += lerp(float3(0.1, 0.4, 1.0), float3(1.0, 0.7, 0.15), step(0.6, patch)) * flash * 0.8;
            albedo = gemBody * 0.5;
        }
    } else if (i.mat == MAT_EYE) {
        // An eyeball, painted from where the pixel sits on it (uv: across and
        // up, in eyeball radii) under a wet, mirror-smooth cornea that
        // catches the sky and the lights. The vertex colour is the iris's.
        float occ;
        if (textured) {
            // His own painted iris (OwnBody.h), sunk behind the clear dome: the view
            // ray bends into the eye (n 1.336) and lands on the iris plane, so it
            // shifts as he looks round and the pupil sits in the depth of the eye.
            float2 e = float2(i.uv.x * 2.0 - 1.0, 1.0 - i.uv.y * 2.0); // eyeball radii from the pupil
            float3 Ne = normalize(i.nrm);
            float3 dp1 = ddx(P), dp2 = ddy(P);
            float2 du1 = ddx(e), du2 = ddy(e);
            float det = du1.x * du2.y - du1.y * du2.x;
            float r2 = dot(e, e);
            if (abs(det) > 1e-14 && r2 < 0.30) {
                float3 X = (dp1 * du2.y - dp2 * du1.y) / det, Y = (dp2 * du1.x - dp1 * du2.x) / det;
                float metres = max(length(X), 1e-6);
                X = normalize(X); Y = normalize(Y - X * dot(X, Y));
                float3 axis = normalize(cross(X, Y));
                axis *= dot(axis, Ne) < 0.0 ? -1.0 : 1.0;
                float3 R = refract(-V, Ne, 1.0 / 1.336);
                float deep = 0.24 * saturate(1.0 - r2 / 0.27);  // how far the iris lies under the dome here
                e += float2(dot(R, X), dot(R, Y)) * (deep / max(-dot(R, axis), 0.35));
            }
            float2 euv = float2(e.x * 0.5 + 0.5, 0.5 - e.y * 0.5);
            albedo = SampleGradL(tAlbedo, sAniso, float3(euv, i.layer), ddx(i.uv), ddy(i.uv)).rgb;
            float2 q = float2(i.uv.x * 2.0 - 1.0, 1.0 - i.uv.y * 2.0);
            occ = 1.0 - 0.62 * smoothstep(-0.02, 0.50, q.y); // the upper lid and its lashes shade the top
            occ *= 1.0 - 0.25 * smoothstep(0.55, 0.9, abs(q.x));
            albedo *= occ;
            N = Ne; // (a wet, smooth surface: no normal map)
        } else {
            albedo = eyeAlbedo(i.uv, i.albedo, occ);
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
        albedo *= furTone * lerp(1.0, 1.1, furH);
        roughness = 0.62;
        f0s = 0.035;
        texAO = furShade;
    } else if (i.mat == MAT_HAIR) {
        float strands = valueNoise(float2(i.uv.x * 900.0, i.uv.y * 40.0));
        albedo *= 0.65 + 0.7 * strands;
        roughness = 0.38;
        f0s = 0.046;
    } else if (i.mat == MAT_PAINT) {
        // Car paint: colour (each car its own, from the instance) under a
        // glassy clear coat that mirrors the street. Metallic paints sparkle.
        // uv.x of 2 is a second colour (a two-tone's roof): the body's own, whatever the car is painted.
        // uv.x -1 - flake: a fixed colour (a police car's white doors), not tinted either, with its own flake.
        bool second = i.uv.x > 1.5;
        bool fixedPaint = i.uv.x < -0.5;
        float3 tint = (!second && !fixedPaint && any(drawParams.rgb > 0.0)) ? drawParams.rgb : float3(1.0, 1.0, 1.0);
        float flake = second ? 0.0 : fixedPaint ? saturate(-1.0 - i.uv.x) : (((uint)(max(drawParams.w, 0.0) + 0.5) & 8u) ? 1.0 : saturate(i.uv.x));
        float sparkle = hash12(floor(P.xz * 900.0) + floor(P.y * 900.0));
        albedo = i.albedo * tint;
        metal = flake * 0.6;
        roughness = lerp(0.11, 0.16, flake) - sparkle * 0.04 * flake;
        mirror = 0.45; // a deep clear coat
        if (i.uv.y < -0.5 && i.uv.y > -1.5) { // a skin's inner face: body colour in a thin satin coat, no flake (see the GL twin)
            flake = 0.0;
            metal = 0.0;
            roughness = 0.38;
            mirror = 0.08;
        }
        // Road grime, mud wash and wear (see the GL twin): uv.y where grime collects, draw flags
        // bits 13-15 how dirty, bits 22-23 how worn; all in the car's own frame.
        uint carBits = (uint)(max(drawParams.w, 0.0) + 0.5);
        float dirtLevel = (float)((carBits >> 13) & 7u) / 7.0;
        float wear = (float)((carBits >> 22) & 3u) / 3.0;
        float3 Lp = i.local;
        // uv.y 2..3: crash damage (DamageView), how much paint has cracked and scraped off there.
        float scrape = i.uv.y > 1.5 ? saturate(i.uv.y - 2.0) : 0.0;
        float mask = i.uv.y > 1.5 ? 0.3 : saturate(i.uv.y);
        float n = valueNoise3(Lp * 5.0) * 0.6 + valueNoise3(Lp * 29.0) * 0.4;
        if (wear > 0.0 && i.uv.y > -0.5) { // not on the satin inner coat (uv.y -1)
            float up = smoothstep(0.35, 0.95, N.y);
            float lum = dot(albedo, float3(0.299, 0.587, 0.114));
            float sunFade = up * wear * (0.75 + 0.25 * n);
            albedo = lerp(albedo, lum * 1.1 + 0.035, sunFade * 0.5);
            roughness = lerp(roughness, 0.42, sunFade * 0.7);
            mirror *= 1.0 - sunFade * 0.6;
            // Clear coat gone chalky in soft, ragged patches (a hard-edged dark blob pattern read as leopard spots
            // on a roof: car damage PC checks 6 and 7).
            float peel = smoothstep(0.56, 0.72, valueNoise3(Lp * 2.7) * 0.6 + valueNoise3(Lp * 11.0) * 0.25 + valueNoise3(Lp * 37.0) * 0.15) * up * smoothstep(0.5, 1.0, wear);
            albedo = lerp(albedo, albedo * 0.86 + 0.012, peel);
            roughness = lerp(roughness, 0.62, peel);
            mirror *= 1.0 - peel;
            flake *= 1.0 - peel;
            // Stone chips (4 mm): only where a chip is big enough on screen to be seen as one; smaller, they
            // came out as fine white speckles over a dark car's hood (PC check 7).
            float chip = step(1.0 - 0.012 * wear * (0.3 + mask), hash13(floor(Lp * 260.0))) * (1.0 - smoothstep(0.25, 0.6, localFootprint * 260.0));
            albedo = lerp(albedo, float3(0.24, 0.24, 0.23), chip);
            roughness = lerp(roughness, 0.6, chip);
            float rn = valueNoise3(Lp * 7.0) * 0.6 + valueNoise3(Lp * 33.0) * 0.4;
            float r = mask * 0.85 + rn * 0.45 + (valueNoise3(Lp * 95.0) - 0.5) * 0.12 - (1.0 - wear) * 0.9 - 0.1; // ragged edges
            float rust = smoothstep(0.66, 0.72, r);
            float bubble = smoothstep(0.58, 0.66, r) - rust;
            float run = smoothstep(0.62, 0.85, valueNoise(float2((Lp.x + Lp.z) * 60.0, Lp.y * 2.0))) * smoothstep(0.45, 0.6, r) * (1.0 - rust);
            albedo *= 1.0 - bubble * 0.25;
)HLSL" +
R"HLSL(            albedo = lerp(albedo, float3(0.3, 0.13, 0.055), run * 0.5);
            albedo = lerp(albedo, lerp(float3(0.2, 0.085, 0.035), float3(0.075, 0.035, 0.02), smoothstep(0.3, 0.8, rn + hash13(floor(Lp * 180.0)) * 0.25)), rust);
            roughness = lerp(roughness, 0.92, max(rust, run * 0.5));
            metal *= 1.0 - rust;
            mirror *= 1.0 - max(rust, bubble * 0.5);
            flake *= 1.0 - rust;
        }
        if (dirtLevel > 0.0 && i.uv.y > 0.0) {
            float mud = saturate((dirtLevel - 0.5) / 0.5);
            float dirt = smoothstep(0.25, 0.85, mask * dirtLevel * (0.55 + 0.9 * n));
            float streak = valueNoise(float2((Lp.x + Lp.z) * 42.0, Lp.y * 1.4)) * 0.75 + valueNoise(float2((Lp.x + Lp.z) * 150.0, Lp.y * 4.0)) * 0.25;
            float col = valueNoise(float2((Lp.x + Lp.z) * 9.0, 3.7));
            // clustered where the spray hit, each run stopping at its own length
            float drip = smoothstep(0.62, 0.82, streak) * smoothstep(0.4, 0.65, valueNoise(float2((Lp.x + Lp.z) * 3.0, 1.3)))
                       * smoothstep(0.45 + 0.6 * col, 0.25 + 0.3 * col, Lp.y) * mud;
            float film = mud * (0.1 + 0.16 * n) * (0.45 + 0.55 * smoothstep(1.3, 0.35, Lp.y)); // dust, heavier low down
            dirt = max(dirt, drip * 0.85);
            float3 dirtCol = lerp(float3(0.42, 0.36, 0.27), float3(0.2, 0.175, 0.14), smoothstep(0.75, 0.2, Lp.y) * (0.5 + 0.5 * dirtLevel));
            float cover = max(dirt * 0.9, film);
            albedo = lerp(albedo, dirtCol * (0.8 + 0.4 * n), cover);
            roughness = lerp(roughness, 0.82, max(dirt, film * 1.5));
            metal *= 1.0 - cover;
            mirror *= 1.0 - max(dirt, film * 1.6);
            flake *= 1.0 - cover;
        }
        if (scrape > 0.0) { // crash damage: ragged bare steel, scorched cracked paint round it (see the GL twin)
            float sn = valueNoise3(Lp * 7.0) * 0.6 + valueNoise3(Lp * 31.0) * 0.33 + valueNoise3(Lp * 120.0) * 0.07; // (the fine octave small: at 0.15 it pocked a crumpled hood with lone bare specks)
            float edge = 0.97 - scrape * 0.3; // at most about a sixth of a badly folded panel bare (it was nearly half: white camouflage blotches in sun)
            float bare = smoothstep(edge, edge + 0.06, sn); // (a soft edge: 0.025 cut hard-edged patches like camouflage)
            // The clear coat crazes where the panel folded: its mirror and the flake's glitter go first, so a crumpled
            // silver or metallic panel reads as bent paint, not liquid chrome (vvslov's 12-26 PC run).
            float craze = smoothstep(0.0, 0.6, scrape);
            roughness = lerp(roughness, 0.42, craze);
            mirror *= 1.0 - 0.8 * craze;
            metal *= 1.0 - 0.6 * craze;
            flake *= 1.0 - 0.6 * craze;
            // A thin rim of cracked, lifted paint round the bare steel. (A wide dark band, scorched-looking, read as
            // grey camouflage blotches over a crumpled white hood with no fire anywhere: PC check 8.)
            float soot = smoothstep(edge - 0.06, edge - 0.01, sn) - bare;
            albedo = lerp(albedo, albedo * 0.62 + 0.01, soot * 0.7);
            roughness = lerp(roughness, 0.72, soot);
            mirror *= 1.0 - soot * 0.85;
            flake *= 1.0 - soot;
            albedo = lerp(albedo, float3(0.12, 0.12, 0.125) * (0.8 + 0.35 * hash13(floor(Lp * 300.0))), bare);
            // Bare steel ground off by the road: dull grey, scored in streaks along the scrape, never a mirror.
            float score = valueNoise(float2(dot(Lp, float3(0.8, 0.2, 0.55)) * 190.0, Lp.y * 9.0));
            metal = lerp(metal, 0.55, bare);
            roughness = lerp(roughness, 0.5 + 0.18 * score, bare);
            mirror *= 1.0 - bare;
            flake *= 1.0 - bare;
        }
        paintFlake = flake;
        textured = false;
    } else if (i.mat == MAT_BLOOD) {
        // Wet blood: dark and glossy (a soft highlight, no mirror); matt and browner as it dries.
        float dry = saturate(i.uv.x);
        albedo = i.albedo;
        roughness = lerp(0.13, 0.72, dry);
        f0s = 0.03;
        mirror = 0.02 * (1.0 - dry);
        textured = false;
    } else if (i.mat == MAT_METAL) {
        metal = 1.0;
        roughness = i.uv.x > 0.0 ? i.uv.x : 0.25;
        textured = false;
        // A worn car's chrome and alloys (see the GL twin).
        uint carBits = (uint)(max(drawParams.w, 0.0) + 0.5);
        float wear = (float)((carBits >> 22) & 3u) / 3.0;
        float grime = (float)((carBits >> 13) & 7u) / 7.0;
        if ((wear > 0.0 || grime > 0.0) && !ownWet && i.uv.y > -0.5) { // uv.y -1: metal inside the cabin or a bay (never on a person: see the tyres below)
            float n = valueNoise3(i.local * 9.0);
            float pit = step(1.0 - 0.05 * wear, hash13(floor(i.local * 420.0)));
            roughness = lerp(roughness, 0.5, wear * (0.35 + 0.4 * n) + grime * 0.3);
            albedo *= 1.0 - pit * 0.6;
            float spot = smoothstep(0.7, 0.8, n * 0.8 + wear * 0.35) * wear;
            albedo = lerp(albedo, float3(0.3, 0.14, 0.06), spot);
            metal *= 1.0 - spot;
            float dust = grime * 0.55 * (0.6 + 0.4 * n);
            albedo = lerp(albedo, float3(0.16, 0.13, 0.1), dust);
            metal *= 1.0 - dust * 0.6;
        }
    } else if (i.mat == MAT_CARGLASS) {
        albedo = float3(0.012, 0.014, 0.016);
        roughness = 0.03;
        mirror = 0.7;
        textured = false;
    } else if (i.mat == MAT_LAMP) {
        uint bits = (uint)(max(drawParams.w, 0.0) + 0.5);
        roughness = 0.1;
        mirror = 0.45;
        // The car's own lamp switches (vehicles/VehicleControls.h lampBits): right-side lamps carry
        // +0.25 on their kind; 65536 / 131072 a side's signal lit now, 1048576 / 2097152 signalling, 262144 high beams.
        bool rightSide = frac(i.uv.x) > 0.1;
        bool sigLit = (bits & (rightSide ? 131072u : 65536u)) != 0u;
        bool sigOn = (bits & (rightSide ? 2097152u : 1048576u)) != 0u;
        bool highBeam = (bits & 262144u) != 0u;
        if (i.uv.x < 0.5) {        // headlight: a chrome reflector behind clear glass
            albedo = float3(0.78, 0.8, 0.84);
            metal = 0.9;
            emissive = float3(1.0, 0.95, 0.86) * (highBeam ? 15.0 : ((bits & 1u) ? 10.0 : 0.0));
        } else if (i.uv.x < 1.5) { // tail light: deep red lens, brighter when braking; blinks when it signals
            // Off, a red lens still reads ruby by day: the chrome reflector behind it throws the daylight back.
            albedo = float3(0.78, 0.035, 0.03);
            mirror = 0.25;
            float brake = ((bits & 2u) && !sigOn) ? 7.0 : 0.0;
            float signal = sigOn ? (sigLit ? 8.0 : 0.0) : 0.0;
            emissive = float3(1.0, 0.03, 0.015) * (max(brake, signal) + ((bits & 1u) ? 3.0 : 0.0));
        } else if (i.uv.x < 2.5) { // reversing light
            albedo = float3(0.72, 0.72, 0.74);
            metal = 0.8;
            emissive = float3(1.0, 1.0, 1.0) * ((bits & 4u) ? 5.0 : 0.0);
        } else if (i.uv.x < 3.5) { // indicator
            albedo = float3(0.8, 0.36, 0.02);
            emissive = float3(1.0, 0.45, 0.04) * (sigLit ? 9.0 : 0.0);
        } else if (i.uv.x >= 6.75 && i.uv.x < 7.75) { // a thin LED tail strip: kind 1, brighter per area (GL comment)
            albedo = float3(0.78, 0.035, 0.03);
            mirror = 0.25;
            float brake = ((bits & 2u) && !sigOn) ? 14.0 : 0.0;
            float signal = sigOn ? (sigLit ? 14.0 : 0.0) : 0.0;
            emissive = float3(1.0, 0.03, 0.015) * (max(brake, signal) + ((bits & 1u) ? 4.5 : 0.0));
        } else if (i.uv.x >= 4.75 && i.uv.x < 5.75) { // a headlamp that's also the running light: lit with the ignition, brighter with the lights
            emissive = albedo * (highBeam ? 15.0 : (bits & 1u) ? 10.0 : (bits & 4096u) ? 7.0 : 0.0);
            albedo = float3(0.22, 0.22, 0.22) + albedo * 0.5;
            metal = 0.3;
        } else if (i.uv.x >= 7.75 && i.uv.x < 8.75) { // a truck's clearance / marker lamp (kind 8): its own colour, lit with the lights
            emissive = albedo * ((bits & 1u) ? 6.0 : 0.0);
            albedo = albedo * 0.6;
            metal = 0.0;
        } else {                   // a dashboard display: black glass, lit while the ignition is on (flag 4096)
            emissive = albedo * ((bits & 4096u) ? 2.2 : 0.0);
            albedo = float3(0.006, 0.007, 0.008);
            metal = 0.0;
            roughness = 0.05;
        }
        textured = false;
    }
    // A car's tyres and black plastic trim (draw bits 13-15 = how dirty): dried mud caked on the
    // sidewalls and the lower edges, lighter and duller than the rubber under it.
    {
        int cb = int(max(drawParams.w, 0.0) + 0.5);
        float cg = float((cb >> 13) & 7) / 7.0;
        // (Not on a person: Teo's draw flag 32768 is bit 15 of these too, and his dark olive jacket took
        // the caked mud as big pale and dark blotches. Only characters carry their own wetness.)
        if (i.mat == MAT_PLAIN && cg > 0.0 && !ownWet && i.uv.y > -0.5 && dot(albedo, float3(0.333, 0.333, 0.333)) < 0.06) { // uv.y -1 = inside the cabin
            float mn = valueNoise3(i.local * 11.0) * 0.6 + valueNoise3(i.local * 47.0) * 0.4;
            float caked = smoothstep(0.45, 0.8, mn + cg * 0.45 - 0.15) * cg;
            albedo = lerp(albedo, float3(0.2, 0.17, 0.13) * (0.8 + 0.4 * mn), caked * 0.9);
            albedo = lerp(albedo, float3(0.1, 0.09, 0.075), cg * 0.35); // a grey dust film
            roughness = lerp(roughness, 0.95, max(caked, cg * 0.5));
            mirror *= 1.0 - cg;
        }
    }
    // Weathering on the rest of the outside world: walls of plain and
    // concrete buildings (world-mapped textures only: not models), and pavement.
    if (gBounce.y >= 0.0 && textured && gLayers[i.layer].uvScale < 0.9) {
        if (wall && (i.mat == MAT_PLAIN || i.mat == MAT_CONCRETE)) {
            float amount = lerp(0.25, 0.8, hash12(floor(i.rawColor.rg * 255.0 + 0.5) + floor(P.xz / 40.0)));
            applyGrime(albedo, roughness, wallGrime(P, across, amount));
        } else if (!wall && (i.mat == MAT_ASPHALT || i.mat == MAT_CONCRETE)) {
            applyGrime(albedo, roughness, groundGrime(P));
        }
    }
    // Winter (S1): slush and black ice on the roads, then snow on whatever faces
    // up outdoors (not people, glass, lights or water). Deeper snow buries more:
    // a dusting leaves the grass and dark ground showing in drifts, ~8 cm covers it.
    float streetAcross = -1.0;
    float ruts = (gWinter.x > 0.001 || gWinter.y > 0.001) ? tyreRuts(P, streetAcross) : 0.0;
    bool street = streetAcross != -1.0 && !wall && normalize(i.nrm.xyz).y > 0.85 &&
                  abs(P.y) < 0.3 && (i.mat == MAT_ASPHALT || i.mat == MAT_PLAIN);
    if (!street) ruts = 0.0;
    // Lane and crosswalk paint vanish under packed snow and grime (it shows again in the ruts, greyed).
    if (street && i.mat == MAT_PLAIN) albedo = lerp(albedo, float3(0.1, 0.1, 0.1), clamp(gWinter.x + gWinter.y, 0.0, 1.0) * 0.8);
    if (i.mat == MAT_ASPHALT && !wall && (gWinter.y > 0.001 || gWinter.z > 0.001)) {
        float n = valueNoise(P.xz * 0.5);
        float sl = gWinter.y * smoothstep(0.2, 0.6, n * 0.6 + valueNoise(P.xz * 2.3) * 0.4 + gWinter.y * 0.3);
        if (street) {
            sl = gWinter.y * clamp((1.0 - ruts) * (0.75 + 0.5 * n), 0.0, 1.0);
            wet = max(wet, ruts * max(gWinter.y, gWinter.x));
        }
        albedo = lerp(albedo, float3(0.2, 0.18, 0.16), sl * 0.85); // grey-brown slush
        roughness = lerp(roughness, 0.18, sl);
        mirror = max(mirror, sl * 0.35);
        wet = max(wet, sl);
        float ic = gWinter.z * smoothstep(0.35, 0.65, valueNoise(P.xz * 0.3) + 0.3 * gWinter.z);
        albedo *= 1.0 - 0.35 * ic; // black ice: the dark road under a glaze
        roughness = lerp(roughness, 0.04, ic);
        mirror = max(mirror, ic * 0.7);
        N = normalize(lerp(N, float3(0.0, 1.0, 0.0), ic));
    }
    // Seasons S11: fallen leaves. Each 15 cm cell may hold a leaf (a rotated
    // oval with a midrib), two layers deep where it's thick; maple gold,
)HLSL" +
R"HLSL(    // orange and red, oak and linden brown, fading to brown and matting flat
    // as they age and get rained on. Most on lawns and in the woods, drifted
    // along pavements, thinner on roads (traffic and sweepers clear them).
    // (lawns are judged by their flat geometry: the grass photo's bumps tilt N)
    if (gAutumn.x > 0.01 && !wall && max(N.y, normalize(i.nrm.xyz).y) > 0.6 && !ownWet && !pane &&
        (i.mat == MAT_TERRAIN || i.mat == MAT_ASPHALT || i.mat == MAT_CONCRETE || (i.mat == MAT_FOLIAGE && normalize(i.nrm.xyz).y > 0.92)) &&
        !any(indoorLight(i.rel) > 0.0)) {
        // Lawns (flat foliage) hold them like open ground.
        float onIt = (i.mat == MAT_TERRAIN || i.mat == MAT_FOLIAGE) ? 1.0 : i.mat == MAT_CONCRETE ? 0.6 : 0.3;
        float drift = valueNoise(P.xz * 0.35 + float2(7.3, 1.9)) * 0.7 + valueNoise(P.xz * 1.6) * 0.3;
        float density = clamp(gAutumn.x * onIt * (0.35 + 1.1 * drift), 0.0, 0.95);
        float cover = 0.0;
        float3 leafCol = float3(0.0, 0.0, 0.0);
        for (int layer = 0; layer < 2; ++layer) {
            float2 q = P.xz * 6.5 + float2(float(layer) * 0.47, float(layer) * 0.31);
            float2 c = floor(q);
            float h = hash12(c + float(layer) * 17.0);
            if (h > density) continue;
            float2 d = frac(q) - 0.5 - (float2(hash12(c + 3.1), hash12(c + 7.7)) - 0.5) * 0.35;
            float a = hash12(c + 11.3) * 6.2832;
            float2 r = float2(cos(a) * d.x + sin(a) * d.y, -sin(a) * d.x + cos(a) * d.y);
            float size = 0.24 + 0.12 * hash12(c + 5.5);
            float e = length(r * float2(1.0, 1.7)) / size;
            float shape = 1.0 - smoothstep(0.85, 1.0, e + 0.12 * sin(atan2(r.y, r.x) * 5.0)); // lobed edge
            if (shape <= 0.0) continue;
            float k = hash12(c + 23.9);
            float3 col = k < 0.35 ? float3(0.62, 0.42, 0.06) : k < 0.6 ? float3(0.66, 0.26, 0.04) : k < 0.75 ? float3(0.48, 0.07, 0.04)
                     : float3(0.32, 0.2, 0.08);
            col = lerp(float3(0.22, 0.14, 0.07), col, gAutumn.y * (0.6 + 0.4 * hash12(c + 2.2)));
            col *= 1.0 - 0.35 * smoothstep(0.03, 0.0, abs(r.x)) * step(e, 0.8); // the midrib
            col *= 0.85 + 0.3 * hash12(c + 9.4);
            leafCol = lerp(leafCol, col, shape);
            cover = max(cover, shape);
        }
        if (cover > 0.0) {
            float wetLeaf = max(gAutumn.z, wet);
            leafCol *= 1.0 - 0.35 * wetLeaf;
            albedo = lerp(albedo, leafCol, cover);
            roughness = lerp(roughness, lerp(0.75, 0.35, wetLeaf), cover);
            mirror *= 1.0 - cover;
            N = normalize(lerp(N, float3(0.0, 1.0, 0.0), 0.5 * cover));
        }
    }
    bool snowable = i.noSnow < 0.5 && !ownWet && !pane && !grassDraw &&
        (i.mat == MAT_PLAIN || i.mat == MAT_FACADE || i.mat == MAT_ASPHALT || i.mat == MAT_CONCRETE ||
         i.mat == MAT_FOLIAGE || i.mat == MAT_PAINT || i.mat == MAT_METAL || i.mat == MAT_TERRAIN || leaves) &&
        !(abs(i.uv.y + 1.0) < 2e-3 && (i.mat == MAT_PLAIN || i.mat == MAT_PAINT || i.mat == MAT_METAL)) /* a car's cabin (uv.y -1): no snow or hoar frost inside it (round 8 found rime on the wheel and console) */;
    // An aircraft carries its own snow (params.z = -2 - load, none of the flags that use z; x and y 0, so its
    // paint takes no tint): the ground's cover is laid in the world and would slide over it as it moves, so on
    // it the cover is laid in the mesh's own frame, `load` (0..1) of the ground's depth (snowed on parked,
    // blown off on the take-off run).
    uint ownBits = (uint)(max(drawParams.w, 0.0) + 0.5);
    bool ownFrame = drawParams.z < -1.5 && (ownBits & (512u | 1024u | 4096u | 8192u)) == 0u;
    bool ownSnow = ownFrame;
    float2 snowXZ = ownFrame ? i.objPos.xz : P.xz;
    float ownDepth = ownFrame ? gSnow.y * saturate(-drawParams.z - 2.0) : -1.0;
    // Trees carry their own snow (trees T8): what their boughs caught and
    // haven't shed yet, worked out per stand of trees from the weather.
    float treeSnow = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 4096u) != 0u ? floor(max(drawParams.z, 0.0)) * 0.01 : -1.0;
    // The side of the bough or needle spray we're looking at, from its real
    // shape (the shading normals of a crown are bent outward for its light):
    // seen from below, the snow on top is hidden.
    float3 faceN = normalize(cross(ddx(P), ddy(P)));
    if (dot(faceN, V) < 0.0) faceN = -faceN;
    if (snowable && N.y > 0.25 && (ownFrame ? ownDepth > 0.0005 : (gSnow.y > 0.0005 || P.y > gWinter.w - 120.0 || treeSnow > 0.0)) &&
        !any(indoorLight(i.rel) > 0.0)) {
        float n1 = valueNoise(snowXZ * 0.9), n2 = valueNoise(snowXZ * 0.11), n3 = valueNoise(snowXZ * 4.3);
        float drift = n2 * 0.6 + n1 * 0.3 + n3 * 0.1;
        // Up the Ironbacks it stays white above the season's snow line.
        // Only the land itself and its plants: a tower's roof in the city isn't
        // above any snow line (and the weather's own tiles bring the mountain towns theirs).
        bool natural = i.mat == MAT_TERRAIN || i.mat == MAT_ROCK || i.mat == MAT_FOLIAGE || leaves;
        // Below the Ironbacks' upper slopes (~350 m) the snow lying is the
        // weather's own (thaws and bare spells show); above, the season's pack holds.
        float mtnLine = max(gWinter.w, 350.0);
        float mtn = natural ? smoothstep(mtnLine, mtnLine + 90.0, P.y + (valueNoise(P.xz * 0.01) - 0.5) * 90.0) : 0.0;
        float depth = ownFrame ? ownDepth : max(gSnow.y, mtn * 0.3);
        float cover = smoothstep(drift * 0.07 - 0.005, drift * 0.07 + 0.02, depth) * (i.mat == MAT_TERRAIN ? smoothstep(0.3, 0.65, N.y) : smoothstep(0.5, 0.85, N.y)); // 30 cm holds on slopes to ~45-50 deg
        bool road = i.mat == MAT_ASPHALT;
        // Pavements at street level get shovelled, salted and trodden: a wandering
        // bare strip, grey trampled snow either side, white only along the edges.
        if (i.mat == MAT_CONCRETE && P.y < 30.0) {
            float path = smoothstep(0.35, 0.6, valueNoise(P.xz * 0.35) * 0.7 + n3 * 0.3);
            cover *= lerp(0.08, 1.0, path);
        }
        float windrow = 0.0;
        if (street) {
            float rs = gWinter.x;
            float packedSnow = rs * (1.0 - ruts * lerp(0.97, 0.7, rs * rs)) * (0.8 + 0.2 * n1);
            if (streetAcross >= 0.0) {
                float edge = min(streetAcross, gCityGrid.w - streetAcross);
                windrow = smoothstep(1.2, 0.35, edge + 0.3 * (n1 - 0.5)) * smoothstep(0.01, 0.06, gSnow.y);
            }
            cover = min(cover, max(packedSnow, windrow));
        } else if (road) // what's left on the road after the plows and tyres: packed patches, bare ruts
            cover = min(cover, gWinter.x * smoothstep(0.25, 0.75, n1 * 0.7 + n3 * 0.3 + gWinter.x * 0.5));
        float fresh = clamp(gSnow.z, 0.0, 1.0);
        float3 snowCol = lerp(float3(0.62, 0.63, 0.66), float3(0.88, 0.9, 0.94), fresh * 0.7 + 0.3) * (0.92 + 0.08 * n3);
        if (road) snowCol = lerp(float3(0.5, 0.49, 0.48), snowCol, 0.45); // packed and tyre-grey
        if (street)
            snowCol = lerp(lerp(float3(0.36, 0.33, 0.3), snowCol, 0.8 - 0.7 * ruts), lerp(snowCol, float3(0.62, 0.6, 0.57), 0.25), windrow);
        // Trees: snow sits on the tops of the boughs, the dark needles and
        // leaves show beneath (the trees' own snow-laden look comes with them).
        if (treeSnow >= 0.0) {
            // Clumps on the upper side of every bough and twig, the dark
            // needles showing beneath and between; more of it the fuller they are.
            float clump = valueNoise(P.xz * 1.9 + float2(P.y * 1.3, -P.y * 0.7)) * 0.65 + n3 * 0.35;
            cover = smoothstep(clump - 0.08, clump + 0.08, treeSnow * 0.8) * smoothstep(0.15, 0.6, faceN.y) * smoothstep(0.0, 0.4, N.y);
        } else if (leaves || i.mat == MAT_FOLIAGE) {
            // Bushes hold some on top; a lawn (a flat, level foliage sheet) is buried like the ground.
            float lawn = smoothstep(0.97, 0.995, abs(faceN.y)) * (leaves ? 0.0 : 1.0);
            cover *= lerp(0.55 * smoothstep(0.6, 0.9, N.y), 1.0, lawn);
        }
        if (road && !street) cover *= 0.85;
        // Fresh snow glitters: single ice crystals catch the light as you move.
        float glint = fresh * step(0.985, hash12(floor(P.xz * 180.0) + floor(dot(V, float3(13.1, 7.7, 3.3)) * 3.0)));
        albedo = lerp(albedo, snowCol, cover);
        roughness = lerp(roughness, lerp(0.72, 0.2, glint), cover);
        metal = lerp(metal, 0.0, cover);
        mirror *= 1.0 - cover;
        f0s = lerp(f0s, 0.02 + 0.4 * glint, cover);
        N = normalize(lerp(N, float3(0.0, 1.0, 0.0), cover * 0.6));
        texAO = lerp(texAO, 1.0, cover * 0.5);
        wet *= 1.0 - cover;
    }
    // Winter S7: hoar frost after a clear, still, freezing night: a thin rime
    // of crystals, the surface still showing through (see the GL twin).
    if (snowable && !ownSnow && gSeason.y > 0.01 && N.y > 0.3 && !any(indoorLight(i.rel) > 0.0)) {
        bool plantish = i.mat == MAT_TERRAIN || leaves || i.mat == MAT_FOLIAGE;
        float onIt = plantish ? 1.0 : i.mat == MAT_ASPHALT ? 0.35 : 0.75;
        if (i.mat == MAT_PAINT) onIt = 0.0;
        float fine = valueNoise(P.xz * 37.0);
        float patchy = valueNoise(P.xz * 1.7) * 0.6 + valueNoise(P.xz * 6.0) * 0.4;
        float fr = gSeason.y * onIt * smoothstep(0.3, 0.7, N.y) * smoothstep(0.55 - 0.45 * gSeason.y, 0.8 - 0.3 * gSeason.y, patchy) *
                   (0.55 + 0.45 * fine);
        float sparkle = step(0.988, hash12(floor(P.xz * 260.0) + floor(dot(V, float3(11.7, 5.3, 9.1)) * 4.0)));
        float3 rime = float3(0.80, 0.84, 0.90) * (0.8 + 0.2 * fine);
        albedo = lerp(albedo, max(albedo, rime), fr * (plantish ? 0.62 : 0.55));
        roughness = lerp(roughness, lerp(0.6, 0.15, sparkle), fr);
        f0s = lerp(f0s, 0.02 + 0.5 * sparkle, fr);
        mirror *= 1.0 - fr;
    }
    // Winter S6: people out in falling snow wear a dusting of it on their
    // shoulders, hats and sleeves (stuck to the cloth, not the world, so it
    // walks with them); they shake off what builds up, so it follows the
    // snowfall now rather than piling up.
    if (i.noSnow > 0.5 && i.mat == MAT_PLAIN && !pane && gSnow.x > 0.03 && gSnow.w > 0.3 && N.y > 0.3 &&
        !any(indoorLight(i.rel) > 0.0)) {
        float fall = smoothstep(0.03, 1.2, gSnow.x) * smoothstep(0.3, 0.8, gSnow.w);
        float flakes = valueNoise(i.uv * 90.0) * 0.6 + valueNoise(i.uv * 23.0) * 0.4;
        float dust = smoothstep(0.35, 0.85, N.y) * smoothstep(0.75 - 0.45 * fall, 0.95 - 0.3 * fall, flakes) * fall;
        albedo = lerp(albedo, float3(0.86, 0.88, 0.92), dust);
        roughness = lerp(roughness, 0.7, dust);
        mirror *= 1.0 - dust;
        wet *= 1.0 - dust;
    }
    // Wild grass sinks into deep snow.
    if (grassDraw && gSnow.y > 0.02 && hash12(floor(P.xz * 7.0)) < smoothstep(0.01, 0.08, gSnow.y)) discard;
    // While it rains, drops ring the water lying on flat ground (strongest in puddles).
    if (gWind.z > 0.0 && !wall && N.y > 0.7 && wet > 0.0 && !ownWet) {
        float2 rg = rainRipples(P.xz, gTime) * gWind.z * wet * (1.0 - smoothstep(10.0, 25.0, dist));
        N = normalize(N + float3(rg.x, 0.0, rg.y) * (0.04 + 0.3 * mirror));
    }
    // Wet surfaces are darker (water fills the pores) and much smoother.
    // Wet plants and soil drink the water: a little darker, a soft sheen, no mirror.
    bool plant = i.mat == MAT_FOLIAGE || leaves || i.mat == MAT_TERRAIN;
    // People: their own wetness (Teo, CharacterGrime) or, for the crowd, a
    // share of the street's (umbrellas, awnings, coats shed it): never the
    // ground's puddle mirror, which made clothes and skin look oiled.
    bool person = ownWet || i.noSnow > 0.5;
    if (person && !ownWet) wet *= 0.4;
    // Clothes, shoes and bags are fabric and worn leather: matte, whatever the
)HLSL" +
R"HLSL(    // baked map says (no plastic sheen on a tee or a trainer).
    // Woven cloth (cotton, denim, wool) is rough through and through, 0.75-0.9; only what the map
    // bakes really smooth (leather, vinyl, a nylon shell) keeps a soft sheen. At 0.58 for everything a
    // tee or a pair of jeans shone like spandex: the oily, slick look on the crowd.
    if (person && i.mat == MAT_PLAIN && !strands) roughness = roughness < 0.4 ? max(roughness, 0.62) : max(roughness, 0.78);
    if (person) {
        // On people: wet skin darkens a touch under a thin bright film; wet
        // cloth drinks the water and goes much darker, with only a soft sheen
        // (water fills the weave); hair is handled above; blood keeps its own.
        if (skinLit) {
            albedo *= lerp(1.0, 0.86, wet);
            roughness = lerp(roughness, min(roughness, 0.3), wet); // a thin film, not a glaze
        } else if (!strands && i.mat != MAT_EYE && i.mat != MAT_BLOOD) {
            // (bright cotton darkens most: wet, it lets light into the weave and out the far side)
            float bright = dot(albedo, float3(0.333, 0.333, 0.333));
            albedo *= lerp(1.0, lerp(0.5, 0.36, clamp(bright * 1.5, 0.0, 1.0)), wet);
            roughness = lerp(roughness, max(roughness * 0.85, 0.55), wet); // water fills the weave: no gloss
        }
    } else {
        // Wetness W5: every material wets and dries its own way (see the OpenGL copy).
        bool sealed = i.mat == MAT_PAINT || i.mat == MAT_METAL || i.mat == MAT_CARGLASS || i.mat == MAT_GLASS ||
                      i.mat == MAT_WINDOW || i.mat == MAT_LAMP || i.mat == MAT_SIGN || i.mat == MAT_EMISSIVE ||
                      i.mat == MAT_WATER || i.mat == MAT_ICE || i.mat == MAT_BLOOD || i.mat == MAT_RAIN || i.mat == MAT_NEON || pane;
        bool sheltered = any(indoorLight(i.rel) > 0.0);
        float soak = sheltered ? 0.0 : saturate(gWetFx.x);
        if (sealed) {
            float amount = sheltered ? 0.0 : saturate(max(gWetFx.y, smoothstep(0.1, 1.5, gRainFx.x)));
            bool glassy = i.mat == MAT_CARGLASS || i.mat == MAT_GLASS || i.mat == MAT_WINDOW;
            if (wall && i.mat != MAT_CARGLASS && i.mat != MAT_PAINT) {
                float drive = saturate(-dot(N.xz, gWind.xy) / 6.5);
                amount *= 0.15 + 0.85 * drive;
            }
            if ((glassy || i.mat == MAT_PAINT) && amount > 0.01 && dot(N, V) > 0.0) {
                float running = smoothstep(0.3, 4.0, gRainFx.x) * (sheltered ? 0.0 : 1.0);
                float cover;
                float3 Nd = waterOnPane(i.objPos, normalize(i.objNrm), normalize(i.objUp), N, amount * (i.mat == MAT_PAINT ? 0.85 : 1.0),
                                        running, gTime, i.mat == MAT_PAINT ? 0.009 : 0.014, dist, cover);
                N = Nd;
                roughness = lerp(roughness, 0.03, cover);
                if (i.mat == MAT_PAINT) mirror = max(mirror, cover * 0.4);
                roughness = lerp(roughness, max(roughness, 0.14), amount * smoothstep(5.0, 14.0, dist) * (glassy ? 1.0 : 0.4));
            }
            if (i.mat == MAT_METAL) roughness = lerp(roughness, roughness * 0.6, max(wet, amount));
        } else {
            float surf;
            if (wall) {
                float drive = saturate(-dot(N.xz, gWind.xy) / 6.5);
                float streak = valueNoise(float2(across * 2.3, P.y * 0.12)) * 0.6 + valueNoise(float2(across * 9.0, P.y * 0.7)) * 0.4;
                float rainNow = sheltered ? 0.0 : smoothstep(0.2, 8.0, gRainFx.x) * (0.12 + 0.88 * drive);
                surf = saturate(max(rainNow, soak * (0.2 + 0.8 * drive)) * (0.45 + 0.75 * streak) - 0.05);
                if (plant) surf *= 0.6;
            } else {
                float hi = valueNoise(P.xz * 1.7) * 0.55 + valueNoise(P.xz * 7.3) * 0.3 + valueNoise(P.xz * 0.23) * 0.15;
                surf = smoothstep(hi - 0.12, hi + 0.12, wet * 1.3 - 0.15);
                if (i.mat == MAT_ASPHALT) surf = max(surf, wet > 0.99 ? 1.0 : 0.0);
            }
            if (sheltered) surf = 0.0;
            float inside = soak;
            if (i.mat == MAT_CONCRETE) {
                float2 tile = frac(P.xz / 2.0);
                float joint = (!wall && (min(tile.x, 1.0 - tile.x) < 0.02 || min(tile.y, 1.0 - tile.y) < 0.02)) ? 1.0 : 0.0;
                inside = soak * max(smoothstep(0.25, 0.75, valueNoise(P.xz * 0.8) * 0.7 + soak * 0.5), joint);
            } else if (i.mat == MAT_ASPHALT) {
                inside = soak * 0.3;
            } else if (i.mat == MAT_TERRAIN || i.mat == MAT_ROCK || i.mat == MAT_FACADE || i.mat == MAT_PLAIN) {
                inside = soak * smoothstep(0.2, 0.6, valueNoise(P.xz * 0.5 + P.y * 0.3) * 0.6 + soak * 0.6);
            }
            if (wall) inside = 0.0;
            float dark = max(surf, inside * 0.85);
            float k = i.mat == MAT_ASPHALT ? 0.55 : i.mat == MAT_CONCRETE ? 0.64 : i.mat == MAT_FACADE ? 0.6 :
                      i.mat == MAT_TERRAIN ? 0.7 : (leaves || i.mat == MAT_FOLIAGE) ? 0.85 : i.mat == MAT_ROCK ? 0.62 : 0.68;
            albedo *= lerp(1.0, k, dark);
            float gloss = surf * (wall ? 0.6 : 1.0);
            float rWet = i.mat == MAT_ASPHALT ? 0.12 : i.mat == MAT_CONCRETE ? 0.3 : plant ? 0.45 : wall ? 0.4 : 0.22;
            roughness = lerp(roughness, min(roughness, rWet), gloss);
            mirror = max(mirror, gloss * (wall ? 0.0 : (plant ? 0.03 : i.mat == MAT_ASPHALT ? 0.25 : 0.1)));
            wet = gloss;
        }
    }

    // A jacket's folds: where the pose bunches the cloth up (ClothSim.cpp, updateFolds) ridges rise
    // across it, and go again as he straightens. In the fabric's own metres, so they stay put on it.
    if (person && textured && i.mat == MAT_PLAIN && i.skinDetail.x > 0.02) {
        float deep = smoothstep(0.10, 1.0, i.skinDetail.x) * (1.0 - smoothstep(6.0, 14.0, length(i.rel)));
        deep *= 1.0 - smoothstep(0.82, 0.87, roughness); // (the knitted cuffs and band stretch, they don't crease)
        if (deep > 0.01) {
            float2 m = i.uv * 1.15;
            const float e = 0.0015;
            float h0 = clothFold(m), hu = clothFold(m + float2(e, 0.0)), hv = clothFold(m + float2(0.0, e));
            float3 bump = normalize(float3((h0 - hu) / e, (hv - h0) / e, 1.0 / max(0.0036 * deep, 1e-5)));
            N = perturbNormal(N, P, i.uv, bump);
            texAO *= 1.0 - 0.35 * deep * (1.0 - h0);
        }
    }

    // People are not walls: the darker foot of a building fell on them too, and
    // its on/off test (wall) drew outlines round every fold and cheek it crossed.
    bool body = person || skinLit || i.mat == MAT_EYE || i.mat == MAT_STRANDS;
    // Teeth, gums and tongue carry how much light gets in to them (pack.py: u = -9, v = the share).
    const bool teeth = i.mat == MAT_PLAIN && person && i.layer < 0.0 && abs(i.uv.x + 9.0) < 0.01;
    if (teeth) texAO = saturate(i.uv.y);
    float ao = texAO * (wall && !body && i.mat != MAT_WINDOW ? lerp(0.6, 1.0, smoothstep(0.0, 3.0, P.y)) : 1.0);
    // (for the ground: people near a car keep their own shade)
    float contact = body ? 1.0 : groundOcclusion(i.rel, N);
    ao *= contact;
    float tubeRough = roughness; // for a room's chrome: a thin tube keeps its streaks until it is a few pixels wide
    // Specular anti-aliasing (Tokuyoshi & Kaplanyan 2019): where the normal
    // swings within a pixel (ripples, rain rings, window reveals, far-off
    // bumps) the highlight is spread over the pixel instead of flashing as one
    // over-bright dot. Widens alpha^2 by the normal's screen-space variance.
    {
        float3 dNx = ddx(N), dNy = ddy(N);
        float kernel = min(0.5 * (dot(dNx, dNx) + dot(dNy, dNy)), 0.18);
        float a2 = roughness * roughness * roughness * roughness;
        float wide = sqrt(sqrt(saturate(a2 + kernel)));
        tubeRough = lerp(roughness, wide, smoothstep(0.010, 0.035, kernel));
        roughness = wide;
    }
    float NdotV = max(dot(N, V), 1e-4);
    float a = max(roughness * roughness, 0.002);
    float3 f0 = lerp(f0s.xxx, albedo, metal);
    float3 diffuseColor = albedo * (1.0 - metal);

    // The static world (params.w flag 64) is on the city's grid: a blackout puts its lights out.
    float grid = 1.0;
    if ((((uint)(max(drawParams.w, 0.0) + 0.5)) & 64u) != 0u) {
        grid = gridPower(P.xz);
        if (i.mat == MAT_FACADE || i.mat == MAT_WINDOW || i.mat == MAT_GLASS || i.mat == MAT_SIGN ||
            i.mat == MAT_EMISSIVE || i.mat == MAT_INTERIOR || i.mat == MAT_LIGHTSPRITE)
            emissive *= grid;
    }
    float3 color;
    float3 ambientPart = 0.0;
    // Interior surfaces take the room's own light where the game has given the room one (see GL).
    float3 volumeLight = indoorLight(i.rel);
    float3 roomLight = i.mat == MAT_INTERIOR ? (any(volumeLight > 0.0) ? volumeLight * 1.05
                                                : float3(1.0, 0.9, 0.76) * 1.05 * lerp(0.05, 1.0, grid) * lerp(1.0, 0.2, gNightLights))
                                             : volumeLight;
    bool indoors = any(roomLight > 0.0);
    float roomMirror = 0.0;
    // Light hair passes light on down between its strands, dark hair swallows it: blonde stays bright all through.
    if (strandRibbon) strandShade = lerp(lerp(0.40, 0.7, saturate(max(albedo.r, max(albedo.g, albedo.b)) * 2.5)), 1.0, strandShade);
    if (indoors) {
        // Indoors: lit by the room's ceiling lights instead of the sun and sky.
        float up = max(N.y, 0.0), down = max(-N.y, 0.0);
        float lightAmount = 0.75 + 0.55 * up - 0.35 * down + 0.16 * N.x + 0.07 * N.z; // a little stronger from the window side
        float3 Lc = normalize(float3(0.2, 1.0, 0.3));
        float3 H = normalize(Lc + V);
        float NdotL = saturate(dot(N, Lc));
        float3 spec = D_GGX(saturate(dot(N, H)), a) * V_SmithGGX(NdotV, NdotL, a) * fresnelSchlick3(f0, saturate(dot(V, H)));
        // The room in its shine: a glint on lacquer and leather, and all there is to see of bare metal.
        float3 roomLo, roomHi;
        roomAround(i.rel, roomLo, roomHi);
#ifndef PROBE
        if (metal > 0.9 && gReflections > 0.0) roughness = tubeRough; // (temporal AA smooths what the mirror pass adds)
#endif
        float2 roomBrdf = envBRDF(NdotV, roughness);
        float3 shine = roomReflection(reflect(-V, N), roughness, roomLo, roomHi) * (f0 * roomBrdf.x + roomBrdf.y);
        shine *= saturate(pow(NdotV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao); // creases don't gleam (Lagarde 2014)
#ifndef PROBE
        // A mirror (or polished chrome): the composite pass adds what it reflects, as it can see what stands about.
        // (Bit by bit as it gets smoother: chrome's own smears cross any hard limit and showed as blotches.)
        roomMirror = metal > 0.9 && gReflections > 0.0 ? 1.0 - smoothstep(0.08, 0.26, roughness) : 0.0;
        float mirrored = saturate(luminance(f0 * roomBrdf.x + roomBrdf.y) * gReflections);
        shine *= (1.0 - roomMirror) / max(1.0 - mirrored * roomMirror, 0.05); // (what it mirrors is mixed in over this)
#endif
        gInRoom = true;
        gRoomLo = roomLo;
        gRoomHi = roomHi;
        color = (diffuseColor * lightAmount * ao + spec * NdotL * 0.15 + shine) * roomLight + emissive +
                localLights(i.rel, i.svPos.xy, N, V, diffuseColor, f0, a, NdotV) * ao; // the furniture's own lamps, in this room
        // The room's own ceiling lamps: pools of light under each fitting, falling off to the corners.
        color += localLightsOf(i.rel, i.svPos.xy, N, V, diffuseColor, f0, max(a, 0.25), NdotV, true) * ao; // rough: no sparkle off plaster
        ambientPart = (diffuseColor * lightAmount * ao + shine * 0.6) * roomLight * 0.78;
        if (strandRibbon) {
            // Hair under the ceiling lights: the same lobes as in the sun (lit like plaster, a dark head went flat black).
            float3 T = normalize(strandT), s1, s2;
            float one = frac(sin(dot(i.rawColor, float3(269.5, 183.3, 246.1))) * 43758.5453);
            float3 hshine = hairLobes(T, V, Lc, albedo, 0.48, s1) + hairLobes(T, V, normalize(float3(-0.5, 0.8, -0.35)), albedo, 0.48, s2) * 0.7;
            color = ((s1 + 0.7 * s2) * (0.55 + 0.75 * frac(one * 7.31)) + hshine * i.strand * (0.15 + 1.1 * one * one)) * PI * 3.2 * ao * roomLight + emissive;
            ambientPart = color * 0.5;
        }
        if (i.mat == MAT_INTERIOR) {
            float v = 0.9 + 0.15 * valueNoise(i.uv * 2.0); // on the surface's own coordinates: world ones slid over a moving lift car's floor and walls
            color *= v;
            ambientPart *= v;
        }
        mirror = 0.0;
    } else {
        float viewDepth = dot(i.rel, gCameraForward);
        // People (skin, eyes, hair, their clothes): a soft penumbra (see sunShadow).
        bool personShade = i.mat == MAT_SKIN || i.mat == MAT_EYE || i.mat == MAT_STRANDS || ownWet || i.noSnow > 0.5;
        float shadow = sunShadow(i.rel, normalize(i.nrm), viewDepth, personShade ? (i.mat == MAT_SKIN ? 3.0 : 3.6) : 0.0, i.mat == MAT_SKIN) * contact * cloudShadow(i.rel + gCameraPos);
        gemSun = shadow;
        // The deepest creases (shut lips, nostrils, eye corners) are finer than the shadow map: the baked shade keeps the sun out.
        if (i.mat == MAT_SKIN) shadow *= smoothstep(0.08, 0.40, (texAO - 0.2) / 0.8);
        if (teeth) shadow *= smoothstep(0.30, 0.7, texAO); // his head is too close to itself to be in the sun's shadow map
        float NdotLraw = dot(N, L);
        float NdotL = saturate(NdotLraw);
        float3 H = normalize(L + V);
        float NdotH = saturate(dot(N, H));
        float3 F = fresnelSchlick3(f0, saturate(dot(V, H)));
)HLSL" +
R"HLSL(        float3 radiance = gSunColor * gSunIntensity * PI;
        float3 diffuse = diffuseColor / PI * (1.0 - F);
        if (skinLit) {
            // Subsurface scattering: light enters the skin and comes out a
            // little further on, red travelling furthest (blood), so the
            // shadow line is soft and warm and the fine bumps soften in red.
            diffuse = diffuseColor / PI * skinScatter(normalize(i.nrm), N, L);
            NdotL = 1.0;
        } else if (i.mat == MAT_EYE) {
            diffuse = diffuseColor / PI * saturate((NdotLraw + 0.2) / 1.2);
            NdotL = 1.0;
        }
        if (leaves) {
            // Light passes through thin leaves: a soft glow on the shaded
            // side, strongest looking toward the sun.
            float wrap = saturate((NdotLraw + 0.6) / 1.6);
            float through = pow(saturate(dot(-V, L)), 3.0) * 0.6 + 0.25;
            diffuse = diffuseColor / PI * (wrap * 0.8 + through * saturate(-NdotLraw + 0.3) * float3(0.9, 1.0, 0.55));
            NdotL = 1.0;
        }
        // The sun is a disc 0.53 degrees across, not a point: same widening as the lamps.
        float3 spec = D_GGX(NdotH, min(a + 0.0016, 1.0)) * V_SmithGGX(NdotV, saturate(NdotLraw), a) * F * saturate(NdotLraw);
        if (i.mat == MAT_PAINT && paintFlake > 0.0) {
            // Metallic flake glints (see the GL twin).
            float3 cell = floor(P * 1500.0);
            float3 tilt = float3(hash12(cell.xy + cell.z * 0.37), hash12(cell.yz + 11.3), hash12(cell.zx + 5.1)) - 0.5;
            float3 fn = normalize(N + tilt * 0.7);
            float fade = saturate(1.0 - dist / 14.0);
            float g = pow(saturate(dot(fn, H)), 900.0) * step(0.5, hash12(cell.xz * 1.7 + cell.y));
            float3 fc = lerp(float3(1.0, 1.0, 1.0), albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02), 0.55);
            spec += fc * (g * 0.7 * paintFlake * fade * saturate(NdotLraw));
        }
        if (skinLit) {
            // Two highlights: the oily film (sharp) and the skin's own roughness (broad).
            // (The film is thin and broken up by the pores: a quarter of the light, and not mirror sharp: see the GL shader.)
            float a1 = max(a * 0.7, 0.002), a2 = min(a * 1.7, 1.0);
            spec = (D_GGX(NdotH, a1 + 0.0016) * V_SmithGGX(NdotV, saturate(NdotLraw), a1) * 0.25 +
                    D_GGX(NdotH, a2) * V_SmithGGX(NdotV, saturate(NdotLraw), a2) * 0.75) * F * saturate(NdotLraw);
            if (!skinDetail) spec *= specOcclusion(NdotV, ao, roughness); // (no pore map: at least its creases hold no highlight)
        }
        if (skinDetail) spec *= skinCavity * specOcclusion(NdotV, ao, roughness);
        if (person && i.mat == MAT_PLAIN && !strands && metal < 0.5) {
            // Fabric: a little of the broad highlight, the rest as sheen.
            float3 sheenCol = lerp(albedo, float3(1.0, 1.0, 1.0), 0.12) * 0.22 * smoothstep(0.0, 0.4, NdotLraw); // (eases in: folds just past the shadow line flashed grey)
            spec = spec * 0.08 + sheenCol * D_Charlie(NdotH, 0.65) * V_Neubelt(NdotV, max(saturate(NdotLraw), 1e-4)) * saturate(NdotLraw);
        }
        if (strands) {
            // Hair: a sharp white sheen and a softer tinted one, both running
            // across the strands (Kajiya-Kay), and light that wraps around.
            float3 T = strandT - N * dot(strandT, N);
            T = dot(T, T) > 1e-12 ? normalize(T) : float3(0.0, 1.0, 0.0);
            float wrap = saturate((NdotLraw + 0.5) / 1.5);
            float t1 = dot(T, H);
            float3 T2 = normalize(T + N * 0.2);
            float t2 = dot(T2, H);
            float s1 = pow(sqrt(max(1.0 - t1 * t1, 0.0)), 140.0);
            float s2 = pow(sqrt(max(1.0 - t2 * t2, 0.0)), 28.0);
            float3 tint = albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02);
            diffuse = diffuseColor / PI * wrap;
            NdotL = 1.0;
            spec = (0.085 * s1 + tint * 0.075 * s2) * (1.0 + 1.6 * wet) * saturate(NdotLraw * 0.8 + 0.25); // silky
        }
        if (strandRibbon) {
            float3 scatter;
            // A thin glint on the strands on top (short hairs lying on the skin: less of it).
            spec = hairLobes(normalize(strandT), V, L, albedo, lerp(0.34, 0.30, wet), scatter) * (1.0 + 0.8 * wet) * i.strand * strandShade * 0.75 // (once, not squared: squared, only the top strands glinted, each a lone bright dash)
                   * (1.4 - 0.85 * smoothstep(0.55, 1.0, i.uv.y));
            scatter *= strandShade;
            diffuse = scatter;
        }
        if (fur) {
            // Fur: light wraps round and scatters through the coat (soft terminator,
            // a fuzzy glow at the rim), with a dull sheen running across the hairs,
            // which stand a little off the skin (Kajiya-Kay on the tilted strand).
            // The hair's direction: down the coat as it hangs (the smooth normal's own slope,
            // so the sheen flows across the body instead of banding with its triangles).
            float3 T = float3(0.0, -1.0, 0.0) - N * (-N.y);
            T = dot(T, T) > 1e-6 ? normalize(T) : normalize(strandT - N * dot(strandT, N) + float3(1e-4, 0.0, 0.0));
            T = normalize(T + N * (0.35 + 0.5 * furH));
            float wrap = saturate((NdotLraw + 0.55) / 1.55);
            float t1 = dot(T, H);
            float t2 = dot(normalize(T + N * 0.3), H);
            float s1 = pow(sqrt(max(1.0 - t1 * t1, 0.0)), 60.0);
            float s2 = pow(sqrt(max(1.0 - t2 * t2, 0.0)), 12.0);
            float3 tint = albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.02);
            float rim = pow(1.0 - saturate(dot(N, V)), 3.0) * 0.35;
            diffuse = diffuseColor / PI * (wrap + rim * saturate(NdotLraw + 0.4));
            NdotL = 1.0;
            spec = (0.04 * s1 + tint * 0.06 * s2) * (1.0 + 1.2 * wet) * saturate(NdotLraw * 0.8 + 0.25) * furShade;
        }
        float3 direct = (diffuse * NdotL + spec) * radiance * shadow;
        if (skinDetail && skinThin > 0.01) {
            // Back-lit: the sun through ears, nostrils, lips and fingers (the
            // baked thinness picks the distance through; thick parts pass nothing).
            // The sun shadow only says whether a building or a tree is in the way.
            // The far side must be in the sun too (see the GL shader: no glow through a lid under the brow).
            float through = saturate(0.3 - NdotLraw);
            float3 tr = skinTransmittance(lerp(2.6, 0.55, skinThin)) * skinThin * 0.15; // (an ear glows, it is not a lamp)
            float farSide = sunShadowAt(i.rel - normalize(i.nrm) * 0.012, viewDepth);
            direct += diffuseColor * tr * through * radiance / PI * shadow * farSide * saturate(1.4 * ao) * smoothstep(0.24, 0.5, texAO); // (never on the inner side of a lip)
        }

        float3 hemi = lerp(gGroundBounce, gSkyZenith * 0.6 + gSkyHorizon * 0.4, N.y * 0.5 + 0.5);
        // The inside of a car (uv.y -1 cabin trim and bay parts, -2 clear-coated cabin parts):
        // daylight reaches it from every side and bounces round the trim; lifted in daylight only
        // (see the OpenGL lit shader).
        if ((i.layer < 0 || carTrim) && (i.mat == MAT_PLAIN || i.mat == MAT_PAINT) &&
            (abs(i.uv.y + 1.0) < 2e-3 || abs(i.uv.y + 2.0) < 2e-3))
        {
            // The extra light is mostly the sunlit street, the body and the cabin itself bouncing in: near neutral,
            // a touch warm, not the sky's blue (a lift of the sky colour alone turned black leather navy).
            float3 bounce = dot(hemi, float3(0.2126, 0.7152, 0.0722)) * float3(1.04, 1.0, 0.93);
            hemi += 2.0 * smoothstep(0.3, 1.5, gSunIntensity) * lerp(hemi, bounce, 0.75);
        }
        // Skin's creases stay warm (light bounces around inside them: red survives).
        float3 ao3 = skinLit ? pow(float3(ao, ao, ao) + 1e-4, float3(0.75, 0.92, 1.0)) : float3(ao, ao, ao);
        ao3 *= skinFold; // folds: plain shade, not the warm crease colour
        if (strandRibbon) ao3 *= strandShade;
        float3 ambient = diffuseColor * hemi * gAmbientIntensity * ao3;
        // Bare metal inside a car (uv.y -1): a moderate share of the cabin's daylight bounce as a broad sheen
        // (see the OpenGL lit shader).
        if (i.mat == MAT_METAL && abs(i.uv.y + 1.0) < 2e-3)
            ambient += f0 * f0 * dot(hemi, float3(0.2126, 0.7152, 0.0722)) * 0.5 * (0.25 + 0.75 * max(N.y, 0.0)) *
                       smoothstep(0.3, 1.5, gSunIntensity) * gAmbientIntensity * ao3; // (a third of the lift, metal grey, upward faces: see GL)
        if (strandRibbon) {
            // The sky's sheen on hair runs along each strand (see the GL shader).
            float3 up, side;
            float3 T = normalize(strandT);
            float3 sheen = hairLobes(T, V, float3(0.0, 1.0, 0.0), albedo, 0.5, up) * gSkyZenith +
                           hairLobes(T, V, normalize(float3(V.x, 0.3, V.z)), albedo, 0.5, side) * gSkyHorizon * 0.5;
            // ...and what gets in between the hairs comes out again in their own colour: without it dark hair in the shade was a black hole.
            ambient += (sheen * 0.4 * i.strand + (up * gSkyZenith + side * gSkyHorizon) * 8.0) * gAmbientIntensity * ao * strandShade;
        }
        // Lamps throw no shadow of him: one behind him lit the inner side of his lips and his tongue
        // straight through his head. Skin and teeth that deep get none of it.
        const float reach = i.mat == MAT_SKIN ? smoothstep(0.24, 0.5, texAO) : teeth ? texAO : 1.0;
        // Hair under a street lamp: a fibre's own faint glint, not a broad grey shine (see the GL shader).
        bool hairLit = strands || strandRibbon;
        color = direct + ambient + emissive + localLights(i.rel, i.svPos.xy, N, V, diffuseColor, hairLit ? f0 * 0.3 : f0, hairLit ? max(a, 0.36) : a, NdotV) * ao3 * reach;
        ambientPart = ambient;
    }

    // Reflections of the surroundings. Smooth surfaces leave theirs to the
    // composite pass (which finds them on screen, or falls back to the sky);
    // rough ones get a blurry sky reflection right here.
    // On skin a pore's or a lip line's far side counts as no flatter to the eye than this: the grazing flare, taken bump by bump,
    // drew every one of them as a pale thread.
    const float NdotVenv = i.mat == MAT_SKIN ? max(NdotV, 0.24) : NdotV;
    float2 brdf = envBRDF(NdotVenv, roughness);
    float3 envSpec3 = f0 * brdf.x + brdf.y;
    if (skinDetail) envSpec3 *= skinCavity * specOcclusion(NdotV, ao, roughness);
    else if (i.mat == MAT_SKIN) envSpec3 *= specOcclusion(NdotV, ao, roughness); // (crowd skin without a pore map: creases hold no reflection)
    // Cloth is threads lying every way: it scatters what is around it, never shows it (a bright
    // road stood on denim and nylon as if they were polished metal).
    bool fabric = person && i.mat == MAT_PLAIN && !strands && metal < 0.5;
    if (fabric) envSpec3 *= 0.30;
    if (i.mat == MAT_SKIN) envSpec3 *= smoothstep(0.2, 0.5, texAO); // no street mirrored inside a mouth
    // Skin seen edge-on: the fine hairs and pores standing on it break the reflection up, and what it would mirror there is
    // mostly his own neck and ear. Left whole, the bright street drew pale streaks down his jaw and neck.
    if (i.mat == MAT_SKIN) envSpec3 *= 1.0 - 0.60 * smoothstep(0.45, 0.88, 1.0 - NdotV);
    if (i.mat == MAT_EYE) envSpec3 *= eyeOcc;
    if (strandRibbon) envSpec3 = 0.012 * i.strand * strandShade; // a fibre reflects ~5% all round (Marschner R), no grazing flare at a ribbon's edges
    float envSpec = luminance(envSpec3);
    // Fresnel with roughness (Fdez-Aguera 2019): glass reflects ~4% of what is
    // in front of it looking straight on (water 2%), nearly all of it at a
    // grazing angle, and a rough surface never becomes a full mirror. envSpec
)HLSL" +
R"HLSL(    // already is that for smooth surfaces, so mirror only lifts rougher ones
    // up to it (adding both, plus a flat 12% floor, made windows glare).
    // gReflections = the reflection strength setting (0 = screen-space ones off).
    float reflScale = gReflections > 0.0 ? gReflections : 1.0;
    float Fr = f0s + (max(1.0 - roughness, f0s) - f0s) * pow(1.0 - NdotVenv, 5.0);
    float reflectWeight = saturate(max(envSpec, mirror * Fr) * reflScale);
    // Indoors: polished metal mirrors the room (roomMirror), and polished stone floors keep their
    // reflections (a lobby's honed floor shows the lamps and the people on it); nothing else does.
    // Floors only for stone (a polished ceiling or wall mirrored the room's dark upper half). The composite
    // pass gives these screen-space reflections only: where the ray finds nothing on screen it
    // keeps the floor's own colour (the scene probe outside knows nothing of the rooms, so it
    // filled the miss with black: the ragged black patches on the PC, which DLSS spread).
    if (indoors) reflectWeight *= max(roomMirror, i.mat == MAT_INTERIOR && roughness < 0.2 && N.y > 0.7 ? 1.0 - roughness / 0.2 : 0.0);
    float3 R = reflect(-V, N);
    float3 reflTurnDx = ddx(R), reflTurnDy = ddy(R); // (outside any branch: car glass blurs its probe by them)
    if (indoors && i.mat == MAT_EYE) {
        // Nothing else indoors mirrors the room, but an eye that catches no light looks dead: the ceiling's strip lights
        // (a metre or so over his head, in rows) and the paler walls, bent small over the wet cornea.
        float2 c = P.xz + R.xz / max(R.y, 0.08) * 1.1;
        float2 strip = abs(frac(c / float2(2.2, 2.6)) - 0.5) * float2(2.2, 2.6);
        float lamp = (1.0 - smoothstep(0.10, 0.24, strip.x)) * (1.0 - smoothstep(0.50, 0.75, strip.y)) * smoothstep(0.10, 0.35, R.y);
        float wall = 0.35 * smoothstep(-0.5, 0.3, R.y);
        color += roomLight * (24.0 * lamp + wall) * (f0s + (1.0 - f0s) * pow(1.0 - NdotV, 5.0) * 0.4) * smoothstep(0.35, 0.8, texAO);
    }
#ifdef PROBE
    bool deferReflection = false; // no composite pass after a probe face
    bool probeOn = false;
#else
    // Car paint, bare metal and car glass take the probe here, as on OpenGL, never the composite's screen-space
    // ray march: on a curved body that march (big steps, a thick hit test) found the street and the car itself in
    // blocky, smeared patches that slid over the panels as the camera moved: the wavy liquid-chrome look and the
    // green specks on the PC (car damage PC checks 3 and 4; the bodies' own normals were smooth). Wet ground,
    // water, polished floors and shop windows keep their screen-space reflections.
    bool curvedGloss = i.mat == MAT_PAINT || i.mat == MAT_METAL || i.mat == MAT_CARGLASS;
    bool deferReflection = roughness < 0.3 && gReflections > 0.0 && !pane && !fabric && !curvedGloss;
    bool probeOn = gProbeOn > 0.5;
#endif
    // Inside a car the street probe is mostly hidden: blurrier and weaker there (see the OpenGL lit shader).
    bool cabinGloss = abs(i.uv.y + 2.0) < 2e-3 || (carTrim && abs(i.uv.x - 11.0) < 2e-3); // (clear coats keep a sharp reflection)
    bool cabinSurf = (i.layer < 0 || carTrim) && (i.mat == MAT_PLAIN || i.mat == MAT_PAINT) && abs(i.uv.y + 1.0) < 2e-3 && !cabinGloss;
    if (cabinSurf) { envSpec3 *= 0.45; reflectWeight *= 0.45; }
    if (!deferReflection) {
        float3 rough = probeOn ? (cabinSurf ? probeLookup(R, 4.5) : fabric ? probeCloth(R) : roughness < 0.7 ? probeSatin(R, roughness) : probeLookup(R, 4.0))
                               : lerp(skyReflection(R), gSkyHorizon * 0.5 + gGroundBounce * 0.5, saturate(roughness * 1.2));
        color += rough * gAmbientIntensity * 1.6 * envSpec3 * ao * reflScale * (indoors ? 0.0 : 1.0);
        // Clothes: that is sky light too. Left out, contact shadows took it for sun and cut it off in hard-edged
        // swirls wherever the cloth turned just past the light.
        if (fabric && !indoors) ambientPart += rough * gAmbientIntensity * 1.6 * envSpec3 * ao * reflScale;
        reflectWeight = 0.0;
    } else {
        color *= 1.0 - reflectWeight;
        ambientPart *= 1.0 - reflectWeight;
    }

    // Gems: the light the stone sends back out of its body (fire and brilliance).
    if (i.mat == MAT_GEM && gemClear > 0.0) {
        float3 keyDir = indoors ? normalize(float3(0.15, 1.0, 0.1)) : L;
        float3 lit = indoors ? roomLight * 1.4 : gSunColor * gSunIntensity * PI * 0.12 * gemSun + gSkyZenith * gAmbientIntensity * 0.6;
        float3 fire = gemFire(gemNf, V, gemIor, keyDir, floor(gemNf * 23.0) + floor((P - floor(P / 64.0) * 64.0) * 7.0));
        float3 tint = lerp(float3(1.0, 1.0, 1.0), gemBody / max(max(gemBody.r, max(gemBody.g, gemBody.b)), 0.02), 0.85);
        color += fire * tint * lit * gemClear * 0.35 * (1.0 - fresnelSchlick3(f0, NdotV).r);
    }

    bool haze = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 256u) != 0u;
    bool flame = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 512u) != 0u;
    bool flipbook = (((uint)(max(drawParams.w, 0.0) + 0.5)) & 32768u) != 0u;
    if (pane && (((uint)(max(drawParams.w, 0.0) + 0.5)) & 8388608u) != 0u) {
        // The shade furniture throws on the floor (flags 32 + 8388608): only darkens, by uv.x.
        color = float3(0.0, 0.0, 0.0);
        ambientPart = float3(0.0, 0.0, 0.0);
        paneAlpha = saturate(i.uv.x) * 0.92;
        reflectWeight = 0.0;
    } else if (pane && flame && flipbook && drawParams.y < 0.0) {
        // Heat shimmer over a fire (params.y < 0): see GLShaders.inl. tSrc4 (lit slot 8) = the scene colour.
        float here = length(i.rel);
        float2 q = float2(i.uv.x * 5.0, i.uv.y * 3.0 + gTime * 2.3);
        float2 wob = float2(valueNoise(q) - 0.5, valueNoise(q * 1.7 + float2(4.1, gTime * 1.1)) - 0.5)
                   + 0.5 * float2(valueNoise(q * 3.1 + 7.7) - 0.5, valueNoise(q * 2.9 - 2.3) - 0.5);
        float mask = sin(3.14159 * saturate(i.uv.x)) * smoothstep(0.0, 0.35, i.uv.y) * smoothstep(1.0, 0.55, i.uv.y);
        float2 suv = i.svPos.xy * gInvScreenSize + wob * (-drawParams.y) * 0.012 * mask * clamp(4.0 / max(here, 1.0), 0.0, 1.5);
        float sceneDepth = tSrc3.Load(int3(i.svPos.xy, 0)).r;
        float behind = sceneDepth > 0.0 ? length(relFromDepth(i.svPos.xy * gInvScreenSize, sceneDepth)) : 0.0;
        mask *= behind > 0.0 ? saturate((behind - here) / 0.7) : 1.0;
        color = tSrc4.SampleLevel(sLinear, suv, 0).rgb;
        ambientPart = float3(0.0, 0.0, 0.0);
        paneAlpha = saturate(mask * 1.5);
        reflectWeight = 0.0;
    } else if (pane && (flame || haze) && flipbook) {
        // Fire from a baked simulation (flags 32 + 512 + 32768), or its smoke column
        // (32 + 256 + 32768): see GLShaders.inl.
        // tSrc3 (lit table slot 7) = a copy of the scene's depth, for the soft edges.
        float opacity = saturate(drawParams.x);
        float clock = max(drawParams.y, 0.0);
        float f0 = floor(clock), fa = clock - f0;
        uint i0 = (uint)fmod(f0, 32.0), i1 = (uint)fmod(f0 + 1.0, 32.0);
        const float2 cell = float2(0.125, 0.25);
        float Lr = (float)max(i.layer, 0);
        float2 fuv = saturate(i.uv);
        float2 c0 = float2((float)(i0 % 8u), (float)(i0 / 8u)) * cell, c1 = float2((float)(i1 % 8u), (float)(i1 / 8u)) * cell;
        uint tw, th, tl;
        tAlbedo.GetDimensions(tw, th, tl);
        float2 tsz = float2((float)tw, (float)th) * cell;
        float2 dxu = ddx(fuv) * tsz, dyu = ddy(fuv) * tsz;
        float lod = clamp(0.5 * log2(max(max(dot(dxu, dxu), dot(dyu, dyu)), 1e-6)), 0.0, 3.0);
        float2 mv = (SampleLevelL(tNormalMap, sLinear, float3(c0 + fuv * cell, Lr), lod).xy * 2.0 - 1.0) * 0.08;
        float2 ua = saturate(fuv - mv * fa), ub = saturate(fuv + mv * (1.0 - fa));
        float3 glow = lerp(SampleLevelL(tAlbedo, sLinear, float3(c0 + ua * cell, Lr), lod).rgb,
                           SampleLevelL(tAlbedo, sLinear, float3(c1 + ub * cell, Lr), lod).rgb, fa);
        float3 fm = lerp(SampleLevelL(tArm, sLinear, float3(c0 + ua * cell, Lr), lod).rgb,
                         SampleLevelL(tArm, sLinear, float3(c1 + ub * cell, Lr), lod).rgb, fa);
        float here = length(i.rel);
        float sceneDepth = tSrc3.Load(int3(i.svPos.xy, 0)).r; // reversed: 0 = sky
        float behind = sceneDepth > 0.0 ? length(relFromDepth(i.svPos.xy * gInvScreenSize, sceneDepth)) : 0.0;
        float soft = (behind > 0.0 ? saturate((behind - here) / 0.7) : 1.0) * smoothstep(0.3, 1.2, here);
        // The frame's own edges (the smoke runs off its top): faded, not cut off in a line.
        soft *= smoothstep(0.0, 0.18, fuv.y) * smoothstep(0.0, 0.08, fuv.x) * smoothstep(1.0, 0.92, fuv.x);
        float cover = saturate(fm.r * opacity * soft);
        float3 sootLit = indoors ? roomLight * 1.4
                                 : gSunColor * gSunIntensity * PI * 0.12 * (0.35 + 0.65 * max(L.y, 0.0)) + gSkyZenith * gAmbientIntensity * 0.6;
        // Deeper towards orange the cooler it is: green and blue fall away faster, so only
        // the hottest core stays near white (the baked colours, scaled up, read as pale steam).
        glow = pow(max(glow, 0.0), float3(1.0, 1.3, 2.1));
        if (haze && drawParams.y < 0.0) {
            // A puff of the smoke column (fx/SmokeColumn: params.y = -(1 + its turn)): see GLShaders.inl.
            // No outline of its own: a soft falloff torn by one field of rising turbulence in world space,
            // shared by the overlapping puffs so they merge into one column.
            // Its fade into what stands behind it: over 3 m, averaged over the pixel and a ring of eight points
            // 8 px round it (see GLShaders.inl: per pixel it traced blown-out window edges as sharp dark lines
            // after DLSS; the farthest of four taps 12 px out drew hard pale stairs round rubble).
            {
                uint dw, dh;
                tSrc3.GetDimensions(dw, dh);
                int2 sp = int2(i.svPos.xy), sz = int2((int)dw - 1, (int)dh - 1);
                float sum = behind > 0.0 ? saturate((behind - here) / 3.0) : 1.0;
                const int2 ring[8] = {int2(8, 0), int2(6, 6), int2(0, 8), int2(-6, 6), int2(-8, 0), int2(-6, -6), int2(0, -8), int2(6, -6)};
                [unroll] for (int t = 0; t < 8; ++t) {
                    int2 q2 = clamp(sp + ring[t], int2(0, 0), sz);
                    float d2 = tSrc3.Load(int3(q2, 0)).r;
                    float b2 = d2 > 0.0 ? length(relFromDepth((float2(q2) + 0.5) * gInvScreenSize, d2)) : 0.0;
                    sum += b2 > 0.0 ? saturate((b2 - here) / 3.0) : 1.0;
                }
                soft = sum / 9.0 * smoothstep(0.3, 1.2, here);
            }
            float turn = -drawParams.y - 1.0;
            // A blast's fireball (z = 4 + its heat): the same puff burnt from inside (see GLShaders.inl).
            float fireHeat = drawParams.z > 3.5 ? drawParams.z - 4.0 : -1.0;
            bool fireball = fireHeat > -0.5;
            float2 cq = (fuv - 0.5) * 2.0; // -1..1 across the card, y down
            float rr = length(cq);
            float3 Vh = float3(gCameraPos.x - P.x, 0.0, gCameraPos.z - P.z);
            Vh = length(Vh) > 1e-4 ? normalize(Vh) : float3(0.0, 0.0, 1.0);
            float3 Rh = float3(Vh.z, 0.0, -Vh.x);
            float3 wq = float3(P.x, P.y - gTime * (fireball ? 1.8 : 1.3), P.z) * (fireball ? 0.55 : 0.42); // (world space: per-pixel view axes streaked it)
            wq = float3(wq.x * 0.8 - wq.y * 0.6, wq.x * 0.6 + wq.y * 0.8, wq.z * 0.9 + wq.x * 0.3) + float3(turn * 0.05, 0.0, 0.0);
            float fw = length(fwidth(wq));
            float aa1 = clamp(1.6 - fw * 2.1 * 4.2, 0.0, 1.0), aa2 = clamp(1.6 - fw * 4.4 * 4.2, 0.0, 1.0), aa3 = clamp(1.6 - fw * 9.3 * 4.2, 0.0, 1.0);
            // (The finer octaves are only worked out where they show: on the PC the effect budget sits near
            // its five screens of smoke with burning cars about, so every sample of every puff pixel counts.)
            float n1 = valueNoise3(wq), n2 = aa1 > 0.0 ? valueNoise3(wq * 2.1 + 3.7) : 0.5;
            float n3 = aa2 > 0.0 ? valueNoise3(wq * 4.4 - 1.9) : 0.5;
            float n4 = aa3 > 0.0 ? valueNoise3(wq * 9.3 + 5.3) : 0.5;
            float lump = n1 * 0.46 + lerp(0.5, n2, aa1) * 0.28 + lerp(0.5, n3, aa2) * 0.16 + lerp(0.5, n4, aa3) * 0.10;
)HLSL" +
R"HLSL(            // Lit tops: the two coarse octaves a little way down the field against the same here (the fine
            // ones only add speckle to the light).
            float3 wu = wq + float3(0.6, -0.8, 0.0) * 0.18;
            float coarse = n1 * 0.46 + lerp(0.5, n2, aa1) * 0.28;
            float coarseDown = valueNoise3(wu) * 0.46 + (aa1 > 0.0 ? lerp(0.5, valueNoise3(wu * 2.1 + 3.7), aa1) : 0.5) * 0.28;
            float topLit = clamp(0.5 + (coarse - coarseDown) * 8.0, 0.0, 1.0);
            float fall = saturate(1.0 - rr * rr);
            fall *= fall; // (a smooth bell: no slope at its rim)
            float dens = fall * 2.0 + (lump - 0.5) * (fireball ? 3.0 : 2.4) - (fireball ? 0.3 : 0.2); // (torn: the field eats into it)
            // (Faded out before the card's round rim: past it the field alone could still give the card some cover
            // where its lumps run high, right out to the straight edges of its quad, which showed through a cloud
            // of puffs as a hard rectangle and a seam across it, PC one-puff test 12-28.)
            // (And over its outer half, torn by the field: a thick puff on its own, with nothing of its column over
            // it, had its cover saturate right out to rr 0.8 and read as a solid ball with a hard round outline,
            // PC smokeceil 01-01.)
            float shape = smoothstep(0.0, 0.95, dens) * smoothstep(1.0, 0.45, rr + (lump - 0.5) * 0.5);
            cover = saturate(min(max(drawParams.x, 0.0), 1.3) * soft * shape * 1.3);
            float nx = cq.x, ny = -cq.y;
            float3 Nw = normalize(Rh * nx * 0.45 + float3(0.0, ny * 0.45 + (topLit - 0.5) * 1.6, 0.0) + Vh);
            float3 Ls = L;
            float lit = saturate(dot(Nw, Ls) * 0.5 + 0.5);
            float upFace = saturate(Nw.y * 0.5 + 0.5);
            float3 sunPart = indoors ? roomLight * 0.26 * (0.3 + 0.7 * upFace)
                                     : gSunColor * gSunIntensity * PI * 0.12 * (0.45 + 0.55 * max(Ls.y, 0.0)) * (0.08 + 1.1 * lit * lit); // (its sunward folds lit, the rest in its own shade)
            float3 skyPart = indoors ? roomLight * 0.07 : gSkyZenith * gAmbientIntensity * 0.8 * (0.45 + 0.35 * upFace);
            float flameGlow = 0.35 * (fireball ? 0.0 : saturate(drawParams.z)) * 0.4 * (1.0 - upFace) * (0.5 + 0.5 * lump);
            color = i.albedo * (sunPart + skyPart) * (0.45 + 1.1 * lump) + float3(1.0, 0.36, 0.08) * flameGlow;
            if (fireball) {
                float3 hq = float3(P.x, P.y - gTime * 2.0, P.z) * 0.8 + float3(0.0, turn * 0.11, 0.0);
                hq = float3(hq.x * 0.8 + hq.z * 0.6, hq.y, hq.z * 0.8 - hq.x * 0.6);
                float fold = valueNoise3(hq) * 0.62 + lerp(0.5, valueNoise3(hq * 2.3 + 1.7), aa2) * 0.38;
                float T = fireHeat * (0.35 + 0.65 * fall) * (0.1 + 1.5 * fold) + (lump - 0.5) * 0.5 * clamp(fireHeat * 2.0, 0.0, 1.0); // (a cooled puff is only soot: no dull red left in it)
                float3 fire = T < 0.5 ? lerp(float3(0.3, 0.035, 0.006), float3(0.95, 0.24, 0.03), smoothstep(0.3, 0.5, T))
                            : (T < 0.8 ? lerp(float3(0.95, 0.24, 0.03), float3(1.0, 0.52, 0.1), (T - 0.5) / 0.3)
                                       : lerp(float3(1.0, 0.52, 0.1), float3(1.0, 0.88, 0.66), smoothstep(1.0, 1.4, T)));
                float burn = smoothstep(0.32, 0.52, T);
                float3 sootGlow = float3(1.0, 0.32, 0.06) * 0.05 * saturate(fireHeat) * (1.0 - upFace);
                color = lerp(color * (1.0 - 0.8 * clamp(fireHeat * 2.0, 0.0, 1.0)) + sootGlow, fire * (0.55 + 1.6 * smoothstep(0.6, 1.2, T)), burn); // (fresh soot darker than the cloud it becomes)
                cover = max(cover, saturate(shape * 1.7) * soft);
            }
            // Debug view 2 on a puff: its lighting terms, red = how much it faces the sun, green = the lumps of its
            // field, blue = how much it faces up (all green indoors), so a shape in its light can be traced to one.
            // (The flat colours of the first try showed its fade and indoor test were clean, PC 12-28.)
            if (gUpscale.y > 1.5 && gUpscale.y < 2.5)
                color = (indoors ? float3(0.0, 0.5, 0.0) : float3(lit, lump, upFace)) * 0.25 / max(gExposure, 1e-4);
        } else if (haze) {
            // The smoke column (tools/fire 'plume'): colour = how much of the sun (r), the sky (g)
            // and the fire below (b) reaches the smoke seen there, worked out through the
            // simulation's own soot; the vertex colour is the soot's (near black, or grey).
            // The card's own fades go on after the soot has been made opaque (applied before, the
            // clamp below cut them to a hard edge: steps where one card met the next at noon).
            soft /= max(smoothstep(0.0, 0.18, fuv.y) * smoothstep(0.0, 0.08, fuv.x) * smoothstep(1.0, 0.92, fuv.x), 1e-3);
            float fadeY = smoothstep(1.0, 0.88, fuv.y) * smoothstep(0.0, 0.3, fuv.y), fade = smoothstep(0.0, 0.12, fuv.x) * smoothstep(1.0, 0.88, fuv.x);
            // The column's outline: see GLShaders.inl.
            // Billows: the width swells and pinches up the column, on world height so the cards
            // stacked up it agree (on the card's own coordinates each card had its own: bands).
            float billow = valueNoise(float2(P.y * 0.23 - clock * 0.012, P.x * 0.04 + P.z * 0.04)) * 0.65
                         + valueNoise(float2(P.y * 0.61 + 3.3 - clock * 0.02, P.z * 0.07)) * 0.35;
            float halfW = lerp(0.5, 0.36, fuv.y) * (0.72 + 0.5 * billow);
            float2 tq = float2(fuv.x * 4.0, P.y * 0.42 + clock * 0.045);
            tq = float2(tq.x * 0.866 + tq.y * 0.5, tq.y * 0.866 - tq.x * 0.5);
            float tornAA = saturate(1.6 - fwidth(tq.x) * 5.1 * 2.0);
            float torn = valueNoise(tq) * 0.45 + valueNoise(tq * 2.3 + 5.1) * 0.35 + lerp(0.5, valueNoise(tq * 5.1 - 2.7), tornAA) * 0.2;
            soft *= 1.0 - smoothstep(0.6, 1.05, abs(fuv.x - 0.5) / halfW + (torn - 0.5) * 1.0);
            cover = saturate(fm.r * opacity * soft * fadeY * (3.6 + 2.6 * fuv.y)) * fade; // (denser low down) // (thick soot: opaque well inside its outline)
            float3 shares = SampleLevelL(tAlbedo, sLinear, float3(c0 + ua * cell, Lr), lod).rgb * (1.0 - fa) +
                            SampleLevelL(tAlbedo, sLinear, float3(c1 + ub * cell, Lr), lod).rgb * fa;
            float3 sunPart = indoors ? roomLight * 1.1 * (0.3 + 0.7 * shares.r)
                                     : gSunColor * gSunIntensity * PI * 0.12 * (0.45 + 0.55 * max(L.y, 0.0)) * (0.3 + 0.7 * shares.r); // (light gets in past the column's rim too)
            float3 skyPart = indoors ? roomLight * 0.5 * shares.g : gSkyZenith * gAmbientIntensity * 0.6 * shares.g;
            // Rolling lumps on top of the simulation's own light: each lump's sunward top catches the
            // light and its underside goes darker (the reference car fires: black smoke reads as
            // brown-grey, lumpy and lit on its tops, not a flat black shape). They rise with the clock.
            float2 bq = float2(fuv.x * 4.6, P.y * 0.6 + clock * 0.03);
            bq = float2(bq.x * 0.866 - bq.y * 0.5, bq.x * 0.5 + bq.y * 0.866); // (off the noise's grid: thresholded on it, the lumps came out square)
            // (Octaves finer than a couple of pixels are dropped for their mean: far off they aliased into
            // a blocky camouflage pattern.)
            float aa1 = saturate(1.6 - fwidth(bq.x) * 4.2), aa2 = saturate(1.6 - fwidth(bq.x) * 8.6);
            float lump = valueNoise(bq) * 0.55 + lerp(0.5, valueNoise(bq * 2.1 + 3.7), aa1) * 0.3 + lerp(0.5, valueNoise(bq * 4.3 - 1.9), aa2) * 0.15;
            float2 bu = bq - float2(-0.125, 0.217); // (a quarter of a cell down the column, in the turned coordinates)
            float lumpUp = valueNoise(bu) * 0.55 + lerp(0.5, valueNoise(bu * 2.1 + 3.7), aa1) * 0.3 + lerp(0.5, valueNoise(bu * 4.3 - 1.9), aa2) * 0.15;
            float topLit = clamp(0.5 + (lump - lumpUp) * 5.0, 0.0, 1.0); // brighter where the lump rises toward its top
            cover *= smoothstep(0.0, 0.3, lump + cover * 0.5);
            float3 soot = i.albedo;
            float flameGlow = shares.b * max(drawParams.z, 0.0) * 0.3 * smoothstep(0.6, 1.0, fuv.y) * (0.35 + 0.65 * smoothstep(0.3, 0.7, lump));
            color = soot * (sunPart * (0.08 + 1.6 * topLit * topLit) + skyPart * (0.6 + 0.6 * lump)) + float3(1.0, 0.36, 0.08) * flameGlow; // (glow from the flames under its foot)
        } else {
            float3 light = glow * max(drawParams.z, 0.0) * opacity * soft;
            // The dim, cool edges of a flame go into its smoke, not into a band of deep red (at night,
            // with the exposure up, they lit up as a saturated red halfway up the fire).
            light *= smoothstep(0.02, 0.22, glow.r);
            color = float3(0.03, 0.028, 0.026) * sootLit * (1.0 - fm.g) + light / max(cover, 0.04);
        }
        ambientPart = float3(0.0, 0.0, 0.0);
        paneAlpha = cover;
        reflectWeight = 0.0;
    } else if (pane && flame) {
        // Fire (flags 32 + 512): glowing, see-through, soft at the edges, licking
        // upward. x = opacity, y = heat (1 white-yellow core .. 0 dull red), z = brightness.
        float nv = saturate(abs(dot(N, V)));
        float heat = saturate(drawParams.y);
        // Licks: 3D turbulence rising through the flame, three octaves (see GLShaders.inl).
        float3 fq = float3(P.x, P.y * 1.5 - gTime * 3.1, P.z);
        float licks = valueNoise3(fq * 2.6) * 0.5 + valueNoise3(fq * 5.9 + 7.3) * 0.32 + valueNoise3(fq * 12.1 - 3.1) * 0.18;
        // A car fire's flames carry how far up each point is in their vertex colour: see GLShaders.inl.
        float tipH = i.albedo.b > 0.5 ? i.albedo.g : 0.3;
        float t = saturate(heat * (0.55 + 0.6 * nv) + (licks - 0.5) * 0.45 - (tipH - 0.3) * 0.55);
        float3 ramp = t < 0.5 ? lerp(float3(0.55, 0.06, 0.01), float3(1.0, 0.36, 0.04), t * 2.0)
                              : lerp(float3(1.0, 0.36, 0.04), float3(1.0, 0.86, 0.55), (t - 0.5) * 2.0);
        color = ramp * max(drawParams.z, 0.0) * (0.7 + 0.6 * licks) * (1.15 - 0.55 * tipH);
        ambientPart = float3(0.0, 0.0, 0.0);
        paneAlpha = saturate(drawParams.x) * smoothstep(0.05, 0.75, nv) * smoothstep(0.3, 0.55, licks + nv * 0.38 - (tipH - 0.3) * 0.35);
        reflectWeight = 0.0;
    } else if (pane && haze) {
        // Smoke and steam (flags 32 + 256): lit like a matte surface, soft at the edges, params.x = opacity.
        float nv = saturate(abs(dot(N, V)));
        paneAlpha = saturate(drawParams.x) * smoothstep(0.0, 0.7, nv);
        if (drawParams.y > 1.5) {
            // Billowing smoke (y 2: fires, wrecks, blasts): see GLShaders.inl.
            float3 sq = P * 0.9 - float3(0.15, 0.55, 0.1) * gTime;
            float billow = valueNoise3(sq) * 0.5 + valueNoise3(sq * 2.17 + 3.7) * 0.3 + valueNoise3(sq * 4.9 - 1.3) * 0.2;
            float body = nv * nv * (3.0 - 2.0 * nv);
            float dens = saturate(body * (0.45 + 1.4 * billow) - 0.1);
            paneAlpha = saturate(drawParams.x) * dens;
            float up = N.y * 0.5 + 0.5;
            // Lit as soot, not as a surface: see GLShaders.inl.
            float3 smokeLit = indoors ? roomLight * 1.4
                                      : gSunColor * gSunIntensity * PI * 0.12 * (0.35 + 0.65 * max(dot(N, L), 0.0)) * (0.55 + 0.45 * up)
                                        + gSkyZenith * gAmbientIntensity * 0.6 * (0.45 + 0.55 * up);
            color = albedo * smokeLit * (1.35 - 0.75 * billow * body); // the thick knots darker, thin edges catch the light
            ambientPart = float3(0.0, 0.0, 0.0);
            reflectWeight = 0.0;
            color += float3(1.0, 0.38, 0.09) * 0.3 * max(drawParams.z, 0.0) * smoothstep(0.55, 0.0, up) * (0.4 + 0.6 * billow);
        } else if (drawParams.y > 0.5) {
            // A wisp (breath, exhaust vapour): soft through, broken by drifting eddies.
            // 3D eddies (see GLShaders.inl: 2D ones left plain round discs seen from above).
            // (Finer and faster, the frames' temporal blending smeared the eddies into hard vertical streaks.)
)HLSL" +
R"HLSL(            float3 q3 = P * 3.2 + float3(gTime * 0.22, -gTime * 0.4, gTime * 0.16);
            float eddy = valueNoise3(q3) * 0.6 + valueNoise3(q3 * 2.3 + 4.1) * 0.4;
            paneAlpha = saturate(drawParams.x) * smoothstep(0.0, 0.85, nv) * smoothstep(0.38, 0.8, eddy * (0.5 + 0.65 * nv)) * 1.8;
        }
        if (i.mat != MAT_RAIN) {
            // Soft where it meets what stands behind it, averaged over the pixel and a ring of eight points 6 px
            // round it (see GLShaders.inl: unfaded, it drew blown-out window edges as thin dark lines).
            float here = length(i.rel);
            uint dw, dh;
            tSrc3.GetDimensions(dw, dh);
            int2 sp = int2(i.svPos.xy), sz = int2((int)dw - 1, (int)dh - 1);
            float d0 = tSrc3.Load(int3(sp, 0)).r;
            float b0 = d0 > 0.0 ? length(relFromDepth(i.svPos.xy * gInvScreenSize, d0)) : 0.0;
            float sum = b0 > 0.0 ? saturate((b0 - here) / 0.6) : 1.0;
            const int2 ring[8] = {int2(6, 0), int2(4, 4), int2(0, 6), int2(-4, 4), int2(-6, 0), int2(-4, -4), int2(0, -6), int2(4, -4)};
            [unroll] for (int t = 0; t < 8; ++t) {
                int2 q2 = clamp(sp + ring[t], int2(0, 0), sz);
                float d2 = tSrc3.Load(int3(q2, 0)).r;
                float b2 = d2 > 0.0 ? length(relFromDepth((float2(q2) + 0.5) * gInvScreenSize, d2)) : 0.0;
                sum += b2 > 0.0 ? saturate((b2 - here) / 0.6) : 1.0;
            }
            paneAlpha *= sum / 9.0;
        }
        if (i.mat == MAT_RAIN && i.uv.y > 5.0) // a snowflake: a soft round blob
            paneAlpha = min(saturate(drawParams.x * 4.5), 0.95) * (1.0 - smoothstep(0.3, 1.0, length(float2(i.uv.x, i.uv.y - 10.0))));
        else if (i.mat == MAT_RAIN) // a streak: soft across, fading at both ends
            paneAlpha = saturate(drawParams.x) * (1.0 - abs(i.uv.x)) * sin(saturate(i.uv.y) * 3.1416);
        reflectWeight = 0.0;
    } else if (pane) {
        float Fp = fresnelSchlick(0.04, saturate(abs(dot(N, V))));
        float3 refl = indoors ? color * 0.6 + 0.03 : (probeOn ? probeLookup(R, 0.0) : skyReflection(R));
        if (i.mat == MAT_CARGLASS && probeOn && !indoors) {
            // Car glass reads the probe blurred, by how fast the reflection turns from pixel to pixel (a curved
            // pane, a pack's slightly wavy glass) and never sharper than mip 1.5: read sharp from the small probe,
            // a bright patterned shop front came back squeezed into a hard checker over parked cars' windows (car
            // glass PC check 6: gone with the reflection off, the glass's own normals smooth). Five looks a few
            // degrees apart soften the texel edges a single look draws.
            float turn = sqrt(max(dot(reflTurnDx, reflTurnDx), dot(reflTurnDy, reflTurnDy)));
            float glassLod = clamp(log2(max(turn * 81.0, 1.0)) + 1.5, 1.5, 4.5);
            float3 gT = normalize(cross(R, abs(R.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0)));
            float3 gB = cross(R, gT);
            refl = probeLookup(R, glassLod) * 0.4 + 0.15 * (probeLookup(normalize(R + gT * 0.035), glassLod) + probeLookup(normalize(R - gT * 0.035), glassLod) +
                                                             probeLookup(normalize(R + gB * 0.035), glassLod) + probeLookup(normalize(R - gB * 0.035), glassLod));
        }
        color = lerp(color * 0.35, refl, saturate((Fp * 1.2 + 0.2) * reflScale));
        paneAlpha = clamp(0.12 + 0.8 * Fp, 0.0, 0.92);
        if (i.mat == MAT_CARGLASS) {
            // Tinted car glass: lets about 60% of the light through face-on, as real side glass
            // does (front sides ~70%, a windscreen ~75%), so the cabin, or the street behind an
            // open door, shows through it darkened; it turns to a mirror toward grazing angles.
            // uv.x 3 marks a supercar's deeper tint (the handed-over packs: tools/cars/newset):
            // ~40% through, or from the rear quarter, two clear panes in line read as an empty frame.
            color = lerp(float3(0.004, 0.0045, 0.005), refl * 0.5, saturate((Fp * 1.0 + 0.08) * reflScale)) + color * 0.2;
            paneAlpha = clamp((i.uv.x > 2.5 ? 0.58 : 0.36) + (i.uv.x > 2.5 ? 0.4 : 0.62) * Fp, 0.0, 0.98);
        }
        if (indoors && i.mat != MAT_CARGLASS) {
            // Glass in a room: what is behind it, and the room on top of that. Its colour is what comes through the
            // sheet; you look through two faces, so each takes the square root.
            float3 through3 = 0.985 * sqrt(saturate(albedo));
            float through = luminance(through3);
            float shine = min(Fp * 1.5, 1.0) * lerp(0.5, 1.0, ao); // (its two faces; less of the room reaches under a table top)
            paneAlpha = 1.0 - through * (1.0 - shine);
            color = (roomReflection(reflect(-V, N), 0.02, gRoomLo, gRoomHi) * shine + albedo * (1.0 - through) * 0.03) * roomLight / max(paneAlpha, 0.02);
        }
        reflectWeight = 0.0;
    }

    float3 fog3 = fogAmount(i.rel, horizon);
    // Splash mist: heavy rain bouncing off the ground hangs in a low haze, seen
    // edge-on over roads and fields further off.
    if (!wall && N.y > 0.7)
        fog3 = 1.0 - (1.0 - fog3) * (1.0 - 0.3 * smoothstep(8.0, 70.0, gRainFx.x) * smoothstep(6.0, 60.0, length(i.rel)));
    float fog = dot(fog3, float3(0.2126, 0.7152, 0.0722));
    color = lerp(color, skyColor(-V) * 0.95, fog3);

#ifndef PROBE
    // PBR range check: opaque surfaces become flat colours (no light or fog).
    // Glass, water, lamps, signs, neon and the like keep their lit look: they
    // are judged by eye. Car paint is a clear coat over coloured paint, so it
    // is checked as paint, not as bare metal.
    if (gUpscale.y > 0.5 && gUpscale.y < 1.5 && i.mat != MAT_GLASS && i.mat != MAT_EMISSIVE && i.mat != MAT_WINDOW && i.mat != MAT_CARGLASS && i.mat != MAT_LAMP && i.mat != MAT_SIGN && i.mat != MAT_WATER && i.mat != MAT_LIGHTSPRITE && i.mat != MAT_RAIN && i.mat != MAT_EYE && i.mat != MAT_ICE && i.mat != MAT_GEM && i.mat != MAT_NEON)
        color = pbrRangeColor(albedo, i.mat == MAT_PAINT ? 0.0 : metal) / max(gExposure, 1e-4);
    // Debug view 2 (where each pixel thinks it is): red = lit as outdoors (sun, shadows, sky),
    // green = indoors (the room's light); blue = how many lamps the light grid lists for its cluster
    // (full at 32). Flat colours, no light, so a speckle that stays is not in the lighting.
    if (gUpscale.y > 1.5 && gUpscale.y < 2.5 && !pane) {
        uint2 lc = lightCluster(dot(i.rel, gCameraForward), i.svPos.xy);
        color = float3(indoors ? 0.0 : 0.8, indoors ? 0.6 : 0.0, saturate(lc.y / 32.0) * 0.8) / max(gExposure, 1e-4);
    }
    // Debug views 4-6: 4 the mesh's own normals (as drawn, before any shader detail), 5 the normals the light uses
    // (after flake, bump and crease detail), 6 material colours: blue paint, yellow bare metal, red lamp, cyan car
    // glass, grey plain, magenta anything else; darker = a darker base colour.
    if (gUpscale.y > 3.5 && gUpscale.y < 4.5 && !pane)
        color = (normalize(i.nrm.xyz) * 0.5 + 0.5) * 0.8 / max(gExposure, 1e-4);
    if (gUpscale.y > 4.5 && gUpscale.y < 5.5 && !pane)
        color = (N * 0.5 + 0.5) * 0.8 / max(gExposure, 1e-4);
    if (gUpscale.y > 5.5 && gUpscale.y < 6.5 && !pane) {
        float3 mc = i.mat == MAT_PAINT ? float3(0.1, 0.3, 0.9) : i.mat == MAT_METAL ? float3(0.95, 0.8, 0.1) :
                    i.mat == MAT_LAMP ? float3(0.9, 0.1, 0.1) : i.mat == MAT_CARGLASS ? float3(0.1, 0.9, 0.9) :
                    i.mat == MAT_PLAIN ? float3(0.6, 0.6, 0.6) : float3(0.9, 0.2, 0.9);
        color = mc * (0.25 + 0.75 * sqrt(saturate(dot(albedo, float3(0.3333, 0.3333, 0.3333))))) / max(gExposure, 1e-4);
    }
#endif
    // The lining at the back of a mouth (and up a nostril): next to no light finds its way in there and out again.
    if (i.mat == MAT_SKIN) {
        const float lining = lerp(0.12, 1.0, smoothstep(0.34, 0.45, texAO));
        color *= lining;
        ambientPart *= lining;
    }
    LitOut o;
    // Never hand on a NaN or an overflow: under DLSS smoke and flames skip DLSS (the particle
    // layer) and go straight into bloom and local exposure, whose blurs spread one bad pixel
    // into screen-wide black (NaN) or white (Inf) boxes (vvslov's 12-26 playtest).
    if (any(isnan(color)) || any(isinf(color)))
        color = float3(0.0, 0.0, 0.0);
    color = min(color, 30000.0);
    if (pane) {
        color = max(color, 0.0); // (negative light in the layer would dim what is behind it)
        paneAlpha = isnan(paneAlpha) ? 0.0 : saturate(paneAlpha);
    }
    o.color = float4(color, paneAlpha);
#ifndef PROBE
    // w: the mirror weight, negative indoors (screen hits only). Beyond +-1.5 it is a person instead, with no mirror
    // at all: -2 a person indoors (for bounceLight), +2 their clothes outdoors (for applyContactShadow).
    o.surface = float4(N, indoors && body ? -2.0 : fabric && !pane ? 2.0 : reflectWeight * (1.0 - fog) * (indoors ? -1.0 : 1.0));
    // A pane dims the sky light behind it with its colour (the GL shader says why).
    o.ambient = pane ? float4(0.0, 0.0, 0.0, paneAlpha) : float4(ambientPart * (1.0 - fog), 1.0);
#endif
    // Teeth, and the skin so deep in a mouth that its baked shade is all but black.
    // An eye too: a lid opening off it left the lid's picture smeared on the eyeball.
    const float mouthInside = i.mat == MAT_EYE ? 1.0 : i.mat == MAT_SKIN ? 1.0 - smoothstep(0.24, 0.34, texAO) : teeth || (i.mat == MAT_PLAIN && i.noSnow > 0.5 && i.layer < 0.0) ? 1.0 : 0.0;
    o.motion = float4((i.curClip.xy / i.curClip.w - i.prevClip.xy / max(i.prevClip.w, 1e-4)) * float2(0.5, -0.5), mouthInside, 1.0);
#ifdef REDLINE_SHADER_SALT
    // A test knob (REDLINE_SHADER_SALT=N): a different program for the graphics driver, as after a game update, so
    // a launch can be timed with none of these shaders in the driver's own cache. Adds nothing anyone can see.
    o.color.a += REDLINE_SHADER_SALT * 1e-30;
#endif
    return o;
}
)HLSL";

// ---------------------------------------------------------------------------
// Full-screen passes: sky + reflections, bloom, tone mapping, anti-aliasing.
// (joined from pieces: Visual Studio 2022 refuses one literal over 16 KB, tools/ci/check_literals.py)
inline const std::string kPost = std::string(R"HLSL(
// Bounce light (look step 8, screen-space GI; see the OpenGL resolve
// pass): rays over the hemisphere march the screen and pick up the lit
// colour of what they hit; the ambient target (t7 = albedo x sky light)
// divided by the lit shader's hemisphere term gives the albedo.
// Indoors the ambient target holds the room's light instead of the sky's (LitPS): dividing by the sky
// there made every surface shine back several times what it got, most of all at night.
float3 roomLightAt(float3 rel)
{
    uint n = (uint)gIndoorInfo.x;
    [loop] for (uint k = 0; k < n; ++k)
        if (all(rel >= gIndoorMin[k].xyz) && all(rel <= gIndoorMax[k].xyz))
            return gIndoorLight[k].rgb;
    return 0.0;
}
float3 bounceLight(float3 rel, float3 N, float2 pixel, float3 ambientRaw, float3 room, bool indoorBody)
{
    float dist = length(rel);
    if (dist > 90.0 || gBounce.x <= 0.0)
        return 0.0;
    float3 hemi = lerp(gGroundBounce, gSkyZenith * 0.6 + gSkyHorizon * 0.4, N.y * 0.5 + 0.5) * gAmbientIntensity;
    // Indoors the ambient part is the room's lamps, not this sky (at night skin 'reflected' many times the
    // light it got: orange sparks in the ears). Nothing gives back more than it gets (see the OpenGL copy).
    bool indoors = any(room > 0.0);
    if (indoors) hemi = room;
    float3 albedo = min(ambientRaw / max(hemi, (1e-4).xxx), float3(0.9, 0.9, 0.9));
    if (indoorBody) albedo /= max(1.0, max(albedo.r, max(albedo.g, albedo.b)));
    if (dot(albedo, 1.0) <= 1e-4)
        return 0.0;
    float3 T = normalize(abs(N.y) < 0.9 ? cross(N, float3(0.0, 1.0, 0.0)) : cross(N, float3(1.0, 0.0, 0.0)));
    float3 B = cross(N, T);
    // Interleaved gradient noise, shifted every frame: neighbours take well spread rays, so TAA
    // settles smooth (white noise left grain on bright surfaces).
    float n0 = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))) + frac(gTime * 37.31) * 0.618034 + frac(gTime * 3.7));
    float n1 = frac(52.9829189 * frac(dot(pixel.yx + 19.0, float2(0.06711056, 0.00583715))) + frac(gTime * 23.17) * 0.754878 + frac(gTime * 2.3));
    float reach = min(2.0 + dist * 0.05, 7.0);
    float3 start = rel + N * (0.03 + dist * 0.002);
    float3 gathered = 0.0;
    float cap = 4.0 * max(dot(hemi, 0.3333), 0.02);
    [loop] for (int r = 0; r < 4; ++r) {
        float u = frac(n0 + r * 0.25), v = frac(n1 + r * 0.618);
        float rr = sqrt(u), a = v * 6.2831853;
        float3 d = normalize(T * (rr * cos(a)) + B * (rr * sin(a)) + N * sqrt(max(1.0 - u, 0.0)));
        [loop] for (int k = 0; k < 6; ++k) {
            float t = reach * (k + 0.5 + 0.5 * n1) / 6.0;
            float3 S = start + d * t * t / reach;
            float4 c = mul(gViewProj, float4(S, 1.0));
            if (c.w <= gNearPlane) break;
            float2 uv = c.xy / c.w * float2(0.5, -0.5) + 0.5;
            if (any(uv < 0.0) || any(uv > 1.0)) break;
            float dd = tSrc1.SampleLevel(sPoint, uv, 0).r;
            if (dd <= 0.0) continue;
            float behind = c.w - gNearPlane / dd;
            if (behind > 0.05 && behind < 1.5) {
                // Squash very bright hits: lone bright dots that TAA can't average away.
                float3 hit = tSrc0.SampleLevel(sPoint, uv, 0).rgb;
                gathered += hit / (1.0 + max(hit.r, max(hit.g, hit.b)) / cap);
                break;
            }
        }
    }
    // (a room's own light already counts some of its bounces)
    float3 bounce = albedo * gathered * 0.25 * gBounce.x * (indoors ? 0.45 : 1.0) * (1.0 - smoothstep(60.0, 90.0, dist));
    // A bad value (a leaf card with no normal, say) must not reach the frame (see the OpenGL copy).
    return (any(isnan(bounce)) || any(isinf(bounce))) ? float3(0.0, 0.0, 0.0) : min(bounce, (cap * 2.0).xxx);
}

// Contact shadows (look step 7): a short march toward the sun in screen
// space catches the small shadows the shadow map is too coarse for (feet,
// kerbs, props, window reveals). Only the direct light is darkened:
// colour minus the ambient part (t7).
float3 applyContactShadow(float3 color, float3 ambient, float3 rel, float3 N, float2 pixel, bool cloth)
{
    float3 L = normalize(gSunDir);
    float sunUp = saturate(gSunIntensity) * smoothstep(-0.02, 0.1, L.y);
    float dist = length(rel);
    if (sunUp <= 0.0 || dist > 60.0 || dot(N, L) <= 0.0 || gShadowsEnabled < 0.5)
        return color;
    // No sun indoors: marched toward it inside a room, every boat, car or person nearby on screen
    // "shaded" what stood under it with a jittered, speckled patch (the vehicle showroom, 12-26).
    if (any(indoorLight(rel) > 0.0))
        return color;
    // Up close (faces, hands: within 3 m) the march is shorter and finer, so a
    // brow shades the lid and the jaw the neck: 8 steps over 10-40 cm, and a
    // surface only millimetres behind counts as an occluder.
    float nearK = clamp(dist / 3.0, 0.0, 1.0);
    float reach = dist < 3.0 ? lerp(0.1, 0.436, nearK) : min(0.4 + dist * 0.012, 1.2);
    float thick = lerp(0.004, 0.02, nearK);
    // ...and only something within a few centimetres of the ray blocks it up close:
    // hair or a hand well in front of a neck on screen isn't between it and the sun.
    // A shoe is 10 cm across, not 60: thicker than that and it shaded a hard-edged slab of road behind itself.
    float maxThick = lerp(0.06, 0.10, nearK) + 0.5 * saturate((dist - 5.0) / 25.0);
    // Up close the steps stay put (no jitter): a jittered march left a ragged,
    // speckled edge where a jaw shades the neck.
    float jitter = dist < 3.0 ? 0.5 : hash12(pixel + frac(gTime * 5.3) * 517.0);
    float3 start = rel + N * (lerp(0.004, 0.02, nearK) + dist * 0.001);
    float hit = 0.0;
    [loop] for (int k = 0; k < 8; ++k) {
        float3 S = start + L * reach * (k + jitter) / 8.0;
        float4 c = mul(gViewProj, float4(S, 1.0));
        if (c.w <= gNearPlane) break;
        float2 uv = c.xy / c.w * float2(0.5, -0.5) + 0.5;
        if (any(uv < 0.0) || any(uv > 1.0)) break;
        float d = tSrc1.SampleLevel(sPoint, uv, 0).r;
        if (d <= 0.0) continue;
        float behind = c.w - gNearPlane / d;
        if (behind > thick && behind < maxThick) {
            // At people's distance only what all but touches: an arm a hand's breadth off a thigh has its soft shadow
            // from the shadow map already, and this one drew a hard ragged patch over it.
            hit = max(1.0 - smoothstep(0.07, 0.16, reach * (k + jitter) / 8.0), saturate((dist - 10.0) / 15.0));
            break;
        }
    }
    float shade = hit * sunUp * (1.0 - smoothstep(40.0, 60.0, dist)) * lerp(0.65, 0.85, nearK)
                 * smoothstep(0.9, 1.6, dist); // within arm's length (face close-ups) the depth buffer is too coarse a
                                              // guide: it cut ragged false shadows across necks; the sun shadow map's
                                              // soft penumbra (and virtual shadow maps on D3D12) shade those instead
    if (cloth) shade *= smoothstep(0.05, 0.40, dot(N, L)); // where the sun only grazes someone's clothes the march hits the cloth itself: swirls
    return color - max(color - ambient, 0.0) * shade;
}

// The room's real floor colour, for the upright parts of chrome: they look down at the floor in front of them, mostly just
// below the picture, where the walk along the ray finds nothing and a painted-in floor is the wrong colour. The same for
// the whole picture (the mean of the floor seen at fixed spots), so it leaves no seams. a = how sure (0: no floor in sight).
float4 roomFloorSeen(float floorY)
{
    float4 sum = 0.0;
    [loop] for (int k = 0; k < 28; ++k) {
        float2 uv = float2((k % 7 + 0.5) / 7.0, 0.34 + (k / 7) * 0.2 + (k % 2) * 0.05);
        float d = tSrc1.SampleLevel(sPoint, uv, 0).r;
        if (d <= 0.0) continue;
        float w = (1.0 - smoothstep(0.03, 0.08, abs(relFromDepth(uv, d).y - floorY))) *
                  smoothstep(0.7, 0.9, tSrc2.SampleLevel(sPoint, uv, 0).y);
        sum += float4(tSrc0.SampleLevel(sLinear, uv, 0).rgb, 1.0) * w;
    }
    return float4(sum.rgb / max(sum.a, 0.001), saturate(sum.a / 3.0));
}

// Below the horizon where the world has run out (the sea stops at the far plane, but from
// high up the true horizon is far beyond it), carry on the sea: the sky reflected off water,
// under the same aerial perspective the scene's fog gives, instead of a flat pale band.
float3 farSeaFill(float3 c, float3 dir, float3 cam)
{
    if (dir.y >= 0.0 || cam.y < 30.0) return c;
    float dist = min(cam.y / max(-dir.y, 1e-4), 400000.0);
    float F = 0.02 + 0.98 * pow(1.0 - clamp(-dir.y, 0.0, 1.0), 5.0);
    float3 water = lerp(gSkyHorizon * 0.12 + gGroundBounce * 0.05, skyColor(float3(dir.x, -dir.y, dir.z)) * 0.9, F);
    float k = gFogFalloff;
    float amount = gFogDensity * exp(-k * cam.y) * dist;
    if (abs(dir.y * dist * k) > 1e-4) amount *= (1.0 - exp(-k * dir.y * dist)) / (k * dir.y * dist);
    float3 fog3 = 1.0 - exp(-amount * float3(0.78, 0.95, 1.25));
    float3 sea = lerp(water, skyColor(dir) * 0.95, fog3);
    return lerp(c, sea, smoothstep(30.0, 120.0, cam.y));
}

float4 CompositeScene(FullscreenOut i)
{
    int3 px = int3(i.pos.xy, 0);
    float depth = tSrc1.Load(px).r;
    if (depth <= 0.0) {
        // Nothing drawn here: sky.
        float3 dir = normalize(relFromDepth(i.uv, 1.0));
        float3 c = farSeaFill(volumetricSky(dir, gCameraPos, gTime, i.pos.xy, gCloudPass.x < 0.5), dir, gCameraPos);
        float s = dot(dir, normalize(gSunDir));
        c += gSunColor * gSunIntensity * 6.0 * smoothstep(0.9993, 0.9997, s);
        return float4(c, 1.0);
    }

    float3 color = tSrc0.Load(px).rgb;
    // The flat debug views (1, 2, 4-6) stay flat: no ambient occlusion, contact shadow, bounce light or reflection
    // laid over them here (the reflection added over them made the car damage PC check's normals view look wavy).
    if (gUpscale.y > 0.5 && gUpscale.y < 6.5 && !(gUpscale.y > 2.5 && gUpscale.y < 3.5))
        return float4(color, 1.0);
    // Debug view 3: the ambient occlusion alone (white open, black shut; screen-space or ray-traced).
    if (gUpscale.y > 2.5 && gUpscale.y < 3.5)
        return float4((gAoEnabled > 0.5 ? tSrc4.Load(px).r : 1.0).xxx * 0.5 / max(gExposure, 1e-4), 1.0);
    if (gAoEnabled > 0.5) // t3 = ambient light, t4 = ambient occlusion
        color = max(color - tSrc3.Load(px).rgb * (1.0 - tSrc4.Load(px).r), 0.0);
    {
        float3 rel = relFromDepth(i.uv, depth);
        float3 Nc = normalize(tSrc2.Load(px).xyz);
        float3 ambientRaw = tSrc3.Load(px).rgb;
        const float tag = tSrc2.Load(px).w; // (see LitPS: beyond +-1.5 a person)
        float3 room = roomLightAt(rel);
        // Only on the share of the surface that still shows: smoke, fire and glass drawn over it multiplied
        // the colour's alpha down (its edges came through a dense cloud as dark lines otherwise).
        const float open = saturate(tSrc0.Load(px).a);
        if (!any(room > 0.0)) color = lerp(color, applyContactShadow(color, ambientRaw, rel, Nc, i.pos.xy, abs(tag) > 1.5), open);
        if (dot(tSrc2.Load(px).xyz, tSrc2.Load(px).xyz) > 1e-6 && open > 0.01) color += bounceLight(rel, Nc, i.pos.xy, ambientRaw, room, tag < -1.5) * open;
    }
    float4 surf = tSrc2.Load(px);
    bool indoorFloor = surf.w < 0.0; // indoors: only what's on screen (see LitPS)
    // How fast the mirrored direction turns from pixel to pixel (a curved hull, a normal map's ripples; see the
    // OpenGL lit shader): read sharper than that, polished bare metal broke the sky and city up into hard
    // blotches. Worked out outside the branch below so the derivatives are good.
    float reflFootprintLod;
    {
        float3 relF = relFromDepth(i.uv, max(depth, 1e-7));
        float3 RF = reflect(normalize(relF), normalize(surf.xyz + float3(0.0, 1e-5, 0.0)));
        float3 tx = ddx(RF), ty = ddy(RF);
        reflFootprintLod = log2(max(sqrt(max(dot(tx, tx), dot(ty, ty))) * 64.0, 1.0));
    }
    // (Only on the share of the surface that still shows, as above: smoke drawn over a tower's glass let the
    // tower's reflection through sharp, PC one-puff test 12-28.)
    float weight = (abs(surf.w) > 1.5 ? 0.0 : abs(surf.w)) * saturate(tSrc0.Load(px).a);
    if (weight > 0.002) {
        float3 rel = relFromDepth(i.uv, depth);
        float dist = length(rel);
        float3 V = -rel / dist;
        float3 N = normalize(surf.xyz);
        float3 R = reflect(-V, N);
        float3 refl; // where the screen has nothing
        float3 room = roomLightAt(rel);
        if (indoorFloor && (N.y > 0.7 || !any(room > 0.0))) {
            refl = color / max(1.0 - weight, 0.25); // a miss on a stone floor: the floor as it was (chrome mirrors the room)
        } else if (any(room > 0.0)) {
            float3 lo, hi;
            roomAround(rel, lo, hi);
            refl = roomReflection(R, 0.05, lo, hi) * room; // a mirror indoors: the room, not the sky
            if (R.y < 0.0) {
                float3 inv = 1.0 / (abs(R) + 1e-4);
                float walls = min((R.x > 0.0 ? hi.x : -lo.x) * inv.x, (R.z > 0.0 ? hi.z : -lo.z) * inv.z);
                float down = 1.0 - smoothstep(0.92, 1.04, -lo.y * inv.y / max(walls, 0.01)); // it meets the floor before a wall
                if (down > 0.0) {
                    float4 ground = roomFloorSeen(rel.y + lo.y);
                    refl = lerp(refl, ground.rgb, ground.a * down);
                    // The very spot it meets the floor, when that is in the picture: its boards and rugs, without the gaps
                    // the walk below leaves far out along the ray. (Whatever stands in between, the walk finds.)
                    float4 c = mul(gViewProj, float4(rel + R * (-lo.y * inv.y), 1.0));
                    float2 at = c.xy / max(c.w, gNearPlane) * float2(0.5, -0.5) + 0.5;
                    if (c.w > gNearPlane && all(at > 0.0) && all(at < 1.0)) {
                        float d = tSrc1.SampleLevel(sPoint, at, 0).r;
                        float off = d > 0.0 ? abs(relFromDepth(at, d).y - (rel.y + lo.y)) : 1.0;
                        float seen = (1.0 - smoothstep(0.03, 0.08, off)) * smoothstep(0.7, 0.9, tSrc2.SampleLevel(sPoint, at, 0).y);
                        float edge = saturate(min(min(at.x, 1.0 - at.x), min(at.y, 1.0 - at.y)) * 10.0);
                        refl = lerp(refl, tSrc0.SampleLevel(sLinear, at, 0).rgb, seen * edge * down);
                    }
                }
            }
        } else
            refl = gProbeOn > 0.5 ? probeLookup(R, max(2.0, min(reflFootprintLod, 4.5))) : skyReflection(R);

        // Screen-space reflection: walk along the mirrored ray and look for
        // the first point where it goes behind something on screen.
        float3 start = rel + N * (0.03 + dist * 0.002);
        bool inRoom = any(room > 0.0); // things stand close together there: short steps, thin things
        float stepLen = inRoom ? 0.04 : max(0.3, dist * 0.015);
        float slack = inRoom ? 0.04 : 0.25;
        if (inRoom) start = rel + N * 0.01;
        float t = stepLen, prevT = 0.0;
        [loop] for (int s = 0; s < 40; ++s) {
            float3 p = start + R * t;
            float4 clip = mul(gViewProj, float4(p, 1.0));
            if (clip.w < gNearPlane) break;
            float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
            if (any(uv < 0.0) || any(uv > 1.0)) break;
            float sceneDepth = tSrc1.SampleLevel(sPoint, uv, 0).r;
            float sceneDist = sceneDepth > 0.0 ? gNearPlane / sceneDepth : 1e9;
            float behind = clip.w - sceneDist;
)HLSL") +
R"HLSL(            if (behind > 0.0 && behind < (t - prevT) * 1.5 + slack) {
                // Close in on the exact hit point.
                float lo = prevT, hi = t;
                [unroll] for (int b = 0; b < 5; ++b) {
                    float mid = (lo + hi) * 0.5;
                    float4 c2 = mul(gViewProj, float4(start + R * mid, 1.0));
                    float2 uv2 = c2.xy / c2.w * float2(0.5, -0.5) + 0.5;
                    float d2 = tSrc1.SampleLevel(sPoint, uv2, 0).r;
                    float sd2 = d2 > 0.0 ? gNearPlane / d2 : 1e9;
                    if (c2.w > sd2) hi = mid; else lo = mid;
                }
                float4 ch = mul(gViewProj, float4(start + R * hi, 1.0));
                float2 hitUV = ch.xy / ch.w * float2(0.5, -0.5) + 0.5;
                float edge = saturate(min(min(hitUV.x, 1.0 - hitUV.x), min(hitUV.y, 1.0 - hitUV.y)) * 10.0);
                float fade = edge * (1.0 - s / 40.0);
                fade *= saturate(4.5 - reflFootprintLod); // too rippled for a one-pixel look: the blurred probe alone
                // A thing whose near side is all the screen has, met from behind (a stool's base under its seat): chrome
                // shows the room instead of a wrong, hard-edged patch. A flat mirror keeps it: better its front than nothing.
                if (inRoom) {
                    float3 there = tSrc2.SampleLevel(sPoint, hitUV, 0).xyz;
                    fade *= lerp(smoothstep(-0.15, 0.25, -dot(there, R)), 1.0, smoothstep(0.8, 0.88, weight));
                }
                // Indoors a polished floor is no mirror: what stands far off blurs out of it
                // (and a long ray over thin things, a wall of letters, catches only bits of them).
                if (indoorFloor && N.y > 0.7)
                    fade *= saturate(1.4 - hi / 9.0);
                float3 hitColor = tSrc0.SampleLevel(sLinear, hitUV, 0).rgb;
                refl = lerp(refl, hitColor, fade);
                break;
            }
            prevT = t;
            t += stepLen;
            stepLen *= 1.12;
        }
        color += refl * weight;
    }
    return float4(color, 1.0);
}

// Volumetric light (look step 6): sun shafts through the haze (the sun's
// shadow cascades, t3) and halos round lamps (the light grid), marched along
// each pixel's ray through the height fog, jittered per frame for TAA.
float volumeShadow(float3 rel, float viewDepth)
{
    if (gShadowsEnabled < 0.5 || viewDepth > gCascadeLast.x) return 1.0;
    uint c = cascadeOf(viewDepth);
    float4 ls = mul(gLightViewProj[c], float4(rel, 1.0));
    float2 uv = ls.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0)) return 1.0;
    return tShadowMap.SampleCmpLevelZero(sShadow, float3(uv, c), ls.z - 0.0002);
}

float3 volumetricLight(float3 dir, float reach, float2 pixel)
{
    float g = gVolume.w;
    float cosS = dot(dir, normalize(gSunDir));
    float hg = 0.0795775 * (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * cosS, 1e-4), 1.5);
    float3 sun = gSunColor * gSunIntensity * smoothstep(-0.05, 0.1, gSunDir.y) * hg * gVolume.x;
    float jitter = hash12(pixel + float2(frac(gTime * 7.31) * 913.0, frac(gTime * 3.17) * 577.0));
    float fwd = dot(dir, gCameraForward);
    float3 sum = 0.0;
    float T = 1.0, prev = 0.0;
    [loop] for (int i = 0; i < 12; ++i) {
        float x = (float(i) + jitter) / 12.0;
        float t = reach * x * x; // more steps near the camera
        float dt = t - prev;
        prev = t;
        float3 rel = dir * t;
        float dens = gFogDensity * exp(-gFogFalloff * max(rel.y + gCameraPos.y, 0.0));
        sum += T * dens * dt * sun * volumeShadow(rel, t * fwd) * cloudShadow(rel + gCameraPos);
        if (gLightGrid.w > 0.5 && gVolume.y > 0.0) {
            uint2 cl = lightCluster(t * fwd, pixel);
            float3 halo = 0.0;
            [loop] for (uint k = 0; k < min(cl.y, 12u); ++k)
                halo += lightHalo(gridUint(cl.x + k, (uint)gLightGrid.y), dir, t - dt, t);
            sum += T * dens * halo * (0.0795775 * gVolume.y);
        }
        T *= exp(-dens * dt);
    }
    return sum;
}

// t0 = lit colour, t1 = depth, t2 = surface (normal + reflection weight)
float4 CompositePS(FullscreenOut i) : SV_Target
{
    float4 c = CompositeScene(i);
    const float4 seeThrough = tSrc0.Load(int3(i.pos.xy, 0)); // (alpha: how much of what is behind the smoke and glass shows)
    const float sceneDepth = tSrc1.Load(int3(i.pos.xy, 0)).r;
    if ((gVolume.x > 0.0 || gVolume.y > 0.0) && !(gUpscale.y > 0.5 && gUpscale.y < 6.5 && !(gUpscale.y > 2.5 && gUpscale.y < 3.5))) {
        float3 rel = relFromDepth(i.uv, sceneDepth > 0.0 ? sceneDepth : 1.0);
        float dist = sceneDepth > 0.0 ? length(rel) : gVolume.z;
        // (the haze behind a puff is hidden by it: added in full, its sunlit shafts and their shadows showed
        // through the smoke with DLSS off, PC one-puff test 12-28)
        c.rgb += volumetricLight(normalize(rel), min(dist, gVolume.z), i.pos.xy) * (sceneDepth > 0.0 ? saturate(seeThrough.a) : 1.0);
    }
    if (gCloudPass.x > 0.5) {
        c = applyClouds(c, i.uv, sceneDepth > 0.0 ? length(relFromDepth(i.uv, sceneDepth)) : 0.0);
    }
    // The sky: what was drawn over it (smoke, flames, glass; premultiplied, the sky's share in alpha) goes over
    // the sky and its clouds here. (CompositeScene's sky alone threw it away: with DLSS off the gaps
    // between towers cut sharp holes through a puff, PC one-puff test 12-28.)
    if (sceneDepth <= 0.0)
        c.rgb = c.rgb * saturate(seeThrough.a) + seeThrough.rgb;
    if (gSmokeInfo.x > 0.5 && (gSmokeInfo.w < 1.5 || gSmokeInfo.w > 2.5)) // smoke volumes, in front of the clouds (D3D12SmokeShaders.inl; w 2 = ParticleOverPS lays them after DLSS)
        c = applySmoke(c, i.uv, sceneDepth > 0.0 ? length(relFromDepth(i.uv, sceneDepth)) : 0.0);
    return c;
}

// Scene probe face, before the scene: the sky. gDrawParams.xyz = the face's
// forward direction, gMeshRot0.xyz its up (Renderer::kProbeFaces).
float4 ProbeSkyPS(FullscreenOut i) : SV_Target
{
    float3 F = gDrawParams.xyz, U = gMeshRot0.xyz;
    float2 ndc = float2(i.uv.x * 2.0 - 1.0, 1.0 - i.uv.y * 2.0);
    float3 dir = normalize(F + cross(F, U) * ndc.x + U * ndc.y);
    float3 c = volumetricSky(dir, gCameraPos, gTime, i.pos.xy);
    float s = dot(dir, normalize(gSunDir));
    c += gSunColor * gSunIntensity * 6.0 * smoothstep(0.9993, 0.9997, s);
    return float4(c, 1.0);
}

// Scene probe mips: the next level of one face, half the size (t9 = that face's level above).
float4 ProbeDownPS(FullscreenOut i) : SV_Target
{
    return float4(tProbe.SampleLevel(sLinear, float3(i.uv, 0.0), 0).rgb, 1.0);
}

// Bloom, going down: each level is half the size of the one before.
// t0 = the bigger level; gDrawParams.xy = its pixel size in UV units.
float4 BloomDownPS(FullscreenOut i) : SV_Target
{
    float2 t = gDrawParams.xy;
    float3 c = tSrc0.SampleLevel(sLinear, i.uv + float2(-1, -1) * t, 0).rgb
             + tSrc0.SampleLevel(sLinear, i.uv + float2(1, -1) * t, 0).rgb
             + tSrc0.SampleLevel(sLinear, i.uv + float2(-1, 1) * t, 0).rgb
             + tSrc0.SampleLevel(sLinear, i.uv + float2(1, 1) * t, 0).rgb;
    c *= 0.25;
    if (gDrawIndex == 0)
        c *= 1.0 / (1.0 + luminance(c) / 24.0); // tame single super-bright pixels so they don't flicker
    return float4(c, 1.0);
}

// Bloom, going up: blur the smaller level and add it onto the bigger one.
float4 BloomUpPS(FullscreenOut i) : SV_Target
{
    float2 t = gDrawParams.xy;
    float3 c = tSrc0.SampleLevel(sLinear, i.uv, 0).rgb * 4.0;
    c += (tSrc0.SampleLevel(sLinear, i.uv + float2(-t.x, 0), 0).rgb + tSrc0.SampleLevel(sLinear, i.uv + float2(t.x, 0), 0).rgb
        + tSrc0.SampleLevel(sLinear, i.uv + float2(0, -t.y), 0).rgb + tSrc0.SampleLevel(sLinear, i.uv + float2(0, t.y), 0).rgb) * 2.0;
    c += tSrc0.SampleLevel(sLinear, i.uv + float2(-t.x, -t.y), 0).rgb + tSrc0.SampleLevel(sLinear, i.uv + float2(t.x, -t.y), 0).rgb
       + tSrc0.SampleLevel(sLinear, i.uv + float2(-t.x, t.y), 0).rgb + tSrc0.SampleLevel(sLinear, i.uv + float2(t.x, t.y), 0).rgb;
    return float4(c / 16.0, 1.0);
}

// t0 = HDR scene, t1 = bloom. Filmic tone mapping (ACES fit), then gamma.
// Alpha keeps the brightness for the anti-aliasing pass.
// How the player feels (ScreenEffects), in the draw constants: gDrawParams =
// blur, double vision, wobble, vignette; gMeshRot0 = desaturate, hue shift,
// pulse, blackout; gMeshRot1 = tint rgb, amount; gMeshRot2.x = time.
float3 sceneAt(float2 uv)
{
    float3 c = tSrc0.SampleLevel(sLinear, uv, 0).rgb;
    if (gBloomStrength > 0.0)
        c = lerp(c, tSrc1.SampleLevel(sLinear, uv, 0).rgb / 6.0, gBloomStrength);
    return c;
}
// Lens dirt (smudges and specks, lit only by bright light on the lens) and
// ghosts: faint, tinted reflections of bright lights mirrored through the
// middle of the screen (Chapman's pseudo lens flare). t1 = bloom.
float lensDirt(float2 uv)
{
    float2 p = uv * float2(gScreenSize.x / gScreenSize.y, 1.0) * 7.0;
    float d = 0.0;
    [unroll] for (int k = 0; k < 3; ++k) {
        float2 cell = floor(p), f = frac(p) - 0.5;
        float2 h = float2(hash12(cell + k * 17.0), hash12(cell.yx + k * 31.0)) - 0.5;
        float r = 0.12 + 0.3 * hash12(cell + 5.3 + k);
        d += smoothstep(r, r * 0.25, length(f - h * 0.6)) * (0.35 + 0.65 * hash12(cell * 1.7 + k));
        p = p * 2.1 + 3.7;
    }
    return 0.25 + d * 0.6 * (0.6 + 0.4 * valueNoise(uv * 9.0));
}
float3 lensDirtAndGhosts(float2 uv, float3 bloom)
{
    float3 c = bloom * lensDirt(uv) * 0.35 * gBloomStrength;
    float2 mirrored = 1.0 - uv;
    float2 toCentre = (0.5 - mirrored);
    float3 ghosts = 0.0;
    [unroll] for (int k = 0; k < 3; ++k) {
        float2 g = frac(mirrored + toCentre * (0.45 + 0.35 * k));
        float w = pow(1.0 - saturate(length(0.5 - g) / 0.7071), 6.0);
        // A ghost is an out-of-focus image of the bright lights: a wide blur (see GLShaders.inl).
        float3 s = tSrc1.SampleLevel(sLinear, g, 0).rgb;
        [unroll] for (int j = 0; j < 8; ++j) {
            float a = j * 0.7854 + k;
            s = min(s, tSrc1.SampleLevel(sLinear, g + float2(cos(a), sin(a) * 1.78) * 0.045, 0).rgb); // dimmest tap: only wide sources ghost (see GLShaders.inl)
        }
        s /= 6.0;
        ghosts += max(s - 1.5, 0.0) * w * (k == 1 ? float3(0.5, 0.7, 1.0) : float3(1.0, 0.7, 0.45));
    }
    return c + ghosts * 0.04;
}

// Depth of field: a 32-tap golden-angle disc gathered per pixel, each tap
// counting as much as its own blur reaches this pixel (so a sharp subject
// doesn't smear over a blurred background and vice versa). t0 = HDR scene,
// t1 = depth. gFocus: x focus distance, y aperture (pixels at 1080p), z near scale.
float dofCoc(float depth, float2 uv)
{
    float dist = depth > 0.0 ? length(relFromDepth(uv, depth)) : 1e5;
    float f = gFocus.x;
    float coc = gFocus.y * (gScreenSize.y / 1080.0) * (1.0 - f / max(dist, 0.01));
    if (coc < 0.0)
        coc *= gFocus.z; // nearer than the focus
    return clamp(abs(coc), 0.0, 18.0 * gScreenSize.y / 1080.0);
}
float4 DofPS(FullscreenOut i) : SV_Target
{
    int3 px = int3(i.pos.xy, 0);
    // Depth by UV, not pixel: after DLSS this pass runs at the window's size
    // while depth stays at the render size.
    float depthC = tSrc1.SampleLevel(sPoint, i.uv, 0).r;
    float centreCoc = dofCoc(depthC, i.uv);
    float3 sum = tSrc0.Load(px).rgb;
    float total = 1.0;
    float maxR = 18.0 * gScreenSize.y / 1080.0;
    [loop] for (int k = 1; k < 32; ++k) {
        float r = sqrt(k / 31.0) * maxR;
        float a = k * 2.39996;
        float2 o = float2(cos(a), sin(a)) * r;
        float2 uv = i.uv + o * gInvScreenSize;
        float d = tSrc1.SampleLevel(sPoint, uv, 0).r;
        float coc = dofCoc(d, uv);
        // A tap counts if its own blur disc reaches us; one behind us (reversed Z:
        // smaller depth) no further than our own blur, so it can't smear over a sharp subject.
        float reach = d < depthC ? min(coc, centreCoc) : coc;
        float w = saturate(reach - r + 1.0);
        sum += tSrc0.SampleLevel(sLinear, uv, 0).rgb * w;
        total += w;
    }
    return float4(sum / total, 1.0);
}

// Motion blur: taps along this pixel's motion (centred on it), each weighted
// by whether its own motion reaches back over this pixel or this pixel's
// motion covers it (a cheap form of McGuire et al. 2012), with nearer
)HLSL" +
R"HLSL(// surfaces winning. t0 = HDR scene, t1 = depth, t2 = motion (uv per frame;
// zero on the sky, which follows the camera's turn instead).
// (By UV, not pixel: after DLSS this runs at the window's size, depth and
// motion stay at the render size.)
float2 motionAt(float2 uv, float depth)
{
    if (depth > 0.0)
        return tSrc2.SampleLevel(sPoint, uv, 0).rg;
    float4 prev = mul(gPrevViewProj, float4(normalize(relFromDepth(uv, 1.0)), 0.0));
    float4 cur = mul(gViewProjNoJitter, float4(normalize(relFromDepth(uv, 1.0)), 0.0));
    return (cur.xy / cur.w - prev.xy / prev.w) * float2(0.5, -0.5);
}
float4 MotionBlurPS(FullscreenOut i) : SV_Target
{
    int3 px = int3(i.pos.xy, 0);
    float3 centre = tSrc0.Load(px).rgb;
    float depthC = tSrc1.SampleLevel(sPoint, i.uv, 0).r;
    float2 v = motionAt(i.uv, depthC) * gScreenSize * gCamera.x; // pixels the shutter sees
    float len = length(v);
    if (len < 0.5 || gCamera.z < 0.5)
        return float4(centre, 1.0);
    if (len > gCamera.y) {
        v *= gCamera.y / len;
        len = gCamera.y;
    }
    float3 sum = centre;
    float total = 1.0;
    float jitter = hash12(i.pos.xy + gTime) - 0.5;
    [unroll] for (int k = 0; k < 12; ++k) {
        float t = ((k + 0.5 + jitter) / 12.0) - 0.5; // -0.5 .. 0.5 along the motion
        float2 uv = i.uv + v * t * gInvScreenSize;
        float depthS = tSrc1.SampleLevel(sPoint, uv, 0).r;
        float lenS = length(motionAt(uv, depthS) * gScreenSize * gCamera.x);
        float d = abs(t) * len;
        float front = saturate((depthS - depthC) * 4000.0 + 0.5); // reversed Z: bigger = nearer
        float w = front * saturate(1.0 - d / max(lenS, 1e-3) + 0.5) + (1.0 - front) * saturate(1.0 - d / len + 0.5);
        sum += tSrc0.SampleLevel(sLinear, uv, 0).rgb * w;
        total += w;
    }
    return float4(sum / total, 1.0);
}

// DLSS's motion vectors (Streamline.h): for every pixel, where it was last
// frame minus where it is now, in UV units (y down), the sky's included
// (from the camera's turn; the scene pass leaves it at zero). Render size.
// t1 = depth, t2 = motion.
float4 DlssMotionPS(FullscreenOut i) : SV_Target
{
    float depth = tSrc1.SampleLevel(sPoint, i.uv, 0).r;
    return float4(-motionAt(i.uv, depth), 0.0, 1.0);
}

// DLSS: the particle layer (smoke, flames, rain, snow: premultiplied colour,
// alpha = how much they cover) laid over DLSS's picture, stretched from the
// render size. Blended ONE / INV_SRC_ALPHA. t0 = the layer; gDrawParams.xy =
// this frame's jitter in UV units (the picture moved that far: read it back).
float4 ParticleOverPS(FullscreenOut i) : SV_Target
{
    float2 uv = i.uv + gDrawParams.xy;
    float4 c = gDrawParams.z > 0.5 ? tSrc0.SampleLevel(sLinear, uv, 0) : float4(0.0, 0.0, 0.0, 0.0); // (z: the layer was drawn)
    // Many bright flames stacked in a half-float layer can still add up past its range (Inf):
    // keep only finite, in-range light, and a cover of 0..1 (see the lit shader's output).
    if (any(isnan(c)))
        c = float4(0.0, 0.0, 0.0, 0.0);
    c = float4(clamp(c.rgb, 0.0, 30000.0), saturate(c.a)); // (min() turns +Inf into bright, not a hole)
    if (gSmokeInfo.x > 0.5 && gSmokeInfo.w > 1.5) {
        // The smoke volumes over the layer (and through the blend below, over DLSS's picture): what is
        // behind shows by s.a, the layer's own light too. (t1 = depth, t6 / t14 = the smoke's, render size)
        float depth = tSrc1.SampleLevel(sPoint, uv, 0).r;
        float4 s = smokeOver(uv, depth > 0.0 ? length(relFromDepth(uv, depth)) : 0.0);
        if (gSmokeInfo.w > 2.5)
            c *= s.a; // w 3: the smoke is already in DLSS's picture; only dim the layer by what it lets through
        else
            c = float4(c.rgb * s.a + s.rgb, 1.0 - (1.0 - c.a) * s.a);
    }
    return c;
}

// A plain bilinear stretch of t0 over this target: DLSS's stand-in when it
// is emulated (REDLINE_DLSS_EMULATE, CI) or has just failed.
float4 StretchPS(FullscreenOut i) : SV_Target
{
    return float4(tSrc0.SampleLevel(sLinear, i.uv, 0).rgb, 1.0);
}

// Auto exposure, 1: the brightness of 32 x 16 patches of the screen, each
// the average of 16 taps (log2 of luminance: a geometric mean, so one lamp
// doesn't outweigh a whole street). t0 = HDR scene.
float4 LuminancePS(FullscreenOut i) : SV_Target
{
    float2 cell = float2(1.0 / 32.0, 1.0 / 16.0);
    float2 base = i.uv - 0.5 * cell;
    float sum = 0.0;
    [unroll] for (int y = 0; y < 4; ++y)
        [unroll] for (int x = 0; x < 4; ++x) {
            float3 c = tSrc0.SampleLevel(sLinear, base + (float2(x, y) + 0.5) * 0.25 * cell, 0).rgb;
            sum += log2(clamp(luminance(c), 1e-4, 6.0e4));
        }
    return float4(sum / 16.0, 0.0, 0.0, 1.0);
}

// Auto exposure, 2: one pixel. Centre-weighted mean of the patches, then a
// second mean that ignores patches far from the first (the sun, a black
// doorway): roughly the middle of a histogram. The exposure moves from the
// time of day's own (w) toward the one that would make this scene look like
// an average one (x) by y, at most z stops either way. Blended over last
// frame's value by the pipeline's blend factor (adaptation over time).
// Writes (exposure, scene log2 luminance).
float4 ExposurePS(FullscreenOut i) : SV_Target
{
    float sumW = 0.0, sumL = 0.0;
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 32; ++x) {
            float2 d = (float2(x, y) + 0.5) / float2(32.0, 16.0) - 0.5;
            float w = 1.0 + 3.0 * saturate(1.0 - length(d * float2(1.6, 2.0)) * 1.4);
            sumW += w;
            sumL += w * tSrc0.Load(int3(x, y, 0)).r;
        }
    float mean = sumL / sumW;
    float tW = 0.0, tL = 0.0;
    for (int y2 = 0; y2 < 16; ++y2)
        for (int x2 = 0; x2 < 32; ++x2) {
            float2 d = (float2(x2, y2) + 0.5) / float2(32.0, 16.0) - 0.5;
            float l = tSrc0.Load(int3(x2, y2, 0)).r;
            float w = (1.0 + 3.0 * saturate(1.0 - length(d * float2(1.6, 2.0)) * 1.4))
                    * (1.0 - smoothstep(1.5, 3.0, abs(l - mean)));
            tW += w;
            tL += w * l;
        }
    float avg = tW > 0.01 ? tL / tW : mean;
    float base = gDrawParams.w;
    float ev = clamp(gDrawParams.y * (log2(gDrawParams.x) - (avg + log2(base))), -gDrawParams.z, gDrawParams.z);
    return float4(base * exp2(ev), avg, 0.0, 1.0);
}

// Local exposure, 1: log2 brightness of 16 x 16 pixel blocks (16 bilinear
// taps each: a geometric mean). Written to r and g: r becomes the
// edge-aware base, g the plain blur. t0 = HDR scene. See the OpenGL
// kLocalLumFragment.
float4 LocalLumPS(FullscreenOut i) : SV_Target
{
    float w, h;
    tSrc0.GetDimensions(w, h);
    float2 texel = 1.0 / float2(w, h);
    float sum = 0.0;
    [unroll] for (int y = 0; y < 4; ++y)
        [unroll] for (int x = 0; x < 4; ++x) {
            float3 c = tSrc0.SampleLevel(sLinear, i.uv + (float2(x, y) * 4.0 - 6.0) * texel, 0).rgb;
            sum += log2(clamp(luminance(c), 1e-4, 6.0e4));
        }
    return float4(sum / 16.0, sum / 16.0, 0.0, 1.0);
}

// Local exposure, 2 and 3: a separable blur along gDrawParams.xy (one texel
// in uv), across then down. r edge-aware (bilateral: a neighbour more than
// about a stop away counts for little), g a plain Gaussian. t0 = the last
// step's image. See the OpenGL kLocalBlurFragment.
float4 LocalBlurPS(FullscreenOut i) : SV_Target
{
    float2 c = tSrc0.SampleLevel(sLinear, i.uv, 0).rg;
    float sumR = c.r, wR = 1.0, sumG = c.g, wG = 1.0;
    [unroll] for (int k = 1; k <= 7; ++k) {
        float g = exp(-float(k * k) / (2.0 * 3.2 * 3.2));
        [unroll] for (int s = -1; s <= 1; s += 2) {
            float2 n = tSrc0.SampleLevel(sLinear, i.uv + gDrawParams.xy * float(k * s), 0).rg;
            float d = n.r - c.r;
            float wb = g * exp(-d * d / (2.0 * 0.9 * 0.9));
            sumR += n.r * wb;
            wR += wb;
            sumG += n.g * g;
            wG += g;
        }
    }
    return float4(sumR / wR, sumG / wG, 0.0, 1.0);
}

// The local base brightness at uv: the four nearest low-res texels of tSrc3,
// weighted by how close each is to this pixel's own brightness (a joint
// bilateral upsample: no glow across a roofline). blend: 0 edge-aware .. 1 plain blur.
float localBase(float2 uv, float here, float blend)
{
    float w, h;
    tSrc3.GetDimensions(w, h);
    float2 size = float2(w, h);
    float2 p = uv * size - 0.5;
    float2 f = frac(p);
    int2 i0 = int2(floor(p));
    float sum = 0.0, wsum = 0.0;
    [unroll] for (int y = 0; y < 2; ++y)
        [unroll] for (int x = 0; x < 2; ++x) {
            int2 q = clamp(i0 + int2(x, y), int2(0, 0), int2(size) - 1);
            float2 t = tSrc3.Load(int3(q, 0)).rg;
            float b = lerp(t.r, t.g, blend);
            float wb = (x == 0 ? 1.0 - f.x : f.x) * (y == 0 ? 1.0 - f.y : f.y);
            float d = b - here;
            float wt = wb * (exp(-d * d / (2.0 * 1.2 * 1.2)) + 0.02);
            sum += b * wt;
            wsum += wt;
        }
    return sum / max(wsum, 1e-5);
}

// Water on the lens or windscreen (clouds C4; ScreenEffects::lensWater): beads of water that
// cling and, the faster you go (lensStreak), run back across the glass in streaks. Each drop is
// a tiny lens: the picture through it upside down and pulled in, with a darker rim.
float lensHash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
float2 lensDrops(float2 uv, float aspect, float t, float water, float streak, float upY, out float rim)
{
    rim = 0.0;
    float2 offs = float2(0.0, 0.0);
    for (int layer = 0; layer < 2; ++layer) {
        float size = layer == 0 ? 0.05 : 0.024;
        float stretch = 1.0 + streak * 3.0;
        float2 p = float2(uv.x * aspect, uv.y * upY) / size;
        p.y = p.y / stretch - t * streak * (layer == 0 ? 2.5 : 4.0); // run "up" the screen: back over the glass
        float2 cell = floor(p), f = frac(p) - 0.5;
        float h = lensHash(cell + float(layer) * 17.0);
        if (h > water * (layer == 0 ? 0.32 : 0.45)) continue;
        float2 c = (float2(lensHash(cell + 3.1), lensHash(cell + 7.7)) - 0.5) * 0.45;
        float r = lerp(0.12, 0.28, lensHash(cell + 11.3));
        float2 d = f - c;
        float dist = length(d) / r;
        if (dist < 1.0) {
            float bulge = sqrt(1.0 - dist * dist);
            offs += -d * size * 2.2 * bulge * float2(1.0 / aspect, stretch * upY);
            rim = max(rim, smoothstep(0.8, 1.0, dist) * (0.6 + 0.4 * d.y / max(length(d), 1e-4) * sign(upY))); // darker on one side: lit from above
        }
    }
    return offs;
}

float4 TonemapPS(FullscreenOut i) : SV_Target
{
    float4 fxA = gDrawParams, fxB = gMeshRot0, fxC = gMeshRot1;
    float t = gMeshRot2.x;
    float3 fxD = gScreenFx.xyz; // fringe, flash, backdrop
    float3 c;
    if (any(fxA != 0.0) || any(fxB != 0.0) || fxC.w > 0.0 || any(fxD != 0.0)) {
        float2 uv = i.uv + fxA.z * 0.012 * float2(sin(t * 0.9 + i.uv.y * 6.0), cos(t * 0.7 + i.uv.x * 5.0));
        float2 px = gInvScreenSize;
        c = sceneAt(uv);
        // Backdrop: a heavy blur behind a menu (two rings of taps, about 20 px at 1080p).
        if (fxD.z > 0.0) {
            float r = fxD.z * 20.0 / (gInvScreenSize.y * 1080.0);
            float3 sum = c;
            [unroll] for (int k = 0; k < 12; ++k) {
                float a = k * 0.5235988;
                float2 o = float2(cos(a), sin(a)) * px;
                sum += sceneAt(uv + o * r) + sceneAt(uv + float2(-o.y, o.x) * r * 0.5);
            }
            c = sum / 25.0;
        }
        // Fringe: red and blue pulled apart and the picture smeared out from the centre.
        if (fxD.x > 0.0) {
            float2 dir = uv - 0.5;
            float3 sum = 0.0;
            [unroll] for (int k = 0; k < 6; ++k) {
                float s = 1.0 - fxD.x * 0.045 * k / 5.0;
                float2 u2 = 0.5 + dir * s;
                float2 ca = dir * fxD.x * 0.018;
)HLSL" +
R"HLSL(                sum += float3(sceneAt(u2 - ca).r, sceneAt(u2).g, sceneAt(u2 + ca).b);
            }
            c = lerp(c, sum / 6.0, min(fxD.x * 2.0, 1.0));
        }
        if (fxA.x > 0.0) {
            // Three rings of taps, 6 px wide per unit at 1080p (~3.3 = the 20 px behind the vehicle menu).
            float r = fxA.x * 6.0 * (1.0 / gInvScreenSize.y) / 1080.0;
            float3 sum = c;
            // Each pixel turns the pattern by its own amount (interleaved gradient noise): a soft disc, not a ring of dots.
            float spin = 6.2831853 * frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))));
            [unroll] for (int ring = 0; ring < 3; ++ring) {
                float rr = r * (1.0 - 0.34 * ring);
                [unroll] for (int k = 0; k < 8; ++k) {
                    float a = k * 0.7853982 + spin + ring * 0.26;
                    sum += sceneAt(uv + float2(cos(a), sin(a)) * px * rr);
                }
            }
            c = sum / 25.0;
        }
        if (fxA.y > 0.0) {
            float2 off = fxA.y * 0.025 * float2(sin(t * 0.6), 0.35 * cos(t * 0.45));
            c = lerp(c, sceneAt(uv + off), 0.45 * min(fxA.y * 2.0, 1.0));
        }
    } else {
        c = tSrc0.Load(int3(i.pos.xy, 0)).rgb;
        if (gCamera.w > 0.0) {
            // Colour fringing toward the edges (red and blue focus a hair apart).
            float2 off = (i.uv - 0.5) * dot(i.uv - 0.5, i.uv - 0.5) * 0.004;
            c.r = tSrc0.SampleLevel(sLinear, i.uv - off, 0).r;
            c.b = tSrc0.SampleLevel(sLinear, i.uv + off, 0).b;
        }
        if (gBloomStrength > 0.0) {
            float3 bloom = tSrc1.SampleLevel(sLinear, i.uv, 0).rgb / 6.0;
            c = lerp(c, bloom, gBloomStrength);
            if (gCamera.w > 0.0)
                c += lensDirtAndGhosts(i.uv, bloom);
        }
    }
    // Water on the lens (gUpscale.w: water 0..1, plus 2 x streak 0..63 packed above it; see lensDrops).
    if (gUpscale.w > 0.0) {
        float streakCode = floor(gUpscale.w * 0.5);
        float water = gUpscale.w - streakCode * 2.0;
        float rim;
        float2 o = lensDrops(i.uv, gInvScreenSize.y / gInvScreenSize.x, t, water, streakCode / 63.0, -1.0, rim);
        if (any(o != 0.0) || rim > 0.0)
            c = sceneAt(i.uv + o) * (1.0 - 0.22 * rim) + 0.015 * (1.0 - rim);
    }
    // Local exposure (Renderer::localExposure): gMeshRot2.y highlight contrast
    // (0 = off), .z shadow contrast, .w middle grey (log2) without auto
    // exposure; gMeshOrigin x blurred blend, y detail strength, z heat map.
    float localStops = 0.0;
    if (gMeshRot2.y > 0.0) {
        float mid = gGradeHighlights.w > 0.0 ? tSrc2.Load(int3(0, 0, 0)).g : gMeshRot2.w;
        float here = log2(clamp(luminance(c), 1e-4, 6.0e4));
        float base = localBase(i.uv, here, gMeshOrigin.x);
        float e = base - mid;
        float k = e > 0.0 ? gMeshRot2.y : gMeshRot2.z;
        localStops = clamp(e * (k - 1.0), -3.0, 3.0) + (here - base) * (gMeshOrigin.y - 1.0);
        c *= exp2(localStops);
    }
    c *= gGradeHighlights.w > 0.0 ? tSrc2.Load(int3(0, 0, 0)).r : gExposure;
    if (gMeshOrigin.z > 0.0) // dev view: blue = lifted, red = pulled down, grey = left alone
        c = lerp(float3(0.18, 0.18, 0.18), localStops > 0.0 ? float3(0.1, 0.35, 1.0) : float3(1.0, 0.25, 0.1), min(abs(localStops), 1.0));
    // A gentle vignette, like a real camera lens.
    float2 d = i.uv - 0.5;
    c *= 1.0 - dot(d, d) * 0.35;
    c = toneMapAndGrade(c);
    if (fxA.w > 0.0 || any(fxB != 0.0) || fxC.w > 0.0 || fxD.y > 0.0) {
        float edge = smoothstep(0.12, 0.55, length(d * float2(1.3, 1.0)));
        c = lerp(c, c * fxC.rgb, fxC.w);
        float l = luminance(c);
        c = saturate(lerp(c, l.xxx, fxB.x));
        if (fxB.y > 0.0) {
            float a = fxB.y * 3.0 * sin(t * 0.5 + d.x * 2.0);
            float3 k = 0.57735;
            c = c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
        }
        c *= 1.0 - fxA.w * edge * 0.85;
        float beat = pow(max(sin(t * 7.5), 0.0), 8.0) + 0.6 * pow(max(sin(t * 7.5 - 0.9), 0.0), 8.0);
        c = lerp(c, float3(0.45, 0.0, 0.02), fxB.z * edge * (0.35 + 0.45 * beat));
        // Flash: blown out toward a pale cyan-white (screen blend), stronger in the middle.
        c = 1.0 - (1.0 - c) * (1.0 - fxD.y * float3(0.7, 0.97, 1.0) * (1.0 - 0.35 * edge));
        c *= 1.0 - fxB.w;
        c = saturate(c);
    }
    c = displayAdjust(c, gDisplay, i.pos.xy, gTime);
    c += (hash12(i.pos.xy) - 0.5) / 255.0; // dither: no banding in the sky
    return float4(c, sqrt(luminance(saturate(c))));
}

// Ambient occlusion: how much of the sky each point can see, judged from the
// depth around it on screen (corners, the foot of a wall, under a car are
// darker). Samples a hemisphere over the surface and checks each sample
// against what the screen shows there. t1 = depth, t2 = surface (normal).
float3 relAt(float2 uv, out bool sky)
{
    float d = tSrc1.SampleLevel(sPoint, uv, 0).r;
    sky = d <= 0.0;
    return relFromDepth(uv, max(d, 1e-7));
}

// Two values per pixel from interleaved gradient noise: any few pixels side by side hold evenly spread ones,
// so the small blur after the ambient occlusion leaves neither grain (random noise) nor bands (a 4x4 pattern).
float2 aoNoise(float2 at)
{
    const float2 k = float2(0.06711056, 0.00583715);
    return float2(frac(52.9829189 * frac(dot(at, k))), frac(52.9829189 * frac(dot(at.yx + 47.0, k))));
}

// Ground-truth ambient occlusion (GTAO; see the OpenGL kSsaoFragment): in a
// few slices through the view direction, find the highest horizon on each
// side and integrate the cosine-weighted sky the normal can still see.
float4 SsaoPS(FullscreenOut i) : SV_Target
{
    int3 px = int3(i.pos.xy, 0);
    float depth = tSrc1.Load(px).r;
    if (depth <= 0.0) return 1.0;
    float3 P = relFromDepth(i.uv, depth);
    float viewDist = gNearPlane / depth; // along the view axis
    if (viewDist > 250.0) return 1.0;
    float dist = length(P);
    float3 dir = P / dist;
    float3 V = -dir;
    float3 N = normalize(tSrc2.Load(px).xyz);
    // Up close (sat in a car) the reach shrinks to creases-and-gaps size: half a metre was a whole cabin, and a
    // light one came out covered in soft dark speckle (see the OpenGL copy).
    float radius = clamp(0.5 + viewDist * 0.035, 0.5, 3.5) * lerp(0.3, 1.0, smoothstep(0.6, 4.0, viewDist));
    float3 side = normalize(abs(dir.y) < 0.99 ? cross(dir, float3(0.0, 1.0, 0.0)) : cross(dir, float3(1.0, 0.0, 0.0)));
    float4 c0 = mul(gViewProj, float4(P, 1.0)), c1 = mul(gViewProj, float4(P + side * radius, 1.0));
    float radiusPx = length((c1.xy / c1.w - c0.xy / c0.w) * 0.5 * gScreenSize);
    if (radiusPx < 1.0) return 1.0;
    radiusPx = min(radiusPx, 160.0);
    // Interleaved gradient noise shifted every frame, so TAA settles it smooth (see the OpenGL copy).
    float noise = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))) + frac(gTime * 37.31) * 0.618034);
    float spin = noise * 3.14159265;
    float visibility = 0.0;
    [unroll] for (int s = 0; s < 2; ++s) {
        float phi = spin + s * 1.5707963;
        float2 d = float2(cos(phi), sin(phi));
        bool skyD;
        float3 Pd = relAt(i.uv + d * 4.0 * gInvScreenSize, skyD);
        float3 dir3 = normalize(Pd) * dist - P;
        dir3 = normalize(dir3 - V * dot(dir3, V) + 1e-6);
        float3 axis = normalize(cross(dir3, V));
        float3 projN = N - axis * dot(N, axis);
        float projLen = length(projN);
        float cosN = clamp(dot(projN, V) / max(projLen, 1e-4), -1.0, 1.0);
        float n = sign(dot(projN, dir3)) * acos(cosN);
        float h[2];
        [unroll] for (int side2 = 0; side2 < 2; ++side2) {
            float2 sd2 = side2 == 0 ? d : -d;
            float best = -1.0;
            [loop] for (int k = 0; k < 6; ++k) {
                float f = (k + frac(noise + k * 0.618)) / 6.0;
                float2 uv = i.uv + sd2 * (f * f * radiusPx + 1.5) * gInvScreenSize;
                if (any(uv < 0.0) || any(uv > 1.0)) break;
                bool sky;
                float3 S = relAt(uv, sky) - P;
                if (sky) continue;
                float len = length(S);
                float cosH = dot(S / max(len, 1e-4), V);
                best = max(best, lerp(cosH, -1.0, saturate(len / radius - 1.0)));
            }
            h[side2] = best;
        }
        float h0 = n + max(-acos(h[1]) - n, -1.5707963);
        float h1 = n + min(acos(h[0]) - n, 1.5707963);
        float a0 = (cosN + 2.0 * h0 * sin(n) - cos(2.0 * h0 - n)) * 0.25;
        float a1 = (cosN + 2.0 * h1 * sin(n) - cos(2.0 * h1 - n)) * 0.25;
        visibility += projLen * (a0 + a1);
    }
    float ao = pow(saturate(visibility * 0.5), 1.3); // a little extra punch in the creases
    ao = lerp(ao, 1.0, smoothstep(120.0, 250.0, viewDist));
    return float4(ao, ao, ao, 1.0);
}

// Smooths the ambient occlusion without blurring across edges. t0 = AO, t1 = depth.
float4 SsaoBlurPS(FullscreenOut i) : SV_Target
{
    int2 px = int2(i.pos.xy);
    float d0 = tSrc1.Load(int3(px, 0)).r;
    float dist0 = d0 > 0.0 ? gNearPlane / d0 : 1e6;
    float sum = 0.0, weight = 0.0;
    [unroll] for (int y = -2; y <= 2; ++y)
        [unroll] for (int x = -2; x <= 2; ++x) {
            int3 q = int3(clamp(px + int2(x, y), int2(0, 0), int2(gScreenSize) - 1), 0);
            float d = tSrc1.Load(q).r;
            float dist = d > 0.0 ? gNearPlane / d : 1e6;
            float w = 1.0 / (1.0 + abs(dist - dist0) * 8.0 / max(dist0, 0.5));
            w *= (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
            sum += tSrc0.Load(q).r * w;
            weight += w;
        }
    float ao = sum / max(weight, 1e-4);
    return float4(ao, ao, ao, 1.0);
}

// Temporal anti-aliasing (see the OpenGL kTaaFragment): t0 = this frame
// (composite, HDR), t1 = depth, t2 = last frame's result, t7 = the scene's motion
// vectors: what moved by itself (people, cars, a turning face) is followed, not smeared.
// Where the scene wrote none (the sky), gPrevViewProj takes this frame's camera-relative
// positions to last frame's screen.
// gDrawParams.x: 1 when the history can be used.
float3 taaYCoCg(float3 c) { return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0.0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25))); }
float3 taaRgb(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
float3 taaSquash(float3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
float3 taaUnsquash(float3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-4); }

float3 taaHistory(float2 uv)
{
    float2 size = gScreenSize;
    float2 pos = uv * size;
    float2 c = floor(pos - 0.5) + 0.5;
    float2 f = pos - c;
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2;
    float2 t0 = (c - 1.0) * gInvScreenSize, t3 = (c + 2.0) * gInvScreenSize, t12 = (c + w2 / w12) * gInvScreenSize;
    float3 r = tSrc2.SampleLevel(sLinear, float2(t12.x, t0.y), 0).rgb * (w12.x * w0.y)
             + tSrc2.SampleLevel(sLinear, float2(t0.x, t12.y), 0).rgb * (w0.x * w12.y)
             + tSrc2.SampleLevel(sLinear, t12, 0).rgb * (w12.x * w12.y)
             + tSrc2.SampleLevel(sLinear, float2(t3.x, t12.y), 0).rgb * (w3.x * w12.y)
             + tSrc2.SampleLevel(sLinear, float2(t12.x, t3.y), 0).rgb * (w12.x * w3.y);
    float w = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / w, 0.0);
}

float4 TaaPS(FullscreenOut i) : SV_Target
{
    int3 px = int3(i.pos.xy, 0);
    float3 current = tSrc0.Load(px).rgb;
    float3 m1 = 0.0, m2 = 0.0;
    int3 nearest = px; // the nearest surface round the pixel: an edge moves with what is in front
    float nearestDepth = -1.0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x) {
            float z = tSrc1.Load(px + int3(x, y, 0)).r;
            if (z > nearestDepth) {
                nearestDepth = z;
                nearest = px + int3(x, y, 0);
            }
            float3 s = taaYCoCg(taaSquash(tSrc0.Load(px + int3(x, y, 0)).rgb));
            m1 += s;
            m2 += s * s;
        }
    float3 mean = m1 / 9.0;
    float3 sigma = sqrt(max(m2 / 9.0 - mean * mean, 0.0));
)HLSL" +
R"HLSL(    // Hair finer than a pixel: a 3x3 patch can land on nothing but hair, and the limit below would then pull the
    // remembered skin down to black, leaving dark clumps. A ring further out says what is really round here.
    float2 moved = tSrc3.Load(nearest).rg;
    float mouth = tSrc3.Load(px).b; // a mouth that talks shows teeth, then none: what it was is no guide to what it is
    float apart = 0.0; // pixels a frame by which what is round here moves apart: something may just have been uncovered
    [unroll] for (int k = 0; k < 8; ++k) {
        const int2 ring[8] = {int2(-3, 0), int2(3, 0), int2(0, -3), int2(0, 3), int2(-2, -2), int2(2, -2), int2(-2, 2), int2(2, 2)};
        float3 s = taaYCoCg(taaSquash(tSrc0.Load(clamp(px + int3(ring[k], 0), int3(0, 0, 0), int3(int2(gScreenSize) - 1, 0))).rgb));
        m1 += s;
        m2 += s * s;
        float3 there3 = tSrc3.Load(clamp(px + int3(ring[k], 0), int3(0, 0, 0), int3(int2(gScreenSize) - 1, 0))).rgb;
        float2 there = there3.rg;
        mouth = max(mouth, there3.b);
        apart = max(apart, length((there - moved) * gScreenSize));
    }
    float3 wideMean = m1 / 17.0;
    float3 wideSigma = sqrt(max(m2 / 17.0 - wideMean * wideMean, 0.0));

    float depth = tSrc1.Load(px).r;
    float4 prev = depth > 0.0 ? mul(gPrevViewProj, float4(relFromDepth(i.uv, depth), 1.0))
                              : mul(gPrevViewProj, float4(normalize(relFromDepth(i.uv, 1.0)), 0.0));
    float2 prevUv = float2(prev.x / prev.w * 0.5 + 0.5, 0.5 - prev.y / prev.w * 0.5);
    if (nearestDepth > 0.0 && any(moved != 0.0))
        prevUv = i.uv - moved;
    if (gDrawParams.x < 0.5 || prev.w <= 0.0 || any(prevUv < 0.0) || any(prevUv > 1.0))
        return float4(current, 1.0);
    // Slow or still, the history is right to trust: a wide band keeps thin hair and wires from winking as the
    // sub-pixel shift hits and misses them. Faster, a tight one clears what was behind.
    float motion = length((prevUv - i.uv) * gScreenSize);
    float3 centre = mean;
    float3 band = lerp(2.25, 1.25, saturate(motion / 6.0)) * sigma;
    // A face close to the camera, moving all of a piece: the wide band however fast it goes, measured over the ring,
    // so thin hair doesn't clump. Not further off: there it left trails of heads and lampposts on the walls behind.
    float close = depth > 0.0 ? 1.0 - smoothstep(1.2, 2.2, gNearPlane / depth) : 0.0;
    close *= (1.0 - saturate((apart - 1.5) / 2.5)) * (1.0 - 0.6 * saturate((motion - 12.0) / 24.0));
    close *= 1.0 - mouth;
    centre = lerp(centre, wideMean, close);
    band = lerp(band, 2.25 * max(sigma, wideSigma), close) * lerp(1.0, 0.55, mouth);
    float3 hi = centre + band;
    float3 history = taaYCoCg(taaSquash(taaHistory(prevUv)));
    float3 d = history - centre;
    float3 a = abs(d / max(hi - centre, 1e-5));
    float m = max(a.x, max(a.y, a.z));
    if (m > 1.0)
        history = centre + d / m;
    // Two settings, picked by how near: a face or head of hair close to the camera keeps more history and
    // sharpens only the new frame, so thin strands and skin stay crisp; everywhere else (#292) keeps less and gives
    // back only the detail the history agrees with, so per-frame noise (bounce rays) doesn't stay as pale grain.
    float moving = max(saturate(motion / 8.0), mouth);
    float keep = lerp(lerp(0.9, 0.8, moving), lerp(0.95, 0.85, moving), close);
    float3 fresh = taaSquash(current), soft = taaRgb(mean);
    float3 crisp = clamp(lerp(max(fresh + 0.7 * (fresh - soft), 0.0), taaRgb(history), keep), 0.0, 0.99);
    float3 result = lerp(fresh, taaRgb(history), keep);
    float agree = 1.0 - smoothstep(0.015, 0.06, length(fresh - taaRgb(history)));
    result = clamp(result + 0.25 * agree * (fresh - soft), 0.0, 0.999);
    result = lerp(result, crisp, close);
    return float4(taaUnsquash(result), 1.0);
}

// Upscaling (look step 1b): the tone-mapped picture, drawn at fewer pixels,
// rebuilt at the window's size: a Catmull-Rom filter (sharper than bilinear,
// 9 bilinear taps), then contrast-adaptive sharpening that lifts detail more
// where the neighbourhood is flat and less on edges (no halos).
// t0 = the low-resolution picture; gInvScreenSize = its pixel size;
// gDrawParams.x = sharpness (0 soft .. 1 crisp).
float3 upscaleTap(float2 uv) { return tSrc0.SampleLevel(sLinear, uv, 0).rgb; }
float4 UpscalePS(FullscreenOut i) : SV_Target
{
    float2 size = gScreenSize;
    float2 t = gInvScreenSize;
    float2 pos = i.uv * size;
    float2 t1 = floor(pos - 0.5) + 0.5;
    float2 f = pos - t1;
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2;
    float2 t0 = (t1 - 1.0) * t, t3 = (t1 + 2.0) * t, t12 = (t1 + w2 / w12) * t;
    float3 c = 0.0;
    c += upscaleTap(float2(t0.x, t0.y)) * w0.x * w0.y;
    c += upscaleTap(float2(t12.x, t0.y)) * w12.x * w0.y;
    c += upscaleTap(float2(t3.x, t0.y)) * w3.x * w0.y;
    c += upscaleTap(float2(t0.x, t12.y)) * w0.x * w12.y;
    c += upscaleTap(float2(t12.x, t12.y)) * w12.x * w12.y;
    c += upscaleTap(float2(t3.x, t12.y)) * w3.x * w12.y;
    c += upscaleTap(float2(t0.x, t3.y)) * w0.x * w3.y;
    c += upscaleTap(float2(t12.x, t3.y)) * w12.x * w3.y;
    c += upscaleTap(float2(t3.x, t3.y)) * w3.x * w3.y;
    c = max(c, 0.0);
    float3 n = upscaleTap(i.uv + float2(0.0, -t.y)), s = upscaleTap(i.uv + float2(0.0, t.y));
    float3 e = upscaleTap(i.uv + float2(t.x, 0.0)), w = upscaleTap(i.uv + float2(-t.x, 0.0));
    float3 mn = min(c, min(min(n, s), min(e, w))), mx = max(c, max(max(n, s), max(e, w)));
    float3 amp = sqrt(saturate(min(mn, 1.0 - mx) / max(mx, 1e-4)));
    float3 wt = amp * (-1.0 / lerp(8.0, 5.0, saturate(gDrawParams.x)));
    float3 o = (c + (n + s + e + w) * wt) / (1.0 + 4.0 * wt);
    return float4(saturate(o), 1.0);
}

// FXAA: finds jagged edges by their brightness and blends along them.
float4 FxaaPS(FullscreenOut i) : SV_Target
{
    float2 t = gInvScreenSize;
    float2 uv = i.uv;
    float lNW = tSrc0.SampleLevel(sLinear, uv + float2(-1, -1) * t, 0).a;
    float lNE = tSrc0.SampleLevel(sLinear, uv + float2(1, -1) * t, 0).a;
    float lSW = tSrc0.SampleLevel(sLinear, uv + float2(-1, 1) * t, 0).a;
    float lSE = tSrc0.SampleLevel(sLinear, uv + float2(1, 1) * t, 0).a;
    float4 m = tSrc0.SampleLevel(sLinear, uv, 0);
    float lM = m.a;
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125))
        return float4(m.rgb, 1.0);

    float2 dir;
    dir.x = -((lNW + lNE) - (lSW + lSE));
    dir.y = ((lNW + lSW) - (lNE + lSE));
    float dirReduce = max((lNW + lNE + lSW + lSE) * (0.25 * 0.125), 1.0 / 128.0);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, -8.0, 8.0) * t;

    float3 a = 0.5 * (tSrc0.SampleLevel(sLinear, uv + dir * (1.0 / 3.0 - 0.5), 0).rgb +
                      tSrc0.SampleLevel(sLinear, uv + dir * (2.0 / 3.0 - 0.5), 0).rgb);
    float3 b = a * 0.5 + 0.25 * (tSrc0.SampleLevel(sLinear, uv + dir * -0.5, 0).rgb +
                                 tSrc0.SampleLevel(sLinear, uv + dir * 0.5, 0).rgb);
    float lB = sqrt(luminance(saturate(b)));
    return float4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
)HLSL";

// The 2D overlay (HUD), drawn last, straight into the window. Stands alone
// (not joined to kCommon), so a problem here can only switch the HUD off.
constexpr const char* kOverlay = R"HLSL(
cbuffer OverlayConstants : register(b1)
{
    float3 oUnused;
    uint oIndex;
    float4 oScreen; // x: 2 / width, y: 2 / height
};
Texture2D tOverlay : register(t0);
Texture2D tPictures : register(t1); // full-colour pictures (uv.x >= 2): the phone's photos
SamplerState sOverlay : register(s0);

struct OverlayOut
{
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

OverlayOut OverlayVS(float2 pos : POSITION, float2 uv : TEXCOORD, float4 color : COLOR)
{
    OverlayOut o;
    o.pos = float4(pos.x * oScreen.x - 1.0, 1.0 - pos.y * oScreen.y, 0.0, 1.0);
    o.uv = uv;
    o.color = color;
    return o;
}

float4 OverlayPS(OverlayOut i) : SV_Target
{
    if (i.uv.x >= 2.0)
        return float4(tPictures.Sample(sOverlay, float2(i.uv.x - 2.0, i.uv.y)).rgb * i.color.rgb, i.color.a);
    return i.color * tOverlay.Sample(sOverlay, i.uv).r;
}

// Frame Generation: the HUD as usual, plus its opacity on a second target
// (NVIDIA's "UI alpha": 0 where there is no HUD), blended the same way.
struct OverlayTargets
{
    float4 color : SV_Target0;
    float4 alpha : SV_Target1;
};
OverlayTargets OverlayUiPS(OverlayOut i)
{
    OverlayTargets o;
    o.color = OverlayPS(i);
    o.alpha = o.color.aaaa;
    return o;
}
)HLSL";

// ---------------------------------------------------------------------------
// Ray tracing (look step 15). Joined after kCommon + kPost and compiled only
// as Shader Model 6.5 by DXC, when the card has DXR 1.1: FXC never sees it.
constexpr const char* kRayTracing = R"HLSL(
RaytracingAccelerationStructure gScene : register(t18); // nearby world, camera-relative (root SRV)

// Ray-traced ambient occlusion: a few short rays over the cosine-weighted
// hemisphere against the real geometry (so things off screen or hidden
// behind others still shade), same output and blur as SsaoPS.
// t1 = depth, t2 = surface normal.
float4 RtaoPS(FullscreenOut i) : SV_Target
{
    int3 px = int3(i.pos.xy, 0);
    float depth = tSrc1.Load(px).r;
    if (depth <= 0.0) return 1.0;
    float viewDist = gNearPlane / depth;
    if (viewDist > 140.0) return 1.0;
    float3 P = relFromDepth(i.uv, depth);
    float3 N = normalize(tSrc2.Load(px).xyz);
    // Sat in a car a metre reached every wall of the cabin: six rays then shaded a light dash and visors in soft
    // dark speckle (the Arc, 12-27). Up close the reach shrinks to a hand's span.
    float radius = clamp(1.0 + viewDist * 0.02, 1.0, 3.5) * lerp(0.25, 1.0, smoothstep(0.6, 4.0, viewDist));
    // Lift off the surface by more as depth precision falls with distance.
    float3 origin = P + N * (0.02 + viewDist * 0.0015);
    float3 T = normalize(abs(N.y) < 0.95 ? cross(N, float3(0.0, 1.0, 0.0)) : cross(N, float3(1.0, 0.0, 0.0)));
    float3 B = cross(N, T);
    // (it moves on from frame to frame without the whole wall changing at once)
    float2 even = aoNoise(i.pos.xy + 5.588238 * floor(frac(gTime * 0.9375) * 64.0));
    float noise = even.x, noise2 = even.y;
    const int kRays = 6;
    float occlusion = 0.0;
    [loop] for (int r = 0; r < kRays; ++r) {
        // Cosine-weighted directions on a spun golden-angle spiral.
        float u = (r + noise) / kRays;
        float phi = (r * 2.39996323 + noise2 * 6.2831853);
        float sinT = sqrt(u), cosT = sqrt(1.0 - u);
        float3 dir = normalize(T * (cos(phi) * sinT) + B * (sin(phi) * sinT) + N * cosT);
        RayDesc ray;
        ray.Origin = origin;
        ray.Direction = dir;
        ray.TMin = 0.0;
        ray.TMax = radius;
        RayQuery<RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES | RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
        q.TraceRayInline(gScene, RAY_FLAG_NONE, 0xFF, ray);
        q.Proceed();
        if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) {
            float t = q.CommittedRayT() / radius;
            occlusion += 1.0 - t * t; // near hits shade more
        }
    }
    float ao = pow(saturate(1.0 - occlusion / kRays), 1.3);
    ao = lerp(ao, 1.0, smoothstep(90.0, 140.0, viewDist));
    return float4(ao, ao, ao, 1.0);
}
)HLSL";

// Virtual geometry G2: cluster culling on the graphics card, with two-pass
// occlusion against a depth pyramid (Hi-Z). Compute shaders, after kCommon.
//
//   CullEarlyCS  one thread per cluster of one mesh: off screen? facing away?
//                hidden in LAST frame's depth pyramid? Kept clusters become
//                indirect draws (pass 1); the hidden ones are listed for a retest.
//   HizFirstCS   this frame's depth (after pass 1) -> pyramid level 0 (half size)
//   HizDownCS    level L-1 -> level L, down to 1x1
//   CullLateCS   the listed clusters, against THIS frame's pyramid: the ones
//                that do show after all (newly uncovered) are drawn (pass 2).
//   CullClearCS  zeroes the counters at the start of a frame.
//
// The pyramid keeps the FARTHEST depth under each texel (reversed-Z: the
// smallest value), so a cluster is hidden when its nearest point is farther
// than everything drawn over its whole screen rectangle. Every depth pixel
// belongs to exactly one texel of each level (sizes round up), so the test
// never hides what shows. Pass 1 only guesses; pass 2 makes it exact: a
// wrong guess costs a second draw, never a missing piece.
constexpr const char* kCull = R"HLSL(
struct ClusterGpu // redline::Cluster
{
    float3 center; float radius;
    float3 coneAxis; float coneCutoff;
    uint firstIndex; uint indexCount;
};
StructuredBuffer<ClusterGpu> gClusters : register(t20); // root SRV: this mesh's clusters
RWByteAddressBuffer gArgs : register(u0);     // indirect draws, 5 uints each (D3D12_DRAW_INDEXED_ARGUMENTS)
RWByteAddressBuffer gCounters : register(u1); // stats, then per mesh: pass 1 draws, pass 2 draws, retests
RWByteAddressBuffer gRetest : register(u2);   // clusters hidden in pass 1, per mesh
RWStructuredBuffer<float> gHiz : register(u3); // the depth pyramid, level after level
cbuffer CullConstants : register(b2)
{
    uint4 gC[5];
};

// Counter slots (D3D12Renderer::kCullStatSlots = 16 first).
static const uint STAT_TESTED = 0, STAT_OFFSCREEN = 1, STAT_BACKFACE = 2, STAT_RETEST = 3,
                  STAT_EARLY = 4, STAT_LATE = 5, STAT_OCCLUDED = 6, STAT_TRIANGLES = 7;
static const uint kStatSlots = 16;

void bump(uint slot, uint by)
{
    uint ignored;
    gCounters.InterlockedAdd(slot * 4u, by, ignored);
}

// Where level `level` of the pyramid starts in gHiz, and its size.
void hizLevel(uint2 depthSize, uint level, out uint offset, out uint2 size)
{
    offset = 0u;
    size = (depthSize + 1u) / 2u;
    for (uint l = 0u; l < level; ++l) {
        if (size.x == 1u && size.y == 1u)
            break; // the top: 1x1 covers it all
        offset += size.x * size.y;
        size = (size + 1u) / 2u;
    }
}

// Is a camera-relative box hidden in the pyramid, seen through viewProj?
bool hiddenInPyramid(float3 lo, float3 hi, float4x4 viewProj, uint2 depthSize)
{
    float2 pmin = float2(1e30, 1e30), pmax = float2(-1e30, -1e30);
    float nearest = 0.0;
    [unroll] for (uint k = 0u; k < 8u; ++k) {
        float3 p = float3((k & 1u) ? hi.x : lo.x, (k & 2u) ? hi.y : lo.y, (k & 4u) ? hi.z : lo.z);
        float4 c = mul(viewProj, float4(p, 1.0));
        if (c.w <= 1e-4)
            return false; // reaches behind the camera: can't tell, so it shows
        float3 n = c.xyz / c.w;
        float2 px = float2(n.x * 0.5 + 0.5, 0.5 - n.y * 0.5) * float2(depthSize);
        pmin = min(pmin, px);
        pmax = max(pmax, px);
        nearest = max(nearest, n.z); // reversed-Z: nearer = larger
    }
    if (nearest >= 1.0)
        return false;
    // One pixel of slack: the depth was drawn with temporal AA's sub-pixel jitter.
    int2 a = int2(floor(pmin)) - 1, b = int2(floor(pmax)) + 1;
    if (b.x < 0 || b.y < 0 || a.x >= int(depthSize.x) || a.y >= int(depthSize.y))
        return false; // off screen (the frustum test decides those)
    uint2 ua = uint2(max(a, int2(0, 0)));
    uint2 ub = min(uint2(b), depthSize - 1u);
    // The level where the rectangle spans at most 2x2 texels.
    uint level = 0u;
    [loop] while (level < 15u && (((ub.x >> (level + 1u)) - (ua.x >> (level + 1u))) > 1u ||
                                  ((ub.y >> (level + 1u)) - (ua.y >> (level + 1u))) > 1u))
        ++level;
    uint offset;
    uint2 size;
    hizLevel(depthSize, level, offset, size);
    uint2 t0 = min(ua >> (level + 1u), size - 1u);
    uint2 t1 = min(ub >> (level + 1u), size - 1u);
    float farthest = 1.0;
    [unroll] for (uint y = 0u; y < 2u; ++y)
        [unroll] for (uint x = 0u; x < 2u; ++x) {
            uint2 t = min(t0 + uint2(x, y), t1);
            farthest = min(farthest, gHiz[offset + t.y * size.x + t.x]);
        }
    return nearest < farthest;
}

struct PlacedCluster
{
    float3 center; // camera-relative
    float radius;
    ClusterGpu c;
};

PlacedCluster placeCluster(uint index)
{
    PlacedCluster p;
    p.c = gClusters[index];
    float4 r0 = asfloat(gC[0]), r1 = asfloat(gC[1]), r2 = asfloat(gC[2]);
    p.center = float3(dot(r0.xyz, p.c.center), dot(r1.xyz, p.c.center), dot(r2.xyz, p.c.center)) + float3(r0.w, r1.w, r2.w);
    p.radius = p.c.radius * asfloat(gC[4].w);
    return p;
}

bool hidden(PlacedCluster p, float4x4 viewProj)
{
    uint2 depthSize = uint2(gC[4].z & 0xFFFFu, gC[4].z >> 16);
    return hiddenInPyramid(p.center - p.radius, p.center + p.radius, viewProj, depthSize);
}

void emitDraw(PlacedCluster p, uint countSlot)
{
    uint slot;
    gCounters.InterlockedAdd(countSlot * 4u, 1u, slot);
    uint at = (gC[3].y + slot) * 20u;
    gArgs.Store4(at, uint4(p.c.indexCount, 1u, p.c.firstIndex, 0u));
    gArgs.Store(at + 16u, gC[3].w); // StartInstanceLocation: this copy's instance record
    bump(STAT_TRIANGLES, p.c.indexCount / 3u);
}

[numthreads(64, 1, 1)]
void CullEarlyCS(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= gC[3].x)
        return;
    PlacedCluster p = placeCluster(id.x);
    bump(STAT_TESTED, 1u);
    // Off screen: outside a side of the (unjittered) view, or behind the near plane.
    float4x4 m = gViewProjNoJitter;
    float4 planes[5] = {m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[3] - m[2]};
    [unroll] for (uint k = 0u; k < 5u; ++k) {
        float4 pl = planes[k];
        if (dot(pl.xyz, p.center) + pl.w < -p.radius * length(pl.xyz)) {
            bump(STAT_OFFSCREEN, 1u);
            return;
        }
    }
    // Facing away: every triangle's back is to the camera (the camera is at 0).
    if ((gC[4].x & 2u) != 0u && p.c.coneCutoff < 1.0) {
        float4 r0 = asfloat(gC[0]), r1 = asfloat(gC[1]), r2 = asfloat(gC[2]);
        float3 axis = float3(dot(r0.xyz, p.c.coneAxis), dot(r1.xyz, p.c.coneAxis), dot(r2.xyz, p.c.coneAxis));
        axis /= max(length(axis), 1e-6);
        if (dot(p.center, axis) >= p.c.coneCutoff * length(p.center) + p.radius) {
            bump(STAT_BACKFACE, 1u);
            return;
        }
    }
    // Hidden last frame: try again after pass 1 has drawn (CullLateCS).
    if ((gC[4].x & 1u) != 0u && hidden(p, gPrevViewProj)) {
        uint slot;
        gCounters.InterlockedAdd((kStatSlots + 2u * gC[4].y + gC[3].z) * 4u, 1u, slot);
        gRetest.Store((gC[3].y + slot) * 4u, id.x);
        bump(STAT_RETEST, 1u);
        return;
    }
    emitDraw(p, kStatSlots + gC[3].z);
    bump(STAT_EARLY, 1u);
}

[numthreads(64, 1, 1)]
void CullLateCS(uint3 id : SV_DispatchThreadID)
{
    uint count = gCounters.Load((kStatSlots + 2u * gC[4].y + gC[3].z) * 4u);
    if (id.x >= count)
        return;
    PlacedCluster p = placeCluster(gRetest.Load((gC[3].y + id.x) * 4u));
    if (hidden(p, gViewProjNoJitter)) {
        bump(STAT_OCCLUDED, 1u);
        return;
    }
    emitDraw(p, kStatSlots + gC[4].y + gC[3].z);
    bump(STAT_LATE, 1u);
}

// gC[0] = (source width, height, source offset (levels after the first), destination offset)
[numthreads(8, 8, 1)]
void HizFirstCS(uint3 id : SV_DispatchThreadID)
{
    uint2 src = gC[0].xy;
    uint2 dst = (src + 1u) / 2u;
    if (id.x >= dst.x || id.y >= dst.y)
        return;
    uint2 a = id.xy * 2u, b = min(a + 1u, src - 1u);
    float d = min(min(tSrc1.Load(int3(a, 0)).r, tSrc1.Load(int3(b.x, a.y, 0)).r),
                  min(tSrc1.Load(int3(a.x, b.y, 0)).r, tSrc1.Load(int3(b, 0)).r));
    gHiz[gC[0].w + id.y * dst.x + id.x] = d;
}

[numthreads(8, 8, 1)]
void HizDownCS(uint3 id : SV_DispatchThreadID)
{
    uint2 src = gC[0].xy;
    uint2 dst = (src + 1u) / 2u;
    if (id.x >= dst.x || id.y >= dst.y)
        return;
    uint2 a = id.xy * 2u, b = min(a + 1u, src - 1u);
    uint s = gC[0].z;
    float d = min(min(gHiz[s + a.y * src.x + a.x], gHiz[s + a.y * src.x + b.x]),
                  min(gHiz[s + b.y * src.x + a.x], gHiz[s + b.y * src.x + b.x]));
    gHiz[gC[0].w + id.y * dst.x + id.x] = d;
}

// Variable rate shading (engine list item 6): the shading rate of every tile of the screen for
// this frame's solid world, from LAST frame's picture (t0 = the HDR composite, t2 = motion; both
// still hold last frame when this runs, before the scene pass clears them). One thread writes one
// uint = 4 tiles of a row of the rate image's rows (bound at u0 for this pass), D3D12_SHADING_RATE
// values: 0 = 1x1, 0x1 = 1x2, 0x4 = 2x1, 0x5 = 2x2.
//   Contrast: luminance is squeezed by the tile's own average (L / (L + mean), then a square
//   root, near how the eye takes brightness), so a dim night street and a bright noon wall are
//   judged alike; where neighbours across (down) never differ by more than the threshold, the
//   tile is shaded half as finely across (down).
//   Motion: where the picture moved far since last frame, temporal AA / DLSS and motion blur
//   smear the detail anyway: 2x2.
//   Eyes and mouths (motion.z) stay 1x1 always.
// gC[0] = (tiles across, tiles down, tile size in pixels, row pitch in bytes)
// gC[1] = (contrast threshold, motion for 2x2 in pixels (both asfloat), render width, height)
float vrsLum(uint2 p)
{
    return max(dot(tSrc0.Load(int3(p, 0)).rgb, float3(0.2126, 0.7152, 0.0722)), 0.0);
}

uint vrsTileRate(uint2 tile)
{
    uint T = gC[0].z;
    uint2 last = uint2(gC[1].z, gC[1].w) - 1u;
    uint2 o = tile * T;
    float threshold = asfloat(gC[1].x), fastPx = asfloat(gC[1].y);
    float mean = 0.0, moved = 0.0;
    uint n = 0;
    for (uint y = 0; y < T; y += 2u)
        for (uint x = 0; x < T; x += 2u) {
            uint2 p = min(o + uint2(x, y), last);
            mean += vrsLum(p);
            float4 m = tSrc2.Load(int3(p, 0));
            if (m.z > 0.5)
                return 0u; // an eye or a mouth
            moved = max(moved, length(m.xy * gScreenSize));
            ++n;
        }
    if (moved >= fastPx)
        return 0x5u;
    mean = mean / float(n) + 1e-4;
    float across = 0.0, down = 0.0;
    for (uint y2 = 0; y2 < T; y2 += 2u)
        for (uint x2 = 0; x2 < T; x2 += 2u) {
            uint2 p = min(o + uint2(x2, y2), last);
            float c = sqrt(vrsLum(p) / (vrsLum(p) + mean));
            uint2 r = min(p + uint2(1, 0), last), d = min(p + uint2(0, 1), last);
            across = max(across, abs(c - sqrt(vrsLum(r) / (vrsLum(r) + mean))));
            down = max(down, abs(c - sqrt(vrsLum(d) / (vrsLum(d) + mean))));
        }
    bool halfAcross = across < threshold, halfDown = down < threshold;
    return halfAcross && halfDown ? 0x5u : halfAcross ? 0x4u : halfDown ? 0x1u : 0u;
}

[numthreads(64, 1, 1)]
void VrsRateCS(uint3 id : SV_DispatchThreadID)
{
    uint quads = (gC[0].x + 3u) / 4u;
    if (id.x >= quads * gC[0].y)
        return;
    uint qy = id.x / quads, qx = id.x % quads;
    uint word = 0u;
    for (uint k = 0u; k < 4u; ++k) {
        uint tx = qx * 4u + k;
        if (tx < gC[0].x)
            word |= vrsTileRate(uint2(tx, qy)) << (8u * k);
    }
    gArgs.Store(qy * gC[0].w + qx * 4u, word);
}

// gC[0].x = how many counters
[numthreads(64, 1, 1)]
void CullClearCS(uint3 id : SV_DispatchThreadID)
{
    if (id.x < gC[0].x)
        gCounters.Store(id.x * 4u, 0u);
}
)HLSL";

} // namespace redline::d3d12shaders
