#include "inc_KdShaderCore.hlsli"

struct VSOutput
{
    float4 pos : SV_Position;
    float4 color : COLOR0;
};

VSOutput VS(
    float4 pos : POSITION, // 頂点座標 (Slot0)
    float4 color : COLOR   // 頂点カラー (Slot4)
)
{
    VSOutput Out;
    
    // 座標変換 (Vector * Matrix)
    Out.pos = mul(pos, g_mW);
    Out.pos = mul(Out.pos, g_mV);
    Out.pos = mul(Out.pos, g_mP);
    
    // カラーコピー
    Out.color = color;
    
    return Out;
}

float4 PS(VSOutput In) : SV_Target0
{
    // 頂点カラーをそのまま出力（テクスチャなし）
    return In.color;
}
