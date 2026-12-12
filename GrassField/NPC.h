#pragma once

#include "AnimatedModel.h"
#include "AnimationController.h"
#include "Terrain.h"
#include "Collision.h"
#include "Maths.h"
#include <vector>
#include <string>
#include <cmath>

// A soldier who patrols near the tree and reacts to the player, driven by a state machine
// (the Animation workbook's "state machine controller"). Each state picks an animation; the
// AnimationController blends between them. Transitions use each kind of condition from the slides:
//   distance to the player (game event), the E key via the game (input), a timer (time),
//   and a one-shot animation ending (sequence finished).
//
//   Patrol --reached waypoint--> Wait --timer--> Patrol
//   Patrol/Wait --player within noticeRadius--> Notice --player beyond leaveRadius--> Wait
//   Notice --startTalking() (E pressed)--> Talk --stopTalking(), or player walks off--> Notice
//   any --player bumps into him--> Bumped (one-shot) --animation finished--> back
class NPC
{
public:
	enum State { Patrol, Wait, Notice, Talk, Bumped, StateCount };

	// Which animation each state plays (the level file can change these). Soldier1's own "talking"
	// has no bone data and is skipped by the loader, so by default Talk uses "idle", with a nod.
	std::string animations[StateCount] = { "walk forward", "idle", "idle", "idle", "hit reaction" };

	AnimatedModel* model = nullptr;
	AnimationController controller;
	State state = Wait;
	State stateBeforeBump = Wait;

	Vec3 position;          // feet, on the terrain
	float yaw = 0.0f;       // facing: (sin(yaw), 0, cos(yaw)), same convention as the camera
	float scale = 0.01f;    // the model is in centimetres
	float groundShift = 0.0f; // model units the pose is lowered by so the lowest foot touches the ground

	std::vector<Vec3> waypoints;
	int waypoint = 0;
	float stateTime = 0.0f;
	float bumpCooldown = 0.0f;
	bool speaking = false;  // set by the game while a dialogue line is showing: he nods

	// Tuning
	float walkSpeed = 1.32f;     // m/s: measured from the planted foot in "walk forward", so the feet don't slide
	float turnSpeed = 2.0f;      // rad/s
	float waitTime = 3.0f;       // seconds at each waypoint
	float noticeRadius = 6.0f;
	float leaveRadius = 8.0f;    // larger than noticeRadius, so standing at the edge doesn't flicker between states
	float talkRadius = 3.0f;
	float bumpRadius = 0.8f;     // a little over the two collision boxes touching (0.6 m apart)
	Vec3 halfSize = Vec3(0.3f, 0.9f, 0.3f); // collision box half-extents (metres)

	int feet[4] = { -1, -1, -1, -1 };
	int rightHand = -1, leftHand = -1; // for attaching the rifle
	float bindFootHeight = 0.0f;

	void init(AnimatedModel* animatedModel, std::vector<Vec3> patrolPoints)
	{
		model = animatedModel;
		waypoints = patrolPoints;
		position = waypoints[0];
		position.y = Terrain::height(position.x, position.z);
		waypoint = 1 % (int)waypoints.size();
		Vec3 first = waypoints[waypoint] - position;
		yaw = atan2f(first.x, first.z); // start facing the first leg of the patrol
		for (int s = 0; s < StateCount; s++)
		{
			if (!model->animation.hasAnimation(animations[s]))
			{
				OutputDebugStringA(("NPC: animation '" + animations[s] + "' not found, using 'idle'\n").c_str());
				animations[s] = "idle";
			}
		}
		controller.init(&model->animation, animations[Wait]);
		// Foot grounding: the lowest of these joints is kept at the height it has in the bind pose
		const char* footNames[4] = { "mixamorig:LeftFoot", "mixamorig:LeftToeBase", "mixamorig:RightFoot", "mixamorig:RightToeBase" };
		bindFootHeight = 1e9f;
		for (int i = 0; i < 4; i++)
		{
			feet[i] = model->animation.findBone(footNames[i]);
			if (feet[i] >= 0) bindFootHeight = fminf(bindFootHeight, controller.bindJoint[feet[i]].y);
		}
		rightHand = model->animation.findBone("mixamorig:RightHand");
		leftHand = model->animation.findBone("mixamorig:LeftHand");
		enter(Wait);
	}

	// Hand joints in model space, after this frame's animation
	Vec3 rightHandPosition() { return controller.jointPosition(rightHand); }
	Vec3 leftHandPosition() { return controller.jointPosition(leftHand); }
	bool hasHands() const { return rightHand >= 0 && leftHand >= 0; }

	const char* stateName() const
	{
		const char* names[] = { "Patrol", "Wait", "Notice", "Talk", "Bumped" };
		return names[state];
	}

