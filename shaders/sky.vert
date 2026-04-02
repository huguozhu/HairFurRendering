#version 430 core

layout(location = 0) in vec2 aPos;

uniform mat4 invViewProj;

out vec3 WorldDir;

void main()
{
    gl_Position = vec4(aPos, 0.9999, 1.0); // near far plane

    // Reconstruct world direction from clip-space fullscreen quad
    vec4 worldPos = invViewProj * vec4(aPos, 1.0, 1.0);
    WorldDir = normalize(worldPos.xyz / worldPos.w);
}
