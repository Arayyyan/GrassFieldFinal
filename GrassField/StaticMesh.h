#pragma once

#include "core.h"
#include "Mesh.h"
#include "PSOManager.h"
#include "Shaders.h"
#include "Texture.h"
#include "GEMLoader.h"
#include <vector>
#include <string>

class StaticMesh
{
public:
	std::vector<Mesh*> meshes;
	std::vector<std::string> textureFilenames;
	// Axis-aligned bounding box of the whole model in model space (for collision and sizing)
	Vec3 boundsMin = Vec3(1e30f, 1e30f, 1e30f);
	Vec3 boundsMax = Vec3(-1e30f, -1e30f, -1e30f);
	std::vector<Vec3> positions; // every vertex position, model space (used to build collision boxes)

	// loadNormalMaps: also load each material's "nh" normal map, straight after its albedo, so the
	// pair sit next to each other in the descriptor heap (the shader reads them as t0 and t1)
	void load(Core* core, std::string filename, TextureManager* textures, TextureType albedoType = TextureType::Colour,
		bool loadNormalMaps = false)
	{
		GEMLoader::GEMModelLoader loader;
		std::vector<GEMLoader::GEMMesh> gemmeshes;
		loader.load(filename, gemmeshes);
		for (int i = 0; i < gemmeshes.size(); i++) {
			Mesh* mesh = new Mesh();
			std::vector<STATIC_VERTEX> vertices;
			for (int j = 0; j < gemmeshes[i].verticesStatic.size(); j++)
			{
				STATIC_VERTEX v;
				memcpy(&v, &gemmeshes[i].verticesStatic[j], sizeof(STATIC_VERTEX));
				vertices.push_back(v);
				positions.push_back(v.pos);
				boundsMin = Vec3(fminf(boundsMin.x, v.pos.x), fminf(boundsMin.y, v.pos.y), fminf(boundsMin.z, v.pos.z));
				boundsMax = Vec3(fmaxf(boundsMax.x, v.pos.x), fmaxf(boundsMax.y, v.pos.y), fmaxf(boundsMax.z, v.pos.z));
			}
			textureFilenames.push_back(gemmeshes[i].material.find("albedo").getValue());
			// Load texture with filename: gemmeshes[i].material.find("albedo").getValue()
			textures->load(core, gemmeshes[i].material.find("albedo").getValue(), albedoType);
			if (loadNormalMaps)
			{
				std::string normals = gemmeshes[i].material.find("nh").getValue();
				textures->load(core, normals, TextureType::Data);
				if (textures->find(normals) != textures->find(gemmeshes[i].material.find("albedo").getValue()) + 1)
				{
					OutputDebugStringA(("Warning: " + normals + " is not next to its albedo in the descriptor heap\n").c_str());
				}
			}
			mesh->init(core, vertices, gemmeshes[i].indices);
			meshes.push_back(mesh);
		}
	}

	void draw(Core* core, PSOManager* psos, Shaders* shaders, TextureManager* textures)
	{
		psos->bind(core, "StaticModel");
		shaders->apply(core, "StaticModel");
		for (int i = 0; i < meshes.size(); i++)
		{
			int heapOffset = textures->find(textureFilenames[i]);
			if (heapOffset < 0)
			{
				continue; // Texture failed to load (see the Output window), drawing would read a bad descriptor
			}
			shaders->updateTexturePS(core, "StaticModel", "tex", heapOffset);
			meshes[i]->draw(core);
		}
	}

	~StaticMesh()
	{
		for (int i = 0; i < meshes.size(); i++)
		{
			delete meshes[i];
		}
	}
};
