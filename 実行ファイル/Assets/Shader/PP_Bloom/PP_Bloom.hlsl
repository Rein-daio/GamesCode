// カメラやライトの定数バッファなど
// #include "inc_KdShaderCore.hlsli" // 競合回避のため除外

Texture2D g_srcTex : register(t0);
SamplerState g_ss : register(s0);
// #define g_ss g_ss_linear_clamp // s0を使用するためコメントアウト

cbuffer cbMaterial : register(b0)
{
	float g_BrightThreshold;	// 高輝度抽出の閾値
	float3 g_texelSize;			// テクセルサイズ (x: 1/w, y: 1/h, z: unused)
	float g_sampleScale;		// サンプリング半径スケール
	float g_Intensity;			// Bloom強度
	float g_ThresholdKnee;		// Soft Kneeの範囲 (0.0 ~ 1.0)
};

struct VSInput
{
	float4 Pos : POSITION;
	float2 UV : TEXCOORD0;
};

struct PSInput
{
	float4 Pos : SV_POSITION;
	float2 UV : TEXCOORD0;
};

//================================================
// 頂点シェーダー
//================================================
PSInput VS(VSInput In)
{
	PSInput Out;
	Out.Pos = In.Pos;
	Out.UV = In.UV;
	return Out;
}

// ================================================
// 共通ユーティリティ (URP互換)
// ================================================
float Max3(float r, float g, float b)
{
    return max(max(r, g), b);
}

float3 SafeHDR(float3 c)
{
    return min(c, 65504.0); // FP16の最大値でクランプ(INF対策)
}

// ================================================
// 高輝度抽出 (Soft Knee対応)
// 関数名: BrightFilteringPS (維持)
// ================================================
float4 BrightFilteringPS(PSInput In) : SV_Target0
{
    // URP: SafeHDRでクランプしてから抽出
    float4 color = g_srcTex.Sample(g_ss, In.UV);
    float3 c = SafeHDR(color.rgb);

    // 輝度算出 (RGBの最大値)
    float brightness = Max3(c.r, c.g, c.b);
    
    // Soft Knee 計算 (URPのロジックを完全移植)
    // C++側から渡す値の想定:
    // g_BrightThreshold    : Threshold
    // g_ThresholdKnee      : 0.0 ~ 1.0 (Knee係数)
    
    // URP内部変数の再現
    float knee = g_BrightThreshold * g_ThresholdKnee;
    float curve_x = g_BrightThreshold;
    float curve_y = g_BrightThreshold - knee;
    float curve_z = 2.0 * knee;
    float curve_w = 0.25 / (knee + 0.00001);

    // 抽出計算
    float soft = brightness - curve_y;
    soft = clamp(soft, 0.0, curve_z);
    soft = soft * soft * curve_w;
    
    float contribution = max(soft, brightness - curve_x);
    contribution /= max(brightness, 0.00001);
    
    return float4(c * contribution, color.a);
}

// ================================================
// ダウンサンプリング
// 関数名: DownsamplePS (維持)
// ================================================
float4 DownsamplePS(PSInput In) : SV_Target0
{
    float2 uv = In.UV;
    // g_texelSize.xy = (1.0/width, 1.0/height)
    float2 texelSize = g_texelSize.xy;

    // URP標準の "5-Tap Bilinear Downsample"
    // 以前の13-tapより高速かつ、Bilinearの特性を活かして同等のボケ味を出します
    // Center (0.5) + 4 Corners (0.125 * 4) = 1.0
    
    float2 uvCenter = uv;
    float2 uvTL = uv - texelSize; // Top-Left
    float2 uvTR = uv + float2(texelSize.x, -texelSize.y); // Top-Right
    float2 uvBL = uv + float2(-texelSize.x, texelSize.y); // Bottom-Left
    float2 uvBR = uv + texelSize; // Bottom-Right

    float3 center = g_srcTex.Sample(g_ss, uvCenter).rgb;
    float3 tl = g_srcTex.Sample(g_ss, uvTL).rgb;
    float3 tr = g_srcTex.Sample(g_ss, uvTR).rgb;
    float3 bl = g_srcTex.Sample(g_ss, uvBL).rgb;
    float3 br = g_srcTex.Sample(g_ss, uvBR).rgb;

    float3 color = center * 0.5 + (tl + tr + bl + br) * 0.125;
    
    return float4(SafeHDR(color), 1.0);
}

// ================================================
// アップサンプリング
// 関数名: UpsamplePS (維持)
// ================================================
float4 UpsamplePS(PSInput In) : SV_Target0
{
    float2 uv = In.UV;
    float2 texelSize = g_texelSize.xy;
    float sampleScale = g_sampleScale; // 半径スケール

    // URP標準の "3x3 Tent Filter"
    // 半径(sampleScale)を考慮してサンプリング
    float3 d = float3(texelSize * sampleScale, 0.0);

    float4 s = 0;

    // 3x3 Tent Filter Pattern
    // 周辺8点は重み1.0, 中心は重み4.0, 合計12.0
    
    s += g_srcTex.Sample(g_ss, uv - d.xz); // (-1, -1)
    s += g_srcTex.Sample(g_ss, uv + d.xz); // ( 1,  1)
    s += g_srcTex.Sample(g_ss, uv - d.zy); // (-1,  1)
    s += g_srcTex.Sample(g_ss, uv + d.zy); // ( 1, -1)

    s += g_srcTex.Sample(g_ss, uv - d.xy); // (-1,  0)
    s += g_srcTex.Sample(g_ss, uv + d.xy); // ( 1,  0)
    s += g_srcTex.Sample(g_ss, uv + float2(d.x, -d.y)); // ( 0, -1) ※URP実装に準拠
    s += g_srcTex.Sample(g_ss, uv + float2(-d.x, d.y)); // ( 0,  1)

    // Center
    s += g_srcTex.Sample(g_ss, uv) * 4.0;

    return s * (1.0 / 12.0);
}

// ================================================
// 最終合成
// 関数名: FinalApplyPS (維持)
// ================================================
float4 FinalApplyPS(PSInput In) : SV_Target0
{
    float4 color = g_srcTex.Sample(g_ss, In.UV);
    return color * g_Intensity;
}