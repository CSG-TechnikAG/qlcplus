#version 460
#extension GL_GOOGLE_include_directive : require
#ifdef P3D_RAY_QUERY
#extension GL_EXT_ray_query : require
#endif
// Surfaces: direct light with real shadows, bounced light, reflections and the
// ambient light of the room.
#include "scene_common.glsl"

layout(location = 0) centroid in vec3 vWorldPos;
layout(location = 1) centroid in vec3 vNormal;
layout(location = 2) in vec4 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 4) in vec4 vMaterial;   // texture or -1, metallic, roughness, alpha
layout(location = 5) in float vEnvMask;

layout(set = 0, binding = 14) uniform sampler2D rtLight;   // reflection, occlusion
layout(set = 0, binding = 15) uniform sampler2D rtGuide;   // normal, distance

layout(location = 0) out vec4 outColor;   // premultiplied

struct Surface
{
    vec3 pos;
    vec3 n;
    vec3 v;
    vec3 albedo;
    float metallic;
    float roughness;
    int kind;
    float dist;
};

// Shadow of one lamp. The light map tells at once whether a point is fully lit
// or fully dark. Only at the edge of a shadow rays are sent to different points
// of the lens, which gives the soft border that a real lens has.
// Rays a pixel may still send. Where very many shadows meet the light maps do.
int rayBudget = 0;

float lampVisibility(int index, Light light, Surface s, vec3 L, float dist, float ndl, float strength)
{
    float texel = dist * 2.0 * light.direction.w / LIGHT_MAP_SIZE;
    float bias = 0.03 + min(1.6 * texel / max(ndl, 0.12), 0.35);
    vec2 uv = lightMapUv(light, -L);
    float lit = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        vec2 o = (vec2(i & 1, i >> 1) * 2.0 - 1.0) * (1.25 / LIGHT_MAP_SIZE);
        lit += dot(step(vec4(dist - bias), textureGather(lightMaps, vec3(uv + o, float(index)), 0)), vec4(0.0625));
    }
    if (lit <= 0.0)
        return 0.0;
#ifdef P3D_RAY_QUERY
    int rays = int(u.quality.x);
    if (u.counts.z > 0.5 && rays > 0 && lit < 0.999 && strength > 0.004 && rayBudget >= rays)
    {
        rayBudget -= rays;
        vec3 up = cross(light.direction.xyz, light.right.xyz);
        vec3 from = s.pos + s.n * (0.004 + 0.0008 * s.dist);
        float turn = ign(gl_FragCoord.xy + float(index) * 7.3, u.counts.w);
        lit = 0.0;
        for (int i = 0; i < rays; ++i)
        {
            float a = (turn + float(i) * 0.61803399) * 2.0 * PI;
            float r = sqrt((float(i) + 0.5) / float(rays)) * light.origin.w;
            vec3 to = light.origin.xyz + (light.right.xyz * cos(a) + up * sin(a)) * r - from;
            float len = length(to);
            lit += traceBlocked(from, to / len, insideRoom(from, to / len, len) - 0.03, 0x01u) ? 0.0 : 1.0;
        }
        lit /= float(rays);
    }
#endif
    return lit * lightThroughSmoke(textureLod(lightMaps, vec3(uv, float(index)), 0.0), dist);
}

vec3 directLight(Surface s)
{
    vec3 diffuse = vec3(0.0), gloss = vec3(0.0);
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
    float a = max(s.roughness * s.roughness, 0.02);
    float ndv = max(dot(s.n, s.v), 1e-3);
    rayBudget = int(u.quality.x) * 5;
    uvec4 lamps = lampsAt(s.pos);
    for (int w = 0; w < 4; ++w)
    for (uint bits = lamps[w]; bits != 0u; bits &= bits - 1u)
    {
        int i = w * 32 + findLSB(bits);
        Light light = lights[i];
        vec3 toLight = light.origin.xyz - s.pos;
        float d2 = dot(toLight, toLight);
        float dist = sqrt(d2);
        vec3 L = toLight / max(dist, 1e-4);
        float ndl = dot(s.n, L);
        // cloth also lets some light through and catches it in its fibres
        float wrap = s.kind == KIND_MOLLETON ? 0.25 : 0.0;
        float facing = saturate((ndl + wrap) / (1.0 + wrap));
        if (facing <= 0.0 || dot(-L, light.direction.xyz) <= light.cone.x)
            continue;
        vec3 e = lightEmission(light, -L, 0.0) * lightFalloff(light, d2);
        if (max(e.r, max(e.g, e.b)) * facing < 2e-4)
            continue;
        e *= lampVisibility(i, light, s, L, dist, max(ndl, 0.0), max(e.r, max(e.g, e.b)) * facing);
        diffuse += e * facing;
        if (ndl > 0.0 && s.roughness < 0.95)
        {
            vec3 h = normalize(L + s.v);
            vec3 f = f0 + (1.0 - f0) * pow(1.0 - max(dot(h, s.v), 0.0), 5.0);
            // the lens has a size: it widens the highlight
            float wide = clamp(a + light.origin.w / (3.0 * dist), a, 1.0);
            float d = ggxD(max(dot(s.n, h), 0.0), wide) * (a * a) / (wide * wide);
            gloss += e * ndl * f * (min(d, 400.0) * ggxV(ndl, ndv, a));
        }
    }
    return s.albedo * (1.0 - 0.85 * s.metallic) * diffuse + gloss;
}

