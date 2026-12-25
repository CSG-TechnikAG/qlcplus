#version 450

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec2 inUv;
layout(location = 4) in vec4 inMaterial;
layout(location = 5) in float inEnvMask;

layout(set = 0, binding = 0) uniform Uniforms
{
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 params;
};

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec2 vUv;
layout(location = 4) out vec4 vMaterial;
layout(location = 5) out float vEnvMask;

void main()
{
    vWorldPos = inPos;
    vNormal = inNormal;
    vColor = inColor;
    vUv = inUv;
    vMaterial = inMaterial;
    vEnvMask = inEnvMask;
    gl_Position = viewProj * vec4(inPos, 1.0);
}
