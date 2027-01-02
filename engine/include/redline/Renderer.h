#pragma once
#include "redline/Clusters.h"
#include "redline/Clouds.h"
#include "redline/Mesh.h"
#include "redline/Occlusion.h"
#include "redline/Textures.h"

#include <cstdint>

#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace redline {

// Which graphics API draws the game.
enum class GraphicsApi {
    Auto,       // Direct3D 12 where it works (Windows), otherwise OpenGL
    Direct3D12, // the main renderer: PBR, HDR, cascaded shadows, reflections, bloom
    OpenGL,     // the original renderer, kept as a fallback and for Linux / macOS
};
const char* graphicsApiName(GraphicsApi api);

// Lighting and atmosphere for the whole scene. Colours are linear (not sRGB).
// How the picture is developed, like a film stock and a colourist's grade:
// a filmic curve (Timothy Lottes' "Advanced Techniques and Optimization of
// HDR Color Pipelines", GDC 2016) and a few grading controls. The defaults
// reproduce the old fixed ACES fit and grade; Environment::preset and the
// game's weather (sandbox::applyRegionalSky) pick a grade per time of day,
// weather and region.
struct ColorGrade {
    float contrast = 1.617f;   // slope of the curve through mid grey (higher = punchier)
    float shoulder = 0.971f;   // how highlights roll off into white (lower = softer, more range)
    float whitePoint = 6.0f;   // scene brightness (after exposure) that becomes pure white
    float midGrey = 0.264f;    // where 18% grey lands on screen, before gamma
    float saturation = 1.12f;
    float sCurve = 0.18f;      // a gentle S on the final picture (0 = none)
    glm::vec3 whiteBalance{1.0f};                // multiplies the light before the curve, like a camera's white balance
    glm::vec3 shadows{0.986f, 0.9965f, 1.0175f}; // tint at black (fades out toward white)
    glm::vec3 highlights{1.012f, 1.003f, 0.988f}; // tint at white (fades out toward black)

    // The curve's two remaining constants (b, c), solved so that mid grey
    // and the white point land where asked. Returns (contrast, shoulder, b, c).
    glm::vec4 curve() const;
    // Blends toward another grade (0 = this one, 1 = other).
    ColorGrade mixedWith(const ColorGrade& other, float t) const;
};

// Depth of field: things nearer or farther than the focus blur into soft
// discs, like a real lens. The game sets the focus (aiming, cutscenes, the
// photo camera); off in normal play.
struct DepthOfField {
    bool enabled = false;
    float focusDistance = 10.0f; // metres from the camera that are sharp
    float aperture = 6.0f;       // blur disc (pixels at 1080p) for something infinitely far; bigger = shallower focus
    float nearScale = 1.0f;      // how much things nearer than the focus blur (0 = only the background)
};

struct Environment {
    glm::vec3 sunDirection{-0.42f, 0.78f, 0.46f}; // points TOWARD the sun
    glm::vec3 sunColor{1.0f, 0.92f, 0.80f};
    float sunIntensity = 2.4f;
    glm::vec3 skyZenith{0.10f, 0.28f, 0.70f};
    glm::vec3 skyHorizon{0.55f, 0.66f, 0.80f};
    glm::vec3 groundBounce{0.30f, 0.27f, 0.24f};
    float ambientIntensity = 0.6f;
    float fogDensity = 0.0011f;      // haze at ground level
    float fogHeightFalloff = 0.004f; // haze thins out with height (halves every ~170 m)
    float fogEnd = 0.0f;             // if > 0: everything fades fully into the sky by this distance
    // Lamp halos in the haze (Renderer::volumetricLamps): how bright, and how far
    // round each lamp the glow reaches as a share of the light's reach. Clear,
    // dry nights keep them small and faint; rain and fog let them spread.
    float lampHaloStrength = 1.0f;
    float lampHaloReach = 0.5f;
    float exposure = 1.0f;
    // Auto exposure (Renderer::autoExposure): how bright a typical scene at
    // this time of day looks with `exposure` (average after exposure, before
    // the curve). Brighter-than-typical views are pulled down toward it,
    // darker ones lifted, so a night stays a night but a tunnel isn't black.
    float exposureKey = 0.4f;
    float wetness = 0.0f;            // 0 = dry, 1 = just rained: dark, shiny streets with puddles (Direct3D 12)
    float nightLights = 0.0f;        // 0 = day, 1 = night: lights come on in windows (Direct3D 12)
    float time = 0.0f;               // seconds, for things that move by themselves (waves)
    // The sky's weather where the camera is (the game sets these per region):
    float cloudCover = 0.45f;        // 0 clear .. 1 overcast (volumetric cumulus 1.5-3.4 km up)
    float cloudDensity = 1.0f;       // how thick they are
    float aurora = 0.0f;             // 0 .. 1: the northern lights, seen at night toward the north (-Z)
    // Volumetric clouds (clouds C1): how far the clouds have drifted with the
    // wind aloft (m, x east, y south; the game adds wind x dt every frame) and
    // the sun's strength ABOVE the clouds (weather dims sunIntensity under a
    // storm, but the storm's own tops still shine). Negative = sunIntensity.
    glm::vec2 cloudDrift{0.0f};
    float cloudSun = -1.0f;
    // How much of the sky's light the clouds overhead let through (clouds C2: 1 clear .. ~0.4 under a storm),
    // for ambient and sky irradiance (the same clouds the cloud pass draws). Set by the game (weather/CloudSky).
    // Twilight (set by forSun): xyz the horizon direction the sun set toward, w how strong the
    // warm band low over that horizon is (0 by day and in full night).
    glm::vec4 twilight{0.0f};
    float cloudSkyDim = 1.0f;
    float cloudCirrus = 0.0f;         // 0..1 how much cirrus streaks the sky at ~9 km (clouds C3)
    // Thunderheads (clouds C3): up to four, xy the tower's centre (world x/z), z its radius (m),
    // w its base height (m, whole part) + strength (fraction; 0 = none); cloudAloft the wind
    // aloft's direction (the anvils stream out along it). Set by the game (weather/CloudSky).
    glm::vec4 cloudStorms[4]{};
    glm::vec2 cloudAloft{1.0f, 0.0f};
    glm::vec3 cloudCityGlow{0.0f};   // the city's lights on the cloud base at night (linear, before exposure)
    float rain = 0.0f;               // 0 .. 1: how hard it's raining (drops falling round the camera, ripples)
    glm::vec2 wind{0.0f};            // wind over the ground (m/s, x east, y south): sways leaves and grass, slants rain
    // Storms and rain where the camera is (the game's weather system sets these):
    glm::vec4 storm{0.0f};           // x storm severity 0..1, y towering cloud 0..1, z stratus deck 0..1, w lightning flash 0..1
    glm::vec4 rainFx{0.0f, 1500.0f, 0.0f, 0.0f}; // x rain rate (mm/h, murk), y cloud base (m), z puddles 0..1, w road water film (mm)
    // Winter (S1) where the camera is (the game's weather sets these):
    glm::vec4 snow{0.0f};            // x snowfall (mm/h of water: murk, flakes), y snow on open ground (m), z fresh 0..1, w share of what falls that is snow 0..1
    glm::vec4 winter{0.0f, 0.0f, 0.0f, 580.0f}; // x snow on the roads 0..1, y slush 0..1, z black ice 0..1, w snow line (m: whiter above it)
    // Wetness W5: x water soaked into porous things (brick, concrete, wood, soil) 0..1, y drops
    // standing on glass and car paint 0..1, z evaporation (mm/h), w relative humidity 0..1.
    // (Wind-driven rain on walls comes from rainFx.x and wind.)
    glm::vec4 wetFx{0.0f, 0.0f, 0.0f, 0.7f};
    // Summer S10: x road heat 0..1 (mirage pools on sun-baked tarmac), y shimmer
    // 0..1 (the hot air boiling: less in wind), z sweat 0..1 (skin sheen), w humid haze.
    glm::vec4 summer{0.0f};
    // Seasons S11: x fallen leaves on the ground 0..1, y how fresh their colour
    // (1 just fallen .. 0 brown), z wet 0..1, w how fast they are falling now.
    glm::vec4 autumn{0.0f};
    // Seasons S12: the green river on St. Patrick's: x amount 0..1, y the channel's half
    // width; greenSeg the dyed stretch (x,z from xy to zw).
    glm::vec4 greenRiver{0.0f};
    glm::vec4 greenSeg{0.0f};
    // The city street grid (winter look): xy the grid origin (world x,z), z the
    // pitch (block + street), w the street width. Streets run along x where
    // (z - origin) mod pitch < width, along z likewise. Lets the shaders lay
    // tyre ruts along the lanes. w = 0: no grid.
    glm::vec4 cityGrid{0.0f};
    glm::vec4 season{1.0f, 0.0f, 0.0f, 0.0f}; // winter S7: x grass green 0..1 (0 dormant straw), y hoar frost 0..1, z frozen puddles 0..1, w mud (spring S9)
    ColorGrade grade;                // the filmic curve and colour grade (see ColorGrade)
    // The lake and sea's waves (water milestone 1): Gerstner waves the game's
    // physics reads too (game/src/water/Waves.h), and how much of them reaches
    // each 80 m cell round the camera. Drawn on the wave patch (params.w flag 512).
    struct WaterWaves {
        glm::vec4 waves[16]{};   // per wave: direction (rad), wavenumber k, amplitude (m), phase at the grid origin
        glm::vec4 info{0.0f};    // x waves, y steepness Q, z seconds since the phases, w 1 = patch drawn
        glm::vec4 grid[25]{};    // 10 x 10 exposures (0..1), four to a row
        glm::vec4 gridInfo{0.0f};// x, y the grid's low corner (world X/Z), z 1 / cell size, w sum of k * amplitude
        glm::vec4 look{0.0f};    // x whitecap cover (0..1), y rough-sea murk, z spare, w wind direction (rad)
        // Boats' wakes (water milestone 3): up to 40 rings, three rows each: (x, z, k, seconds since),
        // (transverse height m, diverging height m, diverging k, 0), (the sample before's x, z, foam 0..1,
        // foam half width m). wakeInfo.x = how many.
        glm::vec4 wakes[120]{};
        glm::vec4 wakeInfo{0.0f};
    } water;

