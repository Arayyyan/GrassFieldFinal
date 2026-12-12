#pragma once

#include "core.h"
#include "Maths.h"
#include "StaticMesh.h"
#include "Shaders.h"
#include "PSOManager.h"
#include "Texture.h"
#include "Lighting.h"

class Weapon
{
public:
	StaticMesh model;
	Vec3 rightGrip;   
	Vec3 leftGrip;    
	float scale = 1.0f; 
	Matrix world;

	void load(Core* core, const std::string& filename, TextureManager* textures)
	{
		model.load(core, filename, textures, TextureType::Colour, true);
	}

	// An orthonormal frame as the columns of a rotation matrix, with forwar along
	// 'direction' and up as close to (0, 1, 0) as possible
	static Matrix frame(Vec3 direction)
	{
		Vec3 forward = direction.normalize();
		Vec3 side = Vec3(0.0f, 1.0f, 0.0f).cross(forward).normalize();
		Vec3 up = forward.cross(side);
		Matrix m;
		m.a(0, 0) = side.x; m.a(0, 1) = up.x; m.a(0, 2) = forward.x;
		m.a(1, 0) = side.y; m.a(1, 1) = up.y; m.a(1, 2) = forward.y;
		m.a(2, 0) = side.z; m.a(2, 1) = up.z; m.a(2, 2) = forward.z;
		return m;
	}

	static Matrix transpose3x3(const Matrix& m)
	{
		Matrix t;
		for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) t.a(r, c) = m.a(c, r);
		return t;
	}

	// rightHand / leftHand: the hand joints in the character's model space
	void attach(const Matrix& characterWorld, Vec3 rightHand, Vec3 leftHand)
	{
		// Rotation taking the rifle's frame onto the hands' frame
		Matrix rotation = frame(leftHand - rightHand) * transpose3x3(frame(leftGrip - rightGrip));
		
		Matrix modelSpace = Matrix::translation(rightHand) * rotation * Matrix::scaling(Vec3(scale, scale, scale))
			* Matrix::translation(rightGrip * -1.0f);
		world = characterWorld * modelSpace;
	}

	void draw(Core* core, PSOManager* psos, Shaders* shaders, TextureManager* textures, Matrix& vp, Lighting* lighting)
	{
		psos->bind(core, "Prop");
		for (int i = 0; i < model.meshes.size(); i++)
		{
			int heapOffset = textures->find(model.textureFilenames[i]);
			if (heapOffset < 0) continue;
			shaders->updateConstantVS("Prop", "staticMeshBuffer", "W", &world);
			shaders->updateConstantVS("Prop", "staticMeshBuffer", "VP", &vp);
			lighting->apply(shaders, "Prop");
			shaders->apply(core, "Prop");
			shaders->updateTexturePS(core, "Prop", "albedoTex", heapOffset);
			model.meshes[i]->draw(core);
		}
	}
};
