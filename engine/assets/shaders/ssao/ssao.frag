#version 330 core
out float FragColor;
in vec2 TexCoords;

uniform sampler2D gPosition;
uniform sampler2D gNormal;
uniform sampler2D texNoise;

layout (std140) uniform FrameBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_ViewPosGamma;
    vec4 u_ScreenTone;
    vec4 u_Ambient;
    ivec4 u_DebugParams;
};

layout (std140) uniform PassBlock
{
    vec4 u_Samples[16];
    vec4 u_SSAOParams; // x = radius, y = bias, zw = noiseScale
    ivec4 u_SSAOCounts; // x = kernelSize
};



// Per-pixel rotation avoids the visible 4x4 block pattern from a tiled noise texture.
float InterleavedGradientNoise(vec2 position)
{
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(position, magic.xy)));
}



void main()
{
    vec3 worldNormal = texture(gNormal, TexCoords).xyz;
    
    // If the normal is exactly 0,0,0 (the clear color), this is the sky. Do not calculate SSAO.
    if (length(worldNormal) < 0.1)
    {
        FragColor = 1.0; // Fully lit
        return;
    }
    
    vec3 worldPos = texture(gPosition, TexCoords).xyz;

    vec3 fragPos = (u_View * vec4(worldPos, 1.0)).xyz;
    vec3 normal = normalize(mat3(u_View) * worldNormal);

    float noiseAngle = InterleavedGradientNoise(gl_FragCoord.xy) * 6.28318530718;
    vec3 randomVec = normalize(vec3(cos(noiseAngle), sin(noiseAngle), 0.0));

    // Create the TBN matrix to orient the hemisphere along the surface normal
    vec3 tangent = normalize(randomVec - normal * dot(randomVec, normal));
    vec3 bitangent = cross(normal, tangent);
    mat3 TBN = mat3(tangent, bitangent, normal);

    int kernelSize = u_SSAOCounts.x;
    float radius = u_SSAOParams.x;
    float bias = u_SSAOParams.y;

    float occlusion = 0.0;
    for(int i = 0; i < kernelSize; ++i)
    {
        // Get sample position in View Space
        vec3 samplePos = TBN * u_Samples[i].xyz;
        samplePos = fragPos + samplePos * radius; 

        // Project sample position to screen space to look up the depth
        vec4 offset = vec4(samplePos, 1.0);
        offset = u_Projection * offset;
        offset.xyz /= offset.w;
        offset.xyz = offset.xyz * 0.5 + 0.5;

        // Read the world space position of the geometry we hit
        vec3 sampleWorldPos = texture(gPosition, offset.xy).xyz;

        // Get depth of the geometry at this screen coordinate
        float sampleDepth = (u_View * vec4(sampleWorldPos, 1.0)).z;

        float distance = abs(fragPos.z - sampleDepth);
        float rangeCheck = smoothstep(radius, radius * 0.5, distance);
        
        // If the sampled depth is closer to the camera than our sample point, it is occluded
        occlusion += (sampleDepth >= samplePos.z + bias ? 1.0 : 0.0) * rangeCheck;           
    }
    
    // Invert the occlusion so 1.0 = Bright (Unoccluded) and 0.0 = Black (Occluded)
    occlusion = 1.0 - (occlusion / float(kernelSize));
    
    // Raise to a power to increase contrast
    FragColor = pow(occlusion, 1.2); 
}