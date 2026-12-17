//#include "inc_KdShaderCore.hlsli"
#ifndef KdLIGHTNINGPass_INCLUDE
#define KdLIGHTNINGPass_INCLUDE
// 頂点シェーダーからピクセルシェーダーへ渡す情報。


//Texture2D g_baseMap_white : register(t0);
#define GET_BaseColor
float4 GetBaseColor(VSOutput input)
{
    return g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV) * g_BaseColor;
}
//#ifndef GET_FinalColor
//#define GET_FinalColor
//float4 GetFinalColor(VSOutput input, float4 color)
//{
//    return color;
//}


// 完成済み：座標変換の説明は後の授業で扱います。

VSOutput VS(float4 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL)
{
    VSOutput output;
    float4 worldPos = mul(pos, g_mW);
    output.Pos = mul(mul(worldPos, g_mV), g_mP);
    output.UV = uv;
    output.wPos = worldPos.xyz;

    // 逆転置行列と同じ向きの法線を求めます（非一様スケールにも対応）。
    float3x3 world = (float3x3) g_mW;
    float3x3 cofactor = float3x3(
        cross(world[1], world[2]),
        cross(world[2], world[0]),
        cross(world[0], world[1]));
    float determinant = dot(world[0], cofactor[0]);
    output.wN = normalize(mul(normal, cofactor) * (determinant < 0 ? -1.0 : 1.0));
    return output;
}



// 授業ではここから編集します。戻り値は赤・緑・青・不透明度です。
float4 PS(VSOutput input) : SV_Target0
{
    
    float effectStrength = ApplyMaterialCoverage(input.UV,input.Pos.xy,input.Pos.z);
    //ピクセルの印影処理
    float4 baseColor = GetBaseColor(input);
    float3 color = CalculateLighting(baseColor.rgb, input.wPos, input.wN, g_specularColor, g_Shininess);
    color.rgb *= baseColor.rgb;
    color.rgb += effectStrength * GetDissolveEmission(effectStrength) /** g_DissolveEdgeColor*/;
    color += GetEffectEmission(effectStrength);
    float4 finalColor = GetFinalColor(input, float4(color, baseColor.a));
   
    return finalColor;
}
#endif