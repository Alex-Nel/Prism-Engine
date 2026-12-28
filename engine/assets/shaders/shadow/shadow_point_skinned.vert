#version 330 core

layout (location = 0) in vec3 aPos;
layout (location = 3) in vec3 aTangent;

// Support for animations
layout (location = 4) in ivec4 aBoneIds;
layout (location = 5) in vec4 aWeights;

const int MAX_BONES = 128;
layout (std140) uniform DrawBlock
{
    mat4 u_Model;
    mat4 u_LightSpaceMatrix;
    vec4 u_DrawFlags;
};

layout (std140) uniform SkinBlock
{
    mat4 u_BoneMatrices[MAX_BONES];
};

out vec4 FragPos;



void main()
{
    vec4 totalPosition = vec4(0.0);
    bool hasBones = false;
    for (int i = 0 ; i < 4 ; i++)
    {
        if(aBoneIds[i] < 0 || aBoneIds[i] >= MAX_BONES)
            continue;

        hasBones = true;
        totalPosition += (u_BoneMatrices[aBoneIds[i]] * vec4(aPos, 1.0)) * aWeights[i];
    }

    if (!hasBones)
        totalPosition = vec4(aPos, 1.0);
    
    vec4 worldPos = u_Model * totalPosition;
    FragPos = worldPos;
    gl_Position = u_LightSpaceMatrix * worldPos;
}