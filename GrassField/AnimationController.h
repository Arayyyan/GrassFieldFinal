#pragma once

#include "Animation.h"
#include "Maths.h"
#include <string>

// Plays animations on one character, cross-fading between them when the animation changes
// (the "blend animation sequences" part of an animation controller). The decisions about WHICH
// animation to play live in the character's state machine (see NPC.h).
//
// Without a blend, it uses the workbook's AnimationInstance::update directly.
// During a blend, each bone's local transform from the old and new animation is mixed:
//   position, scale: lerp      rotation: slerp      (mixing matrices directly would shear)
// and the result goes through the same parent * local chain and final transforms.
class AnimationController
{
public:
	AnimationInstance instance;  // the workbook's instance: current animation, time, bone matrices
	std::string target;          // the animation the controller is moving to
	std::string previous;        // the animation being faded out
	float previousT = 0.0f;
	float blend = 1.0f;          // 0 = all previous, 1 = all target (blend finished)
	float blendDuration = 0.25f; // seconds

	// For the head look-at: each bone's joint position in bind space
	Vec3 bindJoint[256];
	int headBone = -1;
	int neckBone = -1;
	float lookAngle = 0.0f;      // current (smoothed) look target, model-space yaw in radians
	float lookWeight = 0.0f;     // 0 = no look-at, 1 = full
	float nodAngle = 0.0f;

	void init(Animation* animation, const std::string& startAnimation)
	{
		instance.animation = animation;
		target = startAnimation;
		instance.update(target, 0.0f);
		blend = 1.0f;
		// The joint is the bone's origin. final = global * offset * globalInverse, and offset is the
		// inverse of the bind-pose global, so the bind-space joint is inverse(offset * globalInverse) * origin
		for (int i = 0; i < animation->bonesSize(); i++)
		{
			Matrix bindGlobal = (animation->skeleton.bones[i].offset * animation->skeleton.globalInverse).invert();
			bindJoint[i] = Vec3(bindGlobal.a(0, 3), bindGlobal.a(1, 3), bindGlobal.a(2, 3));
		}
		headBone = animation->findBone("mixamorig:Head");
		neckBone = animation->findBone("mixamorig:Neck");
	}

	// Request an animation. If it's different from the current one, fade from the current pose.
	void play(const std::string& name, float fadeTime = 0.25f)
	{
		if (name == target) return;
		if (!instance.animation->hasAnimation(name)) return; // never play a missing/skipped sequence
		previous = instance.currentAnimation;
		previousT = instance.t;
		target = name;
		blendDuration = fadeTime;
		blend = (fadeTime > 0.0f) ? 0.0f : 1.0f;
	}

	float duration() { return instance.animation->animations[target].duration(); }

	// For one-shot animations: true if this update would run past the end of the current animation
	bool willFinish(float dt)
	{
		return instance.currentAnimation == target && (instance.t + dt) >= duration();
	}

	void update(float dt)
	{
		instance.update(target, dt); // workbook path: advances time, loops, builds the final matrices
		if (blend < 1.0f)
		{
			blend += dt / blendDuration;
			AnimationSequence& from = instance.animation->animations[previous];
			previousT += dt;
			if (previousT > from.duration()) previousT -= from.duration();
			if (blend < 1.0f)
			{
				blendPose(from, previousT, instance.animation->animations[target], instance.t, smooth(blend));
			}
		}
	}

