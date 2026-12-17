#ifndef KD_LIT_PASS_INCLUDED
#define KD_LIT_PASS_INCLUDED
VSOutput VS(  float4 pos : POSITION,  // 頂点座標
                float2 uv : TEXCOORD0,  // テクスチャUV座標
                float3 tangent : TANGENT,// 接線ベクトル
                float3 normal : NORMAL  // 法線ベクトル
//                float4 color : COLOR
){
    VSOutput Out;

    // 座標変換
    Out.Pos = mul(pos, g_mW);       // ローカル座標系 -> ワールド座標系へ変換
    Out.wPos = Out.Pos.xyz;
    Out.Pos = mul(Out.Pos, g_mV);   // ワールド座標系 -> ビュー座標系へ変換
    Out.Pos = mul(Out.Pos, g_mP);   // ビュー座標系 -> 射影座標系へ変換

    // 法線
    Out.wT = normalize(mul(tangent, (float3x3)g_mW));
    Out.wN = normalize(mul(normal, (float3x3)g_mW));
    Out.wB = normalize(cross(Out.wN, Out.wT));

    // UV座標
    Out.UV = uv;

    // 出力
    return Out;
}

// The entry shader supplies ApplyMaterialCoverage and ModifySurface.
// Their implementations are selected at compile time, not by a runtime branch.
PSOutput PS(VSOutput input)
{
    float coverage = ApplyMaterialCoverage(input.UV);
    SurfaceData surface = BuildSurface(input);
    ModifySurface(input, coverage, surface);

    float3 toCamera = g_CamPos - input.wPos;
    float cameraDistance = length(toCamera);
    float3 color = EvaluateLighting(input, surface, normalize(toCamera), cameraDistance);
    if (g_DistanceFogDensity > 0)
    {
        float distance = cameraDistance * g_DistanceFogDensity;
        float fog = saturate(1.0 / exp(distance * distance));
        color = lerp(g_DistanceFogColor, color, fog);
    }
    PSOutput output;
    output.color = float4(color + surface.emissionAfterFog, surface.baseColor.a);
    output.normal = float4(surface.normal * 0.5 + 0.5, 1);
    output.metallicRoughness = float4(surface.metallic, surface.roughness, 0, 1);
    return output;
}
#endif
