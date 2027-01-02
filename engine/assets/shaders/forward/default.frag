#version 330 core



out vec4 FragColor;

in vec2 TexCoord;
in vec3 v_Normal;
in vec3 v_FragPos;
in mat3 v_TBN;

const float SDF_EDGE = 128.0 / 255.0;   // Must match FONT_SDF_ONEDGE in font_core.h



// --- Material Struct (samplers only; parameters live in MaterialBlock)

struct Material
{
    sampler2D albedoMap;
    sampler2D normalMap;
    sampler2D metallicMap;
    sampler2D roughnessMap;
    sampler2D aoMap;
};
uniform Material u_Material;

uniform sampler2DArrayShadow shadowMap;
uniform sampler2DArrayShadow spotShadowMap;
uniform sampler2D ssaoMap;



// --- Arrays & Counts ---

#define MAX_DIR_LIGHTS 4
#define MAX_POINT_LIGHTS 8
#define MAX_SPOT_LIGHTS 8
#define MAX_SHADOW_CASCADES 4

layout (std140) uniform FrameBlock
{
    mat4 u_View;
    mat4 u_Projection;
    vec4 u_ViewPosGamma; // xyz = viewPos, w = gamma
    vec4 u_ScreenTone;   // xy = screenSize, z = exposure, w = enableSSAO
    vec4 u_Ambient;      // xyz = globalAmbientColor, w = globalAmbientIllumination
    ivec4 u_DebugParams; // x = iblDebugMode, y = hasGlobalIBL
};

layout (std140) uniform DrawBlock
{
    mat4 u_Model;
    mat4 u_LightSpaceMatrix;
    vec4 u_DrawFlags; // x = receiveShadows, y = unlit, z = sdfAlpha, w = captureLinearRadiance
};

layout (std140) uniform MaterialBlock
{
    vec4 u_AlbedoTint;   // rgb = tint, a = tintAlpha
    vec4 u_MatFactors;   // x = metallicFactor, y = roughnessFactor
    ivec4 u_MatTexFlags; // x = hasNormal, y = hasMetallic, z = hasRoughness, w = hasAO
};

struct DirLight
{
    vec4 directionIntensity; // xyz = direction, w = intensity
    vec4 colorAmbient;       // xyz = color, w = ambientStrength
    ivec4 flags;             // x = castsShadows
};

struct PointLight
{
    vec4 posIntensity;
    vec4 colorRadius;
    vec4 attenuation;
    ivec4 shadow;
};

struct SpotLight
{
    vec4 posIntensity;
    vec4 dirCutOff;
    vec4 colorOuter;
    vec4 attenuationRad;
    mat4 lightSpaceMatrix;
    ivec4 shadow;
};

layout (std140) uniform LightingBlock
{
    DirLight u_DirLights[MAX_DIR_LIGHTS];
    PointLight u_PointLights[MAX_POINT_LIGHTS];
    SpotLight u_SpotLights[MAX_SPOT_LIGHTS];
    mat4 u_LightSpaceMatrices[MAX_SHADOW_CASCADES];
    vec4 u_ShadowTexelSizes;
    vec4 u_CascadeSplits;
    vec4 u_ShadowParams; // x = cameraNear, y = blendFraction, z = maxDistance
    ivec4 u_LightCounts; // x = dirCount, y = pointCount, z = spotCount, w = shadowCascadeCount
};



// ==========================================
// Lighting Calculations
// ==========================================

float GetViewDepth(vec3 fragPos)
{
    return -(u_View * vec4(fragPos, 1.0)).z;
}



// Selects a shadow cascade from a fragment position
int SelectShadowCascade(float viewDepth)
{
    if (u_LightCounts.w <= 1)
        return 0;

    for (int i = 0; i < MAX_SHADOW_CASCADES - 1; ++i)
    {
        if (i >= u_LightCounts.w - 1)
            break;
        if (viewDepth < u_CascadeSplits[i])
            return i;
    }

    return u_LightCounts.w - 1;
}



