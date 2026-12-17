#include "inc_KdShaderCore.hlsli"

//================================
//
// SSR (Screen Space Reflection)
//
//================================

// テクスチャ
Texture2D g_InputColorTex : register(t0);				// 色
Texture2D g_InputNormalTex : register(t1);				// 法線
Texture2D g_InputDepthTex : register(t2);				// 深度
Texture2D g_InputMetallicRoughnessTex : register(t3);	// メタリック・ラフネス
Texture2D g_InputSceneColorTex : register(t4);			// シーンカラー (合成用)

// サンプラ


// 定数バッファ
cbuffer cbSSR : register(b0)
{
	float g_MaxSteps;		// 最大ステップ数
	float g_StepSize;		// ステップサイズ
	float g_Thickness;		// 厚み
	float g_tmp;
};

//================================
// 頂点シェーダ
//================================
struct VSOutput
{
	float4 Pos : SV_Position;
	float2 UV : TEXCOORD0;
};

VSOutput VS(uint id : SV_VertexID)
{
	VSOutput Out;

	// 画面全体を覆う三角形を生成
	Out.UV = float2((id << 1) & 2, id & 2);
	Out.Pos = float4(Out.UV * float2(2, -2) + float2(-1, 1), 0, 1);

	return Out;
}

//================================
// ピクセルシェーダ
//================================

// 深度からワールド座標を復元
float3 GetWorldPos(float2 uv, float depth)
{
	float4 clipPos;
	clipPos.x = uv.x * 2.0 - 1.0;
	clipPos.y = uv.y * -2.0 + 1.0;
	clipPos.z = depth;
	clipPos.w = 1.0;

	float4 worldPos = mul(clipPos, g_mInvVP);
	return worldPos.xyz / worldPos.w;
}

// ビュー空間での座標を取得
float3 GetViewPos(float2 uv, float depth)
{
	float4 clipPos;
	clipPos.x = uv.x * 2.0 - 1.0;
	clipPos.y = uv.y * -2.0 + 1.0;
	clipPos.z = depth;
	clipPos.w = 1.0;

	float4 viewPos = mul(clipPos, g_mInvP);
	return viewPos.xyz / viewPos.w;
}

// 乱数生成
float Random(float2 uv)
{
	return frac(sin(dot(uv, float2(12.9898, 78.233))) * 43758.5453);
}



