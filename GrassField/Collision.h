#pragma once

#include "Maths.h"
#include <vector>
#include <cmath>

// Axis-aligned bounding box: the box between two corners, with its faces lined up with the world axes.
// Two boxes overlap only if their ranges overlap on all three axes
struct AABB
{
	Vec3 minCorner; 
	Vec3 maxCorner;

	AABB() {}
	AABB(Vec3 a, Vec3 b) : minCorner(a), maxCorner(b) {}

	bool overlaps(const AABB& o) const
	{
		return (minCorner.x < o.maxCorner.x && maxCorner.x > o.minCorner.x) &&
			(minCorner.y < o.maxCorner.y && maxCorner.y > o.minCorner.y) &&
			(minCorner.z < o.maxCorner.z && maxCorner.z > o.minCorner.z);
	}

	Vec3 centre() const { return (minCorner + maxCorner) * 0.5f; }

	// The world-space AABB of a model-space box after a transform: transform all 8 corners and
	// take the box around them (a rotated box needs a slightly bigger axis-aligned box)
	AABB transformed(const Matrix& m) const
	{
		AABB result(Vec3(1e30f, 1e30f, 1e30f), Vec3(-1e30f, -1e30f, -1e30f));
		for (int i = 0; i < 8; i++)
		{
			Vec3 corner((i & 1) ? maxCorner.x : minCorner.x, (i & 2) ? maxCorner.y : minCorner.y, (i & 4) ? maxCorner.z : minCorner.z);
			Vec3 p = m.mulPoint(corner);
			result.minCorner = Vec3(fminf(result.minCorner.x, p.x), fminf(result.minCorner.y, p.y), fminf(result.minCorner.z, p.z));
			result.maxCorner = Vec3(fmaxf(result.maxCorner.x, p.x), fmaxf(result.maxCorner.y, p.y), fmaxf(result.maxCorner.z, p.z));
		}
		return result;
	}

	// Box around the vertices below a height, e.g. a tree's trunk without its canopy
	static AABB aroundVerticesBelow(const std::vector<Vec3>& positions, float height)
	{
		AABB result(Vec3(1e30f, 1e30f, 1e30f), Vec3(-1e30f, -1e30f, -1e30f));
		for (const Vec3& p : positions)
		{
			if (p.y > height) continue;
			result.minCorner = Vec3(fminf(result.minCorner.x, p.x), fminf(result.minCorner.y, p.y), fminf(result.minCorner.z, p.z));
			result.maxCorner = Vec3(fmaxf(result.maxCorner.x, p.x), fmaxf(result.maxCorner.y, p.y), fmaxf(result.maxCorner.z, p.z));
		}
		return result;
	}
};

// Collision response: how far to move 'mover' so it no longer overlaps 'obstacle'.
// The penetration depth on each axis is how far the boxes overlap along it; pushing out along the
// axis with the smaller depth is the shortest way out. Only x and z are
// used: the player walks on the terrain, so they're never pushed up or down.
// Because only the blocked axis is corrected, walking into a box at an angle slides along its face.
inline Vec3 pushOut(const AABB& mover, const AABB& obstacle)
{
	if (!mover.overlaps(obstacle)) return Vec3(0.0f, 0.0f, 0.0f);
	float pushPositiveX = obstacle.maxCorner.x - mover.minCorner.x; 
	float pushNegativeX = mover.maxCorner.x - obstacle.minCorner.x;
	float pushPositiveZ = obstacle.maxCorner.z - mover.minCorner.z;
	float pushNegativeZ = mover.maxCorner.z - obstacle.minCorner.z;
	float pushX = (pushPositiveX < pushNegativeX) ? pushPositiveX : -pushNegativeX;
	float pushZ = (pushPositiveZ < pushNegativeZ) ? pushPositiveZ : -pushNegativeZ;
	if (fabsf(pushX) < fabsf(pushZ)) return Vec3(pushX, 0.0f, 0.0f);
	return Vec3(0.0f, 0.0f, pushZ);
}