// True when fragPos projects inside this cascade's shadow-map XY frustum (before bias).
bool CascadeCoversFragment(int cascade, vec3 fragPos)
{
    vec4 lightSpace = u_LightSpaceMatrices[cascade] * vec4(fragPos, 1.0);
    vec3 coords = lightSpace.xyz / lightSpace.w;
    coords = coords * 0.5 + 0.5;
    return coords.x >= 0.0 && coords.x <= 1.0 && coords.y >= 0.0 && coords.y <= 1.0 && coords.z <= 1.0;
}



// Interleaved Gradient Noise (Produces cinematic dither instead of stripes)
float InterleavedGradientNoise(vec2 positionScreen) 
{
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(positionScreen, magic.xy)));
}



// Vogel Disk (Perfect spiral distribution for blurring)
vec2 VogelDiskSample(int sampleIndex, int samplesCount, float phi) 
{
    const float GoldenAngle = 2.39996323;
    float r = sqrt(float(sampleIndex) + 0.5) / sqrt(float(samplesCount));
    float theta = float(sampleIndex) * GoldenAngle + phi;
    return vec2(r * cos(theta), r * sin(theta));
}



// Calculates if the pixel is in shadow (0.0 = bright, 1.0 = shadowed)
float SampleCascadeShadow(int cascade, vec3 fragPos, vec3 normal, vec3 lightDir)
{
    if (!CascadeCoversFragment(cascade, fragPos))
        return 0.0;

    float texelSize = u_ShadowTexelSizes[cascade];
    float NdotL = max(dot(normal, lightDir), 0.0);
    
    // Angle-Based Softness & Gentle Cascade Scaling
    // If the sun is hitting at a grazing angle (NdotL is close to 0), the shadow pixels 
    // are stretched massively. We dynamically increase the blur to hide the blockiness
    float grazingMultiplier = pow(1.0 - NdotL, 2.0); 
    float angleSoftness = 1.0 + (grazingMultiplier * 4.0);
    
    // Scale blur radius with cascade index so higher cascades get a wider filter kernel to eliminate blocky texel stair-steps
    float cascadeSoftness = 1.0 + float(cascade) * 0.35;
    float baseBlurRadius = 2.0 * cascadeSoftness;
    float finalRadius = baseBlurRadius * angleSoftness;

    // Using true geometric slope (tan theta) instead of linear 1-NdotL prevents stripe acne in Cascade 0.
    float slope = sqrt(max(1.0 - NdotL * NdotL, 0.0)) / max(NdotL, 0.05);
    float offsetScale = clamp(slope, 0.2, 2.0);
    float calculatedOffset = texelSize * offsetScale * finalRadius * 0.85;
    
    calculatedOffset = min(calculatedOffset, 1.0); 

    vec3 offsetPos = fragPos + normal * calculatedOffset;

    vec4 fragPosLightSpace = u_LightSpaceMatrices[cascade] * vec4(offsetPos, 1.0);
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;

    if (projCoords.z > 1.0)
        return 0.0;

    vec2 texelSizeUV = 1.0 / vec2(textureSize(shadowMap, 0).xy);

    // Generate seamless noise based on screen pixel
    float noise = InterleavedGradientNoise(gl_FragCoord.xy);
    float phi = noise * 6.28318530718; // 2 * PI

    float shadow = 0.0;
    int NUM_SAMPLES = 16;
    
    // 16-Tap Vogel Disk Blur
    for(int i = 0; i < 16; i++) 
    {
        vec2 offset = VogelDiskSample(i, NUM_SAMPLES, phi) * texelSizeUV * finalRadius;
        
        vec2 sampleUV = projCoords.xy + offset;
        if (sampleUV.x < 0.0 || sampleUV.x > 1.0 || sampleUV.y < 0.0 || sampleUV.y > 1.0)
            continue;

        float lit = texture(shadowMap, vec4(sampleUV, float(cascade), projCoords.z));
        shadow += 1.0 - lit;
    }
    
    return shadow / float(NUM_SAMPLES);
}



