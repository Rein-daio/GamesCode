struct VSInput
{
    float2 pos : POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

struct VSOutput
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

// ★ main に変更
VSOutput main(VSInput input)
{
    VSOutput output;
    output.pos = float4(input.pos, 0, 1);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}

// ★ main に変更
float4 mainPS(VSOutput input) : SV_Target
{
    float dist = length(input.uv);

    float alpha = 1.0 - smoothstep(0.75, 1.0, dist);
    if (alpha <= 0.001)
    {
        discard;
    }

    return float4(input.color.rgb, input.color.a * alpha);
}
