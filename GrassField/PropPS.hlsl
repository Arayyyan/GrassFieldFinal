// Normal-mapped, lit static props (the soldier's rifle). Same lighting as the characters.
Texture2D albedoTex : register(t0);
Texture2D normalTex : register(t1); // must be the next descriptor after albedoTex in the heap
SamplerState samplerLinear : register(s0);

cbuffer lightBuffer
{
	float4 sunDirection; // xyz: towards the sun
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

float3 lighting(float3 n)
{
	float diffuse = max(dot(n, normalize(sunDirection.xyz)), 0.0f);
	float3 ambient = lerp(groundAmbient.rgb, skyAmbient.rgb, (n.y * 0.5f) + 0.5f);
	return (sunColour.rgb * diffuse) + ambient;
}

float4 PS(PS_INPUT input) : SV_Target0
{
	float4 albedo = albedoTex.Sample(samplerLinear, input.TexCoords);

	// Normal mapping: the normal map stores a direction in tangent space (T, B, N),
	// where T points along +u, B along +v, and N out of the surface.
	float3 N = normalize(input.Normal);
	float3 T = normalize(input.Tangent.xyz - (N * dot(N, input.Tangent.xyz))); // Gram-Schmidt: re-orthogonalise after interpolation
	float3 B = cross(N, T) * input.Tangent.w; // w = handedness, so B points along +v even where UVs are mirrored
	float3 nt = (normalTex.Sample(samplerLinear, input.TexCoords).rgb * 2.0f) - 1.0f;
	nt.y = -nt.y; // these maps use the OpenGL convention (+y up the texture); B points down it
	float3 n = normalize((T * nt.x) + (B * nt.y) + (N * nt.z));

	return float4(albedo.rgb * lighting(n), 1.0f);
}
