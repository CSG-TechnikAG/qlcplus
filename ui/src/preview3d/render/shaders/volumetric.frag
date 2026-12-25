#version 450

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D depthTex;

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

layout(set = 0, binding = 2) uniform VolumeUniforms
{
    mat4 invViewProj;
    vec4 cameraPos;   // xyz = eye, w = time
    vec4 roomMin;     // xyz, w = active
    vec4 roomMax;     // xyz, w = density max
    vec4 params;      // x = steps, y = ambient, z = phase g, w = light count
    vec4 grid;        // xyz = grid dims, w = noise scale
} u;

layout(set = 0, binding = 3) uniform sampler3D densityTex;
layout(set = 0, binding = 4) uniform sampler3D noiseTex;

float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float phaseHG(float cosTheta, float g)
{
    float g2 = g * g;
    float denom = pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5);
    return (1.0 - g2) / (12.5663706 * denom);
}

void main()
{
    if (u.roomMin.w < 0.5)
    {
        outColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec3 ro = u.cameraPos.xyz;
    vec2 ndc = vUv * 2.0 - 1.0;
    vec4 farH = u.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 rd = normalize(farH.xyz / farH.w - ro);

    float sceneDist = 1000.0;
    float depth = texture(depthTex, vUv).r;
    if (depth < 0.9999)
    {
        vec4 hitH = u.invViewProj * vec4(ndc, depth, 1.0);
        sceneDist = length(hitH.xyz / hitH.w - ro);
    }

    vec3 rmin = u.roomMin.xyz;
    vec3 rmax = u.roomMax.xyz;
    vec3 safeRd = vec3(abs(rd.x) < 1e-6 ? (rd.x < 0.0 ? -1e-6 : 1e-6) : rd.x,
                       abs(rd.y) < 1e-6 ? (rd.y < 0.0 ? -1e-6 : 1e-6) : rd.y,
                       abs(rd.z) < 1e-6 ? (rd.z < 0.0 ? -1e-6 : 1e-6) : rd.z);
    vec3 inv = 1.0 / safeRd;
    vec3 ta = (rmin - ro) * inv;
    vec3 tb = (rmax - ro) * inv;
    vec3 tlo = min(ta, tb);
    vec3 thi = max(ta, tb);
    float tEnter = max(max(tlo.x, tlo.y), max(tlo.z, 0.05));
    float tExit = min(min(thi.x, thi.y), min(thi.z, min(sceneDist, 80.0)));
    if (tExit <= tEnter)
    {
        outColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    int steps = clamp(int(u.params.x), 8, 64);
    float dt = (tExit - tEnter) / float(steps);
    float jitter = hash12(gl_FragCoord.xy);
    float transmittance = 1.0;
    vec3 inscatter = vec3(0.0);
    float densityMax = u.roomMax.w;
    vec3 roomSize = max(rmax - rmin, vec3(1e-4));
    float time = u.cameraPos.w;
    uint lightCount = uint(clamp(u.params.w, 0.0, 32.0));
    float g = u.params.z;
    float ambientLevel = u.params.y;

    for (int i = 0; i < steps; ++i)
    {
        float t = tEnter + (float(i) + jitter) * dt;
        vec3 pos = ro + rd * t;
        vec3 uvw = (pos - rmin) / roomSize;
        float density = texture(densityTex, uvw).r * densityMax;
        if (density > 0.0002)
        {
            vec3 nuv = pos * u.grid.w;
            nuv += vec3(time * 0.035, time * 0.015, time * 0.025);
            float n1 = texture(noiseTex, nuv).r;
            float n2 = texture(noiseTex, nuv * 2.63 +
                               vec3(-time * 0.04, time * 0.03, time * 0.02)).r;
            float wisp = mix(0.55, 1.55, clamp(0.65 * n1 + 0.35 * n2, 0.0, 1.0));
            density *= wisp;
            float sigmaS = density * 0.92;

            // Local smoke thickness drives both the extinction and how
            // strongly the coloured in-scatter/beam core shows up.
            float densityResponse = 1.0 - exp(-max(density, 0.0) * 1.7);
            vec3 directLight = vec3(0.0);
            vec3 beamHighlight = vec3(0.0);
            vec3 multiLight = vec3(0.0);
            for (uint li = 0u; li < lightCount; ++li)
            {
                Light light = lights[li];
                vec3 toLight = light.origin.xyz - pos;
                float d2 = dot(toLight, toLight);
                if (d2 < 1e-4)
                    continue;
                float dist = sqrt(d2);
                vec3 L = toLight / dist;
                float cone = 1.0;
                float broadCone = 1.0;
                if (light.origin.w < 0.5)
                {
                    float cosAngle = dot(-L, normalize(light.direction.xyz));
                    cone = smoothstep(light.params.x, light.params.y, cosAngle);
                    // Narrowed multiple-scattering halo around each beam.
                    broadCone = smoothstep(-0.35, 0.65, cosAngle);
                }
                float range = max(light.direction.w, 0.01);
                float atten = 1.0 / (1.0 + d2 / (range * range));
                float cosTheta = clamp(dot(L, rd), -1.0, 1.0);
                // Dual-lobe phase function: strong forward Mie scattering
                // plus a broad lobe for multiple scattering in dense haze.
                float phase = mix(phaseHG(cosTheta, g),
                                  phaseHG(cosTheta, g * 0.22), 0.28);
                vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w;
                vec3 scattered = radiance * (atten * phase);
                if (cone > 0.0)
                {
                    directLight += scattered * cone;
                    // Explicit bright beam core/outline, strongest in thick
                    // smoke and tinted/scaled by the fixture's output color.
                    beamHighlight += scattered * pow(cone, 3.0) *
                            (0.45 + 0.75 * densityResponse);
                }
                multiLight += radiance * atten *
                        (0.15 + 0.85 * broadCone) * 0.040 *
                        (0.55 + 0.65 * densityResponse);
            }

            vec3 ambientScatter = vec3(0.16, 0.18, 0.22) * ambientLevel;
            vec3 lightSum = directLight + beamHighlight * 0.55 + multiLight;
            vec3 source = lightSum * sigmaS * 8.0 + ambientScatter * sigmaS * 0.80;
            inscatter += transmittance * source * dt;
            transmittance *= exp(-density * dt);
            if (transmittance < 0.02)
                break;
        }
    }
    outColor = vec4(inscatter, transmittance);
}