    // Ready-made times of day.
    enum class TimeOfDay { Noon, GoldenHour, Dusk, Night, Count };
    static Environment preset(TimeOfDay time);
    static const char* timeOfDayName(TimeOfDay time);
    // The day's light for the sun where it really is (seasons S11: a day-night
    // cycle). `sunDir` points toward the sun (unit; below the horizon at
    // night); `moonDir` lights the night. The presets are blended by the sun's
    // height: noon light above ~30 degrees, golden hour ~12 degrees, dusk at
    // the horizon, civil twilight to -6, full night by nautical dusk (-12).
    // Only the light, sky and grade change; everything else is the noon default.
    static Environment forSun(const glm::vec3& sunDir, const glm::vec3& moonDir);
    // a's light and grade blended toward b's by t (0..1).
    static Environment blendLight(const Environment& a, const Environment& b, float t);
};

struct CameraView {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f}; // OpenGL-style (glm::perspective); each renderer adapts it
    glm::vec3 position{0.0f};
};

// A mesh drawn somewhere other than where it was built: moved and turned
// (no scaling). Used for things that move, such as characters, ragdoll
// limbs and physics props. The mesh's vertices are taken as "local" and
// placed with: world = rotation * (vertex + mesh origin) + position.
struct MeshInstance {
    const Mesh* mesh = nullptr;
    glm::mat3 rotation{1.0f};
    glm::vec3 position{0.0f};
    // Per-instance values the shaders read. Cars: rgb = paint colour
    // (linear), w = flags added up: 1 headlights + tail lights, 2 brake
    // lights, 4 reversing lights, 8 metallic paint. 16 on anything: a horizon
    // mesh (distant land, the sea) that ignores Environment::fogEnd. 32: see-through glass.
    // 64: on the city's power grid (blackouts put its lights out; the static world has it).
    // 128: wild grass (thins out with distance, dithered, so its edge never shows).
    // 256 with 32: smoke or steam, see-through with soft edges, x = opacity.
    // 512 with 32: fire, glowing and see-through, licking upward: x = opacity,
    // y = heat (1 white-yellow .. 0 dull red), z = brightness.
    // 32768 with 32 + 512: fire from a baked flipbook (texture layer and uv 0..1 of a frame
    // in the vertices): y = its clock in frames, soft against the scene behind it;
    // y < 0: heat shimmer instead, -y = strength (the scene behind it wobbles).
    // 512 without 32, on water: the moving wave patch round the camera.
    // 1024: its own wind (leaves, grass): xy = the wind where it stands (m/s,
    // x east, y south), z = how deep in a storm's gust front (0..1).
    // 2048 with 1024: a tree, leaning and swinging about its origin (the foot of the trunk).
    // 4096 with 1024: z also carries the snow on its branches (trees thread).
    // 16384 on water: flood water (storm damage SD4): vertex colour r = silt, g = depth (m),
    // uv = the current (m/s); muddy, shallow, streaked along the flow, no lake waves.
    // 8192: a fur shell (Material::Fur): x = how far out (0..1 of the fur's length), y = the
    // season's share of that length, z = the gap between shells (for dithering). No shadow.
    // 32768: a person skinned on the CPU (the player, a lineup): lit and shadowed as people are, with the
    // soft, person-biased sun shadow (without it their clothes took the world's hard lookup: shadow acne).
    // z = -2 - load (x = y = 0, none of the flags above that use z): an aircraft, carrying its own snow: the
    // ground's snow cover is laid in its mesh's own frame, not the world's (it would slide over it as it moves),
    // load 0..1 of the ground's depth (snowed on parked, blown off on the take-off run).
    // Zero for everything else.
    glm::vec4 params{0.0f};
    // Skinned meshes (MeshData::skin): where this copy's bones start in
    // Renderer::bonePalette (-1 = not skinned, drawn as modelled).
    int32_t bones = -1;
    // Optional: the same copy's bones as they were last frame, also in the palette (-1 = unknown: it is taken to
    // have moved as one piece). Keeps swinging hair sharp under temporal anti-aliasing.
    int32_t previousBones = -1;
    // Dithered cross-fade between detail levels (screen-door, so no sorting):
    // +t = fading in, drawn on a fraction t of the pixels; -t = fading out,
    // drawn on the other 1 - t. A pair with the same t fills every pixel once.
    // 0 = drawn normally. Fading-in copies cast no shadow (the other one does).
    float fade = 0.0f;
    // If valid: the world box the instance fills (skinned meshes, whose pose
    // the mesh's own bounds don't know). Otherwise taken from the mesh.
    Bounds bounds;
    // Optional: a much simpler stand-in (same placement, same bones) drawn
    // instead of the mesh into the shadow cascades past the first (Direct3D
    // 12) and the scene probe: a 30,000-triangle street lamp or a detailed
    // car casts the same shadow at 0.07+ metres a shadow pixel as its
    // far-away model. The first cascade still gets the real thing.
    const Mesh* shadowMesh = nullptr;
    // With a shadowMesh: it stands in for every shadow cascade, the nearest too (and GL's single map). For a
    // mesh whose extra triangles are hidden inside its own shell (a car's modelled cabin): the lighter model's
    // shell casts the same shadow.
    bool shadowMeshEverywhere = false;

    // Where the instance's mesh ends up in the world (for culling).
    Bounds worldBounds() const;
};

// A room with its lights on: anything inside the box (a person walking
// into a shop, a prop) is lit by the room's lights instead of the sun and
// sky, which can't reach in there.
struct IndoorVolume {
    Bounds box;
    glm::vec3 light{1.0f, 0.9f, 0.76f}; // colour x brightness of the room's lighting
};

// Something standing on the ground that keeps light off it, such as a car:
// the ground under and around its footprint is darkened softly (a contact
// shadow that works even where the sun's shadow map can't see it).
struct GroundOccluder {
    glm::vec3 center{0.0f};   // middle of the footprint, at ground height
    float yaw = 0.0f;         // turn about the up axis (radians); the footprint's z is its length
    glm::vec2 halfSize{1.0f}; // half width (x) and half length (z), metres
    float strength = 0.8f;    // 0 none .. 1 black right underneath
};

