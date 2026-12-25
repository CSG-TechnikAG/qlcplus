#version 450
// A display with the picture of the visuals. It is a light of its own: the
// lamps do not change it.
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 3) in vec2 vUv;

layout(set = 0, binding = 0) uniform Uniforms
{
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 params;    // x = exposure of the tone mapping
};
layout(set = 0, binding = 3) uniform sampler2D pictures[8];

layout(location = 0) out vec4 outColor;

// Opposite of aces() in tonemap.frag: the picture keeps its colours
vec3 beforeToneMapping(vec3 y)
{
    y = clamp(y, 0.0, 1.0);
    vec3 a = 2.51 - 2.43 * y;
    vec3 b = 0.59 * y - 0.03;
    return (b + sqrt(b * b + 0.56 * a * y)) / (2.0 * a);
}

void main()
{
    // its back is dark
    bool front = dot(vNormal, cameraPos.xyz - vWorldPos) > 0.0;
    vec3 color = front ? texture(pictures[0], vUv).rgb : vec3(0.004, 0.005, 0.008);
    outColor = vec4(max(beforeToneMapping(color) / params.x, vec3(0.0)), 1.0);
}
