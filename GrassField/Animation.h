#pragma once

#include "Maths.h"
#include <vector>
#include <string>
#include <map>
#include <algorithm>

// Skeletal animation, following the Animation workbook.
// Matrices use the column-vector convention, so "A * B" applies B first:
//   local  = translation * rotation * scale
//   global = parentGlobal * local
//   final  = global * offset * globalInverse   (offset = inverse bind pose: bind space -> bone space)

struct Bone
{
	std::string name;
	Matrix offset;
	int parentIndex;
};

struct Skeleton
{
	std::vector<Bone> bones;
	Matrix globalInverse;
};

struct AnimationFrame
{
	std::vector<Vec3> positions;
	std::vector<Quaternion> rotations;
	std::vector<Vec3> scales;
};

class AnimationSequence
{
public:
	std::vector<AnimationFrame> frames;
	float ticksPerSecond;

	Vec3 interpolate(Vec3 p1, Vec3 p2, float t) {
		return ((p1 * (1.0f - t)) + (p2 * t));
	}

	Quaternion interpolate(Quaternion q1, Quaternion q2, float t) {
		return Quaternion::slerp(q1, q2, t);
	}

	float duration() {
		return ((float)frames.size() / ticksPerSecond);
	}

	void calcFrame(float t, int& frame, float& interpolationFact)
	{
		interpolationFact = t * ticksPerSecond;
		frame = (int)floorf(interpolationFact);
		interpolationFact = interpolationFact - (float)frame;
		// (std::min) in brackets so it still compiles if Windows.h has defined a min macro
		frame = (std::min)(frame, (int)frames.size() - 1);
	}

	int nextFrame(int frame)
	{
		return (std::min)(frame + 1, (int)frames.size() - 1);
	}

	Matrix interpolateBoneToGlobal(Matrix* matrices, int baseFrame, float interpolationFact,
		Skeleton* skeleton, int boneIndex)
	{
		Matrix scale = Matrix::scaling(interpolate(frames[baseFrame].scales[boneIndex],
			frames[nextFrame(baseFrame)].scales[boneIndex], interpolationFact));
		Matrix rotation = interpolate(frames[baseFrame].rotations[boneIndex],
			frames[nextFrame(baseFrame)].rotations[boneIndex], interpolationFact).toMatrix();
		Matrix translation = Matrix::translation(interpolate(frames[baseFrame].positions[boneIndex],
			frames[nextFrame(baseFrame)].positions[boneIndex], interpolationFact));
		Matrix local = translation * rotation * scale;
		if (skeleton->bones[boneIndex].parentIndex > -1)
		{
			Matrix global = matrices[skeleton->bones[boneIndex].parentIndex] * local;
			return global;
		}
		return local;
	}

	// Addition for blending (used by the animation controller): the interpolated local
	// position/rotation/scale of one bone, before it's turned into a matrix
	void sampleLocal(int baseFrame, float interpolationFact, int boneIndex, Vec3& position,
		Quaternion& rotation, Vec3& scale)
	{
		int next = nextFrame(baseFrame);
		position = interpolate(frames[baseFrame].positions[boneIndex], frames[next].positions[boneIndex], interpolationFact);
		rotation = interpolate(frames[baseFrame].rotations[boneIndex], frames[next].rotations[boneIndex], interpolationFact);
		scale = interpolate(frames[baseFrame].scales[boneIndex], frames[next].scales[boneIndex], interpolationFact);
	}
};

class Animation
{
public:
	std::map<std::string, AnimationSequence> animations;
	Skeleton skeleton;

	int bonesSize() { return (int)skeleton.bones.size(); }

	void calcFrame(std::string name, float t, int& frame, float& interpolationFact) {
		animations[name].calcFrame(t, frame, interpolationFact);
	}

	Matrix interpolateBoneToGlobal(std::string name, Matrix* matrices, int baseFrame, float interpolationFact,
		int boneIndex) {
		return animations[name].interpolateBoneToGlobal(matrices, baseFrame, interpolationFact, &skeleton, boneIndex);
	}

	void calcFinalTransforms(Matrix* matrices)
	{
		for (int i = 0; i < bonesSize(); i++)
		{
			matrices[i] = matrices[i] * skeleton.bones[i].offset * skeleton.globalInverse;
		}
	}

	bool hasAnimation(const std::string& name) { return animations.find(name) != animations.end(); }

	int findBone(const std::string& name)
	{
		for (int i = 0; i < bonesSize(); i++)
		{
			if (skeleton.bones[i].name == name) return i;
		}
		return -1;
	}
};

class AnimationInstance
{
public:
	Animation* animation = nullptr;
	std::string currentAnimation;
	float t = 0.0f;
	Matrix matrices[256];

	void resetAnimationTime()
	{
		t = 0;
	}

	bool animationFinished()
	{
		return t > animation->animations[currentAnimation].duration();
	}

	void update(std::string name, float dt) {
		if (name == currentAnimation) {
			t += dt;
		} else {
			currentAnimation = name; t = 0;
		}
		if (animationFinished()) resetAnimationTime();
		int frame = 0;
		float interpolationFact = 0;
		animation->calcFrame(name, t, frame, interpolationFact);
		for (int i = 0; i < animation->bonesSize(); i++)
		{
			matrices[i] = animation->interpolateBoneToGlobal(name, matrices, frame, interpolationFact, i);
		}
		animation->calcFinalTransforms(matrices);
	}
};