// A lamp that lights what's around it: a street lamp's pool of light on the
// pavement, a car's headlight beam. All round (a point light) unless it has a
// cone (a spot light). The renderer uses the nearest kMaxLocalLights each frame.
struct LocalLight {
    glm::vec3 position{0.0f};
    float radius = 15.0f;          // reaches no further than this (metres)
    glm::vec3 color{1.0f};         // linear colour x brightness
    glm::vec3 direction{0, -1, 0}; // spot lights: the way the cone points
    float cosOuter = -2.0f;        // cos of the cone's half angle at its edge (below -1: no cone)
    float cosInner = -2.0f;        // ... where it reaches full brightness
    // Line lights (neon tubes): non-zero = the light runs from position -
    // lineHalf to position + lineHalf, lit from the nearest point along it
    // (highlights from the point nearest the reflection: streaks on wet
    // ground). No cone. radius counts from the line.
    glm::vec3 lineHalf{0.0f};
    // Point lights (no cone, not a line): how much it glows in the haze (the volumetric
    // halo), 0..1. A fire's light is under its own smoke: a full halo painted over it.
    float halo = 1.0f;
};

// A soft mass of smoke ray-marched as a volume (smoke round 8): a blast's
// cloud, a segment of a fire's column. A ball of `radius` (stretched upright
// by `stretch`: height / width) whose outline and inside are torn by 3D noise
// in world space, so overlapping volumes merge into one mass.
struct SmokeVolume {
    glm::vec3 centre{0.0f};
    float radius = 2.0f;
    glm::vec3 albedo{0.05f};   // soot colour (linear)
    float density = 1.0f;      // extinction per metre at its core (about 1 = dense soot)
    float heat = 0.0f;         // burning inside: 0 soot .. 1 orange .. 1.2 a white-hot core (a fireball)
    float stretch = 1.0f;      // height / width
    float seed = 0.0f;         // which part of the noise it shows
    float glow = 0.0f;         // flames under it lighting its belly, 0..1
    float edge = 0.0f;         // -1 soft, aged smoke (gentle lumps, wide thin rim) .. 0 .. 1 firm and unbroken (a column's body)
};

// A district with its power out: a box on the ground (world X/Z) and how
// dark it is (0 normal .. 1 out; it flickers on the way out and back).
struct BlackoutArea {
    glm::vec2 min{0.0f}, max{0.0f};
    float level = 1.0f;
};

// One corner of a 2D triangle drawn over the finished frame (the HUD:
// crosshair, ammo, weapon wheel...). Not lit, not fogged, not tone mapped.
struct OverlayVertex {
    glm::vec2 position{0.0f}; // pixels, from the top-left corner of the window
    glm::vec2 uv{0.0f};       // into the overlay image (0..1)
    uint32_t color = 0;       // sRGB with alpha, premultiplied: r | g << 8 | b << 16 | a << 24
};

// Screen settings the player picks (applied after tone mapping, both renderers).
struct DisplayAdjust {
    float brightness = 1.0f;         // multiplies the exposure (0.5 .. 1.5)
    float gamma = 1.0f;              // above 1 lifts the shadows, below 1 deepens them
    float filmGrain = 0.0f;          // 0 .. 1
    int colorblind = 0;              // 0 off, 1 protanopia, 2 deuteranopia, 3 tritanopia (daltonize filter)
    float colorblindStrength = 1.0f; // 0 .. 1
};

struct RenderStats {
    size_t drawCalls = 0;
    size_t batches = 0;       // draw calls that drew more than one copy of a mesh (instancing)
    size_t triangles = 0;     // drawn in the main (camera) pass
    size_t shadowTriangles = 0; // drawn into the sun's shadow maps (all cascades)
    size_t cascadeTriangles[5] = {}; // per cascade, nearest first (OpenGL: only the close one, [0])
    size_t meshesDrawn = 0;   // main pass
    size_t meshesCulled = 0;  // skipped in the main pass because they were off screen
    size_t meshesOccluded = 0; // skipped because they were hidden behind buildings (occlusion culling)
    size_t occluders = 0;      // boxes drawn into the occlusion buffer
    size_t trianglesOccluded = 0; // triangles those skipped meshes would have drawn
    // Clusters (virtual geometry): pieces of big static meshes tested one by one
    // in the main pass and the shadow maps (see Renderer::clusterCulling).
    size_t clustersTested = 0;
    size_t clustersDrawn = 0;
    size_t clustersOffScreen = 0;  // outside the view (or the shadow map)
    size_t clustersBackface = 0;   // every triangle facing away (main pass only)
    size_t clustersOccluded = 0;   // behind the occluders (main pass only)
    size_t clustersOtherLevel = 0; // virtual geometry G3: another detail level of the same part drawn instead
    size_t clusterTrianglesCulled = 0; // main pass: triangles the skipped clusters would have drawn (not in `triangles`)
    size_t clusterShadowTrianglesCulled = 0; // the same for the shadow maps (not in shadowTriangles)
    size_t clusterRanges = 0;      // draw calls the kept clusters took (merged runs)
    // Virtual geometry G2 (Direct3D 12): clusters culled on the graphics card,
    // with two-pass occlusion against a depth pyramid (Hi-Z). Counted by the
    // GPU, so these are a few frames late. gpuClusterMeshes is this frame's.
    size_t gpuClusterMeshes = 0;     // meshes whose clusters the GPU culled this frame
    size_t gpuClustersTested = 0;
    size_t gpuClustersEarly = 0;     // drawn in the first pass (seen last frame)
    size_t gpuClustersLate = 0;      // drawn in the second pass (newly uncovered)
    size_t gpuClustersOffScreen = 0;
    size_t gpuClustersBackface = 0;
    size_t gpuClustersOccluded = 0;  // still hidden after the second pass
    size_t gpuClustersOtherLevel = 0; // G3: another detail level of the same part drawn instead
    size_t gpuClusterTriangles = 0;  // triangles the kept clusters drew (in `triangles`)
    size_t probeFaces = 0;     // scene-probe faces redrawn this frame (reflections)
    size_t probeTriangles = 0; // triangles drawn into them
    // How long each pass took on the graphics card (Direct3D 12, a few frames
    // late: measured with GPU timestamps). Empty where it isn't measured.
    struct GpuPass {
        const char* name = "";
        float ms = 0.0f;
    };
    std::vector<GpuPass> gpuPasses;
    float gpuFrameMs = 0.0f;  // all of them together
    float gpuMemoryMB = 0.0f; // video memory the renderer is using, if the API reports it (Direct3D 12)
    float gpuBudgetMB = 0.0f; // how much it may use before Windows starts paging (Direct3D 12)
    // The game's graphics memory Windows keeps in system RAM instead (Direct3D 12, DXGI's
    // non-local segment): it grows when the card is over-committed and Windows demotes
    // resources, and anything drawn from there is read over PCIe (much slower).
    float gpuSystemMemoryMB = 0.0f;
    // The renderer's own share, for the memory breakdown (Direct3D 12): render targets, the surface
    // texture arrays, and the ray tracing bottom levels of the meshes near the camera.
    float targetMB = 0.0f, textureMB = 0.0f, rayTracingMB = 0.0f;
    // Texture streaming: sets whose top mip is on the card (streamed ones), MB of those, loads under way.
    int topMipSets = 0, topMipLoading = 0;
    float topMipMB = 0.0f;
    // Streamed meshes (Direct3D 12 copy queue, d3d12/GpuMemory.h): video
    // memory reserved in geometry heaps and given out of them, upload memory
    // still waiting for its copy, copies sent but not landed, and frames that
    // drew a mesh before its copy landed (the GPU waited: should stay 0).
    float streamHeapMB = 0.0f;
    float streamUsedMB = 0.0f;
    float streamDedicatedMB = 0.0f; // the part of streamUsedMB in resources of their own (too big for a heap)
    float stagingMB = 0.0f;
    uint32_t copiesInFlight = 0;
    uint64_t copyWaits = 0;
    // Direct3D 12 command recording (perf Q3): wall time from the first
    // command to the last list closed, and how many lists the frame was sent
    // as (the shadow cascades and the probe recorded on worker threads).
    float recordMs = 0.0f;
    uint32_t commandLists = 0;
    bool parallelRecording = false;
    bool asyncCompute = false; // the clusters' first culling pass ran on the compute queue
    bool variableRateShading = false; // this frame's solid world used the shading-rate image
    // What the upscaler did this frame: "DLSS Quality", "TAA", "TAA + upscale"...
    const char* upscaler = "";
    int renderWidth = 0, renderHeight = 0;   // the world was drawn at this size
    int outputWidth = 0, outputHeight = 0;   // and shown at this one
    int frameGenMultiplier = 1;   // DLSS Frame Generation this frame: frames shown per rendered one (1 = off)
    uint32_t framesPresented = 0; // frames actually shown since the last one (generated ones too); 0 = not counted
};

