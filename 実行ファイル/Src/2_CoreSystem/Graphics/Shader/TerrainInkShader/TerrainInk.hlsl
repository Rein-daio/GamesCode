#include "../inc_KdShaderCore.hlsli"

cbuffer cbPerMaterial : register(b0)
{
    float4 g_InkCanvasArea;
}

Texture2D g_BaseColorTex : register(t0);
Texture2D g_InkCanvasTex : register(t1);

struct VSInput
{
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : NORMAL;
};

struct VSOutput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 worldPos : TEXCOORD2;
};

// ★ main を追加（VS → main に変更）
VSOutput main(VSInput input)
{
    VSOutput output = (VSOutput) 0;

    float4 worldPos = mul(float4(input.pos, 1), g_mW);
    output.worldPos = worldPos.xyz;

    output.pos = mul(mul(worldPos, g_mV), g_mP);

    output.uv = input.uv;
    output.normal = normalize(mul(input.normal, (float3x3) g_mW));

    return output;
}

// ★ main を追加（PS → main に変更）
float4 mainPS(VSOutput input) : SV_Target
{
    float4 baseColor = g_BaseColorTex.Sample(g_ss_aniso_wrap, input.uv);

    float2 canvasUV;
    canvasUV.x = (input.worldPos.x - g_InkCanvasArea.x) / (g_InkCanvasArea.z - g_InkCanvasArea.x);
    canvasUV.y = (input.worldPos.z - g_InkCanvasArea.y) / (g_InkCanvasArea.w - g_InkCanvasArea.y);

    float4 ink = float4(0, 0, 0, 0);

    if (canvasUV.x >= 0.0 && canvasUV.x <= 1.0 &&
        canvasUV.y >= 0.0 && canvasUV.y <= 1.0)
    {
        ink = g_InkCanvasTex.Sample(g_ss_linear_clamp, canvasUV);
    }

    float3 coatedColor = lerp(baseColor.rgb, ink.rgb, ink.a);
    coatedColor += ink.a * 0.08;

    float3 N = normalize(input.normal);
    float3 L = normalize(-g_DL_Dir);
    float NdotL = saturate(dot(N, L));

    float3 litColor = coatedColor * (g_AmbientLight + g_DL_Color * NdotL);

    return float4(litColor, baseColor.a);
}
