#version 460
#ifdef P3D_RAY_QUERY
#extension GL_EXT_ray_query : require
#endif

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vColor;
layout(location = 3) in vec2 vUv;
layout(location = 4) in vec4 vMaterial;
layout(location = 5) in float vEnvMask;

layout(set = 0, binding = 0) uniform Uniforms
{
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 params;
};

struct Light
{
    vec4 origin;
    vec4 direction;
    vec4 colorIntensity;
    vec4 params;
};

layout(set = 0, binding = 1, std430) readonly buffer LightBuffer
{
    Light lights[];
};

#ifdef P3D_RAY_QUERY
layout(set = 0, binding = 2) uniform accelerationStructureEXT sceneTlas;
#endif

layout(set = 0, binding = 3) uniform sampler2D envTextures[8];

layout(location = 0) out vec4 outColor;

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float shadowVisibility(vec3 pos, vec3 normal, vec3 lightPos, float enabled)
{
#ifdef P3D_RAY_QUERY
    if (enabled > 0.5)
    {
        vec3 toLight = lightPos - pos;
        float dist = length(toLight);
        vec3 dir = toLight / max(dist, 1e-5);
        vec3 origin = pos + normal * 0.012 + dir * 0.004;
        rayQueryEXT rq;
        // Static scene casts shadows; fixture geometry is excluded because
        // emitters sit inside/near their own lens and would self-shadow.
        rayQueryInitializeEXT(rq, sceneTlas,
                              gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, 0x01,
                              origin, 0.002, dir, max(dist - 0.02, 0.0));
        while (rayQueryProceedEXT(rq)) {}
        if (rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT)
            return 0.0;
    }
#else
    float unusedEnabled = enabled;
#endif
    return 1.0;
}

float ambientOcclusion(vec3 pos, vec3 normal, vec2 fragCoord)
{
#ifdef P3D_RAY_QUERY
    float occ = 0.0;
    const int samples = 4;
    float jitter = hash12(fragCoord) * 6.2831853;
    vec3 tangent = normalize(abs(normal.z) < 0.9 ? cross(normal, vec3(0, 0, 1))
                                                 : cross(normal, vec3(1, 0, 0)));
    vec3 bitangent = cross(normal, tangent);
    for (int i = 0; i < samples; ++i)
    {
        float a = jitter + 1.5707963 * float(i);
        float r = 0.35 + 0.65 * hash12(fragCoord + vec2(float(i), 1.7));
        vec3 dir = normalize(tangent * cos(a) * r + bitangent * sin(a) * r +
                             normal * (0.35 + 0.65 * hash12(fragCoord + vec2(3.1, float(i)))));
        rayQueryEXT rq;
        rayQueryInitializeEXT(rq, sceneTlas,
                              gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, 0xFF,
                              pos + normal * 0.012, 0.002, dir, 1.25);
        while (rayQueryProceedEXT(rq)) {}
        if (rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT)
            occ += 1.0;
    }
    return clamp(1.0 - occ / float(samples), 0.15, 1.0);
#else
    float unusedAo = pos.x + normal.x + fragCoord.x;
    return 1.0;
#endif
}