// Full-screen effects for how the person you play feels: drunk, high, hurt,
// sick, in withdrawal. Applied at tone mapping. All zero = a clear head.
struct ScreenEffects {
    float blur = 0.0f;         // soft focus: 6 px per unit at 1080p (0..1 a groggy head; ~3.3 behind the vehicle menu)
    float doubleVision = 0.0f; // 0..1: a drifting ghost of the picture
    float wobble = 0.0f;       // 0..1: the picture sways and warps
    float vignette = 0.0f;     // 0..1: dark edges closing in
    float desaturate = 0.0f;   // -1..1: grey (positive) or extra colour (negative)
    float hueShift = 0.0f;     // 0..1: colours slide around the wheel (time-varying)
    float pulse = 0.0f;        // 0..1: a red heartbeat throb at the edges
    float blackout = 0.0f;     // 0..1: fade to black
    glm::vec3 tint{1.0f};      // multiplies the colour, by tintAmount
    float tintAmount = 0.0f;
    float time = 0.0f;         // seconds, for anything that moves
    // Impacts and menus (hud/ScreenMoments.h):
    float fringe = 0.0f;       // 0..1: strong colour fringing and a radial smear out from the centre (a hard landing)
    float flash = 0.0f;        // 0..1: the picture blown out toward a pale cyan-white (one over-exposed frame)
    float backdrop = 0.0f;     // 0..1: a heavy blur (about 20 px at 1080p) behind a menu
    // Water on the lens or windscreen (flying through cloud, rain on the glass): not how you
    // feel, but drawn in the same pass. lensWater 0..1 how many drops; lensStreak 0..1 how fast
    // they run back across the glass (0 = beads that cling).
    float lensWater = 0.0f;
    float lensStreak = 0.0f;
    bool any() const
    {
        return blur > 0.0f || doubleVision > 0.0f || wobble > 0.0f || vignette > 0.0f || desaturate != 0.0f ||
               hueShift > 0.0f || pulse > 0.0f || blackout > 0.0f || tintAmount > 0.0f || fringe > 0.0f ||
               flash > 0.0f || backdrop > 0.0f;
    }
};

// Draws a list of meshes with sun lighting, shadows, a sky and fog.
//
// The renderer only draws what it is given. It knows nothing about the game,
// so the same game code can run with a window (players) or without one
// (a future online server, which never makes a renderer at all).
class Renderer : public MeshUploader {
public:
    ~Renderer() override = default;

    bool shadowsEnabled = true;
    bool wireframe = false;
    bool reflectionsEnabled = true; // reflections of the scene (probe below; plus screen-space ones on Direct3D 12)
    bool bloomEnabled = true;       // glow around bright lights
    // How strongly glass, water, paint and wet streets mirror their
    // surroundings: 1 = true to life (glass ~4% head-on, Fresnel to grazing),
    // lower = softer, higher = glossier (Settings graphics.reflection_strength).
    float reflectionStrength = 1.0f;
    bool antiAliasing = true;       // smooths jagged edges (FXAA)
    bool ambientOcclusion = true;   // darker corners and creases where less sky gets in (screen-space AO)
    // Upscaling (look step 1b): the world is drawn at renderScale x the
    // window's size in each direction (0.5..1), temporal AA gathers the
    // missing detail over frames, then a sharpening upscaler (Catmull-Rom +
    // contrast-adaptive sharpening) fills the window. 1 = native.
    float renderScale = 1.0f;
    float upscaleSharpness = 0.5f; // 0 soft .. 1 crisp
    // Contrast-adaptive sharpening on DLSS's finished picture (Direct3D 12): 0 off .. 1 crisp.
    // DLSS has none of its own any more, and far detail looks soft without it.
    // REDLINE_DLSS_SHARPEN=X overrides (0 = off, to compare). 0.7: picked from the
    // 12-25 PC stills (0.5 still read soft, 0.8 began to grain the glass towers).
    float dlssSharpness = 0.7f;
    // NVIDIA DLSS Super Resolution (Direct3D 12 on an NVIDIA RTX card, with
    // NVIDIA Streamline downloaded at configure time). While on it replaces
    // temporal AA, the resolution scale above and the sharpening upscaler: the
    // world is drawn at DLSS's own render size for the mode and DLSS rebuilds
    // the full-size picture before depth of field, motion blur, bloom and
    // tone mapping, which then run at the window's size.
    // dlssMode: 0 off, 1 DLAA (native size, best edges), 2 Quality (67%),
    // 3 Balanced (58%), 4 Performance (50%), 5 Ultra Performance (33%).
    int dlssMode = 0;
    bool dlssSupported = false; // set by the renderer at start: this PC can use DLSS
    std::string dlssStatus;     // set by the renderer: why not, or which version is running
    // NVIDIA DLSS Frame Generation (RTX 40/50 cards, Direct3D 12): AI-made
    // frames shown between the rendered ones. frameGeneration = how many
    // frames are shown per rendered one: 1 off, 2, 3, 4 (up to
    // frameGenMax, what the card allows). Runs only while gameFrames is true
    // (not in menus, pauses or loading) and pairs with Reflex, which it turns on.
    int frameGeneration = 1;
    bool frameGenSupported = false; // set by the renderer at start
    int frameGenMax = 1;            // set by the renderer: most frames shown per rendered one
    std::string frameGenStatus;     // set by the renderer: why not, or "ready (up to 4x)"
    bool gameFrames = true;         // the game world is on screen and moving (set by the game every frame)
    // NVIDIA Reflex (any GeForce, Direct3D 12): the CPU waits just long
    // enough that the GPU never queues frames up, cutting input lag.
    // 0 off, 1 on, 2 on + boost (GPU clocks kept up). On with Frame Generation regardless.
    int reflexMode = 1;
    bool reflexSupported = false;   // set by the renderer at start
    // Call at the very start of each frame of the game loop, before reading
    // input: Reflex waits there for the best moment to start the frame.
    virtual void beginFrame() {}
    // Ray tracing (look step 15, optional): ambient occlusion from real rays
    // against the nearby world instead of the screen-space guess, so shade
    // under cars, in doorways and behind things off screen is right. Needs
    // Direct3D 12 with DXR 1.1 (RTX / RX 6000 or newer) and Shader Model 6.5
    // (DXC); rayTracingSupported says whether this PC can. Off by default.
    bool rayTracing = false;
    bool rayTracingSupported = false; // set by the renderer once ray tracing is first switched on
    bool rayTracingHardware = false;  // set by the renderer at start: the card has DXR 1.1 (the menu offers ray tracing)
    // The graphics card, set by the renderer at start (Direct3D 12; OpenGL leaves memory 0 = not known).
    std::string adapterName;
    int adapterMemoryMB = 0;
    // Pretend the card has at most this much video memory (MB; 0 = the real budget): --gpu-profile 1060
    // runs a big card as a 6 GB one, so the memory budget shrinks things as it would on that card.
    float budgetCapMB = 0.0f;
    // Variable rate shading (Direct3D 12, VRS Tier 2: GeForce RTX 20 and newer, Radeon RX 6000
    // and newer, Arc): the world's solid surfaces are shaded once per 2x1, 1x2 or 2x2 pixels
    // where that can't be seen, judged per 16-pixel tile from the last frame: even-toned patches
    // (a plain wall, road, sky-lit glass) and parts of the picture moving fast. People, eyes and
    // mouths, see-through and cut-out surfaces (leaves, fences) are always shaded in full. Cards
    // without it (GTX 10) draw exactly as before.
    bool variableRateShading = true;
    bool variableRateShadingSupported = false; // set by the renderer at start
    // Bounce light (screen-space GI): lit surfaces light what faces them
    // (sunlit walls warm the street, a lamp-lit wall glows onto the
    // pavement). 0 = off.
    float bounceLight = 1.0f;
    // Weathering on outside walls and pavement: rain streaks, stains, grit,
    // street dirt along the bottom of walls. grimeLayer is the texture layer
    // holding the masks (set by the game; -1 = none), grime its strength.
    int grimeLayer = -1;
    float grime = 1.0f;
    // The wild grass cards' texture layer (set by the game): grass bends from
    // its roots in the wind where other leaves sway whole. -1 = none.
    int grassLayer = -1;
    // Volumetric light: sun shafts through the haze (shadowed by buildings
    // and trees) and halos round lamps, headlights and signs. 0 = off.
    float volumetricSun = 4.0f;
    float volumetricLamps = 30.0f;
    float volumetricReach = 160.0f;  // metres marched along each ray
    float volumetricForward = 0.6f;  // haze forward scattering (glow toward the sun)
    // Auto exposure, like the eye or a camera: the picture brightens in a
    // tunnel or under an overpass and darkens looking at a bright sky,
    // adjusting over about exposureAdaptSeconds. It measures the scene's
    // average brightness (centre-weighted, ignoring the extremes) and moves
    // the exposure from Environment::exposure toward it by autoExposureStrength
    // (0 = fixed, 1 = every scene ends up as bright as Environment::exposureKey),
    // never more than autoExposureRange stops either way.
    bool autoExposure = true;
    float autoExposureStrength = 0.65f;
    float autoExposureRange = 1.6f;    // stops (EV)
    float exposureAdaptSeconds = 0.9f;
    // A sudden change (teleport, new time of day, a cut): set true and the
    // next frame takes its exposure straight away instead of adapting.
    bool resetExposure = true;
    // Local exposure (Unreal's bilateral local exposure): on top of the one
    // exposure for the whole picture, each part of the screen gets its own.
    // The scene's brightness is split into a smooth base (an edge-aware blur
    // at 1/16 size, mixed with a plain wide blur by localBlurredBlend) and
    // the detail on top; only the base's contrast is squeezed, around the
    // global exposure's middle grey. Bright sky and lit signs come down, a
    // dark alley or room comes up, but texture and highlights keep their
    // punch. Contrast 1 = no change; lower = flatter (0.6-1 is sensible).
    // Settings graphics.local_exposure picks a level (0 off .. 3 strong).
    bool localExposure = true;
    float localHighlightContrast = 0.8f;  // squeeze on parts brighter than middle grey
    float localShadowContrast = 0.88f;    // ... and on parts darker than it
    float localBlurredBlend = 0.4f;       // 0 = edge-aware base only, 1 = plain blur (fewer halos, more ringing)
    float localDetailStrength = 1.0f;     // texture on top of the base (1 = as shot)
    // The preset levels for Settings graphics.local_exposure (0 off, 1 subtle, 2 normal, 3 strong).
    void setLocalExposureLevel(int level);
    // Dev view: shows the base layer's local exposure as a heat map (blue = lifted, red = pulled down).
    bool showLocalExposure = false;
    // Draw every copy of the same mesh (wheels, lamps, signs, props, parked
    // cars...) in one instanced draw call. Off = one call per copy (for
    // measuring the difference).
    bool instancing = true;
    // Temporal anti-aliasing: the camera shifts by a fraction of a pixel every
    // frame and each frame is blended with the last ones (moved to where
    // they are now on screen). Smooths edges, shimmering windows, wires and
    // grass far better than FXAA, which it replaces while on.
    bool temporalAA = true;
    // Motion blur: things moving across the screen (and everything, when the
    // camera turns) smear along their motion, like a film camera's shutter.
    // Per-pixel motion comes from the camera and from each moving copy of a
    // mesh (matched to where it was last frame: cars, people). Strength is
    // how long the shutter stays open, as a fraction of a 60 fps frame, so
    // the blur looks the same at any frame rate.
    bool motionBlur = true;
    float motionBlurStrength = 0.5f;
    DepthOfField depthOfField;
    // Volumetric clouds you can fly through (clouds C1): ray-marched through
    // the scene at half the picture's size (then smoothed over frames), so
    // they stand in front of mountains and swallow a plane that flies in.
    // Off = the older sky-only clouds. quality: 0 low (48 steps) .. 3 ultra (160).
    bool volumetricClouds = true;
    int cloudQuality = 2;
    // The weather map (redline/Clouds.h): what kind of cloud is where over the
    // whole island. Until a game sends one, the camera's own cloud cover and
    // storm (Environment) stand for the weather everywhere.
    void setCloudMap(clouds::CloudMap map);
    const clouds::CloudMap& cloudMap() const { return m_cloudMap; }

