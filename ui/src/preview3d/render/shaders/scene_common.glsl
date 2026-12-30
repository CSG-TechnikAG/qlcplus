// Q Light Controller Plus - 3D Preview
// Shared by every scene shader (raster and compute): frame data, the light
// model, ray tracing helpers, fog density and the bounce light probes.
//
// Units are metres. Light intensities already contain the 1/pi of a diffuse
// surface: reflected radiance = albedo * intensity * cos / distance^2.
//
// With P3D_RAY_QUERY the real scene is traced. Without it (GPUs without ray
// tracing hardware) the same functions use the room and the stage as boxes, so
// beams still end on the deck and on the walls.

#ifndef SCENE_COMMON_GLSL
#define SCENE_COMMON_GLSL

const float PI = 3.14159265359;

const int MAX_LIGHTS = 128;
const int MAX_SCREENS = 8;
const float LIGHT_MAP_SIZE = 128.0;

// what kind of surface a vertex belongs to
const int KIND_OBJECT = 0;
const int KIND_ENVIRONMENT = 1;   // imported room model
const int KIND_LIGHT_WALL = 2;    // invisible room wall, only shows light on it
const int KIND_MOLLETON = 3;
const int KIND_STAGE = 4;
const int KIND_ROOM_FLOOR = 5;

struct ScreenRect
{
    vec4 topLeft;   // xyz, w = u of the left edge
    vec4 right;     // xyz from left to right, w = u of the right edge
    vec4 down;      // xyz from top to bottom, w = v of the top edge
    vec4 normal;    // xyz, w = v of the bottom edge
};

layout(set = 0, binding = 0) uniform FrameUniforms
{
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    vec4 cameraPos;       // xyz, w = time in seconds
    vec4 look;            // x = ambient level, y = environment opacity, z = transparent background, w = fog gain
    vec4 counts;          // x = lights, y = screens, z = ray tracing on, w = frame number
    vec4 roomMin;         // xyz, w = fog in the room
    vec4 roomMax;         // xyz, w = density of a full density texel
    vec4 stage;           // x, y = size, z = bottom, w = there is a stage
    vec4 fog;             // x = noise scale, y = extra density that only makes beams visible, z = even haze, w = bounce light on
    vec4 viewport;        // width, height, 1/width, 1/height
    vec4 quality;         // x = shadow rays, y = occlusion rays, z = fog samples per light, w = fog steps
    vec4 background;      // rgb = colour behind the room
    ScreenRect screens[MAX_SCREENS];
} u;

struct Light
{
    vec4 origin;          // xyz, w = radius of the lens
    vec4 direction;       // xyz, w = half angle of the cone (radians)
    vec4 color;           // rgb, w = intensity
    vec4 cone;            // x = cos outer, y = cos inner, z = gobo layer or -1, w = gobo rotation
    vec4 right;           // xyz = side of the lens, w = share of the light that shows in the fog
    vec4 second;          // rgb = other half of a split colour, w = angle of the split or < -10
};

layout(set = 0, binding = 1, std430) readonly buffer LightBuffer { Light lights[]; };

#ifdef P3D_RAY_QUERY
layout(set = 0, binding = 2) uniform accelerationStructureEXT sceneTlas;
#endif

layout(set = 0, binding = 3) uniform sampler2D envTextures[8];
layout(set = 0, binding = 4, std430) readonly buffer StaticVertices { float staticVerts[]; };
layout(set = 0, binding = 5, std430) readonly buffer FixtureVertices { float fixtureVerts[]; };
// r = distance to the first surface, gba = smoke on the way to 1/3, 2/3 and all of it
layout(set = 0, binding = 6) uniform sampler2DArray lightMaps;
layout(set = 0, binding = 7) uniform sampler2DArray goboMaps;
layout(set = 0, binding = 8) uniform sampler3D densityTex;
layout(set = 0, binding = 9) uniform sampler3D noiseTex;
// spherical harmonics (constant + linear) of the bounced light, one per colour
layout(set = 0, binding = 10) uniform sampler3D probeR;
layout(set = 0, binding = 11) uniform sampler3D probeG;
layout(set = 0, binding = 12) uniform sampler3D probeB;
layout(set = 0, binding = 13) uniform sampler2D screenPicture;
// lamps that reach a cell of the room, one bit each (lightgrid.comp)
const ivec3 LIGHT_GRID = ivec3(32, 32, 16);
#ifdef LIGHT_GRID_WRITE
layout(set = 0, binding = 16, std430) writeonly buffer LightGridBuffer { uvec4 lightGrid[]; };
#else
layout(set = 0, binding = 16, std430) readonly buffer LightGridBuffer { uvec4 lightGrid[]; };
#endif

