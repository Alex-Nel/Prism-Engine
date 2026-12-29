#version 330 core

out vec4 FragColor;
in vec2 TexCoords;

uniform sampler2D hdrLightingMap;

layout (std140) uniform FrameBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_ViewPosGamma; // w = gamma
    vec4 u_ScreenTone;   // z = exposure
    vec4 u_Ambient;
    ivec4 u_DebugParams;
};



// ACES approximation
vec3 ACESFilm(vec3 x)
{
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}



void main()
{
    vec4 lightingSample = texture(hdrLightingMap, TexCoords);
    if (lightingSample.a < 0.1)
        discard;

    vec3 linearLight = lightingSample.rgb;

    // Apply exposure
    float exposure = u_ScreenTone.z > 0.001 ? u_ScreenTone.z : 1.0;
    linearLight *= exposure;

    vec3 mapped = ACESFilm(linearLight);
    float gamma = u_ViewPosGamma.w > 0.01 ? u_ViewPosGamma.w : 2.2;
    mapped = pow(mapped, vec3(1.0 / gamma));
    
    FragColor = vec4(mapped, 1.0);
}