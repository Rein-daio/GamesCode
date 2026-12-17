#ifndef KD_LIT_LIGHTING_INCLUDED
#define KD_LIT_LIGHTING_INCLUDED

// The entry shader includes LightingCommon and a shading model before this file.
// Light traversal and shadow sampling are shared by all shading models.
float3 EvaluateLighting(VSOutput input, SurfaceData surface, float3 vCam, float camDist)
{
    LightingContext context = BuildLightingContext(surface, vCam);
    float3 color = 0;

    LightData directional = GetDirectionalLight(input, camDist, surface.normal);
    if (ShouldShadeLight(context, directional))
        color += ShadeDirectLight(context, directional);

    [loop]
    for (int lightIndex = 0; lightIndex < clamp(g_PL_Count, 0, KD_MAX_POINT_LIGHTS); ++lightIndex)
    {
        LightData light;
        if (!GetPointLight(lightIndex, input.wPos, light)) continue;
        if (!ShouldShadeLight(context, light)) continue;
        [branch]
        if (lightIndex == g_PL_ShadowIndex)
            light.shadow = EvaluatePointShadow(input.wPos, g_PL[lightIndex].Pos,
                saturate(dot(surface.normal, light.direction)));
        color += ShadeDirectLight(context, light);
    }

    [loop]
    for (int spotIndex = 0; spotIndex < clamp(g_SL_Count, 0, 10); ++spotIndex)
    {
        LightData light;
        if (!GetSpotLight(spotIndex, input.wPos, light)) continue;
        if (!ShouldShadeLight(context, light)) continue;
        light.shadow = EvaluateSpotShadow(input.wPos, g_SL[spotIndex],
            saturate(dot(surface.normal, light.direction)));
        color += ShadeDirectLight(context, light);
    }

    ApplyIndirectLighting(context, surface, color);
    return color;
}
#endif