// --- small helpers -------------------------------------------------------

float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, vec3(0.0), vec3(1.0)); }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

float hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

// Interleaved gradient noise: spreads the error so that a small filter hides it.
float ign(vec2 pixel, float frameNumber)
{
    pixel += 5.588238 * mod(frameNumber, 64.0);
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

void basis(vec3 n, out vec3 t, out vec3 b)
{
    float s = n.z >= 0.0 ? 1.0 : -1.0;
    float a = -1.0 / (s + n.z);
    float c = n.x * n.y * a;
    t = vec3(1.0 + s * n.x * n.x * a, s * c, -s * n.x);
    b = vec3(c, s + n.y * n.y * a, -n.y);
}

float phaseHG(float cosTheta, float g)
{
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * PI * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5));
}

// Scattering of stage haze: droplets throw most light forward, a part spreads
// evenly, and a little comes back.
float hazePhase(float cosTheta)
{
    return 0.55 * phaseHG(cosTheta, 0.62) + 0.35 * phaseHG(cosTheta, 0.12) +
           0.10 * phaseHG(cosTheta, -0.35);
}

// --- fog -----------------------------------------------------------------

vec3 roomUvw(vec3 pos)
{
    return (pos - u.roomMin.xyz) / max(u.roomMax.xyz - u.roomMin.xyz, vec3(1e-3));
}

// Smoke without its fine structure (what the simulation delivers), 1/m.
float smokeDensity(vec3 pos)
{
    return texture(densityTex, roomUvw(pos)).r * u.roomMax.w;
}

// Density with drifting banks and wisps, 1/m. detail 0 leaves out the finest part.
float fogDensity(vec3 pos, float detail)
{
    vec3 uvw = roomUvw(pos);
    if (any(lessThan(uvw, vec3(0.0))) || any(greaterThan(uvw, vec3(1.0))))
        return 0.0;
    float time = u.cameraPos.w;
    float smoke = texture(densityTex, uvw).r * u.roomMax.w;
    float haze = u.fog.z;
    if (smoke + haze < 1e-5)
        return 0.0;

    // slow air currents bend the pattern instead of only moving it
    vec3 p = pos * u.fog.x;
    vec4 drift = texture(noiseTex, p * 0.35 + vec3(0.006, -0.004, 0.003) * time);
    vec3 warp = (drift.yzw - 0.5) * 0.55;
    vec4 banks = texture(noiseTex, p + warp + vec3(-0.011, 0.007, -0.009) * time);
    float wisps = banks.y;
    if (detail > 0.0)
    {
        vec4 fine = texture(noiseTex, p * 3.7 + warp * 2.6 + vec3(0.021, 0.017, -0.034) * time);
        wisps = mix(wisps, banks.y * 0.55 + fine.z * 0.45, detail);
    }

    // The even haze only varies softly. Smoke from a machine has edges that
    // tear into wisps where it is thin and stays closed where it is thick.
    float hazeShape = 0.25 + 1.5 * smoothstep(0.22, 0.78, banks.x * 0.65 + wisps * 0.35);
    hazeShape *= mix(1.18, 0.82, saturate(uvw.z));
    float body = saturate(smoke * 1.6);
    float torn = saturate((wisps - (0.60 - 0.50 * body)) / 0.30);
    float smokeShape = mix(torn * torn * 1.8, 0.35 + 1.3 * torn, body * body);

    // fade out at the walls, otherwise one sees the box from outside
    vec3 edge = min(pos - u.roomMin.xyz, u.roomMax.xyz - pos);
    float border = smoothstep(0.0, 0.45, min(edge.x, min(edge.y, edge.z + 0.35)));
    return (haze * hazeShape + smoke * smokeShape) * border;
}

// --- bounce light --------------------------------------------------------

