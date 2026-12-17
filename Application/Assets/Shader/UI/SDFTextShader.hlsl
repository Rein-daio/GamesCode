//================================================
// SDF Text Shader (Signed Distance Field)
//================================================

#include "inc_KdShaderCore.hlsli"

// ============================================
// マテリアル定数バッファ (slot 0)
// ============================================
cbuffer cbMaterial : register(b0)
{
	float4 OutlineColor;  // アウトラインカラー
	float OutlineWidth;   // アウトラインしきい値 (0.0 ~ 0.5)
	float3 _padding;      // 16バイト境界に合わせたパディング
};

// ============================================
// 頂点入力/出力構造体
// ============================================
struct VSInput
{
	float3 Pos   : POSITION;
	float2 UV    : TEXCOORD0;
	float4 Color : COLOR0;
};

struct VSOutput
{
	float4 Pos   : SV_Position;
	float4 Color : COLOR0;
	float2 UV    : TEXCOORD0;
};

// ============================================
// 頂点シェーダー
// ============================================
VSOutput VS(VSInput In)
{
	VSOutput Out;
	
	// ワールド行列を掛け、UI正投影行列を掛けてクリップ空間へ
	Out.Pos = mul(float4(In.Pos, 1.0f), g_mW);
	Out.Pos = mul(Out.Pos, g_mUIP);
	
	Out.UV = In.UV;
	Out.Color = In.Color;
	
	return Out;
}

// ============================================
// ピクセルシェーダー
// ============================================
float4 PS(VSOutput In) : SV_TARGET
{
	// テクスチャサンプリング
	float4 texColor = g_colorTex.Sample(g_ss_linear_clamp, In.UV);

	// MSDF (Multi-channel Signed Distance Field) の場合は RGB の中央値が距離になる
	// median(r, g, b) = max(min(r, g), min(max(r, g), b))
	float distance = max(min(texColor.r, texColor.g), min(max(texColor.r, texColor.g), texColor.b));
	
	// 通常のスプライト（RGBが白でAlphaにマスクがある場合など）にも暫定対応するため
	// Alphaチャンネルも距離の補助として使用する（SDFならAlphaに入っていることもあるため）
	distance = min(distance, texColor.a);
	
	// fwidth()でスクリーン上におけるピクセル距離の変化量を測り、
	// 拡大/縮小率に依存しない均一なアンチエイリアスの幅を求める
	float smoothing = fwidth(distance);
	
	// 基本の文字アルファ (0.5が文字の境界)
	float alpha = smoothstep(0.5 - smoothing, 0.5 + smoothing, distance);
	
	// インデックスカラー＋頂点カラー＋定数バッファ色
	float4 baseColor = In.Color * g_Color;
	float4 finalColor;
	
	if (OutlineWidth > 0.0)
	{
		// 0.5 - OutlineWidth で計算した外側の境界
		float outlineThreshold = 0.5 - OutlineWidth;
		float outlineAlpha = smoothstep(outlineThreshold - smoothing, outlineThreshold + smoothing, distance);
		
		// アウトライン領域とテキスト本体領域との補間割合
		// テキスト本体の領域(alpha)が高いほどbaseColorの色になる
		finalColor.rgb = lerp(OutlineColor.rgb, baseColor.rgb, alpha);
		finalColor.a = max(alpha, outlineAlpha) * baseColor.a;
	}
	else
	{
		// アウトラインなし
		finalColor = baseColor;
		finalColor.a *= alpha;
	}
	
	if(finalColor.a <= 0.01f) discard;

	return finalColor;
}