	bool canTalk(Vec3 playerFeet) const
	{
		Vec3 d = playerFeet - position;
		d.y = 0.0f;
		return d.length() < talkRadius && (state == Notice || state == Talk);
	}
	void startTalking() { if (state == Notice) enter(Talk); }
	void stopTalking() { if (state == Talk) enter(Notice); }
	bool isTalking() const { return state == Talk || (state == Bumped && stateBeforeBump == Talk); }

	AABB bounds() const
	{
		Vec3 centre = position + Vec3(0.0f, halfSize.y, 0.0f);
		return AABB(centre - halfSize, centre + halfSize);
	}

	// playerFeet: the player's position on the ground
	void update(float dt, Vec3 playerFeet)
	{
		stateTime += dt;
		if (bumpCooldown > 0.0f) bumpCooldown -= dt;
		Vec3 toPlayer = playerFeet - position;
		toPlayer.y = 0.0f;
		float playerDistance = toPlayer.length();

		// Transitions
		if (state != Bumped && playerDistance < bumpRadius && bumpCooldown <= 0.0f)
		{
			stateBeforeBump = (state == Talk) ? Talk : Notice;
			enter(Bumped);
		}
		switch (state)
		{
		case Patrol:
		case Wait:
			if (playerDistance < noticeRadius) enter(Notice);
			else if (state == Wait && stateTime > waitTime) enter(Patrol);
			break;
		case Notice:
			if (playerDistance > leaveRadius) enter(Wait);
			break;
		case Talk:
			if (playerDistance > talkRadius + 1.0f) enter(Notice);
			break;
		case Bumped:
			if (controller.willFinish(dt))
			{
				bumpCooldown = 2.0f;
				enter(stateBeforeBump);
			}
			break;
		default:
			break;
		}

		// Behaviour
		bool looking = false;
		if (state == Wait && stateTime > waitTime - 1.5f)
		{
			// Towards the end of the wait, turn to face the next waypoint, so he sets off walking straight
			Vec3 toNext = waypoints[waypoint] - position;
			turnTowards(atan2f(toNext.x, toNext.z), dt);
		}
		else if (state == Patrol)
		{
			Vec3 toWaypoint = waypoints[waypoint] - position;
			toWaypoint.y = 0.0f;
			if (toWaypoint.length() < 0.3f)
			{
				waypoint = (waypoint + 1) % (int)waypoints.size();
				enter(Wait);
			}
			else
			{
				turnTowards(atan2f(toWaypoint.x, toWaypoint.z), dt);
				// Walk where he's facing, so he follows a curve while turning rather than sliding sideways
				position = position + (Vec3(sinf(yaw), 0.0f, cosf(yaw)) * (walkSpeed * dt));
			}
		}
		else if (state == Notice || state == Talk || state == Bumped)
		{
			float playerAngle = atan2f(toPlayer.x, toPlayer.z);
			if (state != Bumped) turnTowards(playerAngle, dt);
			looking = true;
		}
		position.y = Terrain::height(position.x, position.z);

		controller.update(dt);
		// Look target in model space: the player's direction relative to the way the body faces
		float playerAngle = atan2f(toPlayer.x, toPlayer.z);
		float nod = (state == Talk && speaking) ? 0.08f * sinf(stateTime * 7.0f) : 0.0f;
		controller.lookAt(looking, AnimationController::wrapAngle(playerAngle - yaw), nod, dt);

		// Foot grounding: the animations have no hip bob, so mid-stride both feet can be off the ground.
		// Lower the whole pose until the lowest foot joint is back at its standing height.
		float lowest = 1e9f;
		for (int i = 0; i < 4; i++)
		{
			if (feet[i] >= 0) lowest = fminf(lowest, controller.jointPosition(feet[i]).y);
		}
		if (lowest < 1e8f) groundShift = lowest - bindFootHeight;
	}

	Matrix world() const
	{
		return Matrix::translation(position) * Matrix::rotateY(yaw) * Matrix::scaling(Vec3(scale, scale, scale))
			* Matrix::translation(Vec3(0.0f, -groundShift, 0.0f));
	}

	void draw(Core* core, PSOManager* psos, Shaders* shaders, TextureManager* textures, Matrix& vp, Lighting* lighting)
	{
		Matrix w = world();
		model->draw(core, psos, shaders, textures, &controller.instance, w, vp, lighting);
	}

private:
	void enter(State s)
	{
		state = s;
		stateTime = 0.0f;
		controller.play(animations[s], (s == Bumped) ? 0.1f : 0.3f);
	}

	void turnTowards(float targetYaw, float dt)
	{
		float difference = AnimationController::wrapAngle(targetYaw - yaw); // shortest way round
		float step = turnSpeed * dt;
		if (difference > step) difference = step;
		if (difference < -step) difference = -step;
		yaw = AnimationController::wrapAngle(yaw + difference);
	}
};
