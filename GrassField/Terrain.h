#pragma once

#include "core.h"
#include "Maths.h"
#include "Mesh.h"
#include <vector>
#include <cmath>

// Rolling hills as a heightfield: y = h(x, z), built from a sum of sine waves.
// The normal comes from the partial derivatives of h:
//   tangent along x = (1, dh/dx, 0), tangent along z = (0, dh/dz, 1)
//   normal = cross(tangentZ, tangentX) = (-dh/dx, 1, -dh/dz), then normalised
class Terrain
{
public:
	Mesh mesh;
	float size = 200.0f;   // world units, centred on the origin
	int resolution = 160;  // quads along each side

	// Wave amplitudes (A), frequencies (f) and phases (p)
	static constexpr float A1 = 1.5f, fx1 = 0.05f, fz1 = 0.04f;
	static constexpr float A2 = 0.6f, fx2 = 0.13f, fz2 = 0.11f, px2 = 1.7f, pz2 = 0.5f;

	static float height(float x, float z)
	{
		return (A1 * sinf(x * fx1) * cosf(z * fz1)) +
			(A2 * sinf((x * fx2) + px2) * sinf((z * fz2) + pz2));
	}

	static float dHdx(float x, float z)
	{
		return (A1 * fx1 * cosf(x * fx1) * cosf(z * fz1)) +
			(A2 * fx2 * cosf((x * fx2) + px2) * sinf((z * fz2) + pz2));
	}

	static float dHdz(float x, float z)
	{
		return (-A1 * fz1 * sinf(x * fx1) * sinf(z * fz1)) +
			(A2 * fz2 * sinf((x * fx2) + px2) * cosf((z * fz2) + pz2));
	}

	static Vec3 normal(float x, float z)
	{
		return Vec3(-dHdx(x, z), 1.0f, -dHdz(x, z)).normalize();
	}

	void init(Core* core)
	{
		std::vector<STATIC_VERTEX> vertices;
		float half = size * 0.5f;
		float step = size / resolution;
		for (int row = 0; row <= resolution; row++)
		{
			for (int col = 0; col <= resolution; col++)
			{
				float x = -half + (col * step);
				float z = -half + (row * step);
				STATIC_VERTEX v;
				v.pos = Vec3(x, height(x, z), z);
				v.normal = normal(x, z);
				Vec3 t = Vec3(1.0f, dHdx(x, z), 0.0f).normalize();
				// w = -1: the shaders build the bitangent as cross(N, T) * w, and cross(N, T) points along -z
				// here, so w = -1 makes it point along +z, the direction the texture's v increases
				v.tangent = Vec4(t.x, t.y, t.z, -1.0f);
				v.tu = x; // world-space UVs in metres; the shader divides by the texture's tile size
				v.tv = z;
				vertices.push_back(v);
			}
		}
		std::vector<unsigned int> indices;
		for (int row = 0; row < resolution; row++)
		{
			for (int col = 0; col < resolution; col++)
			{
				unsigned int current = (row * (resolution + 1)) + col;
				unsigned int next = current + resolution + 1;
				indices.push_back(current);
				indices.push_back(next);
				indices.push_back(current + 1);
				indices.push_back(current + 1);
				indices.push_back(next);
				indices.push_back(next + 1);
			}
		}
		mesh.init(core, vertices, indices);
	}

	bool inside(float x, float z, float margin) const
	{
		float half = (size * 0.5f) - margin;
		return x > -half && x < half && z > -half && z < half;
	}

	void draw(Core* core)
	{
		mesh.draw(core);
	}
};
