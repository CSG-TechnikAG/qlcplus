#version 460
layout(location = 0) in vec2 vUv;
layout(set = 0, binding = 0) uniform sampler2D sceneImage;   // scene with fog, premultiplied
layout(set = 0, binding = 1) uniform ToneUniforms
{
    vec4 params;    // x = exposure, y = encode sRGB, z = vignette strength, w = glare
    vec4 vignette;  // x = width / max(w,h), y = height / max(w,h), w = frame number
};
layout(set = 0, binding = 2) uniform sampler2D bloomImage;
layout(set = 0, binding = 3) uniform sampler2D uiImage;      // panels, hands, controllers, premultiplied
layout(location = 0) out vec4 outColor;

vec3 aces(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float noise(vec2 pixel)
{
    return fract(52.9829189 * fract(dot(pixel + 5.588238 * mod(vignette.w, 64.0), vec2(0.06711056, 0.00583715))));
}

void main()
{
    vec4 scene = texture(sceneImage, vUv);
    vec3 light = scene.rgb + texture(bloomImage, vUv).rgb * params.w;
    light *= params.x;
    // Very bright coloured light loses its colour, as on film and in the eye.
    float peak = max(light.r, max(light.g, light.b));
    float white = smoothstep(5.0, 40.0, peak) * 0.4;
    light = mix(light, vec3(dot(light, vec3(0.2126, 0.7152, 0.0722)) + peak * 0.25), white);
    vec3 mapped = aces(light);
    float alpha = scene.a;

    if (params.z > 0.0001)
    {
        // comfort vignette
        float r = length((vUv - vec2(0.5)) * vignette.xy) / 0.72;
        float va = clamp((r - 0.55) / 0.45, 0.0, 1.0) * params.z * (220.0 / 255.0);
        mapped *= 1.0 - va;
        alpha = alpha + va * (1.0 - alpha);
    }

    // panels and hands have their own brightness and do not get tone mapped
    vec4 ui = texture(uiImage, vUv);
    mapped = mapped * (1.0 - ui.a) + ui.rgb;
    alpha = alpha + ui.a * (1.0 - alpha);

    vec3 color = params.y > 0.5 ? pow(max(mapped, vec3(0.0)), vec3(1.0 / 2.2)) : mapped;
    // Fog has very smooth gradients: a little noise hides the steps of 8 bit.
    float grain = (noise(gl_FragCoord.xy) - 0.5) / 255.0;
    if (max(color.r, max(color.g, color.b)) > 0.004)
        color += params.y > 0.5 ? vec3(grain) : grain * (0.15 + 2.2 * pow(color, vec3(0.55)));
    outColor = vec4(clamp(color, 0.0, 1.0), clamp(alpha, 0.0, 1.0));
}
