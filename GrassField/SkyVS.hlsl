cbuffer staticMeshBuffer
{
	float4x4 W;
	float4x4 VP;
};

struct VS_INPUT
{
	float4 Pos : POSITION;
	float3 Normal : NORMAL;
	float4 Tangent : TANGENT;
	float2 TexCoords : TEXCOORD;
};

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float3 Dir : TEXCOORD;
};

// The sky is a sphere centred on the camera. A point on a unit sphere centred
// at the origin IS the view direction to it, so the local position is passed on as the direction.
PS_INPUT VS(VS_INPUT input)
{
	PS_INPUT output;
	output.Pos = mul(input.Pos, W);
	output.Pos = mul(output.Pos, VP);
	output.Dir = input.Pos.xyz;
	return output;
}
