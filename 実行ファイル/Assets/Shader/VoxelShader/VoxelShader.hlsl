#include "../inc_KdShaderCore.hlsli"

//================================
//
// マテリアル
//
//================================
cbuffer cbPerMaterial : register(b0)
{
    float4 g_BaseColor;
    float4 g_EmissiveColor;
};

// テクスチャ
Texture2D g_baseMap_white : register(t0); // ベースカラーテクスチャ

//========================================================
// Pass:0
// 通常描画
//
//========================================================

// 頂点シェーダから出力するデータ
struct VSOutput
{
    float4 Pos : SV_Position;   // 射影座標
    float2 UV : TEXCOORD0;      // UV座標
    float3 wN : TEXCOORD3;      // ワールド法線
    float3 wPos : TEXCOORD5;    // ワールド3D座標
};

// ピクセルシェーダーから出力するデータ
struct PSOutput
{
    float4 color : SV_Target0;  // 色
    float4 normal : SV_Target1; // 法線ベクトル
};

//-------------------------------
// 頂点シェーダ
//================================

VSOutput VS(float4 pos : POSITION,  // 頂点座標
            float2 uv : TEXCOORD0,  // テクスチャUV座標
            float3 normal : NORMAL  // 法線ベクトル
){
    VSOutput Out;

    // 座標変換
    float4 wPos = mul(pos, g_mW);
    Out.wPos = wPos.xyz;
    Out.Pos = mul(wPos, g_mVP);

    // 法線
    Out.wN = normalize(mul(normal, (float3x3)g_mW));
    
    // UV座標
    Out.UV = uv;
    
    // 出力
    return Out;
}

//-------------------------------
// ピクセルシェーダ
//-------------------------------

PSOutput PS(VSOutput In) : SV_Target0
{
    PSOutput Out = (PSOutput) 0;
    
    // 法線
    float3 wN = normalize(In.wN);

    // ライティング
    float light = saturate(dot(wN, -g_DL_Dir)) * 0.5 + 0.5;
    float3 lightColor = g_DL_Color * light + g_AmbientLight;

    // 材質の色
    float4 baseColor = g_baseMap_white.Sample(g_ss_aniso_wrap, In.UV) * g_BaseColor;

    // 最終的な色
    float3 color = baseColor.rgb * lightColor;
    
    // エミッシブ
    color += g_EmissiveColor.rgb;

    // 出力
    Out.color = float4(color, baseColor.a);
    Out.normal = float4(wN * 0.5 + 0.5, 1);
    
    return Out;
}

//========================================================
// シャドウマップ生成描画
//
//========================================================

struct ShadowCasterVSOutput
{
    float4 Pos : SV_Position;
    float4 wvpPos : TEXCOORD1;
};

ShadowCasterVSOutput ShadowCasterVS(float4 pos : POSITION)
{
    ShadowCasterVSOutput Out;

    Out.Pos = mul(pos, g_mW);
    Out.Pos = mul(Out.Pos, g_mV);
    Out.Pos = mul(Out.Pos, g_mP);

    Out.wvpPos = Out.Pos;
    
    return Out;
}

float4 ShadowCasterPS(ShadowCasterVSOutput In) : SV_Target0
{
    return In.wvpPos.z / In.wvpPos.w;
}