    // Lens dirt lit up by bright lights, slight colour fringing at the edges
    // and faint ghost reflections of bright lights (the lens, not the eye).
    bool lensEffects = true;
    // Film-style tone curve (0..1): bright saturated light runs to white like
    // film (AgX-style inset/outset around the ColorGrade curve) instead of
    // clipping per channel. 0 = the plain per-channel curve. Greys unchanged.
    float filmLook = 1.0f;

    // Debug views (dev menu DEBUG, --pbr-range). 1 = PBR range check: every
    // surface painted by whether its base colour is physically plausible (red
    // too dark, yellow only for man-made blacks, blue brighter than snow,
    // magenta a metal too dark; the rest its own albedo in grey). While a view
    // is on, auto exposure, bloom and lens effects pause so the colours read
    // true; the settings come back when it is switched off.
    int debugView = 0;

    // The scene probe (reflections, both renderers, while reflectionsEnabled):
    // a small cube of the world around the camera, six faces of kProbeSize
    // pixels, a few of them redrawn every frame, plus blurrier copies (mips)
    // for rough surfaces. Car paint, shop windows and wet streets reflect the
    // street and the buildings instead of only the sky. Direct3D 12 still
    // prefers its screen-space reflections and uses the probe where they miss.
    bool sceneProbe = true;
    int probeFacesPerFrame = 1;          // redrawn while the camera stays near
    // After a cut or a long jump (and the first frame): the six faces redrawn this many a frame, the probe off
    // (the sky's light in its place) until all six are in. All six in one frame was the first frame's biggest
    // cost: ~4.4 M more triangles, and on Windows' software GPU a memory peak past the runner's 16 GB.
    int probeFacesAfterCut = 2;
    // Every face of the scene probe drawn since the last cut (or reflections off): a picture taken now shows
    // the reflections it will keep.
    bool probeReady() const { return !sceneProbe || !reflectionsEnabled || m_probe.valid; }
    // Whether a frame drawn now from `camera` will have every face in (a cut or a 40 m jump starts them over):
    // test pictures wait for it, so a shot just after a teleport isn't missing its reflections.
    bool probeReadyFor(const glm::vec3& camera) const;
    // Optional, filled every frame (render() empties them): a simpler copy of
    // the static world (e.g. each chunk's mid LOD in place of its detailed
    // one) for passes that can't tell the difference: the scene probe (128
    // pixels a face) and, from coarseCastersFrom metres out, the shadow
    // cascades (Direct3D 12). coarseReplaced = the meshes they stand in for.
    // The main pass never draws them.
    std::vector<const Mesh*> coarseMeshes;
    std::vector<const Mesh*> coarseReplaced;
    // A shadow cascade that only reaches receivers past this distance draws
    // the coarse casters (0 = never). Set it past where the detailed LOD ends,
    // so detailed surfaces never get shadows from a simpler copy of themselves.
    float coarseCastersFrom = 0.0f;
    static constexpr int kProbeSize = 128;
    static constexpr int kProbeMips = 5; // 128, 64, 32, 16, 8 pixels
    // Virtual geometry (milestone G1): big static meshes built with clusters
    // (buildClusters, redline/Clusters.h; the world streamer does it for every
    // chunk) are tested piece by piece: pieces off screen, facing away from the
    // camera or hidden behind the occluders are not drawn, and the shadow maps
    // skip pieces outside their area. Draws exactly the same picture with less
    // work. Off = every mesh drawn whole (for comparing).
    bool clusterCulling = true;
    // Virtual geometry G2: cull the clusters on the graphics card instead
    // (Direct3D 12 only; frustum, facing and two-pass Hi-Z occlusion against
    // the real depth buffer, drawn with ExecuteIndirect). Off, or on the
    // OpenGL renderer = the CPU culling above. Shadows always use the CPU.
    bool gpuCulling = true;
    // Virtual geometry G3: meshes built with detail levels (the world streamer's
    // chunks) draw each part at the simplest level that strays from the
    // original by under clusterLodPixels on screen (the shadow maps use the
    // camera's choice, so shadows match what casts them). Off = the original
    // triangles everywhere (for comparing).
    bool clusterLod = true;
    float clusterLodPixels = 1.0f;
    // Skip meshes hidden behind `occluders` (buildings), tested on a small
    // CPU depth buffer (OcclusionBuffer). Shadows are not affected.
    bool occlusionCulling = true;
    // This frame's occluders, near the camera (render() empties it). Leave
    // out any box the camera is in or close to.
    std::vector<OccluderBox> occluders;
    DisplayAdjust display;          // brightness, gamma, film grain, colour-blind filter
    ScreenEffects screenEffects;    // drunk / hurt / high (set every frame; all zero = none)

