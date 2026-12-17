#include "inc_KdShaderCore.hlsli"

//=====================================================
// 定数バッファ
//=====================================================
cbuffer cbMaterial : register(b0)
{
    int   g_SampleCount;    // サンプル数
    float g_Radius;         // サンプリング半径
    float g_Bias;           // バイアス（自己遮蔽防止）
    float g_Intensity;      // 強度

    float g_Lumin;          // ブラーの輝度重み
    float g_Dispersion;     // ブラーの分散
    float2 g_Dir;           // ブラー方向
};

//=====================================================
// テクスチャ・サンプラ
//=====================================================
// g_colorTex           : t100
// g_normalTex          : t101
// g_depthTex           : t102
// g_dirLightShadowMap  : t103

// ブラー用入力テクスチャ
Texture2D g_inputTex : register(t0);

//=====================================================
// 構造体
//=====================================================
struct VSOutputIn
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};

//=====================================================
// Vertex Shader
//=====================================================
VSOutputIn SSAO( uint id : SV_VertexID )
{
    VSOutputIn output;
    
    // 全画面三角形の生成
    // id: 0 -> (-1, -1), 1 -> (-1, 3), 2 -> (3, -1)
    float2 uv = float2((id << 1) & 2, id & 2);
    output.Pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    output.UV = uv;
    
    return output;
}

VSOutputIn BilateralBlur( uint id : SV_VertexID )
{
    return SSAO(id);
}

//=====================================================
// ユーティリティ関数
//=====================================================

// ビュー空間の座標を復元
float3 GetViewPos(float2 uv, float depth)
{
    // クリップ空間座標 (-1 ~ 1)
    float4 clipPos;
    clipPos.x = (uv.x * 2.0f) - 1.0f;
    clipPos.y = (1.0f - uv.y) * 2.0f - 1.0f;
    clipPos.z = depth;
    clipPos.w = 1.0f;

    // 射影行列の逆行列でビュー空間へ
    float4 viewPos = mul(clipPos, g_mInvP);
    return viewPos.xyz / viewPos.w;
}

// 法線の復元 (0~1 -> -1~1)
float3 GetViewNormal(float2 uv)
{
    float3 normal = g_normalTex.Sample(g_ss_point_clamp, uv).rgb;
    return normalize(normal * 2.0f - 1.0f);
}

// インターリーブ勾配ノイズ (Interleaved Gradient Noise)
float InterleavedGradientNoise(float2 screenPos)
{
    float3 magic = float3(0.06711056f, 0.00583715f, 52.9829189f);
    return frac(magic.z * frac(dot(screenPos, magic.xy)));
}

// 半球サンプリング用のランダムベクトル生成
float3 GetHemisphereSample(float2 uv, float2 screenPos, int sampleIndex, int sampleCount)
{
    // インターリーブ勾配ノイズで回転角度を決定
    float noise = InterleavedGradientNoise(screenPos);
    
    // 黄金角によるサンプリング
    float phi = (sampleIndex + noise) * 2.39996323f; // Golden Angle
    float theta = acos(1.0f - (float(sampleIndex) + 0.5f) / float(sampleCount)); // 均等分布

    // 球面座標 -> 直交座標
    float3 sampleDir;
    sampleDir.x = sin(theta) * cos(phi);
    sampleDir.y = sin(theta) * sin(phi);
    sampleDir.z = cos(theta);

    // 半径のランダム化 (中心に集める)
    float scale = (float)sampleIndex / (float)sampleCount;
    scale = lerp(0.1f, 1.0f, scale * scale);
    
    return sampleDir * scale;
}

