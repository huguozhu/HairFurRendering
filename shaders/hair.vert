#version 430 core

layout(location = 0) in vec4 aPosition; // xyz = world pos, w = 1
layout(location = 1) in vec4 aNormal;   // xyz = normal, w = v_texcoord
layout(location = 2) in vec4 aTangent;  // xyz = tangent, w = colorSeed

uniform mat4 view;
uniform mat4 projection;

out vec3 FragPos;
out vec3 Normal;
out vec3 Tangent;
out float VCoord;    // 0 at root, 1 at tip
out float ColorSeed; // per-strand random [0,1]

void main()
{
    FragPos = aPosition.xyz;
    Normal = aNormal.xyz;
    Tangent = aTangent.xyz;
    VCoord = aNormal.w;
    ColorSeed = aTangent.w;

    gl_Position = projection * view * vec4(FragPos, 1.0);
}