// Calculates if the pixel is in shadow (0.0 = bright, 1.0 = shadowed)
float ShadowCalculation(vec3 fragPos, vec3 normal, vec3 lightDir)
{
    int cascadeCount = u_LightCounts.w;
    float receiveShadows = u_DrawFlags.x;
    if (cascadeCount <= 0 || receiveShadows < 0.5)
        return 0.0;
    
    if (cascadeCount <= 1)
        return SampleCascadeShadow(0, fragPos, normal, lightDir);

    float viewDepth = GetViewDepth(fragPos);
    int cascade = SelectShadowCascade(viewDepth);
    float shadow = SampleCascadeShadow(cascade, fragPos, normal, lightDir);

    if (cascade >= cascadeCount - 1)
        return shadow;

    float splitFar = u_CascadeSplits[cascade];
    float splitNear = (cascade == 0) ? u_ShadowParams.x : u_CascadeSplits[cascade - 1];
    float sliceDepth = splitFar - splitNear;
    float blendRange = sliceDepth * u_ShadowParams.y;
    float blendStart = splitFar - blendRange;

    if (viewDepth > blendStart && CascadeCoversFragment(cascade + 1, fragPos))
    {
        float t = smoothstep(blendStart, splitFar, viewDepth);
        float nextShadow = SampleCascadeShadow(cascade + 1, fragPos, normal, lightDir);
        shadow = mix(shadow, nextShadow, t);
    }


    // Fade shadows out in the distance
    float distanceToCam = length(u_ViewPosGamma.xyz - fragPos);
    float fadeStart = max(u_ShadowParams.z - 30.0, 0.0); // Start fading 30 units before the edge
    
    if (distanceToCam > fadeStart) 
    {
        float fadeFactor = clamp((distanceToCam - fadeStart) / 30.0, 0.0, 1.0);
        shadow = mix(shadow, 0.0, fadeFactor); // Blend shadow to 0.0 (fully lit)
    }

    shadow *= receiveShadows;

    return shadow;
}



// Calculates if the pixel is in a spotlight's shadow (0.0 = bright, 1.0 = shadowed)
float CalculateSpotShadow(SpotLight light, vec3 fragPos, vec3 normal, vec3 lightDir)
{
    float receiveShadows = u_DrawFlags.x;
    if (light.shadow.x < 0 || receiveShadows < 0.5)
        return 0.0;

    // A standard perspective shadow bias
    float NdotL = max(dot(normal, lightDir), 0.0);
    vec3 offsetPos = fragPos + normal * (0.05 * (1.0 - NdotL) + 0.01);
    
    vec4 fragPosLightSpace = light.lightSpaceMatrix * vec4(offsetPos, 1.0);
    if (fragPosLightSpace.w <= 0.0)
        return 0.0;
    
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;
    
    if (projCoords.z < 0.0 || projCoords.z > 1.0 ||
        projCoords.x < 0.0 || projCoords.x > 1.0 ||
        projCoords.y < 0.0 || projCoords.y > 1.0)
        return 0.0;
    
    // Apply bias to the Z coordinate
    projCoords.z -= 0.0005;
    
    float shadow = 0.0;
    vec2 texelSizeUV = 1.0 / vec2(textureSize(spotShadowMap, 0).xy);
    
    float noise = InterleavedGradientNoise(gl_FragCoord.xy);
    float phi = noise * 6.28318530718;
    int NUM_SAMPLES = 16;
    float filterRadius = 2.0;
    
    for (int i = 0; i < 16; i++)
    {
        vec2 offset = VogelDiskSample(i, NUM_SAMPLES, phi) * texelSizeUV * filterRadius;
        vec2 sampleUV = projCoords.xy + offset;

        if (sampleUV.x < 0.0 || sampleUV.x > 1.0 || sampleUV.y < 0.0 || sampleUV.y > 1.0)
            continue;
        
        float lit = texture(spotShadowMap, vec4(sampleUV, float(light.shadow.x), projCoords.z));
        shadow += 1.0 - lit;
    }
    
    return (shadow / float(NUM_SAMPLES)) * receiveShadows;
}





// ==========================================
// PBR Calculations
// ==========================================

const float PI = 3.14159265359;

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;

    float num = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return num / max(denom, 0.0000001);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;

    float num = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return num / denom;
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);

    return ggx1 * ggx2;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}





// ==========================================
// Lighting Calculations
// ==========================================

