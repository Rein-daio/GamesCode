#ifndef KD_LIGHTING_COMMON_INCLUDED
#define KD_LIGHTING_COMMON_INCLUDED

// 16サンプル Poisson Disk
static const float2 g_poissonDisk16[16] = {
    float2( -0.94201624, -0.39906216 ),
    float2( 0.94558609, -0.76890725 ),
    float2( -0.094184101, -0.92938870 ),
    float2( 0.34495938, 0.29387760 ),
    float2( -0.91588581, 0.45771432 ),
    float2( -0.81544232, -0.87912464 ),
    float2( -0.38277543, 0.27676845 ),
    float2( 0.97484398, 0.75648379 ),
    float2( 0.44323325, -0.97511554 ),
    float2( 0.53742981, -0.47373420 ),
    float2( -0.26496911, -0.41893023 ),
    float2( 0.79197514, 0.19090188 ),
    float2( -0.24188840, 0.99706507 ),
    float2( -0.81409955, 0.91437590 ),
    float2( 0.19984126, 0.78641367 ),
    float2( 0.14383161, -0.14100790 )
};

// インターリーブ勾配ノイズ
float InterleavedGradientNoise(float2 screenPos)
{
    float3 magic = float3(0.06711056f, 0.00583715f, 52.9829189f);
    return frac(magic.z * frac(dot(screenPos, magic.xy)));
}


uint PointShadowFace(float3 direction)
{
    float3 magnitude = abs(direction);
    if (magnitude.x >= magnitude.y && magnitude.x >= magnitude.z) return direction.x >= 0 ? 0 : 1;
    if (magnitude.y >= magnitude.z) return direction.y >= 0 ? 2 : 3;
    return direction.z >= 0 ? 4 : 5;
}

float EvaluatePointShadow(float3 worldPosition, float3 lightPosition, float NdotL)
{
    float3 direction = worldPosition - lightPosition;
    uint face = PointShadowFace(direction);
    float4 projected = mul(float4(worldPosition, 1), g_PL_ShadowVP[face]);
    if (projected.w <= 0) return 1;
    float3 ndc = projected.xyz / projected.w;
    if (ndc.z < 0 || ndc.z > 1) return 1;

    uint width, height, layers;
    g_pointLightShadowMap.GetDimensions(width, height, layers);
    if (width == 0 || height == 0 || layers < 6) return 1;
    // Offset directions in world space and reselect the face for every tap.
    // This lets the filter cross face boundaries instead of clamping at seams.
    float3 unitDirection = normalize(direction);
    float3 reference = abs(unitDirection.y) > 0.99 ? float3(1,0,0) : float3(0,1,0);
    float3 tangent = normalize(cross(reference, unitDirection));
    float3 bitangent = cross(unitDirection, tangent);
    float footprint = 2.0 * max(abs(direction.x), max(abs(direction.y), abs(direction.z))) / float(width);
    float bias = g_PL_ShadowBias * (1.0 + 2.0 * (1.0 - NdotL));
    float shadow = 0;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            float3 sampleDirection = direction + (tangent * x + bitangent * y) * footprint;
            uint sampleFace = PointShadowFace(sampleDirection);
            float4 samplePosition = mul(float4(lightPosition + sampleDirection, 1), g_PL_ShadowVP[sampleFace]);
            float3 sampleNdc = samplePosition.xyz / samplePosition.w;
            float2 uv = sampleNdc.xy * float2(0.5, -0.5) + 0.5;
            shadow += g_pointLightShadowMap.SampleCmpLevelZero(g_ss_comparison,
                float3(uv, sampleFace), sampleNdc.z - bias);
        }
    }
    return shadow / 9.0;
}

float EvaluateDirectionalShadow(VSOutput In, float camDist, float NdotL)
{
    float shadow = 1;
    if (g_DL_ShadowPower > 0)
    {
        // カスケード選択
        uint cascadeIndex = 0;
        if (camDist > g_DL_CascadeSplits[0]) cascadeIndex = 1;
        if (camDist > g_DL_CascadeSplits[1]) cascadeIndex = 2;

        float4 liPos = mul(float4(In.wPos, 1), g_DL_mLightVP[cascadeIndex]);
        liPos.xyz /= liPos.w;

        // 深度マップの範囲内？
        if (abs(liPos.x) <= 1 && abs(liPos.y) <= 1 && liPos.z <= 1)
        {
            // 射影座標 -> UV座標へ変換
            float2 uv = liPos.xy * float2(1, -1) * 0.5 + 0.5;

				// ライトカメラからの距離を、バイアス分減らす(シャドウアクネ対策)
            float bias = g_DL_DirLightShadowBias * tan(acos(NdotL));
            bias = clamp(bias, 0, 0.0001); // シャドウアクネ対策用バイアス
            float z = liPos.z - bias; // シャドウアクネ対策

            // 画面のサイズ
            float2 pxSize;
            float elements;
            float levels;
            g_dirLightShadowMap.GetDimensions(0, pxSize.x, pxSize.y, elements, levels);

            // ランダム回転
            float noise = InterleavedGradientNoise(In.Pos.xy);
            float s = sin(noise * 6.28318530718);
            float c = cos(noise * 6.28318530718);
            float2x2 rot = float2x2(c, -s, s, c);

				// ポワソンサンプリングで、周辺のピクセルを影判定
            shadow = 0;
            for (int i = 0; i < 16; i++)
            {
                // 回転させたオフセット
                float2 offset = mul(g_poissonDisk16[i], rot) / pxSize;
                shadow += g_dirLightShadowMap.SampleCmpLevelZero(g_ss_comparison, float3(uv + offset, cascadeIndex), z);
            }
            shadow /= 16.0;

            // 影の濃さ
            shadow = lerp(1.0, shadow, g_DL_ShadowPower);
        }
    }
    return shadow;
}

