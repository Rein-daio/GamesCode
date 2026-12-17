#include "inc_KdShaderCore.hlsli"

//================================================
// 定数バッファ
//================================================
cbuffer cb : register(b0)
{
	float3 g_texelSize; // 1.0 / ScreenSize
	float  g_fxaaQualitySubpix;
	float  g_fxaaQualityEdgeThreshold;
	float  g_fxaaQualityEdgeThresholdMin;
};

//================================================
// テクスチャ
//================================================
Texture2D g_srcTex : register(t0);
SamplerState g_ss : register(s0);

//================================================
// 頂点シェーダ
//================================================
struct VSInput
{
	float4 Pos : POSITION;
	float2 UV  : TEXCOORD0;
};

struct PSInput
{
	float4 Pos : SV_POSITION;
	float2 UV  : TEXCOORD0;
};

PSInput VS(VSInput In)
{
	PSInput Out;
	Out.Pos = In.Pos;
	Out.UV = In.UV;
	return Out;
}

//================================================


// Simplified FXAA for this framework
float4 FXAA(float2 uv)
{
	// FXAA parameters
	float FXAA_SPAN_MAX = 8.0;
	float FXAA_REDUCE_MUL = 1.0/8.0;
	float FXAA_REDUCE_MIN = 1.0/128.0;

	float3 rgbNW = g_srcTex.Sample(g_ss, uv + (float2(-1.0, -1.0) * g_texelSize.xy)).xyz;
	float3 rgbNE = g_srcTex.Sample(g_ss, uv + (float2(1.0, -1.0) * g_texelSize.xy)).xyz;
	float3 rgbSW = g_srcTex.Sample(g_ss, uv + (float2(-1.0, 1.0) * g_texelSize.xy)).xyz;
	float3 rgbSE = g_srcTex.Sample(g_ss, uv + (float2(1.0, 1.0) * g_texelSize.xy)).xyz;
	float3 rgbM  = g_srcTex.Sample(g_ss, uv).xyz;

	float3 luma = float3(0.299, 0.587, 0.114);
	float lumaNW = dot(rgbNW, luma);
	float lumaNE = dot(rgbNE, luma);
	float lumaSW = dot(rgbSW, luma);
	float lumaSE = dot(rgbSE, luma);
	float lumaM  = dot(rgbM,  luma);

	float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
	float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

	float2 dir;
	dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
	dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

	float dirReduce = max(
		(lumaNW + lumaNE + lumaSW + lumaSE) * (0.25 * FXAA_REDUCE_MUL),
		FXAA_REDUCE_MIN);

	float rcpDirMin = 1.0/(min(abs(dir.x), abs(dir.y)) + dirReduce);

	dir = min(float2( FXAA_SPAN_MAX,  FXAA_SPAN_MAX),
		  max(float2(-FXAA_SPAN_MAX, -FXAA_SPAN_MAX),
		  dir * rcpDirMin)) * g_texelSize.xy;

	float3 rgbA = (1.0/2.0) * (
		g_srcTex.Sample(g_ss, uv + dir * (1.0/3.0 - 0.5)).xyz +
		g_srcTex.Sample(g_ss, uv + dir * (2.0/3.0 - 0.5)).xyz);
	float3 rgbB = rgbA * (1.0/2.0) + (1.0/4.0) * (
		g_srcTex.Sample(g_ss, uv + dir * (0.0/3.0 - 0.5)).xyz +
		g_srcTex.Sample(g_ss, uv + dir * (3.0/3.0 - 0.5)).xyz);
	float lumaB = dot(rgbB, luma);

	if((lumaB < lumaMin) || (lumaB > lumaMax)) return float4(rgbA, 1.0);
	return float4(rgbB, 1.0);
}

//================================================
// ピクセルシェーダ
//================================================
float4 PS(PSInput In) : SV_Target
{
	return FXAA(In.UV);
}