vec3 bounceLight(vec3 pos, vec3 n)
{
    if (u.fog.w < 0.5)
        return vec3(0.0);
    vec3 uvw = clamp(roomUvw(pos), vec3(0.0), vec3(1.0));
    vec4 dir = vec4(1.0, n * 2.0);
    vec3 e = vec3(dot(texture(probeR, uvw), dir), dot(texture(probeG, uvw), dir),
                  dot(texture(probeB, uvw), dir));
    return max(e, vec3(0.0));
}

// the same without a direction, for the fog
vec3 bounceGlow(vec3 pos)
{
    if (u.fog.w < 0.5)
        return vec3(0.0);
    vec3 uvw = clamp(roomUvw(pos), vec3(0.0), vec3(1.0));
    return max(vec3(texture(probeR, uvw).x, texture(probeG, uvw).x, texture(probeB, uvw).x), vec3(0.0));
}

vec3 ambientLight(vec3 n)
{
    return mix(vec3(0.26, 0.28, 0.31), vec3(0.72, 0.76, 0.82), n.z * 0.5 + 0.5) * u.look.x;
}

// --- lights --------------------------------------------------------------

#ifndef LIGHT_GRID_WRITE
/** Bits of the lamps that can reach a point. Use as:
 *  for (int w = 0; w < 4; ++w) for (uint bits = lamps[w]; bits != 0u; bits &= bits - 1u) ... */
uvec4 lampsAt(vec3 pos)
{
    ivec3 cell = ivec3(floor(roomUvw(pos) * vec3(LIGHT_GRID)));
    // a point on the wall itself still belongs to the room
    cell += ivec3(equal(cell, ivec3(-1))) - ivec3(equal(cell, LIGHT_GRID));
    if (any(lessThan(cell, ivec3(0))) || any(greaterThanEqual(cell, LIGHT_GRID)))
    {
        // outside of the room: all lamps
        int count = int(u.counts.x);
        uvec4 all = uvec4(0u);
        for (int w = 0; w < 4; ++w)
            all[w] = count >= (w + 1) * 32 ? 0xFFFFFFFFu : (count > w * 32 ? (1u << (count - w * 32)) - 1u : 0u);
        return all;
    }
    return lightGrid[(cell.z * LIGHT_GRID.y + cell.y) * LIGHT_GRID.x + cell.x];
}
#endif

// Position in the light map: the angle to the axis grows evenly to the edge.
vec2 lightMapUv(Light light, vec3 dir)
{
    float c = clamp(dot(dir, light.direction.xyz), -1.0, 1.0);
    vec3 up = cross(light.direction.xyz, light.right.xyz);
    vec2 side = vec2(dot(dir, light.right.xyz), dot(dir, up));
    float len = length(side);
    float r = acos(c) / max(light.direction.w, 1e-3);
    vec2 p = len > 1e-6 ? side / len * r : vec2(0.0);
    return p * 0.5 + 0.5;
}

vec3 lightMapDirection(Light light, vec2 uv)
{
    vec2 p = uv * 2.0 - 1.0;
    float r = length(p);
    float angle = min(r, 1.45) * light.direction.w;
    vec2 side = r > 1e-6 ? p / r : vec2(1.0, 0.0);
    vec3 up = cross(light.direction.xyz, light.right.xyz);
    return normalize(light.direction.xyz * cos(angle) +
                     (light.right.xyz * side.x + up * side.y) * sin(angle));
}

// Colour and intensity in one direction: cone edge, gobo and split colour.
vec3 lightEmission(Light light, vec3 dir, float goboBlur)
{
    float c = dot(dir, light.direction.xyz);
    if (c <= light.cone.x)
        return vec3(0.0);
    float shape = smoothstep(light.cone.x, light.cone.y, c);
    vec3 color = light.color.rgb;
    bool split = light.second.w > -10.0;
    if (light.cone.z >= 0.0 || split)
    {
        vec3 up = cross(light.direction.xyz, light.right.xyz);
        vec2 p = vec2(dot(dir, light.right.xyz), dot(dir, up)) /
                 max(c * tan(light.direction.w), 1e-4);
        if (split)
        {
            float side = dot(p, vec2(cos(light.second.w), sin(light.second.w)));
            color = mix(color, light.second.rgb, smoothstep(-0.05, 0.05, side));
        }
        if (light.cone.z >= 0.0)
        {
            float s = sin(light.cone.w), k = cos(light.cone.w);
            vec2 g = vec2(p.x * k - p.y * s, p.x * s + p.y * k) * 0.98;
            shape *= textureLod(goboMaps, vec3(g * 0.5 + 0.5, light.cone.z), goboBlur).r;
        }
    }
    return color * (shape * light.color.w);
}

