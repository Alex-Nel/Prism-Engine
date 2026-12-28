#version 330 core

out vec4 FragColor;
in vec3 TexCoords;

uniform samplerCube u_Skybox;

// Shares PassBlock layout with skybox.vert (z = isHDR)
layout (std140) uniform PassBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_Params;
};

void main()
{
    bool isHDR = u_Params.z > 0.5;
    vec3 sampleCoords = isHDR ? TexCoords : vec3(-TexCoords.x, TexCoords.y, TexCoords.z);
    vec3 color = texture(u_Skybox, sampleCoords).rgb;
    if (!isHDR)
        color = pow(color, vec3(2.2));

    FragColor = vec4(color, 1.0);
}