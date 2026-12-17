//#include "inc_KdShaderCore.hlsli"
#ifndef KdLitType_INCLUDE
#define KdLitType_INCLUDE
// 頂点シェーダーからピクセルシェーダーへ渡す情報。
struct VSOutput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
    float3 wPos : TEXCOORD1;
    float3 wN : TEXCOORD2;
};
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
//float ApplyMaterialCoverage(float2 uv, float2 screenPos)
//{
//    return 0.0f;
//}
//float3 GetEffectEmission(float effect)
//{
//    return float3(0.0f, 0.0f, 0.0f);
//}
// 授業ではここから編集します。戻り値は赤・緑・青・不透明度です。
//float4 PS(VSOutput input) : SV_Target0
//{
    
//    float effectStrength = ApplyMaterialCoverage(input.UV,input.Pos.xy,input.Pos.z);
//    //ピクセルの印影処理
//    float4 baseColor = g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV) * g_BaseColor;
//    float3 color = CalculateLighting(baseColor.rgb, input.wPos, input.wN, g_specularColor, g_Shininess);
//    color += GetEffectEmission(effectStrength);
    
//    color.rgb *= g_BaseColor.rgb;
//    color.rgb += effectStrength * GetDissolveEmission(effectStrength)/** g_DissolveEdgeColor*/;
//    return float4(color, baseColor.a);
//}
#endif