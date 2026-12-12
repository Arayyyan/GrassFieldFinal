#pragma once

#include "core.h"
#include "Maths.h"
#include "Mesh.h"
#include "Shaders.h"
#include "PSOManager.h"
#include "Lighting.h"
#include <vector>

// Grass drawn with instancing; draw() fills "cbuffer grassBuffer" in GrassVS.hlsl (all float4 / float4x4, so no packing surprises)
// One ring of grass around the camera. Further rings use bigger cells (fewer blades)
// with wider blades, so the field still looks full at a distance: level of detail.
struct GrassLayer
{
	float cellSize;       // spacing between blades
	unsigned int gridCount; // cells per side (gridCount * cellSize / 2 must exceed fadeEnd)
	float fadeInStart, fadeInEnd;   // inner edge: blades grow in over this range
	float fadeOutStart, fadeOutEnd; // outer edge: blades shrink away over this range
	float widthScale, heightScale;

	unsigned int numInstances() const { return gridCount * gridCount; }
};

class Grass
{
public:
	Mesh blade;

	// Near, mid and far rings. Each fades in over the same range the previous one fades out.
	// A negative fade-in range means "no inner edge" (the near layer starts at the player).
	GrassLayer layers[3] = {
		{ 0.22f, 384, -2.0f, -1.0f,   30.0f,  41.0f,  1.0f, 1.0f },  // near:  ~147k blades, out to 41 m
		{ 0.55f, 408, 30.0f, 41.0f,   90.0f, 110.0f,  4.0f, 1.2f },  // mid:   ~166k blades, out to 110 m
		{ 1.60f, 356, 90.0f, 110.0f, 250.0f, 280.0f, 12.0f, 1.5f },  // far:   ~127k blades, the rest of the terrain
	};

	Vec4 wind = Vec4(1.0f, 0.3f, 0.35f, 1.6f); // xy: direction, z: strength, w: wave speed
	float pushRadius = 1.2f;                    // how far the player's push reaches

	// One blade, 1 unit tall and 1 unit wide at the root, tapering to a point:
	// 4 rows of left/right pairs + a tip = 9 vertices, 7 triangles
	void init(Core* core)
	{
		std::vector<GRASS_VERTEX> vertices;
		const int rows = 4;
		for (int i = 0; i < rows; i++)
		{
			float t = (float)i / rows;          // 0, 0.25, 0.5, 0.75
			float halfWidth = 0.5f * (1.0f - t); // linear taper
			vertices.push_back({ Vec3(-halfWidth, t, 0.0f) });
			vertices.push_back({ Vec3(halfWidth, t, 0.0f) });
		}
		vertices.push_back({ Vec3(0.0f, 1.0f, 0.0f) }); // tip

		std::vector<unsigned int> indices;
		for (int i = 0; i < rows - 1; i++)
		{
			unsigned int l0 = i * 2, r0 = l0 + 1, l1 = l0 + 2, r1 = l0 + 3;
			indices.push_back(l0); indices.push_back(l1); indices.push_back(r0);
			indices.push_back(r0); indices.push_back(l1); indices.push_back(r1);
		}
		unsigned int lastL = (rows - 1) * 2;
		indices.push_back(lastL); indices.push_back(rows * 2); indices.push_back(lastL + 1);

		blade.init(core, &vertices[0], sizeof(GRASS_VERTEX), (int)vertices.size(), &indices[0], (int)indices.size());
		blade.inputLayoutDesc = VertexLayoutCache::getGrassLayout();
	}

	// time: seconds since start. player / npc: feet positions of the two characters who push the grass
	// lighting must already be applied to the "Grass" shader: this updates and draws each layer,
	// and the constant buffer ring moves on after every draw, so everything is re-sent per layer.
	void draw(Core* core, PSOManager* psos, Shaders* shaders, Matrix& vp, Vec3 cameraPosition, float time, Vec3 player,
		Vec3 npc, Lighting* lighting)
	{
		Vec4 cameraAndTime = Vec4(cameraPosition.x, cameraPosition.y, cameraPosition.z, time);
		Vec4 playerAndRadius = Vec4(player.x, player.y, player.z, pushRadius);
		Vec4 npcAndRadius = Vec4(npc.x, npc.y, npc.z, pushRadius * 0.8f);
		psos->bind(core, "Grass");
		for (const GrassLayer& layer : layers)
		{
			Vec4 grid = Vec4(layer.cellSize, (float)layer.gridCount, layer.fadeOutStart, layer.fadeOutEnd);
			Vec4 lod = Vec4(layer.fadeInStart, layer.fadeInEnd, layer.widthScale, layer.heightScale);
			shaders->updateConstantVS("Grass", "grassBuffer", "VP", &vp);
			shaders->updateConstantVS("Grass", "grassBuffer", "cameraPos", &cameraAndTime);
			shaders->updateConstantVS("Grass", "grassBuffer", "wind", &wind);
			shaders->updateConstantVS("Grass", "grassBuffer", "grid", &grid);
			shaders->updateConstantVS("Grass", "grassBuffer", "player", &playerAndRadius);
			shaders->updateConstantVS("Grass", "grassBuffer", "lod", &lod);
			shaders->updateConstantVS("Grass", "grassBuffer", "npc", &npcAndRadius);
			lighting->apply(shaders, "Grass");
			shaders->apply(core, "Grass");
			blade.drawInstanced(core, layer.numInstances());
		}
	}
};
