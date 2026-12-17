// GLSL shader sources, built into the engine so there are no files to lose.
// Included only by Renderer.cpp.

namespace redline::shaders {

// Pieces shared by the sky and the lit-surface shaders.
constexpr const char* kCommon = R"GLSL(
uniform vec3 uSunDir;      // toward the sun
uniform vec3 uSunColor;
uniform float uSunIntensity;
uniform vec3 uSkyZenith;
uniform vec3 uSkyHorizon;
uniform vec3 uGroundBounce;
uniform float uExposure;

vec3 skyColor(vec3 dir)
{
    float up = clamp(dir.y, 0.0, 1.0);
    vec3 sky = mix(uSkyHorizon, uSkyZenith, pow(up, 0.55));
    // Below the horizon, fade toward a hazy ground colour.
    float down = clamp(-dir.y * 4.0, 0.0, 1.0);
    sky = mix(sky, uSkyHorizon * 0.75 + uGroundBounce * 0.25, down);
    // Warm haze around the sun.
    float s = max(dot(dir, uSunDir), 0.0);
    sky += uSunColor * (pow(s, 8.0) * 0.25 + pow(s, 64.0) * 0.4);
    return sky;
}

// Filmic tone mapping (ACES fit) then gamma, so bright sun doesn't clip.
vec3 finalColor(vec3 c)
{
    c *= uExposure;
    c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
    return pow(c, vec3(1.0 / 2.2));
}

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float valueNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x),
               mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
)GLSL";

constexpr const char* kLitVertex = R"GLSL(
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in float aMaterial;

uniform mat4 uViewProj;
uniform mat4 uLightViewProj;
uniform vec3 uMeshOrigin;   // where the mesh's local (0,0,0) sits in the world
uniform mat3 uMeshRotation; // how it is turned (identity for the static world)

out vec3 vWorldPos;
out vec3 vNormal;
out vec3 vAlbedo;
out vec4 vLightSpacePos;
flat out int vMaterial;

void main()
{
    vec3 worldPos = uMeshRotation * aPosition + uMeshOrigin;
    vec3 normal = uMeshRotation * aNormal;
    vWorldPos = worldPos;
    vNormal = normal;
    vAlbedo = pow(aColor, vec3(2.2)); // sRGB -> linear
    vMaterial = int(aMaterial + 0.5);
    // Push the lookup point slightly off the surface to avoid "shadow acne".
    vLightSpacePos = uLightViewProj * vec4(worldPos + normal * 0.06, 1.0);
    gl_Position = uViewProj * vec4(worldPos, 1.0);
}
)GLSL";

constexpr const char* kLitFragment = R"GLSL(
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vAlbedo;
in vec4 vLightSpacePos;
flat in int vMaterial;

uniform vec3 uCameraPos;
uniform float uAmbientIntensity;
uniform float uFogDensity;
uniform float uFogFalloff;
uniform float uFogEnd;
uniform int uShadowsEnabled;
uniform sampler2DShadow uShadowMap;
uniform float uShadowTexel;

out vec4 fragColor;

const int MAT_PLAIN = 0, MAT_FACADE = 1, MAT_ASPHALT = 2, MAT_CONCRETE = 3,
          MAT_FOLIAGE = 4, MAT_GLASS = 5, MAT_EMISSIVE = 6, MAT_INTERIOR = 7;

float sunShadow()
{
    if (uShadowsEnabled == 0) return 1.0;
    vec3 p = vLightSpacePos.xyz / vLightSpacePos.w * 0.5 + 0.5;
    if (any(lessThan(p, vec3(0.0))) || any(greaterThan(p, vec3(1.0)))) return 1.0;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            sum += texture(uShadowMap, vec3(p.xy + vec2(x, y) * uShadowTexel, p.z - 0.0004));
    return sum / 9.0;
}

float fresnel(vec3 n, vec3 v, float f0)
{
    return f0 + (1.0 - f0) * pow(1.0 - max(dot(n, v), 0.0), 5.0);
}

