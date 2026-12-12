#pragma once

#include "core.h"
#include "Maths.h"
#include "Mesh.h"
#include "StaticMesh.h"
#include "Shaders.h"
#include "PSOManager.h"
#include "Texture.h"
#include "Lighting.h"
#include <vector>

// Many copies of one static model, drawn with ONE instanced draw call: the mesh is the same, and each
// copy's world matrix comes from a second vertex buffer that the input assembler advances once per
// instance (D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA) rather than once per vertex.
// Used for the acacia trees and the flowering shrubs.
class InstancedModel
{
public:
	StaticMesh model;
	std::vector<INSTANCE_DATA> instances;
	ID3D12Resource* instanceBuffer = nullptr;
	D3D12_VERTEX_BUFFER_VIEW instanceView = {};
	float translucency = 0.0f; // how much sunlight shines through when looking towards the sun

	void load(Core* core, std::string filename, TextureManager* textures, TextureType albedoType)
	{
		model.load(core, filename, textures, albedoType);
	}

	// Upload the instance matrices once: these never move (any sway is done in the vertex shader)
	void setInstances(Core* core, const std::vector<Matrix>& worlds)
	{
		for (const Matrix& w : worlds)
		{
			INSTANCE_DATA instance;
			instance.world = w;
			instances.push_back(instance);
		}
		if (instances.empty()) return;
		unsigned int size = (unsigned int)(instances.size() * sizeof(INSTANCE_DATA));
		D3D12_HEAP_PROPERTIES heapprops = {};
		heapprops.Type = D3D12_HEAP_TYPE_DEFAULT;
		heapprops.CreationNodeMask = 1;
		heapprops.VisibleNodeMask = 1;
		D3D12_RESOURCE_DESC desc = {};
		desc.Width = size;
		desc.Height = 1;
		desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		desc.DepthOrArraySize = 1;
		desc.MipLevels = 1;
		desc.SampleDesc.Count = 1;
		desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		core->device->CreateCommittedResource(&heapprops, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_COMMON, NULL, IID_PPV_ARGS(&instanceBuffer));
		core->uploadResource(instanceBuffer, instances.data(), size, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
		instanceView.BufferLocation = instanceBuffer->GetGPUVirtualAddress();
		instanceView.StrideInBytes = sizeof(INSTANCE_DATA);
		instanceView.SizeInBytes = size;
	}

	Vec3 position(int i) const
	{
		const Matrix& w = instances[i].world;
		return Vec3(w.a(0, 3), w.a(1, 3), w.a(2, 3));
	}

	void draw(Core* core, PSOManager* psos, Shaders* shaders, TextureManager* textures, Matrix& vp,
		Vec4 wind, float time, Vec3 cameraPosition, Lighting* lighting)
	{
		if (instances.empty()) return;
		Vec4 timeData = Vec4(time, model.boundsMax.y, 0.0f, 0.0f);
		Vec4 camera = Vec4(cameraPosition.x, cameraPosition.y, cameraPosition.z, 0.0f);
		Vec4 material = Vec4(translucency, 0.0f, 0.0f, 0.0f);
		psos->bind(core, "Instanced");
		for (int i = 0; i < model.meshes.size(); i++)
		{
			int heapOffset = textures->find(model.textureFilenames[i]);
			if (heapOffset < 0) continue;
			shaders->updateConstantVS("Instanced", "instanceBuffer", "VP", &vp);
			shaders->updateConstantVS("Instanced", "instanceBuffer", "wind", &wind);
			shaders->updateConstantVS("Instanced", "instanceBuffer", "timeData", &timeData);
			lighting->apply(shaders, "Instanced");
			shaders->updateConstantPS("Instanced", "lightBuffer", "cameraPosition", &camera);
			shaders->updateConstantPS("Instanced", "lightBuffer", "material", &material);
			shaders->apply(core, "Instanced");
			shaders->updateTexturePS(core, "Instanced", "albedoTex", heapOffset);
			model.meshes[i]->drawInstanced(core, (unsigned int)instances.size(), instanceView);
		}
	}

	~InstancedModel()
	{
		if (instanceBuffer) instanceBuffer->Release();
	}
};
