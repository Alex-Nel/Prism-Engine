#version 330 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in ivec4 aBoneIds;
layout (location = 5) in vec4 aWeights;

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

const int MAX_BONES = 128;
layout (std140) uniform SkinBlock
{
    mat4 u_BoneMatrices[MAX_BONES];
};

out vec3 WorldPos;
out vec2 TexCoords;
out mat3 TBN;

void main()
{
    vec4 totalPosition = vec4(0.0);
    vec3 totalNormal = vec3(0.0);
    vec3 totalTangent = vec3(0.0);

    for(int i = 0 ; i < 4 ; i++)
    {
        if(aBoneIds[i] < 0 || aBoneIds[i] >= MAX_BONES)
            continue;

        vec4 localPosition = u_BoneMatrices[aBoneIds[i]] * vec4(aPos, 1.0);
        totalPosition += localPosition * aWeights[i];

        mat3 boneNormalMatrix = mat3(u_BoneMatrices[aBoneIds[i]]);
        totalNormal += boneNormalMatrix * aNormal * aWeights[i];
        totalTangent += boneNormalMatrix * aTangent * aWeights[i];
    }

    if (totalPosition.w == 0.0)
    {
        totalPosition = vec4(aPos, 1.0);
        totalNormal = aNormal;
        totalTangent = aTangent;
    }

    // Calculate World Position
    vec3 worldPos = vec3(u_Model * totalPosition);
    WorldPos = worldPos;
    TexCoords = aTexCoords;

    mat3 normalMatrix = mat3(transpose(inverse(u_Model)));
    vec3 N = normalize(normalMatrix * totalNormal);

    vec3 T = normalMatrix * totalTangent;
    if (dot(T, T) > 1e-6)
    {
        T = normalize(T - dot(T, N) * N);
    }
    else
    {
        vec3 c1 = cross(N, vec3(0.0, 0.0, 1.0));
        vec3 c2 = cross(N, vec3(0.0, 1.0, 0.0));
        T = normalize(dot(c1, c1) > dot(c2, c2) ? c1 : c2);
    }

    vec3 B = cross(N, T);
    
    TBN = mat3(T, B, N);

    // Output identical gl_Position
    gl_Position = u_Projection * u_View * vec4(worldPos, 1.0);
}