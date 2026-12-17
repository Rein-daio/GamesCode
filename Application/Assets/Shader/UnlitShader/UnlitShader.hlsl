#include "inc_KdShaderCore.hlsli"


Texture2D g_colorTexture : register(t0);

// マテリアル単位の定数バッファ（スロット0番）
cbuffer cbPerMaterial : register(b0)
{
    float g_testParam; // ここに表示したいパラメータを書く！
    float4 g_testColor; // float4なら自動的にカラーエディタとして認識されます
    float4 g_testSsss;
};

struct VSOutput
{
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};


VSOutput VS(
    float4 pos : POSITION, // 頂点座標
    float2 uv : TEXCOORD0 // テクスチャUV座標
)
{
    VSOutput Out;
    
    // 座標変換
    Out.pos = mul(pos, g_mW);
    Out.pos = mul(Out.pos, g_mV);
    Out.pos = mul(Out.pos, g_mP);
    
    // UVコピー
    Out.uv = uv;
    
    return Out;
}

float4 PS(VSOutput In) : SV_Target0
{
    float4 outCol = g_colorTexture.Sample(g_ss_aniso_wrap, In.uv) * g_testColor;
    return outCol;
}