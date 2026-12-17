// ディゾルブ処理だけ

#include"inc_KdShaderCore.hlsli"

#include "../KdLitShader/KdLitType.hlsl"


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
    float4 g_BaseColor = { 1, 1, 1, 1 };
    float g_Shininess;
    float3 g_specularColor;
  
    float g_pixel;
}

//float Rand(float2 p)
//{
//    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453);
//}
//float ApplyDissolve(float2 uv) : SV_Target0
//{
   
//    float noiseTex =
//    g_dissolveMap_white.Sample(g_ss_aniso_wrap, uv).r;
//    float noiseRand = Rand(uv * 128.0f);
//    float noise = lerp(noiseTex, noiseRand, 1.0f);
//    float amount = saturate(g_DissolveAmount);
//    float diff = noise - amount;
//    float edge = 0;
//    if (amount >= 1.0f)
//    {
//        discard;
//    }
//    else if (amount > 0.0f)
//    {
//        clip(diff);
//        if (g_DissolveEdgeWidth > 0.0f)
//        {
//            float width = max(g_DissolveEdgeWidth, 0.0001f);
//            edge = 1.0f - smoothstep(0.0f, width, diff);
           
//        }

//    }
//    //float edgeWidth = 0.05f;
//    //float edge =1.0f -smoothstep(0.0f, edgeWidth, diff);
//    //float3 edgeColor = float3(1, 0.5, 0);
//    //return float4(g_BaseColor.rgb + edgeColor * edge,1.0f);
//    //float2 uv = input.UV;

//    //clip(uv.x - g_DissolveAmount);
//    return edge;
//}
#define APPLY_MATERIAL_COVERAGE
float ApplyMaterialCoverage(float2 uv, float2 screenPos ,float PosZ=0)
{
    //画面のXのピクセル数が偶数だったらそのピクセルを破棄する
    //if (fmod(screenPos.x, 2.0f) < 1.0f)
    //{
    //    discard;
    //}
    ////Yのピクセル数が偶数だったらそのピクセルを破棄する
    //if (fmod(screenPos.y, 2.0f) < 1.0f)
    //{
    //    discard;
    //}
    ////画面の真ん中より右側にいたらそのピクセルを破棄する
    //if (screenPos.x >990.0f)
    //{
    //    discard;
    //}
    static const float bayer[16] =
    {
        0.0f, 8.0f, 2.0f, 10.0f,
        12.0f, 4.0f, 14.0f, 6.0f,
         3.0f, 11.0f, 1.0f, 9.0f,
        15.0f, 7.0f, 13.0f, 5.0f
    };
    uint2 pixel = (uint2) floor(screenPos);
    int index = (pixel.y % 4) * 4 + (pixel.x % 4);
    float threshold = (bayer[index] + 0.5) / 16;
    float opacity = saturate(g_pixel);
    opacity -= threshold;
    float camposmin = min(PosZ * 0.01f,0.01f);
    float campos = PosZ;
    float alf = camposmin / camposmin;
    clip(opacity *alf);
    return 0.0f; //ApplyDissolve(uv);
    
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
    // 赤い色(ここを変えると色味を変えられる)
    float3 tint = float3(1.0f, 0.0f, 0.0f);

    // input.UV を使う: UVの縦方向(上=0 → 下=1)で赤の強さを変える
    float amount = saturate(input.UV.y);

    // color を使う: 元の色に赤をamountの割合で混ぜる(アルファはそのまま)
    float3 rgb = lerp(color.rgb, tint, amount * 0.5f);

    return float4(rgb, color.a);
}
#define GET_BaseColor
#include"../KdLitShader/KdLiting.hlsl"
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