    // Where the sun's shadows are sharpest. In a big world, shadows can only
    // cover the area around the camera: set shadowRadius (metres) and move
    // shadowCenter with the camera every frame.
    //   OpenGL: one shadow map covering shadowRadius around shadowCenter.
    //   Direct3D 12: four cascades that follow the camera on their own, sharp
    //   up close and reaching shadowDistance; shadowCenter is ignored.
    glm::vec3 shadowCenter{0.0f};
    float shadowRadius = 0.0f;
    float shadowDistance = 900.0f; // Direct3D 12: how far shadows reach
    // OpenGL, used only when shadowRadius is 0: a fixed area the shadows
    // cover (empty = fit every mesh drawn). Fine for small scenes.
    Bounds shadowArea;

    // Rooms near the camera whose lights matter this frame (at most kMaxIndoorVolumes are used).
    static constexpr size_t kMaxIndoorVolumes = 16;
    std::vector<IndoorVolume> indoorVolumes;
    // Inside a building with no window or open door to the outside in view (the game's portals,
    // interiors/Portals.h): only what's in this box casts sun shadows (the building and a margin, so
    // sunlight through a window behind the camera still falls right). The rest of the world can't be
    // seen and its shadows can't fall anywhere that can. active = false: every caster as usual.
    struct ShadowCasterBox {
        bool active = false;
        Bounds box;
    } indoorCasters;
    bool shadowCasterAllowed(const Bounds& b) const
    {
        return !indoorCasters.active ||
               (b.max.x >= indoorCasters.box.min.x && b.min.x <= indoorCasters.box.max.x && b.max.y >= indoorCasters.box.min.y &&
                b.min.y <= indoorCasters.box.max.y && b.max.z >= indoorCasters.box.min.z && b.min.z <= indoorCasters.box.max.z);
    }
    // Contact shadows under cars, nearest first (at most kMaxGroundOccluders are used).
    static constexpr size_t kMaxGroundOccluders = 24;
    std::vector<GroundOccluder> groundOccluders;
    // Bones of this frame's skinned instances (GPU skinning): three vec4s per
    // bone, the rows of a 3x4 matrix taking the mesh's bind pose to where it
    // is drawn (relative to the instance's position). MeshInstance::bones
    // indexes bones, not vec4s. Fill it every frame; render() empties it.
    std::vector<glm::vec4> bonePalette;
    // Street lamps, headlights, shop signs, tail lights...: thousands are
    // fine. Each frame the nearest kMaxLocalLights (counting from the edge of
    // each one's reach) are sorted into a grid of screen tiles x depth slices
    // (clustered shading), so every pixel only tests the few lights that can
    // reach it.
    static constexpr size_t kMaxLocalLights = 2048;
    std::vector<LocalLight> localLights;
    // Districts with no power (a blacked-out grid): lit windows, signs, glows
    // and room lights of the static world (params.w flag 64) go dark in them.
    // Smoke volumes this frame (smoke round 8): blast clouds and fire columns,
    // ray-marched at half size after the scene, cut off by what stands behind
    // them. The kMaxSmokeVolumes nearest are drawn; render() empties it.
    // smokeQuality: 0 low (16 steps) .. 3 ultra (48). Off = nothing drawn
    // (the game then draws its older smoke cards).
    static constexpr size_t kMaxSmokeVolumes = 16;
    std::vector<SmokeVolume> smokeVolumes;
    // Cuts smokeVolumes to kMaxSmokeVolumes, steadily from frame to frame (both renderers call it): the ones that
    // look biggest, but one already drawn keeps its place against a newcomer that looks only a little bigger, and
    // a newcomer fades in over half a second. (Re-sorted from scratch every frame, with a street of burning cars
    // and blast clouds well past 16 volumes, the ones near the cut swapped in and out frame by frame: dark smoke
    // flickering over the screen, playtest 01-01 0:24.)
    void pickSmokeVolumes(const glm::vec3& cameraPos);
    bool volumetricSmoke = true;
    int smokeQuality = 1;
    static constexpr size_t kMaxBlackouts = 8;
    std::vector<BlackoutArea> blackouts;
    // The first kMaxBlackouts as the shaders get them: (min x, min z, max x, max z) and levels, zero-filled.
    void packBlackouts(glm::vec4* areas, float* levels) const;

private:
    struct KeptSmoke {
        glm::vec3 centre{0.0f};
        float seed = 0.0f;
        float weight = 0.0f;
    };
    std::vector<KeptSmoke> m_keptSmoke;
    void pickSmokeVolumesInner(const glm::vec3& cameraPos, float dt, bool plain);
    double m_keptSmokeTime = -1.0;

public:

    // The light grid the shaders read, as one array of 16-byte rows (uvec4;
    // light rows hold float bits):
    //   rows [0, 3 * lights): per light (position - origin, radius),
    //       (colour, cosOuter), (direction, cosInner);
    //   rows [headerRow, ...): one uint per cluster, 4 per row: first index
    //       (high 20 bits) and count (low 12 bits) into the index list;
    //   rows [indexRow, ...): light numbers, 4 per row.
    // Cluster (x, y, z): x across in kTilesX tiles, y up from the bottom in
    // kTilesY tiles, z by distance along the view direction: slice 0 below
    // kNear metres, then kSlices - 1 slices spaced logarithmically to kFar
    // (everything farther lands in the last one).
    struct LightGrid {
        static constexpr int kTilesX = 16, kTilesY = 9, kSlices = 24;
        static constexpr int kClusters = kTilesX * kTilesY * kSlices;
        static constexpr float kNear = 1.0f, kFar = 800.0f;
        std::vector<glm::uvec4> rows;
        uint32_t lights = 0, headerRow = 0, indexRow = 0, indices = 0;
        // The shader's slice from a distance: 1 + floor(log(d) * sliceScale) for d >= kNear.
        static float sliceScale() { return float(kSlices - 1) / 6.684612f; } // log(kFar / kNear)
    };
    // Builds `grid` for this camera (unjittered) and picture size.
    // Positions in it are relative to `origin`.
    static void buildLightGrid(const std::vector<LocalLight>& lights, const CameraView& camera, glm::ivec2 size,
                               const glm::vec3& origin, LightGrid& grid);
    // This frame's grid (both renderers fill it before the lit pass).
    LightGrid m_lightGrid;

