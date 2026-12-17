#include "inc_KdShaderCore.hlsli"

// 頂点シェーダーからピクセルシェーダーへ渡す情報。
struct VSOutput
{
    float4 Pos : SV_Position;
    float2 UV : TEXCOORD0;
    float3 wPos : TEXCOORD1;
    float3 wN : TEXCOORD2;
};

// 完成済み：座標変換の説明は後の授業で扱います。
VSOutput VS(float4 pos : POSITION, float2 uv : TEXCOORD0, float3 normal : NORMAL)
{
    VSOutput output;
    float4 worldPos = mul(pos, g_mW);
    output.Pos = mul(mul(worldPos, g_mV), g_mP);
    output.UV = uv;
    output.wPos = worldPos.xyz;

    // 逆転置行列と同じ向きの法線を求めます（非一様スケールにも対応）。
    float3x3 world = (float3x3)g_mW;
    float3x3 cofactor = float3x3(
        cross(world[1], world[2]),
        cross(world[2], world[0]),
        cross(world[0], world[1]));
    float determinant = dot(world[0], cofactor[0]);
    output.wN = normalize(mul(normal, cofactor) * (determinant < 0 ? -1.0 : 1.0));
    return output;
}
cbuffer cbPerMaterial : register(b0)
{
    float g_Shininess; 
    float3 g_specularColor;
    float4 g_baseColor;
    
};
Texture2D g_baseMap_white : register(t0);
// 授業ではここから編集します。戻り値は赤・緑・青・不透明度です。
float4 PS(VSOutput input) : SV_Target0
{
    
    float4 texColor = g_baseMap_white.Sample(g_ss_aniso_wrap, input.UV);
    float4 baseColor = texColor*g_baseColor;
    //面の法線(線形保管のために正規化)
    float3 N = normalize(input.wN); //面の法線
    float3 L = normalize(-g_DL_Dir); //光の方向
    //NとLがそろっているか
    float NdotL = dot(N, L);
    NdotL = saturate(NdotL);
    //1に近いほど向かい合っている
    float3 diffuse = baseColor.rgb * NdotL*g_DL_Color;
    
    
    float3 V = normalize(g_CamPos - input.wPos); //視線ベクトル
    float3 harf =L+V; //反射ベクトル
    float3 H = harf * rsqrt(max(dot(harf,harf), 0.00001f)); //反射ベクトルの正規化
    float specular = 0;
    float3 specularColor = float3(0, 0, 0); //スペキュラの色
    //光源とカメラが面の表側にある時だけ
    if (NdotL>0.0f&&dot(N, H)>0.0f)
    {
        specular = saturate(dot(N, H)); //スペキュラの強さ
        float shininess = max(g_Shininess, 1.0f); //スペキュラの鋭さ
        specular = pow(specular, shininess); //スペキュラの強さを鋭くする
       
    }
    specularColor = g_DL_Color * specular * g_specularColor; //光の色を反映
    float3 anbient = g_AmbientLight.rgb * baseColor.rgb; //環境光の色を反映
    return float4(diffuse + specularColor + anbient, baseColor.a); // マゼンタ。白にする場合は float4(1, 1, 1, 1)。
}
