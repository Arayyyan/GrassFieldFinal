#pragma once

#include "Maths.h"
#include "Window.hpp"
#include "Terrain.h"
#include "Collision.h"
#include <vector>
#include <cmath>

// First-person camera. Yaw rotates around the world Y axis, pitch tilts up and down.
// Forward direction from spherical angles (left-handed, +Z forward at yaw 0):
//   forward = (cos(pitch) sin(yaw), sin(pitch), cos(pitch) cos(yaw))
class Camera
{
public:
	Vec3 position;
	float yaw = 0.0f;
	float pitch = 0.0f;
	float eyeHeight = 1.7f;
	float moveSpeed = 6.0f;      // units per second
	float turnSpeed = 1.8f;      // radians per second (arrow keys)
	float mouseSensitivity = 0.005f; // radians per pixel
	int lastMouseX = 0;
	int lastMouseY = 0;
	bool dragging = false;
	Vec3 halfSize = Vec3(0.3f, 0.9f, 0.3f); // the player's collision box (half-extents, metres)

	Vec3 forward() const
	{
		return Vec3(cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw));
	}

	// Movement ignores pitch, so looking up or down doesn't change walking speed
	Vec3 flatForward() const { return Vec3(sinf(yaw), 0.0f, cosf(yaw)); }
	Vec3 flatRight() const { return Vec3(cosf(yaw), 0.0f, -sinf(yaw)); } // cross(up, flatForward)

	void spawn(Vec3 groundPosition, float startYaw)
	{
		position = Vec3(groundPosition.x, Terrain::height(groundPosition.x, groundPosition.z) + eyeHeight, groundPosition.z);
		yaw = startYaw;
		pitch = 0.0f;
	}

	Vec3 feet() const { return position - Vec3(0.0f, eyeHeight, 0.0f); }

	AABB bounds(Vec3 feetPosition) const
	{
		Vec3 centre = feetPosition + Vec3(0.0f, halfSize.y, 0.0f);
		return AABB(centre - halfSize, centre + halfSize);
	}

	// obstacles: boxes the player can't walk through (tree trunks, the soldier)
	void update(Window* win, float dt, Terrain* terrain, const std::vector<AABB>& obstacles)
	{
		// Mouse look while the left button is held
		if (win->mouseButtons[0])
		{
			if (dragging)
			{
				yaw += (win->mousex - lastMouseX) * mouseSensitivity;
				pitch -= (win->mousey - lastMouseY) * mouseSensitivity;
			}
			dragging = true;
		}
		else
		{
			dragging = false;
		}
		lastMouseX = win->mousex;
		lastMouseY = win->mousey;

		// Arrow keys also turn
		if (win->keys[VK_LEFT]) yaw -= turnSpeed * dt;
		if (win->keys[VK_RIGHT]) yaw += turnSpeed * dt;
		if (win->keys[VK_UP]) pitch += turnSpeed * dt;
		if (win->keys[VK_DOWN]) pitch -= turnSpeed * dt;

		const float pitchLimit = 1.5f; // just under 90 degrees, stops the view flipping
		if (pitch > pitchLimit) pitch = pitchLimit;
		if (pitch < -pitchLimit) pitch = -pitchLimit;

		// WASD movement on the ground plane
		Vec3 move;
		if (win->keys['W']) move = move + flatForward();
		if (win->keys['S']) move = move - flatForward();
		if (win->keys['D']) move = move + flatRight();
		if (win->keys['A']) move = move - flatRight();
		if (move.length() > 0.0f)
		{
			move = move.normalize() * (moveSpeed * dt); // normalise so diagonals aren't faster
			Vec3 next = position + move;
			if (terrain->inside(next.x, next.z, 2.0f))
			{
				position = next;
			}
		}

		// Collision response: push the player's box out of anything it overlaps. Two passes, because
		// being pushed out of one box can push it into another (e.g. between a trunk and the soldier).
		// This runs even when the player isn't moving, so the soldier can't walk into them either.
		for (int pass = 0; pass < 2; pass++)
		{
			for (const AABB& obstacle : obstacles)
			{
				Vec3 feetNow = Vec3(position.x, Terrain::height(position.x, position.z), position.z);
				position = position + pushOut(bounds(feetNow), obstacle);
			}
		}

		// Stick to the ground
		position.y = Terrain::height(position.x, position.z) + eyeHeight;
	}

	Matrix view() const
	{
		return Matrix::lookAt(position, position + forward(), Vec3(0, 1, 0));
	}
};