    // Puts a set of surface textures on the graphics card (replacing any
    // earlier set). Vertices pick a layer with Vertex::layer.
    virtual void setTextures(const TextureSetData& textures) = 0;
    // Texture streaming (Direct3D 12): the finest mip each texture set's surfaces want now (per layer; e.g.
    // TextureUseMeter::wanted(), prefetched along the camera's speed) and the room left under the video memory
    // budget (MB, < 0 over, 0 unknown). The renderer keeps a set's top mip on the card while it is wanted, fading
    // it in and out. The other renderers keep every mip and ignore this.
    virtual void wantTextureMips(const std::vector<float>& finestMip, double headroomMB)
    {
        (void)finestMip;
        (void)headroomMB;
    }
    // The top mips held for that (MB), and giving some back when the card runs short (returns MB freed).
    virtual double streamedTextureMB() const { return 0.0; }
    virtual double shrinkStreamedTextures(double wantMB)
    {
        (void)wantMB;
        return 0.0;
    }
    // True when this renderer keeps texture layer `cacheId` (TextureSetData::
    // cacheIds) in a cache of its own and will load it itself: pass it to
    // TextureLibrary::build so those pixels aren't read for nothing.
    // Direct3D 12 with DirectStorage does; called from several threads.
    virtual bool hasOwnTextureCache(const std::string& cacheId) const { (void)cacheId; return false; }

    // 2D on top of everything: triangles (three vertices each), drawn in
    // order with alpha blending after the frame is finished. The caller
    // fills it every frame (it is not cleared for you).
    std::vector<OverlayVertex> overlay;
    // The overlay's one image (RGBA, 8 bits per channel): its red channel is
    // how much of each vertex colour shows (font letters, a solid white
    // corner for plain shapes). Replaces any earlier image.
    virtual void setOverlayImage(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) = 0;
    // A second overlay image in full colour (RGBA, top row first), for pictures:
    // the phone's photos. Overlay vertices whose uv.x is 2 or more sample it at
    // (uv.x - 2, uv.y), multiplied by their colour (white = the picture as is).
    // Replaces any earlier picture image.
    virtual void setOverlayPictures(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) = 0;
    static constexpr float kPictureU = 2.0f;
    // Bytes of video memory the textures take.
    size_t textureBytes() const { return m_textureBytes; }

    // Draws one frame: static meshes where they were built, plus moving
    // instances. Direct3D 12 also shows it on screen; with OpenGL,
    // Window::endFrame() does that.
    virtual void render(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                        const CameraView& camera, const Environment& env, glm::ivec2 viewportSize) = 0;
    void render(const std::vector<const Mesh*>& meshes, const CameraView& camera, const Environment& env,
                glm::ivec2 viewportSize)
    {
        render(meshes, {}, camera, env, viewportSize);
    }

    virtual GraphicsApi api() const = 0;
    // The graphics card's name, e.g. "NVIDIA GeForce RTX 5060".
    virtual const std::string& deviceName() const = 0;

    const RenderStats& stats() const { return m_stats; }

    // Set a path and the next frame drawn (HUD included) is saved there as a
    // 24-bit .bmp, then the path is cleared. For screenshots in automated runs
    // (the Windows build check saves Direct3D 12 frames this way).
    std::string screenshotPath;

    // Set it and the next frame drawn is copied, WITHOUT the HUD (just the world,
    // tone mapped, at the window's size), into `capture`: a camera's photo. The
    // flag clears itself; capture.serial goes up by one each time.
    bool captureFrame = false;
    struct Capture {
        std::vector<uint8_t> rgba; // top row first, 4 bytes a pixel, alpha 255
        uint32_t width = 0, height = 0;
        uint64_t serial = 0;
    };
    Capture capture;

    // One copy of a mesh as the vertex shader gets it (per-instance vertex
    // data, 64 bytes): the rotation's rows, with the position of the mesh's
    // (0,0,0) in their w (relative to a point the renderer picks), then params.
    struct InstanceRecord {
        glm::vec4 rows[3];
        glm::vec4 params;
        glm::vec4 extra; // x: first bone in the bone palette (skinned meshes)
        glm::vec4 motion; // xyz: how far this copy moved since last frame (motion vectors)
    };
    static_assert(sizeof(InstanceRecord) == 96, "the shaders' instance layout assumes 96 bytes");
    // `count` copies of one mesh, records [first, first + count): one draw call.
    struct DrawBatch {
        const Mesh* mesh = nullptr;
        uint32_t first = 0;
        uint32_t count = 0;
        bool skinned = false; // bent by bones on the GPU (the skinned pipeline)
        // Clusters (one copy only): rangeCount runs of the index buffer,
        // m_ranges[firstRange, firstRange + rangeCount), instead of the whole mesh.
        uint32_t firstRange = 0;
        uint32_t rangeCount = 0;
        // One copy of a clustered mesh whose clusters the GPU culls and draws
        // (ClusterPass::gpu): the renderer draws it with ExecuteIndirect.
        bool gpuClusters = false;
    };
    // Triangles one batch draws (its ranges, or the whole mesh per copy).
    size_t batchTriangles(const DrawBatch& b) const;
    // This frame's cluster draw ranges (DrawBatch::firstRange indexes it).
    const std::vector<IndexRange>& drawRanges() const { return m_ranges; }

protected:
    // While a debug view is on, pauses the post effects that would tint its
    // flat colours (see debugView); the destructor puts them back.
    struct DebugViewPause {
        Renderer& r;
        bool on, autoExposure, bloom, lens;
        explicit DebugViewPause(Renderer& renderer)
            : r(renderer), on(renderer.debugView != 0), autoExposure(renderer.autoExposure),
              bloom(renderer.bloomEnabled), lens(renderer.lensEffects)
        {
            if (on) r.autoExposure = r.bloomEnabled = r.lensEffects = false;
        }
        ~DebugViewPause()
        {
            if (on) { r.autoExposure = autoExposure; r.bloomEnabled = bloom; r.lensEffects = lens; }
        }
        DebugViewPause(const DebugViewPause&) = delete;
        DebugViewPause& operator=(const DebugViewPause&) = delete;
    };
    clouds::CloudMap m_cloudMap;
    glm::vec2 m_cloudRange{0.0f}; // lowest base, highest top on the map
    bool m_cloudRaining = false;  // rain shafts under it: the march starts at the ground
    uint32_t m_cloudMapVersion = 0;
    // The map the shaders use this frame: the game's, or one made from env.
    // range: x lowest base, y highest top, z where the march starts (the ground under rain, else x).
    const clouds::CloudMap& frameCloudMap(const Environment& env, glm::vec3& range);
    clouds::CloudMap m_envCloudMap;
    // Writes `rgba` (top row first, 8 bits per channel; `rowPitch` bytes per row)
    // to screenshotPath as a .bmp and clears the path. Logs the result.
    void saveScreenshot(const uint8_t* rgba, uint32_t width, uint32_t height, size_t rowPitch, bool bottomUp);
    // Fills `capture` from rows of RGBA (or BGRA when `bgra`) and clears captureFrame.
    void storeCapture(const uint8_t* pixels, uint32_t width, uint32_t height, size_t rowPitch, bool bottomUp, bool bgra = false);

