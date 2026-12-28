#version 330 core

layout (location = 0) in vec3 aPos;
layout (std140) uniform DrawBlock
{
    mat4 u_Model;
    mat4 u_LightSpaceMatrix;
    vec4 u_DrawFlags;
};

out vec4 FragPos;

void main()
{
    vec4 worldPos = u_Model * vec4(aPos, 1.0);
    FragPos = worldPos;
    gl_Position = u_LightSpaceMatrix * worldPos;
}