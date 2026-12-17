#include "inc_KdShaderCore.hlsli"
#include"KdLiting.hlsl"
// 頂点シェーダーからピクセルシェーダーへ渡す情報。
//struct VSOutput
//{
//    float4 Pos : SV_Position;
//    float2 UV : TEXCOORD0;
//    float3 wPos : TEXCOORD1;
//    float3 wN : TEXCOORD2;
//}

;

// 完成済み：座標変換の説明は後の授業で扱います。
//VSOutput VS(float4 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL)
//{
//    VSOutput output;
//    float4 worldPos = mul(pos, g_mW);
//    output.Pos = mul(mul(worldPos, g_mV), g_mP);
//    output.UV = uv;
//    output.wPos = worldPos.xyz;

//    // 逆転置行列と同じ向きの法線を求めます（非一様スケールにも対応）。
//    float3x3 world = (float3x3) g_mW;
//    float3x3 cofactor = float3x3(
//        cross(world[1], world[2]),
//        cross(world[2], world[0]),
//        cross(world[0], world[1]));
//    float determinant = dot(world[0], cofactor[0]);
//    output.wN = normalize(mul(normal, cofactor) * (determinant < 0 ? -1.0 : 1.0));
//    return output;
//}
cbuffer cbPerMateriaru : register(b0)
{
    float4 g_BaseColor = {1,1,1,1};
    float g_DissolveAmount;
    float g_DissolveEdgeWidth;
    float3 g_DissolveEdgeColor;
    float g_Shininess;
    float3 g_specularColor;
   
}

//Texture2D g_baseMap_white : register(t0);
#define APPLY_MATERIAL_COVERAGE
float ApplyMaterialCoverage(float2 uv, float2 screenPos, float PosZ = 0)
{
    return 0.0f;
    
}
#define GET_EFFECT_EMISSION
float3 GetEffectEmission(float effectStrength)
{
    return float3(0.0f, 0.0f, 0.0f);
}
#define GET_DISSOLVE_EMISSION
float3 GetDissolveEmission(float effectStrength)
{
    return float3(0.0f, 0.0f, 0.0f);
}
#define GET_FinalColor
float4 GetFinalColor(VSOutput input, float4 color)
{
    return color;
}
#define GET_BaseColor
float4 GetBaseColor(VSOutput input, float4 color)
{
    return color;
}

//#include"KdLitPass.hlsl"

//float4 PS(VSOutput input) : SV_Target0
//{
    
//    float4 texColor = g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV);
//    float4 baseColor = texColor * g_baseColor;
//    float3 Color = CalculateLighting(baseColor.rgb,input.wPos,input.wN,g_specularColor,g_Shininess);
//    return float4(Color, baseColor.a); // マゼンタ。白にする場合は float4(1, 1, 1, 1)。
//}
