#version 460
layout(location = 0) in vec4 vColor;
layout(location = 1) flat in float vCover;
layout(location = 0) out vec4 outColor;   // premultiplied
void main()
{
    outColor = vec4(vColor.rgb * vColor.a, vColor.a * vCover);
}