//=====================================================
// SSAO Pixel Shader
//=====================================================
float4 SSAOPS(VSOutputIn input) : SV_TARGET
{
    float2 uv = input.UV;
    float2 screenPos = input.Pos.xy;

    // 深度と法線の取得
    float depth = g_depthTex.Sample(g_ss_point_clamp, uv).r;
    
    // 背景などは除外 (深度が1.0に近い場合)
    if (depth >= 1.0f) return float4(1, 1, 1, 1);

    float3 viewPos = GetViewPos(uv, depth);
    float3 viewNormal = GetViewNormal(uv);

    // サンプリング半径の調整 (遠くにあるほど半径を小さく見せる必要はないが、ピクセル単位では小さくなる)
    // ここではワールド空間での一定半径を使用するため、ビュー空間での計算で自動的に処理される

    float occlusion = 0.0f;

    [loop]
    for(int i = 0; i < g_SampleCount; ++i)
    {
        // サンプリング方向の生成 (接空間)
        float3 sampleDir = GetHemisphereSample(uv, screenPos, i, g_SampleCount);
        
        // 法線方向に向ける (法線半球)
        // 簡易的な方法: 法線との内積が負なら反転
        if(dot(sampleDir, viewNormal) < 0)
        {
            sampleDir = -sampleDir;
        }

        // サンプリング位置 (ビュー空間)
        float3 samplePos = viewPos + sampleDir * g_Radius;

        // サンプリング位置をクリップ空間へ投影してUV座標を求める
        float4 offsetClip = mul(float4(samplePos, 1.0f), g_mP);
        float2 offsetUV = offsetClip.xy / offsetClip.w;
        offsetUV.x = offsetUV.x * 0.5f + 0.5f;
        offsetUV.y = -offsetUV.y * 0.5f + 0.5f;

        // サンプリング位置の深度を取得
        float sampleDepth = g_depthTex.SampleLevel(g_ss_point_clamp, offsetUV, 0).r;
        float3 sampleActualPos = GetViewPos(offsetUV, sampleDepth);

        // 範囲チェック (Range Check)
        // サンプリング点と実際のジオメトリの距離が離れすぎている場合は遮蔽とみなさない
        float rangeCheck = smoothstep(0.0f, 1.0f, g_Radius / abs(viewPos.z - sampleActualPos.z));

        // 遮蔽判定
        // サンプリング点のZ値(samplePos.z)が、実際のジオメトリのZ値(sampleActualPos.z)より奥にある場合、遮蔽されている
        // ビュー空間ではZは奥がプラスの場合とマイナスの場合があるが、ここではGetViewPosの実装依存
        // 一般的にビュー空間は右手系なら奥がマイナス、左手系なら奥がプラス
        // DirectX(左手系)の標準では奥がプラス
        if (sampleActualPos.z < samplePos.z - g_Bias)
        {
            occlusion += rangeCheck;
        }
    }

    occlusion = 1.0f - (occlusion / float(g_SampleCount)) * g_Intensity;
    
    return float4(occlusion, occlusion, occlusion, 1.0f);
}

//=====================================================
// Bilateral Blur Pixel Shader
//=====================================================
// ガウス重み計算
float GetGaussianWeight(float x, float sigma)
{
    return 0.39894228f * exp(-0.5f * x * x / (sigma * sigma)) / sigma;
}

float4 BilateralBlurPS(VSOutputIn input) : SV_TARGET
{
    float2 uv = input.UV;
    
    // 中心ピクセルの情報
    float centerDepth = g_depthTex.Sample(g_ss_point_clamp, uv).r;
    float3 centerNormal = GetViewNormal(uv);
    float4 centerColor = g_inputTex.Sample(g_ss_point_clamp, uv);
    
    float totalWeight = 0.0f;
    float4 totalColor = 0.0f;

    // カーネルサイズ (奇数)
    const int kernelSize = 5;
    const int halfKernel = kernelSize / 2;

    // ブラー方向 (C++側から g_Dir で渡す想定だが、ここでは簡易的に固定または定数バッファで制御)
    // 実際には2パスで行うため、外部から方向ベクトルをもらう必要がある
    // ここでは cbMaterial に g_Dummy を使って方向を入れるか、
    // 既存のコードに合わせて g_direction (float2) を使う想定にする
    // しかし cbMaterial にはないので、シェーダー引数として定義されていない変数を使うことになる
    // 既存コードでは m_material->SetValue<KdVector2>(1, "g_direction", ...) としていたので
    // ここでも定数バッファ b1 を定義するか、cbMaterialに追加する必要がある
    // 今回は cbMaterial に追加していないので、既存の仕組み(b1)を使うと仮定して定義を追加する

    float2 texelSize = 1.0f / float2(1280, 720); // 仮サイズ、実際にはテクスチャサイズが必要

    for (int i = -halfKernel; i <= halfKernel; ++i)
    {
        // サンプリングUV
        // g_Dir は float2(1/width, 0) または float2(0, 1/height)
        // ここでは外部から渡される g_Dir を使用する前提
        // しかし定義がないので、一旦単純なボックスフィルタか、
        // もしくはコード内で定義を追加する
        
        // ★修正: g_Dir を使用するために定数バッファ定義を追加
        // 下記の cbuffer cbBlur : register(b1) を参照
        
        float2 offset = float2(i, i) * g_Dir; 
        float2 sampleUV = uv + offset;

        float sampleDepth = g_depthTex.Sample(g_ss_point_clamp, sampleUV).r;
        float3 sampleNormal = GetViewNormal(sampleUV);
        float4 sampleColor = g_inputTex.Sample(g_ss_point_clamp, sampleUV);

        // 重み計算
        
        // 1. 空間的重み (Gaussian)
        float weightSpace = GetGaussianWeight(float(i), g_Dispersion);

        // 2. 深度による重み (エッジ保存)
        float weightDepth = 1.0f / (0.0001f + abs(centerDepth - sampleDepth) * 100.0f);

        // 3. 法線による重み (エッジ保存)
        float weightNormal = pow(max(0, dot(centerNormal, sampleNormal)), 32.0f);

        float weight = weightSpace * weightDepth * weightNormal;

        totalColor += sampleColor * weight;
        totalWeight += weight;
    }

    return totalColor / (totalWeight + 0.0001f);
}

// ブラー方向用の定数バッファ

