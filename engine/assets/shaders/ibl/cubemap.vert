#version 330 core

layout (location = 0) in vec3 aPos;

out vec3 WorldPos;

layout (std140) uniform PassBlock
{
    mat4 u_Projection;
    mat4 u_View;
    vec4 u_Params; // x = roughness
};



void main()
{
    WorldPos = aPos;
    gl_Position = u_Projection * u_View * vec4(WorldPos, 1.0);
}