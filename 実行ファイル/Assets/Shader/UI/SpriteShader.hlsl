#include "inc_KdShaderCore.hlsli"

//----------------------------------------
// 定数バッファ[0]：マテリアル単位
//----------------------------------------
cbuffer cbPerMaterial : register(b0)
{
    float4 g_BaseColor; // マテリアルのベースカラー
};

struct VSOutput
{
    float4 Pos : SV_Position;
    float4 Color : COLOR0;
    float2 UV : TEXCOORD0;
};

struct VSInput
{
    float3 Pos      : POSITION;   // Slot 0
    float2 UV       : TEXCOORD0;  // Slot 1
    float4 Color    : COLOR0;     // Slot 4
};

// 頂点シェーダー
VSOutput VS(VSInput input)
{
    VSOutput output;
    
    // 座標変換：ローカル(Pixel) -> スクリーン(Pixel) -> NDC
    // mul(Vector, Matrix) は行優先(Row-Major)前提の計算
    float4 pos = float4(input.Pos, 1.0f);
    pos = mul(pos, g_mW);   // 位置・サイズ反映
    pos = mul(pos, g_mUIP); // 正投影変換
    
    output.Pos = pos;
    output.UV = input.UV;
    output.Color = input.Color;
    
    return output;
}

// ピクセルシェーダー
float4 PS(VSOutput In) : SV_Target0
{
    // テクスチャサンプリング
    float4 col = g_colorTex.Sample(g_ss_linear_clamp, In.UV);
    
    // 各種カラーの乗算
    // テクスチャ * 頂点色 * マテリアルカラー * UIグローバルカラー
    col *= In.Color;
    col *= g_BaseColor;
    col *= g_Color;
    
    return col;
}