float lightFalloff(Light light, float dist2)
{
    return 1.0 / (dist2 + light.origin.w * light.origin.w * 4.0 + 0.02);
}

// Share of the light left after the smoke between the lens and dist.
float lightThroughSmoke(vec4 mapped, float dist)
{
    float f = saturate(dist / max(mapped.r, 1e-3)) * 3.0;
    float tau = f < 1.0 ? mix(0.0, mapped.g, f)
              : (f < 2.0 ? mix(mapped.g, mapped.b, f - 1.0) : mix(mapped.b, mapped.a, f - 2.0));
    // Droplets throw most of the light forward: a good part of what leaves the
    // straight way still arrives.
    return 0.75 * exp(-tau * 0.62) + 0.25 * exp(-tau * 0.18);
}

// Shadow and smoke from the light map, with soft texel borders.
float mappedVisibility(int index, Light light, vec3 dir, float dist, float bias)
{
    vec2 uv = lightMapUv(light, dir);
    vec2 st = uv * LIGHT_MAP_SIZE - 0.5;
    vec2 base = floor(st);
    vec2 f = st - base;
    vec4 d = textureGather(lightMaps, vec3((base + 1.0) / LIGHT_MAP_SIZE, float(index)), 0);
    vec4 lit = step(vec4(dist - bias), d); // order: (0,1) (1,1) (1,0) (0,0)
    float shadow = mix(mix(lit.w, lit.z, f.x), mix(lit.x, lit.y, f.x), f.y);
    if (shadow <= 0.0)
        return 0.0;
    return shadow * lightThroughSmoke(textureLod(lightMaps, vec3(uv, float(index)), 0.0), dist);
}

// --- tracing -------------------------------------------------------------

struct Hit
{
    bool hit;
    float t;
    vec3 pos;
    vec3 normal;
    vec3 albedo;
    vec3 emission;
    float roughness;
    float metallic;
    int kind;
};

Hit noHit()
{
    Hit h;
    h.hit = false;
    h.t = 1e9;
    h.pos = vec3(0.0);
    h.normal = vec3(0.0, 0.0, 1.0);
    h.albedo = vec3(0.0);
    h.emission = vec3(0.0);
    h.roughness = 1.0;
    h.metallic = 0.0;
    h.kind = KIND_OBJECT;
    return h;
}

vec3 stageAlbedo(vec3 pos);

// inside = true: from inside the box to its wall
bool boxHit(vec3 ro, vec3 rd, vec3 lo, vec3 hi, bool inside, out float t, out vec3 n)
{
    vec3 inv = 1.0 / mix(rd, vec3(1e-6), lessThan(abs(rd), vec3(1e-6)));
    vec3 a = (lo - ro) * inv, b = (hi - ro) * inv;
    vec3 near = min(a, b), far = max(a, b);
    float t0 = max(near.x, max(near.y, near.z));
    float t1 = min(far.x, min(far.y, far.z));
    n = vec3(0.0);
    t = inside ? t1 : t0;
    if (t1 < max(t0, 0.0) || t <= 0.0)
        return false;
    vec3 side = inside ? step(far, vec3(t1)) : step(vec3(t0), near);
    n = -sign(rd) * side;
    n = normalize(n + vec3(0.0, 0.0, 1e-6));
    return true;
}

// Without ray tracing hardware: only the room and the stage.
Hit traceBoxes(vec3 ro, vec3 rd, float tMax)
{
    Hit h = noHit();
    h.t = tMax;
    float t;
    vec3 n;
    if (u.stage.w > 0.5 &&
        boxHit(ro, rd, vec3(0.0, 0.0, u.stage.z), vec3(u.stage.xy, 0.0), false, t, n) && t < h.t)
    {
        h.hit = true;
        h.t = t;
        h.normal = n;
        h.kind = KIND_STAGE;
        h.albedo = vec3(0.19);
        h.roughness = 0.5;
    }
    if (u.roomMax.x > u.roomMin.x &&
        all(greaterThan(ro, u.roomMin.xyz - 0.01)) && all(lessThan(ro, u.roomMax.xyz + 0.01)) &&
        boxHit(ro, rd, u.roomMin.xyz, u.roomMax.xyz, true, t, n) && t < h.t)
    {
        h.hit = true;
        h.t = t;
        h.normal = n;
        h.kind = n.z > 0.5 ? KIND_ROOM_FLOOR : KIND_LIGHT_WALL;
        h.albedo = n.z > 0.5 ? vec3(0.05) : vec3(0.14);
    }
    h.pos = ro + rd * h.t;
    return h;
}