// Reflection and occlusion were traced for fewer pixels: take the values that
// belong to this surface. The weight tells how well they fit.
vec4 tracedLight(Surface s, out float fit)
{
    fit = 0.0;
#ifdef P3D_RAY_QUERY
    if (u.counts.z > 0.5)
    {
        vec2 size = vec2(textureSize(rtGuide, 0));
        vec2 st = gl_FragCoord.xy * 0.5 - 0.5;
        vec2 base = floor(st), f = st - base;
        vec4 sum = vec4(0.0);
        for (int i = 0; i < 4; ++i)
        {
            vec2 o = vec2(i & 1, i >> 1);
            ivec2 q = clamp(ivec2(base + o), ivec2(0), ivec2(size) - 1);
            vec4 g = texelFetch(rtGuide, q, 0);
            vec2 w2 = mix(1.0 - f, f, o);
            float w = (w2.x * w2.y + 0.01) * pow(max(dot(g.xyz, s.n), 0.0), 8.0) *
                      exp(-abs(g.w - s.dist) / (0.02 * s.dist + 0.02));
            sum += texelFetch(rtLight, q, 0) * w;
            fit += w;
        }
        vec4 result = fit > 1e-4 ? sum / fit : vec4(0.0, 0.0, 0.0, 1.0);
        fit = saturate(fit * 4.0);
        return result;
    }
#endif
    return vec4(0.0, 0.0, 0.0, 1.0);
}

void main()
{
    int kind = int(vEnvMask + 0.5);
    vec4 base = vColor;
    float alpha = vColor.a;
    int texIndex = int(vMaterial.x + 0.5);
    if (vMaterial.x > -0.5 && texIndex < 8)
    {
        vec4 texel = texture(envTextures[texIndex], vUv);
        base.rgb *= texel.rgb;
        alpha *= texel.a;
    }
    if (vMaterial.w > 0.001 && alpha < vMaterial.w)
        discard;

    bool roomPart = kind == KIND_ENVIRONMENT || kind == KIND_LIGHT_WALL || kind == KIND_ROOM_FLOOR;
    float opacity = roomPart ? saturate(u.look.y) : 1.0;
    if (roomPart && opacity <= 0.001)
        discard;

    Surface s;
    s.pos = vWorldPos;
    s.v = u.cameraPos.xyz - vWorldPos;
    s.dist = length(s.v);
    s.v /= max(s.dist, 1e-4);
    s.n = normalize(vNormal);
    if (dot(s.n, s.v) < 0.0)
        s.n = -s.n;
    s.kind = kind;
    s.albedo = base.rgb;
    s.metallic = vMaterial.y;
    s.roughness = vMaterial.z > 0.0 ? vMaterial.z : 0.6;

    // A lens or an LED that is on: much brighter when one looks into it.
    if (kind != KIND_ENVIRONMENT && vColor.a < 0.5)
    {
        float into = pow(max(dot(normalize(vNormal), s.v), 0.0), 3.0);
        outColor = vec4(base.rgb * vUv.x * mix(0.35, 1.0, into), 1.0);
        return;
    }

    if (kind == KIND_STAGE)
    {
        s.albedo = stageAlbedo(vWorldPos);
        s.roughness = stageRoughness(vWorldPos);
    }
    else if (kind == KIND_ROOM_FLOOR)
    {
        s.albedo *= 0.8 + 0.4 * tileNoise(vWorldPos.xy * 0.11);
        s.roughness = clamp(0.42 + 0.25 * tileNoise(vWorldPos.xy * 0.19), 0.3, 0.8);
    }
    else if (kind == KIND_MOLLETON || kind == KIND_LIGHT_WALL)
        s.roughness = 1.0;

    float fit;
    vec4 traced = tracedLight(s, fit);
    float open = mix(1.0, traced.a, fit);
    vec3 bounced = bounceLight(vWorldPos + s.n * 0.12, s.n);
    // The invisible walls of the room only show the light that lamps throw on them.
    vec3 around = kind == KIND_LIGHT_WALL ? vec3(0.0) : ambientLight(s.n);
    if (kind == KIND_LIGHT_WALL)
        bounced *= 0.35;
    vec3 color = directLight(s);
    color += s.albedo * (1.0 - 0.6 * s.metallic) * (around + bounced) * open;

    if (kind != KIND_LIGHT_WALL && kind != KIND_MOLLETON)
    {
        vec3 r = reflect(-s.v, s.n);
        vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
        vec3 f = f0 + (max(vec3(1.0 - s.roughness), f0) - f0) * pow(1.0 - max(dot(s.n, s.v), 0.14), 5.0);
        vec3 soft = (bounceLight(vWorldPos + r * 0.4, r) + ambientLight(r) * 0.8) * open;
        float sharp = fit * (1.0 - smoothstep(0.55, 0.8, s.roughness));
        color += f * mix(soft, traced.rgb, sharp);
    }
    else if (kind == KIND_MOLLETON)
    {
        // Black stage cloth: a faint shine of its fibres keeps the folds visible.
        float rim = pow(1.0 - saturate(dot(s.n, s.v)), 3.0);
        color += (bounced + around * 0.6 + 0.0010) * (0.004 + 0.012 * rim);
    }

    color = max(color, vec3(0.0));
    if (kind == KIND_LIGHT_WALL)
    {
        // Light on an invisible wall: it adds to what is there, also to the real
        // room behind it in passthrough.
        outColor = vec4(color * opacity + u.background.rgb, u.look.z > 0.5 ? 0.0 : 1.0);
        return;
    }
    float cover = opacity;
    if (vMaterial.w < -0.5)
        cover *= saturate(alpha);
    outColor = vec4(color * cover, cover);
}