vec3 shade(vec3 pos, vec3 normal, vec3 albedo, vec3 viewDir, vec2 fragCoord,
           float metallic, float roughness, bool legacySpecular, float envOpacity,
           bool lightOnlyWall, bool doubleSided, float wallEmission)
{
    vec3 N = normalize(normal);
    if (doubleSided && dot(N, viewDir) < 0.0)
        N = -N;
    vec3 result = vec3(0.0);
    float ambientLevel = ambient.x;
    if (!lightOnlyWall)
    {
        float ao = ambientOcclusion(pos, N, fragCoord);
        vec3 hemi = mix(vec3(0.12, 0.13, 0.15), vec3(0.35, 0.38, 0.42),
                        N.z * 0.5 + 0.5);
        result += albedo * hemi * ambientLevel * ao * envOpacity;
    }

    uint count = uint(params.y);
    for (uint i = 0u; i < count && i < 128u; ++i)
    {
        Light light = lights[i];
        vec3 toLight = light.origin.xyz - pos;
        float dist = length(toLight);
        if (dist < 1e-4)
            continue;
        vec3 L = toLight / dist;
        float ndl = max(dot(N, L), 0.0);
        if (ndl <= 0.0)
            continue;

        float kind = light.origin.w;
        float cone = 1.0;
        if (kind < 0.5)
        {
            float cosOuter = light.params.x;
            float cosInner = light.params.y;
            float cosAngle = dot(-L, normalize(light.direction.xyz));
            cone = smoothstep(cosOuter, cosInner, cosAngle);
        }
        if (cone <= 0.0)
            continue;

        float range = max(light.direction.w, 0.01);
        float atten = 1.0 / (1.0 + (dist * dist) / (range * range));
        float peak = max(light.colorIntensity.r, max(light.colorIntensity.g,
                                                      light.colorIntensity.b));
        float contribution = peak * light.colorIntensity.w * ndl * cone * atten;
        float shadow = shadowVisibility(pos, N, light.origin.xyz,
                                        (light.params.w > 0.5 && contribution > 0.002) ? 1.0 : 0.0);
        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w;
        vec3 H = normalize(L + viewDir);
        float spec;
        vec3 diffAlbedo = albedo;
        if (legacySpecular)
        {
            spec = pow(max(dot(N, H), 0.0), 48.0) * 0.25;
        }
        else
        {
            float r = clamp(roughness, 0.04, 1.0);
            float shininess = mix(256.0, 8.0, r);
            spec = pow(max(dot(N, H), 0.0), shininess) * mix(0.04, 0.9, metallic);
            diffAlbedo = albedo * (1.0 - 0.65 * metallic);
        }
        result += (diffAlbedo * ndl + vec3(spec)) * radiance * cone * atten * shadow;
        if (wallEmission > 0.0)
        {
            // A beam reaching a wall also produces a localized emission spot
            // on the wall surface (grazing beams keep a soft spill).
            float spill = wallEmission * (0.22 + 0.78 * ndl);
            result += vec3(spill) * radiance * cone * atten * shadow;
        }
    }

#ifdef P3D_RAY_QUERY
    if (!lightOnlyWall && params.w > 0.5 && ambientLevel > 0.001)
    {
        vec3 R = reflect(-viewDir, N);
        rayQueryEXT rq;
        rayQueryInitializeEXT(rq, sceneTlas,
                              gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, 0xFF,
                              pos + N * 0.015, 0.002, R, 12.0);
        while (rayQueryProceedEXT(rq)) {}
        float fresnel = pow(1.0 - max(dot(N, viewDir), 0.0), 5.0);
        vec3 sky = mix(vec3(0.015, 0.02, 0.03), vec3(0.10, 0.13, 0.18), R.z * 0.5 + 0.5);
        if (rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT)
            result += sky * (0.03 + 0.25 * fresnel) * (1.0 - albedo * 0.5) * ambientLevel * 2.0 * envOpacity;
    }
#endif
    return result;
}

void main()
{
    vec3 N = normalize(vNormal);
    vec3 V = normalize(cameraPos.xyz - vWorldPos);
    vec4 base = vColor;
    float alpha = vColor.a;
    int texIndex = int(vMaterial.x + 0.5);
    if (texIndex >= 0 && texIndex < 8)
    {
        vec4 texel = texture(envTextures[texIndex], vUv);
        base.rgb *= texel.rgb;
        alpha = vColor.a * texel.a;
    }
    bool emissive = (vMaterial.x < -0.5 && vColor.a < 0.5);
    bool blended = (vMaterial.w < -0.5);
    if (vMaterial.w > 0.001 && alpha < vMaterial.w)
        discard;

    vec3 albedo = base.rgb;
    bool legacySpecular = (vMaterial.x < -0.5);
    bool isMolleton = (vEnvMask > 2.5);
    bool isEnvironment = (vEnvMask > 0.5 && vEnvMask < 2.5);
    bool lightOnlyWall = (vEnvMask > 1.5 && vEnvMask < 2.5);
    float envOpacity = isEnvironment ? clamp(params.z, 0.0, 1.0) : 1.0;
    if (isEnvironment && envOpacity <= 0.001)
        discard;
    float wallEmission = lightOnlyWall ? 0.28 : (isMolleton ? 0.55 : 0.0);
    vec3 color = shade(vWorldPos, N, albedo, V, gl_FragCoord.xy,
                       vMaterial.y, vMaterial.z, legacySpecular, envOpacity,
                       lightOnlyWall, isMolleton, wallEmission);
    if (lightOnlyWall && max(color.r, max(color.g, color.b)) < 0.0005)
        discard;
    if (isMolleton)
    {
        // Black stage molleton stays almost black even in ambient light; only
        // a faint velvet sheen keeps its folds readable in darkness.
        vec3 clothN = dot(N, V) < 0.0 ? -N : N;
        float fold = 0.5 + 0.5 * clamp(dot(clothN, normalize(vec3(0.35, 0.25, 0.9))),
                                       -1.0, 1.0);
        float sheen = pow(1.0 - clamp(dot(clothN, V), 0.0, 1.0), 3.0);
        color += vec3(0.0012, 0.0013, 0.0016) * (0.4 + 0.6 * fold) +
                 vec3(0.0010, 0.0011, 0.0013) * sheen;
    }
    if (emissive)
        color = albedo * 1.5;
    float outAlpha = blended ? clamp(alpha * envOpacity, 0.0, 1.0)
                             : (isEnvironment ? envOpacity : 1.0);
    outColor = vec4(max(color, vec3(0.0)), outAlpha);
}