#ifdef P3D_RAY_QUERY
const int VERTEX_FLOATS = 17;

float sceneFloat(bool fixture, int index)
{
    return fixture ? fixtureVerts[index] : staticVerts[index];
}

vec3 sceneVec3(bool fixture, int vertex, int offset)
{
    int i = vertex * VERTEX_FLOATS + offset;
    return vec3(sceneFloat(fixture, i), sceneFloat(fixture, i + 1), sceneFloat(fixture, i + 2));
}
#endif

// mask 1 = stage, trusses, room; 2 = fixtures
Hit traceScene(vec3 ro, vec3 rd, float tMax, uint mask)
{
#ifdef P3D_RAY_QUERY
    if (u.counts.z > 0.5)
    {
        Hit h = noHit();
        float from = 0.0;
        bool fixture = false;
        int v = 0;
        for (int part = 0; ; ++part)
        {
            rayQueryEXT rq;
            rayQueryInitializeEXT(rq, sceneTlas, gl_RayFlagsOpaqueEXT, mask, ro, from + 0.002, rd, tMax);
            while (rayQueryProceedEXT(rq)) {}
            if (rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT)
                return h;
            fixture = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true) == 1;
            v = rayQueryGetIntersectionPrimitiveIndexEXT(rq, true) * 3;
            vec2 bc = rayQueryGetIntersectionBarycentricsEXT(rq, true);
            vec3 w = vec3(1.0 - bc.x - bc.y, bc);
            h.t = rayQueryGetIntersectionTEXT(rq, true);
            h.normal = normalize(sceneVec3(fixture, v, 3) * w.x + sceneVec3(fixture, v + 1, 3) * w.y +
                                 sceneVec3(fixture, v + 2, 3) * w.z);
            // from outside the walls of the room do not exist
            bool outside = int(sceneFloat(fixture, v * VERTEX_FLOATS + 16) + 0.5) == KIND_LIGHT_WALL &&
                           dot(h.normal, rd) > 0.0;
            if (!outside || part >= 2)
                break;
            from = h.t;
        }
        h.hit = true;
        h.pos = ro + rd * h.t;
        if (dot(h.normal, rd) > 0.0)
            h.normal = -h.normal;
        h.albedo = sceneVec3(fixture, v, 6);
        int first = v * VERTEX_FLOATS;
        float glow = sceneFloat(fixture, first + 9);
        h.metallic = sceneFloat(fixture, first + 13);
        h.roughness = sceneFloat(fixture, first + 14);
        h.kind = int(sceneFloat(fixture, first + 16) + 0.5);
        if (h.kind == KIND_STAGE)
            h.albedo = stageAlbedo(h.pos);
        if (h.kind != KIND_ENVIRONMENT && glow < 0.5)
        {
            h.emission = h.albedo * sceneFloat(fixture, first + 10);
            h.albedo = vec3(0.02);
        }
        return h;
    }
#endif
    return traceBoxes(ro, rd, tMax);
}

bool traceBlocked(vec3 ro, vec3 rd, float tMax, uint mask)
{
#ifdef P3D_RAY_QUERY
    if (u.counts.z > 0.5)
    {
        rayQueryEXT rq;
        rayQueryInitializeEXT(rq, sceneTlas, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT,
                              mask, ro, 0.002, rd, max(tMax, 0.0));
        while (rayQueryProceedEXT(rq)) {}
        return rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT;
    }
#endif
    return false;
}

// Distance to a lamp as far as it lies in the room: its walls do not stand in
// the way of a lamp outside.
float insideRoom(vec3 ro, vec3 rd, float len)
{
    vec3 inv = 1.0 / mix(rd, vec3(1e-6), lessThan(abs(rd), vec3(1e-6)));
    vec3 far = max((u.roomMin.xyz - ro) * inv, (u.roomMax.xyz - ro) * inv);
    float leave = min(far.x, min(far.y, far.z));
    return leave > 0.0 ? min(len, leave) : len;
}

