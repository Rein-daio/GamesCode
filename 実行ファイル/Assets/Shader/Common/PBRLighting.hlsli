#ifndef KD_PBR_LIGHTING_INCLUDED
#define KD_PBR_LIGHTING_INCLUDED

// The selected shading model supplies LightingContext and these four hooks:
// BuildLightingContext, ShouldShadeLight, ShadeDirectLight, ApplyIndirectLighting.
struct LightingContext
{
    float3 normal;
    float3 viewDirection;
    float NdotV;
    float roughness;
    float roughness2;
    float4 baseColor;
    float3 baseDiffuse;
    float3 baseSpecular;
};

LightingContext BuildLightingContext(SurfaceData surface, float3 viewDirection)
{
    LightingContext context;
    context.normal = surface.normal;
    context.viewDirection = viewDirection;
    context.NdotV = saturate(dot(surface.normal, viewDirection));
    context.roughness = surface.roughness;
    context.roughness2 = surface.roughness * surface.roughness;
    context.baseColor = surface.baseColor;
    const float3 specularCoefficient = float3(0.04, 0.04, 0.04);
    context.baseDiffuse = lerp(surface.baseColor.rgb * (1.0 - specularCoefficient),
        float3(0, 0, 0), surface.metallic);
    context.baseSpecular = lerp(specularCoefficient, surface.baseColor.rgb, surface.metallic);
    return context;
}

bool ShouldShadeLight(LightingContext context, LightData light)
{
    // Preserve the original directional/punctual distinction, and avoid shadow
    // sampling for rejected punctual lights. Other models can change this rule.
    return !light.punctual || saturate(dot(context.normal, light.direction)) > 0;
}

float3 ShadeDirectLight(LightingContext context, LightData light)
{
    float3 halfVector = light.direction + context.viewDirection;
    float3 H = light.punctual
        ? halfVector * rsqrt(max(dot(halfVector, halfVector), 1e-8))
        : normalize(halfVector);
    float NdotL = saturate(dot(context.normal, light.direction));
    float LdotH = saturate(dot(light.direction, H));
    float NdotH = saturate(dot(context.normal, H));
    float3 diffuse = Diffuse_Burley(context.baseDiffuse, NdotL, context.NdotV, LdotH, context.roughness);
    // The original directional light does not clamp squared roughness.
    float roughness2 = light.punctual ? max(context.roughness2, 0.002) : context.roughness2;
    float3 specular = Specular_BRDF(roughness2, context.baseSpecular, context.NdotV, NdotL, LdotH, NdotH);
    return NdotL * light.color * (diffuse + specular) * light.attenuation * light.cone * light.shadow;
}

void ApplyIndirectLighting(LightingContext context, SurfaceData surface, inout float3 color)
{
    // Accumulate in place to preserve the original order: ambient, emission, IBL.
    color += g_AmbientLight * context.baseColor.rgb * context.baseColor.a;
    color += surface.emission;
    float3 envDiff = g_IBLTex.SampleLevel(g_ss_aniso_wrap, context.normal, 8).rgb;
    color += envDiff * context.baseDiffuse / 3.141592;
    float3 vRef = reflect(-context.viewDirection, context.normal);
    float3 envSpec = g_IBLTex.SampleLevel(g_ss_aniso_wrap, vRef, context.roughness * 8).rgb;
    color += envSpec * context.baseSpecular;
}
#endif
