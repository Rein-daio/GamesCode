#ifndef KD_SHADOW_CASTER_PASS_INCLUDED
#define KD_SHADOW_CASTER_PASS_INCLUDED
struct ShadowCasterVSOutput
{
    float4 Pos : SV_Position; // 射影座標
    float2 UV : TEXCOORD0; // UV座標
    float4 wvpPos : TEXCOORD1;
};

// 頂点シェーダ
ShadowCasterVSOutput ShadowCasterVS(float4 pos : POSITION, // 頂点座標
                        float2 uv : TEXCOORD0 // テクスチャUV座標
//                        float3 tangent : TANGENT, // 接線ベクトル
//                        float3 normal : NORMAL // 法線ベクトル
//                float4 color : COLOR
)
{
    ShadowCasterVSOutput Out;

    // 座標変換
    Out.Pos = mul(pos, g_mW); // ローカル座標系 -> ワールド座標系へ変換
    Out.Pos = mul(Out.Pos, g_mV); // ワールド座標系 -> ビュー座標系へ変換
    Out.Pos = mul(Out.Pos, g_mP); // ビュー座標系 -> 射影座標系へ変換

    Out.wvpPos = Out.Pos;

    // UV座標
    Out.UV = uv;

    // 出力
    return Out;
}

// ピクセルシェーダ
float4 ShadowCasterPS(ShadowCasterVSOutput In) : SV_Target0
{
    ApplyMaterialCoverage(In.UV);
    return In.wvpPos.z / In.wvpPos.w;
}
#endif