	// Makes the face point at 'targetAngle' (yaw in model space, 0 = the model's +z), on top of whatever
	// animation is playing, and adds an optional nod (radians, pitch).
	//
	// Where does the face point right now? final = global * offset * globalInverse, and offset undoes the
	// bind pose, so final's rotation turns the bind pose into the current pose. In the bind pose the face
	// points along +z, so the face now points along final * (0, 0, 1): the matrix's third column.
	// The turn needed is the difference between that and the target. Measuring it every frame matters:
	// the rifle animations hold the head turned to one side, so "body angle + head angle" isn't enough.
	//
	// Rotating a bone about its joint in model space is R = T(joint) * Ry(angle) * T(-joint), and rotating
	// the bone's global is the same as final' = R * final. The neck takes 40% of the turn, the head the rest.
	void lookAt(bool active, float targetAngle, float nod, float dt)
	{
		// Fade the effect in and out, and ease the target, independent of frame rate
		lookWeight += ((active ? 1.0f : 0.0f) - lookWeight) * (1.0f - expf(-5.0f * dt));
		if (active) lookAngle += wrapAngle(targetAngle - lookAngle) * (1.0f - expf(-8.0f * dt));
		nodAngle += (nod - nodAngle) * (1.0f - expf(-10.0f * dt));
		if (headBone < 0 || neckBone < 0 || lookWeight < 0.001f) return;

		Matrix* m = instance.matrices;
		float faceYaw = atan2f(m[headBone].a(0, 2), m[headBone].a(2, 2));
		float turn = wrapAngle(lookAngle - faceYaw);
		const float limit = 1.3f; // ~75 degrees: further than that, the body should turn instead
		if (turn > limit) turn = limit;
		if (turn < -limit) turn = -limit;
		turn *= lookWeight;

		Vec3 neckPivot = m[neckBone].mulPoint(bindJoint[neckBone]);
		Matrix neckTurn = aroundPivot(neckPivot, Matrix::rotateY(turn * 0.4f));
		m[neckBone] = neckTurn * m[neckBone];
		// The head is the neck's child, so it gets the neck's turn too, then the rest around its own joint.
		// The nod tilts about the axis across the face: turn to face +z, tilt about X, turn back.
		Vec3 headPivot = neckTurn.mulPoint(m[headBone].mulPoint(bindJoint[headBone]));
		Matrix nodRotation = Matrix::rotateY(lookAngle) * Matrix::rotateX(nodAngle * lookWeight) * Matrix::rotateY(-lookAngle);
		m[headBone] = aroundPivot(headPivot, nodRotation * Matrix::rotateY(turn * 0.6f)) * neckTurn * m[headBone];
	}

	// Where a bone's joint is right now, in model space
	Vec3 jointPosition(int bone)
	{
		return instance.matrices[bone].mulPoint(bindJoint[bone]);
	}

	static float wrapAngle(float a)
	{
		while (a > M_PI) a -= 2.0f * M_PI;
		while (a < -M_PI) a += 2.0f * M_PI;
		return a;
	}

private:
	static float smooth(float x) { return x * x * (3.0f - (2.0f * x)); } // smoothstep: eases in and out

	static Matrix aroundPivot(Vec3 pivot, const Matrix& rotation)
	{
		return Matrix::translation(pivot) * rotation * Matrix::translation(pivot * -1.0f);
	}

	void blendPose(AnimationSequence& a, float ta, AnimationSequence& b, float tb, float weight)
	{
		Animation* anim = instance.animation;
		int frameA, frameB;
		float factA, factB;
		a.calcFrame(ta, frameA, factA);
		b.calcFrame(tb, frameB, factB);
		Matrix* m = instance.matrices;
		for (int i = 0; i < anim->bonesSize(); i++)
		{
			Vec3 pa, sa, pb, sb;
			Quaternion qa, qb;
			a.sampleLocal(frameA, factA, i, pa, qa, sa);
			b.sampleLocal(frameB, factB, i, pb, qb, sb);
			Vec3 p = (pa * (1.0f - weight)) + (pb * weight);
			Vec3 s = (sa * (1.0f - weight)) + (sb * weight);
			Quaternion q = Quaternion::slerp(qa, qb, weight);
			Matrix local = Matrix::translation(p) * q.toMatrix() * Matrix::scaling(s);
			int parent = anim->skeleton.bones[i].parentIndex;
			m[i] = (parent > -1) ? (m[parent] * local) : local; // parents come before children in the bone list
		}
		anim->calcFinalTransforms(m);
	}
};
