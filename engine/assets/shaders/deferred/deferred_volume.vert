#version 330 core

layout (location = 0) in vec3 aPos;

layout (std140) uniform FrameBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_ViewPosGamma;
    vec4 u_ScreenTone;
    vec4 u_Ambient;
    ivec4 u_DebugParams;
};

layout (std140) uniform DrawBlock
{
    mat4 u_Model;
    mat4 u_LightSpaceMatrix;
    vec4 u_DrawFlags;
};

out vec4 ClipSpacePos;



void main()
{
    // We pass the Clip Space position to the fragment shader
    ClipSpacePos = u_Projection * u_View * u_Model * vec4(aPos, 1.0);
    gl_Position = ClipSpacePos;
}