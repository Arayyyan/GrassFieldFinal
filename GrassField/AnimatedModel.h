#pragma once

#include "core.h"
#include "Mesh.h"
#include "Animation.h"
#include "PSOManager.h"
#include "Shaders.h"
#include "Texture.h"
#include "GEMLoader.h"
#include "Lighting.h"
#include <vector>
#include <string>

// An animated .gem model: meshes + skeleton + animation sequences
// Shared by every character that uses this model; each character has its own AnimationInstance
class AnimatedModel
{
public:
	std::vector<Mesh*> meshes;
	std::vector<std::string> albedoFilenames;
	Animation animation;

	void load(Core* core, std::string filename, TextureManager* textures)
	{
		GEMLoader::GEMModelLoader loader;
		std::vector<GEMLoader::GEMMesh> gemmeshes;
		GEMLoader::GEMAnimation gemanimation;
		loader.load(filename, gemmeshes, gemanimation);

		// Meshes
		for (int i = 0; i < gemmeshes.size(); i++) {
			Mesh* mesh = new Mesh();
			std::vector<ANIMATED_VERTEX> vertices;
			for (int j = 0; j < gemmeshes[i].verticesAnimated.size(); j++) {
				ANIMATED_VERTEX v;
				memcpy(&v, &gemmeshes[i].verticesAnimated[j], sizeof(ANIMATED_VERTEX));
				vertices.push_back(v);
			}
			// Albedo then normal map, loaded back to back so they sit next to each other in the
			// descriptor heap: the shader's t0 (albedo) and t1 (normal) are read as one table
			std::string albedo = gemmeshes[i].material.find("albedo").getValue();
			std::string normals = gemmeshes[i].material.find("nh").getValue();
			textures->load(core, albedo, TextureType::Colour);
			textures->load(core, normals, TextureType::Data); // normal maps are data, not colour: no sRGB conversion
			if (textures->find(normals) != textures->find(albedo) + 1)
			{
				OutputDebugStringA(("Warning: " + normals + " is not next to its albedo in the descriptor heap\n").c_str());
			}
			albedoFilenames.push_back(albedo);
			mesh->init(core, vertices, gemmeshes[i].indices);
			meshes.push_back(mesh);
		}

		// Bones
		for (int i = 0; i < gemanimation.bones.size(); i++)
		{
			Bone bone;
			bone.name = gemanimation.bones[i].name;
			memcpy(&bone.offset, &gemanimation.bones[i].offset, 16 * sizeof(float));
			bone.parentIndex = gemanimation.bones[i].parentIndex;
			animation.skeleton.bones.push_back(bone);
		}
		memcpy(&animation.skeleton.globalInverse, &gemanimation.globalInverse, 16 * sizeof(float));
		std::vector<Vec3> bindLocal = bindLocalTranslations();

		// Animations
		for (int i = 0; i < gemanimation.animations.size(); i++)
		{
			std::string name = gemanimation.animations[i].name;
			AnimationSequence aseq;
			aseq.ticksPerSecond = gemanimation.animations[i].ticksPerSecond;
			for (int n = 0; n < gemanimation.animations[i].frames.size(); n++)
			{
				AnimationFrame frame;
				for (int index = 0; index < gemanimation.animations[i].frames[n].positions.size(); index++)
				{
					Vec3 p;
					Quaternion q;
					Vec3 s;
					memcpy(&p, &gemanimation.animations[i].frames[n].positions[index], sizeof(Vec3));
					frame.positions.push_back(p);
					memcpy(&q, &gemanimation.animations[i].frames[n].rotations[index], sizeof(Quaternion));
					frame.rotations.push_back(q);
					memcpy(&s, &gemanimation.animations[i].frames[n].scales[index], sizeof(Vec3));
					frame.scales.push_back(s);
				}
				aseq.frames.push_back(frame);
			}
			if (isBroken(aseq))
			{
				// Some sequences in the soldier files have every bone translation at zero, which
				// collapses the skeleton into a tiny huddle. Skip them so they can't be played
				OutputDebugStringA(("Skipping animation with no bone translations: " + name + "\n").c_str());
				continue;
			}
			retarget(aseq, bindLocal);
			animation.animations.insert({ name, aseq });
		}
	}

	// Each bone's translation from its parent in the bind pose: the character's own bone lengths
	std::vector<Vec3> bindLocalTranslations()
	{
		std::vector<Matrix> bindGlobal;
		std::vector<Vec3> local;
		for (int i = 0; i < animation.bonesSize(); i++)
		{
			Bone& bone = animation.skeleton.bones[i];
			bindGlobal.push_back((bone.offset * animation.skeleton.globalInverse).invert());
			Matrix l = (bone.parentIndex > -1) ? (bindGlobal[bone.parentIndex].invert() * bindGlobal[i]) : bindGlobal[i];
			local.push_back(Vec3(l.a(0, 3), l.a(1, 3), l.a(2, 3)));
		}
		return local;
	}

	// Rotation-only retargeting: keep the animation's joint rotations but use this character's own
	// bone lengths. Animations recorded on a differently-proportioned body would otherwise stretch limbs; 
	// e.g. the soldier's forearm is 19 cm but "idle" moves the wrist 23 cm from the elbow. The root gets its bind position too,
	// which puts the hips at standing height (these animations have their root motion removed).
	void retarget(AnimationSequence& aseq, const std::vector<Vec3>& bindLocal)
	{
		for (AnimationFrame& frame : aseq.frames)
		{
			for (int b = 0; b < (int)frame.positions.size() && b < (int)bindLocal.size(); b++)
			{
				frame.positions[b] = bindLocal[b];
			}
		}
	}

	// True if every non-root bone has a zero translation in every frame
	bool isBroken(AnimationSequence& aseq)
	{
		if (aseq.frames.empty()) return true;
		for (int n = 0; n < aseq.frames.size(); n++)
		{
			for (int b = 1; b < aseq.frames[n].positions.size(); b++)
			{
				if (aseq.frames[n].positions[b].length() > 1e-6f) return false;
			}
		}
		return true;
	}

	// world: where the character stands (feet), built by the caller from position/rotation/scale
	void draw(Core* core, PSOManager* psos, Shaders* shaders, TextureManager* textures,
		AnimationInstance* instance, Matrix& world, Matrix& vp, Lighting* lighting)
	{
		Matrix w = world;
		psos->bind(core, "Animated");
		for (int i = 0; i < meshes.size(); i++)
		{
			int heapOffset = textures->find(albedoFilenames[i]);
			if (heapOffset < 0)
			{
				continue; // Texture failed to load (see the Output window)
			}
			// The ring buffer moves on after every draw, so everything is uploaded per mesh
			shaders->updateConstantVS("Animated", "animatedMeshBuffer", "W", &w);
			shaders->updateConstantVS("Animated", "animatedMeshBuffer", "VP", &vp);
			shaders->updateConstantVS("Animated", "animatedMeshBuffer", "bones", instance->matrices);
			lighting->apply(shaders, "Animated");
			shaders->apply(core, "Animated");
			shaders->updateTexturePS(core, "Animated", "albedoTex", heapOffset);
			meshes[i]->draw(core);
		}
	}

	~AnimatedModel()
	{
		for (int i = 0; i < meshes.size(); i++)
		{
			delete meshes[i];
		}
	}
};
