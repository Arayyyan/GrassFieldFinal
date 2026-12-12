// 2D UI: positions arrive already in normalised device coordinates (the CPU converts from pixels)
struct VS_INPUT
{
	float2 Pos : POSITION;
	float2 TexCoords : TEXCOORD0;
	float4 Colour : COLOR;
	float Mode : TEXCOORD1; // 0 = solid colour, 1 = text, 2 = bold text
};

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float2 TexCoords : TEXCOORD0;
	float4 Colour : COLOR;
	float Mode : TEXCOORD1;
};

PS_INPUT VS(VS_INPUT input)
{
	PS_INPUT output;
	output.Pos = float4(input.Pos, 0.0f, 1.0f);
	output.TexCoords = input.TexCoords;
	output.Colour = input.Colour;
	output.Mode = input.Mode;
	return output;
}