void main()
{
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(uSunDir);
    vec3 P = vWorldPos;

    vec3 albedo = vAlbedo;
    float reflectivity = 0.0; // how much sky the surface mirrors
    float shininess = 0.0;    // 0 = no sun highlight
    vec3 emissive = vec3(0.0);
    bool wall = abs(N.y) < 0.5;
    // Position across a wall: x for walls facing +-Z, z for walls facing +-X.
    float across = abs(N.x) > 0.5 ? P.z : P.x;

    if (vMaterial == MAT_FACADE && wall) {
        const float floorH = 3.4, bayW = 3.2;
        vec2 cell = vec2(across / bayW, P.y / floorH);
        vec2 f = fract(cell);
        vec2 id = floor(cell);
        bool storefront = P.y < 4.2;
        bool window = storefront
            ? (f.x > 0.06 && f.x < 0.94 && P.y > 0.55 && P.y < 3.5)
            : (f.x > 0.2 && f.x < 0.8 && f.y > 0.24 && f.y < 0.84);
        // Thin ledge between floors.
        if (!storefront && f.y < 0.05) albedo *= 0.72;
        vec3 wallColor = albedo * (0.92 + 0.16 * valueNoise(vec2(across, P.y) * 1.7));
        float rnd = hash12(id + vec2(N.x * 7.0, N.z * 13.0));
        vec3 glassColor = mix(vec3(0.025, 0.035, 0.05), vec3(0.07, 0.06, 0.05), rnd);
        // Far away, windows shrink below a pixel and shimmer. Fade them into
        // an average wall colour instead.
        vec2 fw = fwidth(cell);
        float detail = 1.0 - smoothstep(0.25, 0.6, max(fw.x, fw.y));
        float w = mix(storefront ? 0.6 : 0.35, window ? 1.0 : 0.0, detail);
        albedo = mix(wallColor, glassColor, w);
        reflectivity = 0.6 * w;
        shininess = window && detail > 0.5 ? 400.0 : 0.0;
        if (window && rnd > 0.9) emissive = vec3(1.0, 0.75, 0.45) * 0.05 * detail; // a lamp on inside
    } else if (vMaterial == MAT_GLASS && wall) {
        vec2 gc = vec2(across / 1.6, P.y / 3.4);
        vec2 g = fract(gc);
        vec2 fw = fwidth(gc);
        float detail = 1.0 - smoothstep(0.2, 0.5, max(fw.x, fw.y));
        float frame = mix(0.08, (g.x < 0.05 || g.y < 0.04) ? 1.0 : 0.0, detail);
        albedo = mix(vAlbedo * 0.25, vec3(0.12), frame);
        reflectivity = 1.0 - frame;
        shininess = 600.0;
    } else if (vMaterial == MAT_ASPHALT) {
        float n = valueNoise(P.xz * 3.0) * 0.5 + valueNoise(P.xz * 0.35) * 0.5;
        albedo *= 0.8 + 0.4 * n;
        // A darker, worn strip where tyres run.
        shininess = 20.0;
    } else if (vMaterial == MAT_CONCRETE) {
        vec2 tile = fract(P.xz / 2.0);
        if (!wall && (tile.x < 0.015 || tile.y < 0.015)) albedo *= 0.75;
        albedo *= 0.92 + 0.12 * valueNoise(P.xz * 4.0);
    } else if (vMaterial == MAT_FOLIAGE) {
        albedo *= 0.7 + 0.6 * valueNoise(P.xz * 1.3 + P.y * 2.1);
    } else if (vMaterial == MAT_EMISSIVE) {
        emissive = vAlbedo * 4.0;
    }

    // Fake ambient occlusion: walls get darker near the street.
    float ao = wall ? mix(0.55, 1.0, smoothstep(0.0, 4.0, P.y)) : 1.0;

    float shadow = sunShadow();
    float ndl = max(dot(N, L), 0.0);
    vec3 direct = albedo * uSunColor * uSunIntensity * ndl * shadow;

    vec3 hemi = mix(uGroundBounce, uSkyZenith * 0.6 + uSkyHorizon * 0.4, N.y * 0.5 + 0.5);
    vec3 ambient = albedo * hemi * uAmbientIntensity * ao;

    vec3 color = direct + ambient + emissive;

    if (vMaterial == MAT_INTERIOR) {
        // Indoors: lit by warm ceiling lights instead of the sun and sky.
        // (Proper indoor lights and light probes come with the new renderer.)
        float up = max(N.y, 0.0), down = max(-N.y, 0.0);
        float lightAmount = 0.75 + 0.55 * up - 0.35 * down;
        color = albedo * vec3(1.0, 0.9, 0.76) * 1.05 * lightAmount + emissive;
        color *= 0.9 + 0.15 * valueNoise(P.xz * 2.0 + P.y);
    }

    if (reflectivity > 0.0) {
        float F = fresnel(N, V, 0.04) * reflectivity;
        vec3 R = reflect(-V, N);
        vec3 refl = skyColor(R);
        // Reflections pointing down mostly see the street, not the sky.
        refl = mix(refl, uGroundBounce * 0.5, smoothstep(0.05, -0.3, R.y));
        color = mix(color, refl, clamp(F + 0.12 * reflectivity, 0.0, 1.0));
    }
    if (shininess > 0.0) {
        vec3 H = normalize(L + V);
        float spec = pow(max(dot(N, H), 0.0), shininess) * (shininess / 50.0);
        color += uSunColor * uSunIntensity * spec * shadow * fresnel(N, V, 0.08) * ndl;
    }

    // Distance haze.
    // Haze is thickest near the ground and thins out with height, so looking
    // down from high up stays clear. Integrated along the view ray.
    float dist = length(uCameraPos - P);
    float rayY = (P.y - uCameraPos.y) / max(dist, 1e-3);
    float k = uFogFalloff;
    float amount = uFogDensity * exp(-k * max(uCameraPos.y, 0.0)) * dist;
    if (abs(rayY * dist * k) > 1e-4)
        amount *= (1.0 - exp(-k * rayY * dist)) / (k * rayY * dist);
    float fog = 1.0 - exp(-amount);
    // Fade completely into the sky before the edge of what's loaded.
    if (uFogEnd > 0.0) fog = max(fog, smoothstep(uFogEnd * 0.72, uFogEnd, dist));
    color = mix(color, skyColor(-V) * 0.95, fog);

    fragColor = vec4(finalColor(color), 1.0);
}
)GLSL";

constexpr const char* kDepthVertex = R"GLSL(
layout(location = 0) in vec3 aPosition;
uniform mat4 uLightViewProj;
uniform vec3 uMeshOrigin;
uniform mat3 uMeshRotation;
void main() { gl_Position = uLightViewProj * vec4(uMeshRotation * aPosition + uMeshOrigin, 1.0); }
)GLSL";

constexpr const char* kDepthFragment = R"GLSL(
void main() {}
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
out vec4 fragColor;
void main()
{
    vec4 farPoint = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(farPoint.xyz / farPoint.w - uCameraPos);
    vec3 c = skyColor(dir);
    float s = dot(dir, normalize(uSunDir));
    c += uSunColor * uSunIntensity * 6.0 * smoothstep(0.9993, 0.9997, s); // the sun's disc
    fragColor = vec4(finalColor(c), 1.0);
}
)GLSL";

} // namespace redline::shaders
