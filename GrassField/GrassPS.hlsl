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
	float3 ViewDir : TEXCOORD0;
	float T : TEXCOORD1;
	float Variation : TEXCOORD2;
};

float4 PS(PS_INPUT input, bool isFrontFace : SV_IsFrontFace) : SV_Target0
{
	// Blades are flat and seen from both sides: flip the normal for the back face
	float3 n = normalize(input.Normal);
	if (!isFrontFace)
	{
		n = -n;
	}
	// Tilt normals towards up, so a field reads as a soft surface rather than thousands of flat cards
	n = normalize((n * 0.4f) + float3(0.0f, 0.6f, 0.0f));

	float3 sun = normalize(sunDirection.xyz);
	float3 v = normalize(input.ViewDir);

	// Colour: dark at the root (self-shadowing in the dense grass), lighter at the tip,
	// with some blades shifted towards a dry yellow
	float3 rootColour = float3(0.03f, 0.08f, 0.015f);
	float3 tipColour = lerp(float3(0.22f, 0.42f, 0.07f), float3(0.45f, 0.42f, 0.12f), input.Variation * 0.6f);
	float3 albedo = lerp(rootColour, tipColour, input.T);

	float diffuse = max(dot(n, sun), 0.0f);
	float3 ambient = lerp(groundAmbient.rgb, skyAmbient.rgb, (n.y * 0.5f) + 0.5f);

	// Translucency: when you look towards the sun through the grass, light shines through the thin tips.
	// -v points from the camera into the scene, so dot(-v, sun) is 1 when looking straight at the sun.
	float backlight = pow(saturate(dot(-v, sun)), 4.0f) * input.T;
	float3 transmitted = sunColour.rgb * backlight * 0.6f;

	float3 colour = albedo * ((sunColour.rgb * diffuse) + ambient + transmitted);
	return float4(colour, 1.0f);
}
