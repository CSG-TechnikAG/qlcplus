#version 450
layout(location = 0) in vec2 vUv;
layout(set = 0, binding = 0) uniform sampler2D hdrImage;
layout(set = 0, binding = 1) uniform ToneUniforms
{
    vec4 params; // x = exposure
};
layout(set = 0, binding = 2) uniform sampler2D volumeImage;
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
    vec3 srgb = pow(mapped, vec3(1.0 / 2.2));
    outColor = vec4(srgb, hdr.a);
}