float EvaluateSpotShadow(float3 worldPosition, SpotLight light, float NdotL)
{
    float shadow = 1;
    if (light.EnableShadow > 0)
    {
        float4 projected = mul(float4(worldPosition, 1), light.mLightVP);
        if (projected.w > 0)
        {
            float3 ndc = projected.xyz / projected.w;
            if (all(abs(ndc.xy) <= 1) && ndc.z >= 0 && ndc.z <= 1)
            {
                float2 uv = ndc.xy * float2(0.5, -0.5) + 0.5;
                uint width, height;
                g_spotLightShadowMap.GetDimensions(width, height);
                float2 texel = 1.0 / float2(width, height);
                float depth = ndc.z - light.ShadowBias * (1.0 + 2.0 * (1.0 - NdotL));
                shadow = 0;
                [unroll]
                for (int y = -1; y <= 1; ++y)
                {
                    [unroll]
                    for (int x = -1; x <= 1; ++x)
                        shadow += g_spotLightShadowMap.SampleCmpLevelZero(g_ss_comparison, uv + float2(x,y) * texel, depth);
                }
                shadow /= 9.0;
            }
        }
    }

    return shadow;
}

// Keep light color, distance/cone attenuation and visibility separate so each
// shading model can decide how to combine them. This is not a GPU buffer.
struct LightData
{
    float3 direction;
    float3 color;
    float attenuation;
    float cone;
    float shadow;
    bool punctual;
};

LightData GetDirectionalLight(VSOutput input, float cameraDistance, float3 normal)
{
    LightData data;
    data.direction = -g_DL_Dir;
    data.color = g_DL_Color;
    data.attenuation = 1;
    data.cone = 1;
    data.shadow = EvaluateDirectionalShadow(input, cameraDistance,
        saturate(dot(normal, data.direction)));
    data.punctual = false;
    return data;
}

// Only geometric range tests belong here. Back-face rejection belongs to the
// shading model, allowing future models to shade the unlit side differently.
bool GetPointLight(int index, float3 worldPosition, out LightData data)
{
    data = (LightData)0;
    PointLight light = g_PL[index];
    float3 toLight = light.Pos - worldPosition;
    float distanceSquared = dot(toLight, toLight);
    if (light.Radius <= 0 || distanceSquared <= 1e-8 || distanceSquared >= light.Radius * light.Radius)
        return false;
    float distanceToLight = sqrt(distanceSquared);
    data.direction = toLight / distanceToLight;
    data.color = light.Color;
    data.attenuation = saturate(1.0 - distanceToLight / light.Radius);
    data.attenuation *= data.attenuation;
    data.cone = 1;
    data.shadow = 1;
    data.punctual = true;
    return true;
}

bool GetSpotLight(int index, float3 worldPosition, out LightData data)
{
    data = (LightData)0;
    SpotLight light = g_SL[index];
    float3 toLight = light.Pos - worldPosition;
    float distanceSquared = dot(toLight, toLight);
    if (light.Range <= 0 || distanceSquared <= 1e-8 || distanceSquared >= light.Range * light.Range)
        return false;
    float distanceToLight = sqrt(distanceSquared);
    data.direction = toLight / distanceToLight;
    float coneCosine = dot(light.Dir, -data.direction);
    if (coneCosine < light.OuterCorn) return false;
    float coneWidth = light.InnerCorn - light.OuterCorn;
    data.cone = coneWidth > 1e-6 ? saturate((coneCosine - light.OuterCorn) / coneWidth) : 1.0;
    data.cone = data.cone * data.cone * (3.0 - 2.0 * data.cone);
    data.color = light.Color;
    data.attenuation = saturate(1.0 - distanceToLight / light.Range);
    data.attenuation *= data.attenuation;
    data.shadow = 1;
    data.punctual = true;
    return true;
}
#endif
