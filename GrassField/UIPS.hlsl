Texture2D fontTex : register(t0);
SamplerState samplerLinear : register(s0);

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float2 TexCoords : TEXCOORD0;
	float4 Colour : COLOR;
	float Mode : TEXCOORD1;
};

float4 PS(PS_INPUT input) : SV_Target0
{
	if (input.Mode < 0.5f)
	{
		return input.Colour; // solid rectangle
	}
	// Signed distance field text: the texture stores distance to the glyph's edge, 0.5 = on the edge.
	// fwidth = how much the distance changes across one screen pixel, so smoothstep over that range
	// gives an edge about one pixel wide (anti-aliased) at any text size. Bold moves the threshold out.
	float d = fontTex.Sample(samplerLinear, input.TexCoords).r;
	float edge = (input.Mode > 1.5f) ? 0.42f : 0.5f;
	float w = max(fwidth(d) * 0.7f, 0.0001f);
	float alpha = smoothstep(edge - w, edge + w, d);
	return float4(input.Colour.rgb, input.Colour.a * alpha);
}
