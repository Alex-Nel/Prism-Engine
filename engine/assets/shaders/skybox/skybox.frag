#version 330 core

out vec4 FragColor;

in vec3 TexCoords;

uniform samplerCube u_Skybox;

layout (std140) uniform PassBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_Params; // x = gamma, y = exposure, z = isHDR (0.0 or 1.0)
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
    bool isHDR = u_Params.z > 0.5;

    // HDR cubemaps are generated with OpenGL's standard face convention and are sampled directly by the IBL shaders.
    // The legacy six-image skybox loader swaps its X faces, so only that path needs the compatibility flip.
    vec3 sampleCoords = isHDR ? TexCoords : vec3(-TexCoords.x, TexCoords.y, TexCoords.z);
    vec3 color = texture(u_Skybox, sampleCoords).rgb;

    float exposure = u_Params.y > 0.001 ? u_Params.y : 1.0;
    color *= exposure;

    if (isHDR)
    {
        // HDR textures are linear, so tone-map them to display range
        color = ACESFilm(color);
    }
    else
    {
        // LDR textures (like png skyboxes) are already in sRGB space. We linearize them first so they react accurately to custom gamma.
        color = pow(color, vec3(2.2));
    }

    // Apply the user's custom gamma correction
    float gamma = u_Params.x > 0.01 ? u_Params.x : 2.2;
    color = pow(color, vec3(1.0 / gamma));

    FragColor = vec4(color, 1.0);
}