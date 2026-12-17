//#include "inc_KdShaderCore.hlsli"

#ifndef KdLIGHTNING_INCLUDE
#define KdLIGHTNING_INCLUDE
Texture2D g_dissolveMap_white : register(t0);
Texture2D g_baseMap_white : register(t1);

float3 CalculateLighting(float3 baseColor, float3 worldPos, float3 worldNormal, float3 SpecularColor, float shining)
{
    //面の法線(線形保管のために正規化)
    float3 N = normalize(worldNormal); //面の法線
    float3 L = normalize(-g_DL_Dir); //光の方向
    //NとLがそろっているか
    float NdotL = dot(N, L);
    NdotL = saturate(NdotL);
    //1に近いほど向かい合っている
    float3 diffuse = baseColor.rgb * NdotL * g_DL_Color;
    
    
    float3 V = normalize(g_CamPos - worldPos); //視線ベクトル
    float3 harf = L + V; //反射ベクトル
    float3 H = harf * rsqrt(max(dot(harf, harf), 0.00001f)); //反射ベクトルの正規化
    float specular = 0;
    float3 specularColor = float3(0, 0, 0); //スペキュラの色
    //光源とカメラが面の表側にある時だけ
    if (NdotL > 0.0f && dot(N, H) > 0.0f)
    {
        specular = saturate(dot(N, H)); //スペキュラの強さ
        float shininess = max( shining, 1.0f); //スペキュラの鋭さ
        specular = pow(specular, shininess); //スペキュラの強さを鋭くする
    }
    specularColor = g_DL_Color * specular * SpecularColor; //光の色を反映
    float3 anbient = g_AmbientLight.rgb * baseColor.rgb; //環境光の色を反映
    
    return diffuse + specularColor + anbient;
}

#endif