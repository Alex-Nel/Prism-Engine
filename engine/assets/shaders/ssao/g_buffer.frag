#version 330 core

layout (location = 0) out vec4 gPosition;
layout (location = 1) out vec4 gNormal;
layout (location = 2) out vec4 gAlbedoSpec;

in vec3 WorldPos;
in vec2 TexCoords;
in mat3 TBN;

struct Material
{
    sampler2D albedoMap;
    sampler2D normalMap;
    sampler2D metallicMap;
    sampler2D roughnessMap;
    sampler2D aoMap;
};

uniform Material u_Material;

layout (std140) uniform FrameBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_ViewPosGamma; // w = gamma
    vec4 u_ScreenTone;
    vec4 u_Ambient;
    ivec4 u_DebugParams;
};

layout (std140) uniform DrawBlock
{
    mat4 u_Model;
    mat4 u_LightSpaceMatrix;
    vec4 u_DrawFlags; // x = receiveShadows
};

layout (std140) uniform MaterialBlock
{
    vec4 u_AlbedoTint;   // rgb = tint, a = tintAlpha
    vec4 u_MatFactors;   // x = metallicFactor, y = roughnessFactor
    ivec4 u_MatTexFlags; // x = hasNormal, y = hasMetallic, z = hasRoughness, w = hasAO
};



void main()
{
    // --- Albedo ---
    vec4 texColor = texture(u_Material.albedoMap, TexCoords);
    if (texColor.a < 0.1)
        discard;

    float gamma = u_ViewPosGamma.w > 0.01 ? u_ViewPosGamma.w : 2.2;
    texColor.rgb = pow(texColor.rgb, vec3(gamma));
    
    // --- Normal Mapping ---
    vec3 finalNormal;
    if (u_MatTexFlags.x != 0)
    {
        vec3 normalMap = texture(u_Material.normalMap, TexCoords).rgb;
        normalMap = normalMap * 2.0 - 1.0;   
        finalNormal = normalize(TBN * normalMap); 
    }
    else
    {
        finalNormal = normalize(TBN[2]); // Fallback to geometry normal
    }

    // --- Metallic & Roughness ---
    float metallic = (u_MatTexFlags.y != 0) ? texture(u_Material.metallicMap, TexCoords).b : u_MatFactors.x;
    float roughness = (u_MatTexFlags.z != 0) ? texture(u_Material.roughnessMap, TexCoords).g : u_MatFactors.y;
    float ao = (u_MatTexFlags.w != 0) ? texture(u_Material.aoMap, TexCoords).r : 1.0;

    gPosition = vec4(WorldPos, metallic);    
    gNormal = vec4(finalNormal, (u_DrawFlags.x > 0.5) ? ao : -ao);
    gAlbedoSpec.rgb = texColor.rgb * u_AlbedoTint.rgb;
    gAlbedoSpec.a = roughness;
}