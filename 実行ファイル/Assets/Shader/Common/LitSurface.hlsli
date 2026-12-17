#ifndef KD_LIT_SURFACE_INCLUDED
#define KD_LIT_SURFACE_INCLUDED

struct VSOutput
{
    float4 Pos : SV_Position;
    float2 UV : TEXCOORD0;
    float3 wT : TEXCOORD1;
    float3 wB : TEXCOORD2;
    float3 wN : TEXCOORD3;
    float3 wPos : TEXCOORD5;
};

struct PSOutput
{
    float4 color : SV_Target0;
    float4 normal : SV_Target1;
    float4 metallicRoughness : SV_Target2;
};

struct SurfaceData
{
    float4 baseColor;
    float3 normal;
    float metallic;
    float roughness;
    float3 emission;
    // Preserve the existing dissolve edge, which is added after distance fog.
    float3 emissionAfterFog;
};

Texture2D g_baseMap_white : register(t0);
Texture2D g_normalMap_normal : register(t1);
Texture2D g_metallicSmoothnesMap_white : register(t2);
Texture2D g_emissiveMap_white : register(t3);

SurfaceData BuildSurface(VSOutput input)
{
    SurfaceData surface = (SurfaceData)0;
    float3x3 tbn = { normalize(input.wT), normalize(input.wB), normalize(input.wN) };
    float3 normal = g_normalMap_normal.Sample(g_ss_aniso_wrap, input.UV).rgb;
    surface.normal = normalize(mul(normal * 2.0 - 1.0, tbn));
    float4 mr = g_metallicSmoothnesMap_white.Sample(g_ss_aniso_wrap, input.UV);
    surface.metallic = mr.b * g_Metallic;
    surface.roughness = 1.0 - mr.g * g_Smoothness;
    surface.baseColor = g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV) * g_BaseColor;
    surface.emission = g_emissiveMap_white.Sample(g_ss_aniso_wrap, input.UV).rgb * g_EmissiveColor.rgb;
    return surface;
}
#endif
