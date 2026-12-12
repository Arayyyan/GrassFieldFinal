Texture2D albedoTex : register(t0);
SamplerState samplerLinear : register(s0);

cbuffer lightBuffer
{
	float4 sunDirection; // xyz: towards the sun
	float4 sunColour;
	float4 skyAmbient;
	float4 groundAmbient;
	float4 cameraPosition; // xyz: camera, used for translucency
	float4 material;       // x: translucency (0 for trees, ~0.5 for thin petals and leaves)
};

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float3 Normal : NORMAL;
	float3 WorldPos : TEXCOORD1;
	float2 TexCoords : TEXCOORD0;
};

float4 PS(PS_INPUT input, bool isFrontFace : SV_IsFrontFace) : SV_Target0
{
	float4 albedo = albedoTex.Sample(samplerLinear, input.TexCoords);
	// Alpha testing: the shrub's petal and flower cut-outs are flat cards; their alpha (from the mask)
	// marks which texels are actually petal. Anything below 0.5 isn't drawn at all.
	// (The acacia's texture has no alpha, i.e. 1 everywhere, so it always passes.)
	if (albedo.a < 0.5f)
	{
		discard;
	}

	// Cards are seen from both sides: flip the normal on the back face
	float3 n = normalize(input.Normal);
	if (!isFrontFace)
	{
		n = -n;
	}
	float3 sun = normalize(sunDirection.xyz);
	float3 v = normalize(cameraPosition.xyz - input.WorldPos);

	float diffuse = max(dot(n, sun), 0.0f);
	float3 ambient = lerp(groundAmbient.rgb, skyAmbient.rgb, (n.y * 0.5f) + 0.5f);
	// Thin leaves and petals let light through when you look towards the sun
	float backlight = pow(saturate(dot(-v, sun)), 4.0f) * material.x;

	float3 colour = albedo.rgb * ((sunColour.rgb * (diffuse + backlight)) + ambient);
	return float4(colour, 1.0f);
}