float4 PS(VSOutput In) : SV_Target0
{
	// 深度取得
	float depth = g_InputDepthTex.Sample(g_ss_point_clamp, In.UV).r;
	if (depth >= 1.0) discard; // 背景は計算しない

	// ビュー座標復元
	float3 viewPos = GetViewPos(In.UV, depth);

	// 法線取得 (0.0~1.0 -> -1.0~1.0)
	float3 normal = g_InputNormalTex.Sample(g_ss_linear_clamp, In.UV).rgb * 2.0 - 1.0;
	normal = normalize(normal);

	// ビュー空間法線に変換
	float3 viewNormal = mul(normal, (float3x3)g_mV);
	viewNormal = normalize(viewNormal);

	// メタリック・ラフネス取得
	float4 mr = g_InputMetallicRoughnessTex.Sample(g_ss_linear_clamp, In.UV);
	float metallic = mr.r;
	float roughness = mr.g;

	// 反射計算が必要か？ (金属でない、または粗すぎる場合は反射しない)
	if (metallic < 0.01 || roughness > 0.8)
	{
		return 0;
	}

	// カメラへのベクトル (ビュー空間では原点がカメラなので -viewPos)
	float3 toCam = normalize(-viewPos);

	// 反射ベクトル (ビュー空間)
	float3 reflectDir = reflect(-toCam, viewNormal);

	// レイマーチング
	float3 rayPos = viewPos;
	float3 rayDir = reflectDir;
	
	// ステップサイズ調整
	float stepSize = g_StepSize;

	// Jittering (バンディング対策)
	float noise = Random(In.UV);
	rayPos += rayDir * stepSize * noise;

	float4 hitColor = 0;
	bool hit = false;

	// レイマーチング (View Space)
	for (int i = 0; i < g_MaxSteps; i++)
	{
		float3 prevRayPos = rayPos;
		rayPos += rayDir * stepSize;

		// プロジェクション変換 (View -> Clip)
		float4 projPos = mul(float4(rayPos, 1.0), g_mP);
		
		// カメラより後ろなら終了
		if (projPos.w <= 0.0) break;

		projPos.xyz /= projPos.w;

		// 画面外なら終了
		if (abs(projPos.x) > 1.0 || abs(projPos.y) > 1.0 || projPos.z < 0.0 || projPos.z > 1.0)
		{
			break;
		}

		// UV座標変換
		float2 uv = projPos.xy * float2(0.5, -0.5) + 0.5;

		// 深度バッファの深度と比較
		float currentDepth = projPos.z;
		float bufferDepth = g_InputDepthTex.SampleLevel(g_ss_point_clamp, uv, 0).r;

		// 深度バッファの方が手前にある場合、衝突の可能性あり
		if (currentDepth > bufferDepth)
		{
			// Binary Search (二分探索)
			float3 startPos = prevRayPos;
			float3 endPos = rayPos;
			float3 midPos;
			float midBufferDepth;
			float4 midProjPos;

			for (int j = 0; j < 4; j++)
			{
				midPos = (startPos + endPos) * 0.5;
				
				midProjPos = mul(float4(midPos, 1.0), g_mP);
				if (midProjPos.w <= 0.0) continue; // Safety check

				midProjPos.xyz /= midProjPos.w;
				float2 midUV = midProjPos.xy * float2(0.5, -0.5) + 0.5;
				
				midBufferDepth = g_InputDepthTex.SampleLevel(g_ss_point_clamp, midUV, 0).r;
				
				if (midProjPos.z > midBufferDepth)
				{
					endPos = midPos;
				}
				else
				{
					startPos = midPos;
				}
			}
			
			// 最終的な衝突位置
			rayPos = endPos;
			
			// UV再計算
			float4 finalProjPos = mul(float4(rayPos, 1.0), g_mP);
			if (finalProjPos.w > 0.0)
			{
				finalProjPos.xyz /= finalProjPos.w;
				uv = finalProjPos.xy * float2(0.5, -0.5) + 0.5;
				bufferDepth = g_InputDepthTex.SampleLevel(g_ss_point_clamp, uv, 0).r;

				// 厚み判定 (裏側への貫通防止)
				// ビュー空間で距離比較
				float3 hitViewPos = GetViewPos(uv, bufferDepth);
				float dist = length(rayPos - hitViewPos);

				if (dist < g_Thickness)
				{
					hit = true;
					
					// フェード処理
					float alpha = 1.0;
					
					// 画面端フェード
					float2 edge = abs(uv * 2.0 - 1.0);
					float edgeFade = 1.0 - pow(max(edge.x, edge.y), 4.0);
					alpha *= edgeFade;

					// ラフネスフェード
					alpha *= (1.0 - roughness);

					// 反射色取得
					float mipLevel = roughness * 8.0; 
					hitColor = g_InputColorTex.SampleLevel(g_ss_linear_clamp, uv, mipLevel);
					hitColor.a = alpha;
					break;
				}
			}
		}
	}

	// 元の色 (SSRパスでは使用しない)
	float4 baseColor = g_InputColorTex.Sample(g_ss_point_clamp, In.UV);

	// IBL Fallback (SSRがヒットしなかった場合)
	if (!hit)
	{
		// ワールド座標復元 (IBL用)
		float3 worldPos = GetWorldPos(In.UV, depth);

		// ワールド空間での反射ベクトル計算
		float3 toCamWorld = normalize(g_CamPos - worldPos);
		float3 reflectDirWorld = reflect(-toCamWorld, normal);
		
		// IBLサンプリング
		// ※IBLテクスチャのミップ数に合わせて調整 (通常は10程度)
		float mipLevel = roughness * 10.0; 
		hitColor = g_IBLTex.SampleLevel(g_ss_linear_clamp, reflectDirWorld, mipLevel);
		
		// IBLは常にヒット扱い
		hitColor.a = 1.0;
		hit = true;
	}

	if (hit)
	{
		// フレネル反射率 (簡易)
		float3 F0 = lerp(0.04, baseColor.rgb, metallic);
		
		// View SpaceでのFresnel計算 (toCamはView Space, viewNormalもView Space)
		float3 F = F0 + (1.0 - F0) * pow(1.0 - saturate(dot(toCam, viewNormal)), 5.0);

		// 反射色を出力 (Alphaにブレンド率を入れる)
		// RGB: Pre-multiplied Reflection Color (HitColor * F * Alpha)
		// A:   Reflection Strength (F * Alpha) -> これを使って拡散反射を減衰させる
		return float4(hitColor.rgb * F * hitColor.a, max(F.r, max(F.g, F.b)) * hitColor.a);
	}

	return 0;
}


