cbuffer grassBuffer
{
	float4x4 VP;
	float4 cameraPos; // xyz: camera position, w: time in seconds
	float4 wind;      // xy: direction, z: strength, w: wave speed
	float4 grid;      // x: cell size, y: cells per side, z: fade start distance, w: fade end distance
	float4 player;    // xyz: player feet position, w: push radius
	float4 lod;       // x/y: fade-in start/end distance (inner edge of this layer), z: width scale, w: height scale
	float4 npc;       // xyz: NPC feet position, w: push radius
};

// Bend pushed away from someone standing at 'pusher' (xz), strongest up close, zero at 'radius'
float2 pushAway(float2 rootXZ, float2 pusher, float radius)
{
	float2 away = rootXZ - pusher;
	float awayLength = length(away);
	float push = saturate(1.0f - (awayLength / radius));
	if (awayLength > 0.0001f)
	{
		return (away / awayLength) * push * 1.2f;
	}
	return float2(0.0f, 0.0f);
}

struct VS_INPUT
{
	float3 Pos : POSITION; // x: across the blade (-0.5..0.5), y: t (0 root, 1 tip)
};

struct PS_INPUT
{
	float4 Pos : SV_POSITION;
	float3 Normal : NORMAL;
	float3 ViewDir : TEXCOORD0;   // from the surface towards the camera
	float T : TEXCOORD1;          // 0 at the root, 1 at the tip
	float Variation : TEXCOORD2;  // per-blade random value for colour
};

// Same terrain height function as Terrain.h (keep the two in sync)
float terrainHeight(float x, float z)
{
	return (1.5f * sin(x * 0.05f) * cos(z * 0.04f)) +
		(0.6f * sin((x * 0.13f) + 1.7f) * sin((z * 0.11f) + 0.5f));
}

// Integer hash (PCG): turns a 2D cell index plus a seed into a pseudo-random number in [0, 1).
// The same cell always gives the same number, which keeps each blade stable as the grid moves.
// Integer maths is exact on every GPU (unlike the common frac(sin(x) * 43758.5) trick,
// which can show stripes because sin loses precision for large x).
float hash(float2 cell, uint seed)
{
	int2 c = int2(cell);
	uint h = ((uint)c.x * 73856093u) ^ ((uint)c.y * 19349663u) ^ (seed * 83492791u);
	h = (h * 747796405u) + 2891336453u;
	uint word = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
	word = (word >> 22u) ^ word;
	return (float)(word >> 8) / 16777216.0f; // top 24 bits -> [0, 1)
}

PS_INPUT VS(VS_INPUT input, uint instanceID : SV_InstanceID)
{
	PS_INPUT output;

	// 1. Which grid cell is this instance? The grid is centred on the camera's cell.
	uint gridCount = (uint)grid.y;
	float cellSize = grid.x;
	float2 local = float2(instanceID % gridCount, instanceID / gridCount);
	float2 cameraCell = floor(cameraPos.xz / cellSize);
	float2 cell = cameraCell + local - (gridCount * 0.5f); // world cell index

	// 2. Random values for this cell
	float r1 = hash(cell, 1u);
	float r2 = hash(cell, 2u);
	float r3 = hash(cell, 3u);
	float r4 = hash(cell, 4u);

	// 3. Root position: jittered inside the cell, sitting on the terrain
	float2 rootXZ = (cell + float2(r1, r2)) * cellSize;
	float rootY = terrainHeight(rootXZ.x, rootXZ.y);

	float height = (0.35f + (r3 * 0.45f)) * lod.w;  // 0.35 - 0.8 in the near layer
	float width = (0.05f + (r4 * 0.04f)) * lod.z;   // 0.05 - 0.09 in the near layer, wider further out
	float yaw = r1 * 6.2831853f;          // random facing

	// Level of detail: each layer covers a ring around the camera.
	// Blades shrink to nothing at the outer edge (fade out) and grow in from the inner edge (fade in),
	// overlapping the neighbouring layer so the hand-over has no visible seam.
	float dist = length(rootXZ - cameraPos.xz);
	float fadeOut = saturate((grid.w - dist) / (grid.w - grid.z));
	float fadeIn = saturate((dist - lod.x) / (lod.y - lod.x));
	float fade = fadeOut * fadeIn;
	// No grass outside the terrain
	if (abs(rootXZ.x) > 99.0f || abs(rootXZ.y) > 99.0f)
	{
		fade = 0.0f;
	}
	height *= fade;
	width *= fade;

	// 4. Bending. The wind is a wave travelling along the wind direction:
	//    phase = (position along the wind) * frequency - time * speed
	float2 windDir = normalize(wind.xy);
	float time = cameraPos.w;
	float phase = (dot(rootXZ, windDir) * 0.35f) - (time * wind.w);
	float gust = (sin(phase) * 0.6f) + (sin((phase * 2.3f) + (r3 * 6.2831853f)) * 0.25f) + 0.4f; // 0.4 = constant lean
	float2 bend = windDir * gust * wind.z;

	// The player and the NPC push the grass away from their feet
	bend += pushAway(rootXZ, player.xz, player.w);
	bend += pushAway(rootXZ, npc.xz, npc.w);

	// t^2 keeps the root planted and moves the tip most (a parabola, roughly how a blade curves)
	float t = input.Pos.y;
	float2 offset = bend * (t * t) * height;
	// Lower the blade a little as it bends, so it doesn't look stretched
	float droop = 1.0f - (0.3f * saturate(length(bend)) * t);

	// 5. Build the world position: width along the blade's facing, height up, plus the bend
	float2 across = float2(cos(yaw), sin(yaw));
	float3 worldPos;
	worldPos.x = rootXZ.x + (across.x * input.Pos.x * width) + offset.x;
	worldPos.z = rootXZ.y + (across.y * input.Pos.x * width) + offset.y;
	worldPos.y = rootY + (t * height * droop);

	output.Pos = mul(float4(worldPos, 1.0f), VP);
	output.Normal = float3(-across.y, 0.0f, across.x); // perpendicular to the blade's width
	output.ViewDir = cameraPos.xyz - worldPos;
	output.T = t;
	output.Variation = r2;
	return output;
}
