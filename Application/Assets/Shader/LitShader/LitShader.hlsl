#include "inc_KdShaderCore.hlsli"
#include "../LitShader/inc_PBRCommon.hlsli"

cbuffer cbPerMaterial : register(b0)
{
#include "../Common/LitMaterialFields.hlsli"
};

#include "../Common/LitSurface.hlsli"

// Standard Lit keeps every pixel and leaves the surface unchanged.
float ApplyMaterialCoverage(float2 uv) { return 0; }
void ModifySurface(VSOutput input, float coverage, inout SurfaceData surface) {}

#include "../Common/LightingCommon.hlsli"
#include "../Common/PBRLighting.hlsli"
#include "../Common/LitLighting.hlsli"
#include "../Common/LitPass.hlsli"
#include "../Common/ShadowCasterPass.hlsli"