//================================
// バイラテラルブラー用ピクセルシェーダ (合成含む)
//================================
float4 BlurPS(VSOutput In) : SV_Target0
{
	float4 reflectionColor = 0;
	float totalWeight = 0;

	// 中心ピクセルの深度と法線
	float centerDepth = g_InputDepthTex.Sample(g_ss_point_clamp, In.UV).r;
	float3 centerNormal = g_InputNormalTex.Sample(g_ss_point_clamp, In.UV).rgb * 2.0 - 1.0;
	centerNormal = normalize(centerNormal);

	// 簡易的な5x5カーネル
	const int kernelSize = 2;
	float2 texelSize = 1.0 / float2(1280, 720); // 画面サイズ (定数バッファ推奨)

	for (int y = -kernelSize; y <= kernelSize; y++)
	{
		for (int x = -kernelSize; x <= kernelSize; x++)
		{
			float2 offset = float2(x, y) * texelSize;
			float2 uv = In.UV + offset;

			// サンプリング
			float4 sampleColor = g_InputColorTex.Sample(g_ss_linear_clamp, uv);
			float sampleDepth = g_InputDepthTex.Sample(g_ss_point_clamp, uv).r;
			float3 sampleNormal = g_InputNormalTex.Sample(g_ss_point_clamp, uv).rgb * 2.0 - 1.0;
			sampleNormal = normalize(sampleNormal);

			// 重み計算
			// 1. 空間的重み (Gaussian)
			float spatialWeight = exp(-(x * x + y * y) / (2.0 * 1.0));

			// 2. 深度の重み (深度が大きく違う場合は重みを下げる)
			float depthDiff = abs(centerDepth - sampleDepth);
			float depthWeight = exp(-depthDiff * depthDiff * 1000.0); // 係数は調整が必要

			// 3. 法線の重み (法線が大きく違う場合は重みを下げる)
			float normalDot = max(0, dot(centerNormal, sampleNormal));
			float normalWeight = pow(normalDot, 32.0); // 係数は調整が必要

			// 統合重み
			float weight = spatialWeight * depthWeight * normalWeight;

			reflectionColor += sampleColor * weight;
			totalWeight += weight;
		}
	}

	if (totalWeight > 0.0)
	{
		reflectionColor /= totalWeight;
	}

	// シーンカラーと合成
	float4 baseColor = g_InputSceneColorTex.Sample(g_ss_point_clamp, In.UV);
	
	// エネルギー保存則を考慮した合成
	// Final = BaseColor * (1 - ReflectionStrength) + ReflectionColor
	// ReflectionStrength は reflectionColor.a に入っている
	float reflectionStrength = saturate(reflectionColor.a);
	return float4(baseColor.rgb * (1.0 - reflectionStrength) + reflectionColor.rgb, baseColor.a);
}
