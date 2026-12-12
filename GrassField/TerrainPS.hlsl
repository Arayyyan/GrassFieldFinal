Texture2D albedoTex : register(t0);
Texture2D normalTex : register(t1); 
SamplerState samplerLinear : register(s0);

cbuffer lightBuffer
{
	float4 sunDirection; 
	float4 sunColour;
	float4 skyAmbient;
	float4 groundAmbient;
};

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float3 Normal : NORMAL;
	float4 Tangent : TANGENT;
	float2 TexCoords : TEXCOORD; 
};

// blend sky/ground by how much the normal faces up
float3 lighting(float3 n)
{
	float diffuse = max(dot(n, normalize(sunDirection.xyz)), 0.0f);
	float3 ambient = lerp(groundAmbient.rgb, skyAmbient.rgb, (n.y * 0.5f) + 0.5f);
	return (sunColour.rgb * diffuse) + ambient;
}

float4 PS(PS_INPUT input) : SV_Target0
{
	// The dirt texture covers 3m. Over a 200 m field a single tiling repeats visibly, so a second,
	// much larger tiling at an 19.7 m is mixed in to break up the pattern
	float2 uv = input.TexCoords / 3.0f;
	float2 uvLarge = input.TexCoords / 19.7f;
	float3 albedo = lerp(albedoTex.Sample(samplerLinear, uv).rgb, albedoTex.Sample(samplerLinear, uvLarge).rgb, 0.35f);
	// Broad patches of darker, damper soil
	float patches = (sin(input.TexCoords.x * 0.23f) * sin(input.TexCoords.y * 0.19f)) * 0.5f + 0.5f;
	albedo *= lerp(1.0f, 0.6f, patches * 0.6f);

	// Normal mapping. The terrain's tangent points along +x (= +u) and its w is -1, so
	// B = cross(N, T) * w points along +z (= +v). The dirt normal map was generated from the height
	// map with +y pointing along +v (the DirectX convention), so it maps straight onto (T, B, N).
	float3 N = normalize(input.Normal);
	float3 T = normalize(input.Tangent.xyz - (N * dot(N, input.Tangent.xyz)));
	float3 B = cross(N, T) * input.Tangent.w;
	float3 nt = (normalTex.Sample(samplerLinear, uv).rgb * 2.0f) - 1.0f;
	float3 n = normalize((T * nt.x) + (B * nt.y) + (N * nt.z));

	return float4(albedo * lighting(n), 1.0f);
}