vec3 CalcDirLight(DirLight light, vec3 normal, vec3 viewDir, float ao, vec3 albedo, float metallic, float roughness, vec3 fragPos)
{
    vec3 lightDir = normalize(-light.directionIntensity.xyz);
    
    vec3 halfVector = normalize(lightDir + viewDir);
    
    vec3 radiance = light.colorAmbient.rgb * light.directionIntensity.w;

    vec3 F0 = vec3(0.04); 
    F0 = mix(F0, albedo, metallic);

    float NDF = DistributionGGX(normal, halfVector, roughness);   
    float G   = GeometrySmith(normal, viewDir, lightDir, roughness);      
    vec3 F    = FresnelSchlick(max(dot(halfVector, viewDir), 0.0), F0);
       
    vec3 numerator    = NDF * G * F; 
    float denominator = 4.0 * max(dot(normal, viewDir), 0.0) * max(dot(normal, lightDir), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = vec3(1.0) - kS;
    kD *= 1.0 - metallic; 

    float NdotL = max(dot(normal, lightDir), 0.0);
    vec3 Lo = (kD * albedo + specular) * radiance * NdotL;

    // Ambient lighting (scaled proportionally for PBR sRGB workflow)
    vec3 ambient = light.colorAmbient.rgb * (light.colorAmbient.w * 0.30) * albedo * ao;

    float shadow = 0.0;
    if (light.flags.x == 1)
        shadow = ShadowCalculation(fragPos, normal, lightDir);
    
    return ambient + (1.0 - shadow) * Lo;
}



vec3 CalcPointLight(PointLight light, vec3 normal, vec3 fragPos, vec3 viewDir, vec3 albedo, float metallic, float roughness)
{
    vec3 lightDir = normalize(light.posIntensity.xyz - fragPos);
    
    vec3 halfVector = normalize(lightDir + viewDir);
    float distance = length(light.posIntensity.xyz - fragPos);

    float attenuation = 1.0 / (light.attenuation.x + light.attenuation.y * distance + light.attenuation.z * (distance * distance));
    
    vec3 radiance = light.colorRadius.rgb * light.posIntensity.w * attenuation;

    vec3 F0 = vec3(0.04); 
    F0 = mix(F0, albedo, metallic);

    float NDF = DistributionGGX(normal, halfVector, roughness);   
    float G   = GeometrySmith(normal, viewDir, lightDir, roughness);      
    vec3 F    = FresnelSchlick(max(dot(halfVector, viewDir), 0.0), F0);
       
    vec3 numerator    = NDF * G * F; 
    float denominator = 4.0 * max(dot(normal, viewDir), 0.0) * max(dot(normal, lightDir), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = vec3(1.0) - kS;
    kD *= 1.0 - metallic; 

    float NdotL = max(dot(normal, lightDir), 0.0);
    return (kD * albedo + specular) * radiance * NdotL;
}



vec3 CalcSpotLight(SpotLight light, vec3 normal, vec3 fragPos, vec3 viewDir, vec3 albedo, float metallic, float roughness)
{
    vec3 lightDir = normalize(light.posIntensity.xyz - fragPos);
    
    vec3 halfVector = normalize(lightDir + viewDir);
    float distance = length(light.posIntensity.xyz - fragPos);

    float attenuation = 1.0 / (light.attenuationRad.x + light.attenuationRad.y * distance + light.attenuationRad.z * (distance * distance));
    
    // Spotlight Soft Edges Intensity (angular smoothstep using true physical cone angles in radians)
    float theta = dot(lightDir, normalize(-light.dirCutOff.xyz));
    float spotIntensity = smoothstep(light.colorOuter.w, light.dirCutOff.w, theta);
    
    vec3 radiance = light.colorOuter.rgb * light.posIntensity.w * attenuation * spotIntensity;

    vec3 F0 = vec3(0.04); 
    F0 = mix(F0, albedo, metallic);

    float NDF = DistributionGGX(normal, halfVector, roughness);   
    float G   = GeometrySmith(normal, viewDir, lightDir, roughness);      
    vec3 F    = FresnelSchlick(max(dot(halfVector, viewDir), 0.0), F0);
       
    vec3 numerator    = NDF * G * F; 
    float denominator = 4.0 * max(dot(normal, viewDir), 0.0) * max(dot(normal, lightDir), 0.0) + 0.0001;
    vec3 specular = numerator / denominator;

    vec3 kS = F;
    vec3 kD = vec3(1.0) - kS;
    kD *= 1.0 - metallic; 

    float NdotL = max(dot(normal, lightDir), 0.0);
    vec3 Lo = (kD * albedo + specular) * radiance * NdotL;
    float shadow = CalculateSpotShadow(light, fragPos, normal, lightDir);
    return (1.0 - shadow) * Lo;
}





// ACES Filmic Tone Mapping approximation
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
    // Final Pixel Color
    vec4 texColor = texture(u_Material.albedoMap, TexCoord);
    float coverage = texColor.a;
    if (u_DrawFlags.z > 0.5)
    {
        // Derivatives keep the antialiased edge about one screen pixel wide at any magnification
        float edgeWidth = max(length(vec2(dFdx(texColor.a), dFdy(texColor.a))) * 0.70710678, 0.0001);
        coverage = smoothstep(SDF_EDGE - edgeWidth, SDF_EDGE + edgeWidth, texColor.a);
    }

    float alpha = coverage * u_AlbedoTint.a;
    if (alpha < 0.01)
        discard;

    if (u_DrawFlags.y > 0.5)
    {
        FragColor = vec4(texColor.rgb * u_AlbedoTint.rgb, alpha);
        return;
    }
    
    float gamma = u_ViewPosGamma.w > 0.01 ? u_ViewPosGamma.w : 2.2;
    vec3 linearAlbedo = pow(texColor.rgb, vec3(gamma)) * u_AlbedoTint.rgb;

    // --- 3D Lighting for Forward Meshes ---
    vec3 norm = normalize(v_Normal);
    if (u_MatTexFlags.x != 0)
    {
        vec3 mappedNormal = texture(u_Material.normalMap, TexCoord).rgb * 2.0 - 1.0;
        norm = normalize(v_TBN * mappedNormal);
    }
    if (!gl_FrontFacing)
        norm = -norm;

    vec3 viewDir = normalize(u_ViewPosGamma.xyz - v_FragPos);

    float ambientOcclusion = (u_MatTexFlags.w != 0) ? texture(u_Material.aoMap, TexCoord).r : 1.0; 
    if (u_ScreenTone.w > 0.5)
    {
        vec2 screenUV = (gl_FragCoord.xy - vec2(u_DebugParams.zw)) / u_ScreenTone.xy;
        ambientOcclusion *= texture(ssaoMap, screenUV).r;
    }

    float metallic = (u_MatTexFlags.y != 0) ? texture(u_Material.metallicMap, TexCoord).b : u_MatFactors.x;
    float roughness = (u_MatTexFlags.z != 0) ? texture(u_Material.roughnessMap, TexCoord).g : u_MatFactors.y;

    vec3 globalAmbient = u_Ambient.rgb * u_Ambient.w * linearAlbedo * ambientOcclusion;
    vec3 totalLight = globalAmbient;

    // Accumulate directional lights
    for (int i = 0; i < MAX_DIR_LIGHTS; i++)
    {
        if (i >= u_LightCounts.x)
            break;
        totalLight += CalcDirLight(u_DirLights[i], norm, viewDir, ambientOcclusion, linearAlbedo, metallic, roughness, v_FragPos);
    }

    // Accumulate Point Lights
    for (int i = 0; i < MAX_POINT_LIGHTS; i++)
    {
        if (i >= u_LightCounts.y)
            break;
        totalLight += CalcPointLight(u_PointLights[i], norm, v_FragPos, viewDir, linearAlbedo, metallic, roughness);
    }

    // Accumulate Spot Lights
    for (int i = 0; i < MAX_SPOT_LIGHTS; i++)
    {
        if (i >= u_LightCounts.z)
            break;
        totalLight += CalcSpotLight(u_SpotLights[i], norm, v_FragPos, viewDir, linearAlbedo, metallic, roughness);
    }



    // Probe captures must retain linear HDR radiance for convolution. Normal forward rendering still performs its display conversion here.
    if (u_DrawFlags.w < 0.5)
    {
        float exposure = u_ScreenTone.z > 0.001 ? u_ScreenTone.z : 1.0;
        totalLight *= exposure;
        totalLight = ACESFilm(totalLight);
        totalLight = pow(totalLight, vec3(1.0 / gamma));
    }

    FragColor = vec4(totalLight, alpha);
}