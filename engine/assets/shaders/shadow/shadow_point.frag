#version 330 core

in vec4 FragPos;

layout (std140) uniform PassBlock
{
    vec4 u_LightPosFar; // xyz = lightPos, w = farPlane
};



void main()
{
    // We calculate the physical 3D distance between the pixel and the light
    float lightDistance = length(FragPos.xyz - u_LightPosFar.xyz);
    
    // Map it to a linear [0.0, 1.0] range
    lightDistance = lightDistance / u_LightPosFar.w;
    
    // Write this linear depth directly into the depth map
    gl_FragDepth = lightDistance;
}