// The displays are not in the ray tracing structure: there are only a few.
bool traceScreens(vec3 ro, vec3 rd, inout float tMax, float blur, out vec3 radiance)
{
    bool found = false;
    radiance = vec3(0.0);
    int count = int(u.counts.y);
    for (int i = 0; i < count; ++i)
    {
        ScreenRect s = u.screens[i];
        float d = dot(rd, s.normal.xyz);
        if (abs(d) < 1e-5)
            continue;
        float t = dot(s.topLeft.xyz - ro, s.normal.xyz) / d;
        if (t <= 0.01 || t >= tMax)
            continue;
        vec3 q = ro + rd * t - s.topLeft.xyz;
        float a = dot(q, s.right.xyz) / dot(s.right.xyz, s.right.xyz);
        float b = dot(q, s.down.xyz) / dot(s.down.xyz, s.down.xyz);
        if (a < 0.0 || a > 1.0 || b < 0.0 || b > 1.0)
            continue;
        tMax = t;
        found = true;
        radiance = d < 0.0 ? textureLod(screenPicture, vec2(mix(s.topLeft.w, s.right.w, a),
                                                            mix(s.down.w, s.normal.w, b)), blur).rgb
                           : vec3(0.004);
    }
    return found;
}

// --- surfaces ------------------------------------------------------------

float tileNoise(vec2 p)
{
    return textureLod(noiseTex, vec3(p, 0.37), 0.0).x;
}

// Grey stage decks of 2 x 1 m with fine joints and worn, slightly uneven paint.
vec3 stageAlbedo(vec3 pos)
{
    vec2 cell = pos.xy / vec2(2.0, 1.0);
    vec2 inCell = fract(cell);
    vec2 toEdge = min(inCell, 1.0 - inCell) * vec2(2.0, 1.0);
    float joint = smoothstep(0.003, 0.010, min(toEdge.x, toEdge.y));
    float plate = hash13(vec3(floor(cell), 3.0));
    float wear = tileNoise(pos.xy * 0.13) * 0.5 + tileNoise(pos.xy * 0.47) * 0.5;
    float grey = 0.19 * (0.90 + 0.20 * plate) * (0.78 + 0.44 * wear);
    return vec3(grey, grey * 1.005, grey * 1.02) * mix(0.28, 1.0, joint);
}

float stageRoughness(vec3 pos)
{
    return clamp(0.34 + 0.30 * tileNoise(pos.xy * 0.21 + 0.4), 0.25, 0.75);
}

float ggxD(float ndh, float a)
{
    float a2 = a * a;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(d * d, 1e-6); // the pi is part of the light intensity
}

float ggxV(float ndl, float ndv, float a)
{
    float k = a * 0.5;
    return 0.25 / ((ndl * (1.0 - k) + k) * (ndv * (1.0 - k) + k));
}

#ifndef LIGHT_GRID_WRITE
// Direct and bounced light on something a ray has hit. Shadows come from the
// light maps, so this costs no further rays.
vec3 shadeHit(Hit h, vec3 rd)
{
    vec3 result = h.emission;
    if (h.kind != KIND_LIGHT_WALL)
        result += h.albedo * ambientLight(h.normal) * 0.7;
    vec3 sum = bounceLight(h.pos + h.normal * 0.1, h.normal);
    uvec4 lamps = lampsAt(h.pos);
    for (int w = 0; w < 4; ++w)
    for (uint bits = lamps[w]; bits != 0u; bits &= bits - 1u)
    {
        int i = w * 32 + findLSB(bits);
        Light light = lights[i];
        vec3 toLight = light.origin.xyz - h.pos;
        float d2 = dot(toLight, toLight);
        float dist = sqrt(d2);
        vec3 L = toLight / max(dist, 1e-4);
        float ndl = dot(h.normal, L);
        if (ndl <= 0.0 || dot(-L, light.direction.xyz) <= light.cone.x)
            continue;
        vec3 e = lightEmission(light, -L, 2.0) * (lightFalloff(light, d2) * ndl);
        if (luminance(e) < 1e-4)
            continue;
        sum += e * mappedVisibility(i, light, -L, dist, 0.06 + 0.02 * dist);
    }
    return result + h.albedo * sum;
}

#endif

#endif
