// ディゾルブ処理だけ

#include"inc_KdShaderCore.hlsli"
#include"../KdLitShader/KdLiting.hlsl"
#include "../KdLitShader/KdLitType.hlsl"

cbuffer cbPerMateriaru : register(b0)
{
    float4 g_BaseColor = { 1, 1, 1, 1 };
    float g_DissolveAmount;
    float g_DissolveEdgeWidth;
    float3 g_DissolveEdgeColor;
    float g_Shininess;
    float3 g_specularColor;
    float g_Cutoff;
    float g_DissolveType;

}
//Texture2D g_dissolveMap_white : register(t0);
//Texture2D g_baseMap_white : register(t1);
//=========================================================
// マテリアルのカバレッジ処理
//
// g_DissolveType
// 0 : 通常のカットオフ
// 1 : ノイズディゾルブ
// 2 : 円形ディゾルブ
// 3 : 縞模様ディゾルブ
//
// 戻り値
// 0.0 : 通常部分
// 1.0 : ディゾルブ境界
//
// 描画しないピクセルは clip() で除外する。
//=========================================================

#define APPLY_MATERIAL_COVERAGE

float ApplyMaterialCoverage(float2 uv, float2 screenPos, float PosZ = 0)
{
    if (g_Cutoff >= 1.0f)
    {
        discard;
    }

    float amount = saturate(g_Cutoff);
    // ---------------------------------------------
    // 0 : 通常のカットオフ
    // ---------------------------------------------
   
    float edge = 0;
    // ---------------------------------------------
    // 1 : ノイズディゾルブ
    // ---------------------------------------------
    if (g_DissolveType > 0.99f && g_DissolveType < 1.99f)
    {
        float noise = g_dissolveMap_white.Sample(
            g_ss_aniso_wrap, uv).r;

        float diff = noise - amount;

        // 消える側のピクセルを除外
        clip(diff);

        // 境界の強さ
        float width = max(g_DissolveEdgeWidth, 0.0001f);

        edge = 1.0f - smoothstep(0.0f, width, diff);

      
    }

    // ---------------------------------------------
    // 2 : 円形ディゾルブ
    // ---------------------------------------------
    if (g_DissolveType > 1.99f && g_DissolveType < 2.99f)
    {
        float2 center = float2(0.5f, 0.5f);

        float dist = distance(uv, center);

        // UV空間の四隅までの最大距離
        float maxRadius = 0.70710678f;

        // amount=0 なら全体を残し、
        // amount=1 なら全体を消す
        float radius = maxRadius * (1.0f - amount);

        float diff = radius - dist;

        // 円の外側を除外
        clip(diff);

        // 境界エフェクト
        float width = max(g_DissolveEdgeWidth, 0.0001f);

        edge = 1.0f - smoothstep(0.0f, width, diff);

        
    }

   // ---------------------------------------------
// 3 : 縞模様ディゾルブ
// ---------------------------------------------
    if (g_DissolveType > 2.99f)
    {

       {
            float d = frac(uv.x * 8.0f);
            float diff = d - amount;
            clip(diff);
            return 1.0f - smoothstep(0.0f, max(g_DissolveEdgeWidth, 0.0001f), diff);
        }
        
    }
   
        
    return edge;
    
}

#define GET_EFFECT_EMISSION
float3 GetEffectEmission(float effectStrength)
{
    return float3(0.0f, 0.0f, 0.0f);
}
#define GET_DISSOLVE_EMISSION
float3 GetDissolveEmission(float effectStrength)
{
    return g_DissolveEdgeColor;
}
#define GET_FinalColor
float4 GetFinalColor(VSOutput input, float4 color)
{
    // 赤い色(ここを変えると色味を変えられる)
    float3 tint = float3(1.0f, 1.0f, 1.0f);

    // input.UV を使う: UVの縦方向(上=0 → 下=1)で赤の強さを変える
    float amount = saturate(input.UV.y);

    // color を使う: 元の色に赤をamountの割合で混ぜる(アルファはそのまま)
    float3 rgb = lerp(color.rgb, tint, amount * 0.5f);

    return float4(rgb, color.a);
}
#include"../KdLitShader/KdLitPass.hlsl"

//float4 PS(VSOutput input):SV_Target0
//{
//    //float4 color = g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV);
//    float4 baseColor = g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV) * g_BaseColor;
//    float3 color = CalculateLighting(baseColor.rgb, input.wPos, input.wN, g_specularColor, g_Shininess);
//    float edge = ApplyDissolve(input.UV);
   
//    color.rgb *= g_BaseColor.rgb;
//    color.rgb += edge * g_DissolveEdgeColor;
//    return float4(color.rgb, baseColor.a);
//}
