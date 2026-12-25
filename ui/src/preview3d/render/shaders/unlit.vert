#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(set = 0, binding = 0) uniform Uniforms
{
    mat4 viewProj;
    vec4 cameraPos;
    vec4 ambient;
    vec4 params;
};
layout(location = 0) out vec4 vColor;
void main()
{
    vColor = inColor;
    gl_Position = viewProj * vec4(inPos, 1.0);
}
