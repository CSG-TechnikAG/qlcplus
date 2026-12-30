#version 450
layout(location = 0) in vec2 vUv;
layout(set = 0, binding = 0) uniform sampler2D hdrImage;
layout(set = 0, binding = 1) uniform ToneUniforms
{
    vec4 params;    // x = exposure, y = encode sRGB, z = vignette strength
    vec4 vignette;  // x = width / max(w,h), y = height / max(w,h)
};
layout(set = 0, binding = 2) uniform sampler2D volumeImage;
layout(set = 0, binding = 3) uniform sampler2D overlayImage;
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

void main()
{
    vec4 hdr = texture(hdrImage, vUv);
    vec4 volume = texture(volumeImage, vUv);
    vec3 composed = hdr.rgb * volume.a + volume.rgb;
    vec3 mapped = aces(composed * params.x);
    vec3 color = params.y > 0.5 ? pow(mapped, vec3(1.0 / 2.2)) : mapped;
    float outAlpha = hdr.a;

    // Comfort vignette (matches the 2D overlay gradient: radius 0.72 of max(w,h),
    // fully transparent below 0.55, up to 220/255 darkening at the edge).
    if (params.z > 0.0001)
    {
        float r = length((vUv - vec2(0.5)) * vignette.xy) / 0.72;
        float va = clamp((r - 0.55) / 0.45, 0.0, 1.0) * params.z * (220.0 / 255.0);
        color *= 1.0 - va;
        outAlpha = outAlpha + va * (1.0 - outAlpha);
    }

    // The VR overlay is painted premultiplied onto a transparent image.
    vec4 over = texture(overlayImage, vUv);
    float oa = clamp(over.a, 0.0, 1.0);
    color = color * (1.0 - oa) + over.rgb;
    outAlpha = outAlpha + oa * (1.0 - outAlpha);
    outColor = vec4(clamp(color, 0.0, 1.0), clamp(outAlpha, 0.0, 1.0));
}
