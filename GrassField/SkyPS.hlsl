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
	float3 Dir : TEXCOORD;
};

float4 PS(PS_INPUT input) : SV_Target0
{
	float3 dir = normalize(input.Dir);
	float3 sun = normalize(sunDirection.xyz);

	float3 zenith = float3(0.06f, 0.09f, 0.28f);
	float3 horizon = float3(1.0f, 0.42f, 0.16f);
	float3 belowHorizon = float3(0.12f, 0.07f, 0.05f);

	// Vertical gradient: dir.y is the sine of the elevation angle.
	// pow(h, 0.45) keeps the warm band thin near the horizon.
	float h = dir.y;
	float3 colour;
	if (h > 0.0f)
	{
		colour = lerp(horizon, zenith, pow(saturate(h), 0.45f));
	}
	else
	{
		colour = lerp(horizon, belowHorizon, saturate(-h * 4.0f));
	}

	// Sun: cos(angle) between view direction and sun direction.
	// A low power gives a wide glow, a very high power gives a small sharp disc.
	float sunAmount = saturate(dot(dir, sun));
	colour += sunColour.rgb * ((pow(sunAmount, 6.0f) * 0.35f) + (pow(sunAmount, 900.0f) * 8.0f));

	return float4(colour, 1.0f);
}