    // One thing to draw this frame, static or moving, in a common form.
    struct DrawEntry {
        const Mesh* mesh = nullptr;
        glm::mat3 rotation{1.0f};
        glm::vec3 origin{0.0f}; // world position of the mesh's local (0,0,0)
        Bounds bounds;          // world space
        glm::vec4 params{0.0f}; // MeshInstance::params
        int32_t bones = -1;     // MeshInstance::bones
        float fade = 0.0f;      // MeshInstance::fade
        bool coarseOnly = false; // from coarseMeshes: drawn only into the scene probe
        int32_t previousBones = -1; // MeshInstance::previousBones
        glm::vec3 motion{0.0f}; // how far it moved since last frame (metres; motion blur)
        bool shadowProxy = false; // MeshInstance::shadowMesh standing in: far cascades and the probe only
        bool hasProxy = false;    // has a shadowProxy entry: the far cascades and the probe skip this one
        bool proxyEverywhere = false; // MeshInstance::shadowMeshEverywhere: the proxy casts in every cascade, the original in none
    };
    // Cluster culling for the next batchDraws() calls: set before a pass's
    // batchDraws, cleared after (null = draw every mesh whole). `main` = the
    // camera's own pass (counts into the main-pass stats).
    struct ClusterPass {
        ClusterView view;
        bool main = false;
        bool gpu = false; // the renderer culls this pass's clusters on the GPU (DrawBatch::gpuClusters)
        bool probe = false; // a scene-probe face: culled triangles come off RenderStats::probeTriangles
    };
    const ClusterPass* m_clusterPass = nullptr;
    // Fills a cluster view's detail-level fields for this camera (clusterLod).
    void setClusterLod(ClusterView& view, const glm::vec3& cameraPos, const glm::mat4& projection, float renderHeight) const
    {
        view.lod = clusterLod && clusterLodPixels > 0.0f;
        view.lodCamera = cameraPos;
        view.lodScale = clusterLodScale(projection[1][1], renderHeight, clusterLodPixels);
        view.lodNear = 0.1f;
    }
    std::vector<IndexRange> m_ranges; // emptied by gatherDraws
    // Fading in (MeshInstance::fade > 0): the copy fading out casts the shadow.
    static bool isFadingIn(const DrawEntry& d) { return d.fade > 0.0f; }
    // Horizon meshes (params.w flag 16) are kilometres away: no shadows for them.
    static bool isHorizonDraw(const glm::vec4& params) { return (int(params.w + 0.5f) & 16) != 0; }
    // See-through glass (params.w flag 32): drawn after everything else, blended,
    // without writing depth, and casting no shadow.
    static bool isGlassDraw(const glm::vec4& params) { return (int(params.w + 0.5f) & 32) != 0; }
    // The heat shimmer over a fire (flags 32 + 512 + 32768 with params.y < 0): it shows a copy of
    // the scene taken before the see-through pass, bent. Drawn first of the see-through things,
    // or it would show the scene without the smoke and flames behind it, wiping them out.
    static bool isShimmerDraw(const glm::vec4& params)
    {
        const int f = int(params.w + 0.5f);
        return (f & 32) != 0 && (f & 512) != 0 && (f & 32768) != 0 && params.y < 0.0f;
    }
    // Smoke, steam, flames, rain and snow (see-through, plus flag 256 haze or 512 fire).
    static bool isParticleDraw(const glm::vec4& params)
    {
        const int f = int(params.w + 0.5f);
        return (f & 32) != 0 && (f & (256 | 512)) != 0;
    }
    // Fur shells (params.w flag 8192): the coat's outer layers, left out of shadows and probes.
    static bool isFurShellDraw(const glm::vec4& params) { return (int(params.w + 0.5f) & 8192) != 0; }
    // Fills m_draws from both lists (skipping meshes not on the GPU yet).
    void gatherDraws(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances);
    // The sun's shadow cascades: a close one round the camera (both renderers: OpenGL keeps it beside its one
    // big map) and four slices of the view to the shadow distance (Direct3D 12), each with an orthographic map
    // fitted around a sphere enclosing it. Each blends into the next over the last kCascadeBlend of its slice.
    static constexpr uint32_t kShadowCascades = 5;
    static constexpr float kCloseShadowReach = 8.0f;  // m along the view: the close cascade's far end
    static constexpr float kCascadeBlend = 0.2f;      // share of a slice where it fades into the next
    struct CascadeFit {
        glm::mat4 lightViewProj[kShadowCascades]; // world space
        float splits[kShadowCascades] = {};       // far end of each slice (metres from the camera)
        float texel[kShadowCascades] = {};        // metres per shadow-map pixel
    };
    static CascadeFit fitCascades(const glm::vec3& camPos, const glm::vec3& forward, const glm::mat4& projection,
                                  float nearPlane, float shadowDistance, uint32_t shadowSize, const glm::vec3& sunDirection);
    // The draws that cast into cascade c (indices into m_draws).
    void pickCascadeCasters(const CascadeFit& fit, uint32_t c, std::vector<uint32_t>& picked) const;
    // REDLINE_CASCADE_LOG=1: what fills each cascade (triangles by kind, biggest meshes), once a second.
    void logCascadeCasters(const CascadeFit& fit) const;

    // Turns the picked draws (indices into m_draws) into batches, one per mesh
    // (or one per draw with instancing off), appending their records. Batches
    // are ordered nearest first (fewer hidden pixels shaded), all unskinned
    // batches before the skinned ones (one pipeline switch). `relativeTo` is
    // subtracted from positions (camera-relative renderers). Counts the draw
    // calls and batches in m_stats.
    void batchDraws(std::vector<uint32_t>& picked, const glm::vec3& camera, const glm::vec3& relativeTo,
                    std::vector<InstanceRecord>& records, std::vector<DrawBatch>& batches);
    // Debugging (env REDLINE_TRI_REPORT=1, on screenshot frames): logs the draws
    // with the most triangles in view, where they are and how big.
    void logHeaviestDraws(const std::vector<uint32_t>& visible, const glm::vec3& camera) const;
    // The record for one draw.
    static InstanceRecord instanceRecord(const DrawEntry& d, const glm::vec3& relativeTo);

    // Occlusion culling: draws `occluders` for this camera (and empties it);
    // false if there is nothing to test against. Then hiddenByOccluders()
    // per draw (it counts what it skips in m_stats).
    bool prepareOcclusion(const CameraView& camera);
    // Temporal AA. jitterCamera() at the start of render(): returns the camera
    // to draw with (shifted by this frame's sub-pixel jitter when temporalAA
    // is on) and works out m_taa for the TAA pass. finishTaaFrame() at the end.
    CameraView jitterCamera(const CameraView& camera, glm::ivec2 size);
    void finishTaaFrame();
    struct TaaState {
        bool active = false;       // TAA runs this frame
        bool historyValid = false; // last frame's result can be used
        glm::vec2 jitter{0.0f};    // this frame's shift in pixels
        glm::mat4 viewProj{1.0f};  // this frame, without the jitter
        glm::mat4 prevViewProj{1.0f};
        glm::vec3 camera{0.0f};
        glm::vec3 prevCamera{0.0f};
        glm::ivec2 prevSize{0};
        bool prevActive = false;
        bool havePrev = false;     // prevViewProj is last frame's (any frame drawn before)
        bool motionValid = false;  // last frame can be reprojected to (no cut): motion blur
        uint32_t frame = 0;
        int history = 0; // which of the two history images is last frame's
    } m_taa;
    // An upscaler that needs the jitter even with temporalAA off (DLSS), and
    // how many Halton positions to cycle through (8 for TAA; DLSS wants
    // 8 x (output / render size)^2 so each output pixel still gets 8).
    bool m_jitterForUpscaler = false;
    uint32_t m_jitterPhases = 8;
    bool hiddenByOccluders(const DrawEntry& d);
    // Motion vectors without help from the game: each moving copy of a mesh
    // (MeshInstance) is matched to the nearest copy of the same mesh last
    // frame (within a few metres) and DrawEntry::motion set to the difference.
    void matchMotion(size_t firstInstance);
    std::unordered_map<const Mesh*, std::vector<glm::vec3>> m_prevOrigins; // last frame's copies, sorted by x
    // Seconds since the last frame (from Environment::time; 0 on the first
    // frame or after a jump). stepClock() at the start of render().
    float stepClock(float time);
    float m_frameDt = 0.0f, m_lastClock = -1.0f;
    OcclusionBuffer m_occlusion;

    // Scene probe (see sceneProbe). Face f looks along kProbeFaces[f].forward
    // with .up up (the shaders' probeLookup() uses the same table).
    struct ProbeFace {
        glm::vec3 forward, up;
    };
    static const ProbeFace kProbeFaces[6];
    static glm::mat4 probeView(int face);  // rotation only (the probe sits at the camera)
    static glm::mat4 probeProjection();    // 90 degrees, square, OpenGL-style
    // The faces to redraw this frame (appended to `faces`); empty when the probe is off.
    void planProbeFaces(const glm::vec3& camera, std::vector<int>& faces);
    // The draws worth drawing into one face seen from `center`: in its view,
    // not glass, people or a copy fading in, not under ~2 of its pixels, and
    // not small things right at the camera (the player's own car would fill
    // every reflection). Appends indices into m_draws; counts the triangles.
    void pickProbeDraws(int face, const glm::vec3& center, std::vector<uint32_t>& out);
    std::unordered_set<const Mesh*> m_coarseHidden; // this frame's coarseReplaced
    struct ProbeState {
        bool valid = false;  // every face drawn since the last cut
        glm::vec3 center{0.0f};
        int next = 0;        // the face to redraw next
        int filling = 0;     // faces still to draw after a cut before it's valid
    } m_probe;

    RenderStats m_stats;
    std::vector<DrawEntry> m_draws;
    size_t m_textureBytes = 0;
};

} // namespace redline
