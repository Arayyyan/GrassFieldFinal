// Instanced static models (acacias and shrubs): world matrix per instance, plus a gentle wind sway
cbuffer instanceBuffer
{
	float4x4 VP;
	float4 wind;      // xy: direction, z: strength, w: wave speed
	float4 timeData;  // x: time in seconds, y: model height (for normalising sway)
};

struct VS_INPUT
{
	float3 Pos : POSITION;
	float3 Normal : NORMAL;
	float4 Tangent : TANGENT;
	float2 TexCoords : TEXCOORD;
	// Per-instance world matrix, one row per element (second vertex buffer, advances once per instance)
	float4 World0 : INSTANCEWORLD0;
	float4 World1 : INSTANCEWORLD1;
	float4 World2 : INSTANCEWORLD2;
	float4 World3 : INSTANCEWORLD3;
};

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float3 Normal : NORMAL;
	float3 WorldPos : TEXCOORD1; // for the view direction in the pixel shader
	float2 TexCoords : TEXCOORD0;
};

PS_INPUT VS(VS_INPUT input)
{
	PS_INPUT output;
	// The rows were built on the CPU in the column-vector convention (translation in the last column),
	// so the matrix is used as mul(matrix, columnVector).
	float4x4 world = float4x4(input.World0, input.World1, input.World2, input.World3);
	float4 worldPos = mul(world, float4(input.Pos, 1.0f));

	// Vertex animation: the model sways in the same travelling wind wave as the grass.
	// Sway grows with height above the model's base (model-space y), squared so the base stays put.
	float h = saturate(input.Pos.y / timeData.y);
	float2 windDir = normalize(wind.xy);
	float2 root = float2(world[0][3], world[2][3]); // the instance's position: translation column
	float phase = (dot(root, windDir) * 0.35f) - (timeData.x * wind.w);
	float gust = (sin(phase) * 0.6f) + 0.4f;
	worldPos.xz += windDir * gust * wind.z * 0.15f * (h * h);

	output.Pos = mul(worldPos, VP);
	output.Normal = normalize(mul((float3x3)world, input.Normal));
	output.WorldPos = worldPos.xyz;
	output.TexCoords = input.TexCoords;
	return output;
}
