#pragma once

#include <cmath>
#include <cstring>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

struct Vec3
{
	float x, y, z;

	Vec3(float _x = 0.0f, float _y = 0.0f, float _z = 0.0f)
		: x(_x), y(_y), z(_z) {
	}

	Vec3 operator+(const Vec3& v) const { return Vec3(x + v.x, y + v.y, z + v.z); }
	Vec3 operator-(const Vec3& v) const { return Vec3(x - v.x, y - v.y, z - v.z); }
	Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }

	float dot(const Vec3& v) const { return (x * v.x) + (y * v.y) + (z * v.z); }

	Vec3 cross(const Vec3& v) const
	{
		return Vec3((y * v.z) - (z * v.y), (z * v.x) - (x * v.z), (x * v.y) - (y * v.x));
	}

	float length() const { return sqrtf(dot(*this)); }

	Vec3 normalize() const
	{
		float len = length();
		if (len == 0.0f) return *this;
		return Vec3(x / len, y / len, z / len);
	}
};

struct Vec4
{
	float x, y, z, w;

	Vec4(float _x = 0.0f, float _y = 0.0f, float _z = 0.0f, float _w = 0.0f)
		: x(_x), y(_y), z(_z), w(_w) {
	}
};

// Row-major storage, column-vector convention (translation in m[3], m[7], m[11]).
// HLSL reads constant buffer matrices as column-major, so the shader sees the
// transpose, which is what mul(rowVector, M) in the workbook's shader expects.
class Matrix
{
public:
	float m[16];

	Matrix() { identity(); }

	void identity()
	{
		memset(m, 0, sizeof(float) * 16);
		m[0] = 1.0f;
		m[5] = 1.0f;
		m[10] = 1.0f;
		m[15] = 1.0f;
	}

	float& a(int row, int col) { return m[(row * 4) + col]; }
	float a(int row, int col) const { return m[(row * 4) + col]; }

	Matrix operator*(const Matrix& other) const
	{
		Matrix result;
		for (int row = 0; row < 4; row++)
		{
			for (int col = 0; col < 4; col++)
			{
				float sum = 0.0f;
				for (int k = 0; k < 4; k++)
				{
					sum += a(row, k) * other.a(k, col);
				}
				result.a(row, col) = sum;
			}
		}
		return result;
	}

	Vec3 mulPoint(const Vec3& v) const
	{
		return Vec3((a(0, 0) * v.x) + (a(0, 1) * v.y) + (a(0, 2) * v.z) + a(0, 3),
			(a(1, 0) * v.x) + (a(1, 1) * v.y) + (a(1, 2) * v.z) + a(1, 3),
			(a(2, 0) * v.x) + (a(2, 1) * v.y) + (a(2, 2) * v.z) + a(2, 3));
	}

	static Matrix translation(const Vec3& t)
	{
		Matrix mat;
		mat.a(0, 3) = t.x;
		mat.a(1, 3) = t.y;
		mat.a(2, 3) = t.z;
		return mat;
	}

	static Matrix scaling(const Vec3& s)
	{
		Matrix mat;
		mat.a(0, 0) = s.x;
		mat.a(1, 1) = s.y;
		mat.a(2, 2) = s.z;
		return mat;
	}

	// Left-handed look-at
	static Matrix lookAt(const Vec3& from, const Vec3& to, const Vec3& up)
	{
		Vec3 dir = (to - from).normalize();
		Vec3 right = up.cross(dir).normalize();
		Vec3 upNew = dir.cross(right);
		Matrix mat;
		mat.a(0, 0) = right.x;
		mat.a(0, 1) = right.y;
		mat.a(0, 2) = right.z;
		mat.a(0, 3) = -from.dot(right);
		mat.a(1, 0) = upNew.x;
		mat.a(1, 1) = upNew.y;
		mat.a(1, 2) = upNew.z;
		mat.a(1, 3) = -from.dot(upNew);
		mat.a(2, 0) = dir.x;
		mat.a(2, 1) = dir.y;
		mat.a(2, 2) = dir.z;
		mat.a(2, 3) = -from.dot(dir);
		return mat;
	}

	// Left-handed perspective projection, depth mapped to [0, 1]. fov is vertical, in radians.
	static Matrix perspective(float fov, float aspect, float zNear, float zFar)
	{
		Matrix mat;
		memset(mat.m, 0, sizeof(float) * 16);
		float yScale = 1.0f / tanf(fov * 0.5f);
		mat.a(0, 0) = yScale / aspect;
		mat.a(1, 1) = yScale;
		mat.a(2, 2) = zFar / (zFar - zNear);
		mat.a(2, 3) = -(zNear * zFar) / (zFar - zNear);
		mat.a(3, 2) = 1.0f;
		return mat;
	}

	// Rotation about the Y axis. At angle 0 the +Z axis is unchanged; positive angles turn
	// +Z towards +X, matching the camera's yaw: (0, 0, 1) -> (sin(angle), 0, cos(angle))
	static Matrix rotateY(float angle)
	{
		Matrix mat;
		float c = cosf(angle);
		float s = sinf(angle);
		mat.a(0, 0) = c;
		mat.a(0, 2) = s;
		mat.a(2, 0) = -s;
		mat.a(2, 2) = c;
		return mat;
	}

	// Rotation about the X axis (positive turns +Y towards +Z)
	static Matrix rotateX(float angle)
	{
		Matrix mat;
		float c = cosf(angle);
		float s = sinf(angle);
		mat.a(1, 1) = c;
		mat.a(1, 2) = -s;
		mat.a(2, 1) = s;
		mat.a(2, 2) = c;
		return mat;
	}

	// General 4x4 inverse (cofactor expansion). Returns identity if the matrix can't be inverted.
	Matrix invert() const
	{
		float inv[16];
		inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
		inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
		inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
		inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
		inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
		inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
		inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
		inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
		inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
		inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
		inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
		inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
		inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
		inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
		inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
		inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
		float det = (m[0] * inv[0]) + (m[1] * inv[4]) + (m[2] * inv[8]) + (m[3] * inv[12]);
		Matrix result;
		if (fabsf(det) < 1e-12f)
		{
			return result;
		}
		float invDet = 1.0f / det;
		for (int i = 0; i < 16; i++)
		{
			result.m[i] = inv[i] * invDet;
		}
		return result;
	}
};

// Unit quaternion for rotations. Stored x, y, z, w: the same order as the .gem files,
// so animation keys can be memcpy'd straight in (as the Animation workbook does).
class Quaternion
{
public:
	float x, y, z, w;

	Quaternion(float _x = 0.0f, float _y = 0.0f, float _z = 0.0f, float _w = 1.0f)
		: x(_x), y(_y), z(_z), w(_w) {
	}

	float dot(const Quaternion& q) const { return (x * q.x) + (y * q.y) + (z * q.z) + (w * q.w); }

	Quaternion normalize() const
	{
		float len = sqrtf(dot(*this));
		if (len == 0.0f) return Quaternion();
		return Quaternion(x / len, y / len, z / len, w / len);
	}

	// Spherical linear interpolation: constant angular speed along the shortest arc.
	// q and -q are the same rotation, so if they point apart (dot < 0) one is flipped
	// to take the short way round.
	static Quaternion slerp(const Quaternion& q1, const Quaternion& q2, float t)
	{
		Quaternion b = q2;
		float cosTheta = q1.dot(q2);
		if (cosTheta < 0.0f)
		{
			b = Quaternion(-q2.x, -q2.y, -q2.z, -q2.w);
			cosTheta = -cosTheta;
		}
		float k1, k2;
		if (cosTheta > 0.9995f)
		{
			// Almost the same rotation: sin(theta) ~ 0, so fall back to a normalised lerp
			k1 = 1.0f - t;
			k2 = t;
		}
		else
		{
			float theta = acosf(cosTheta);
			float sinTheta = sinf(theta);
			k1 = sinf((1.0f - t) * theta) / sinTheta;
			k2 = sinf(t * theta) / sinTheta;
		}
		return Quaternion((q1.x * k1) + (b.x * k2), (q1.y * k1) + (b.y * k2),
			(q1.z * k1) + (b.z * k2), (q1.w * k1) + (b.w * k2)).normalize();
	}

	// Rotation matrix in the same (column-vector) convention as Matrix
	Matrix toMatrix() const
	{
		float xx = x * x, yy = y * y, zz = z * z;
		float xy = x * y, xz = x * z, yz = y * z;
		float wx = w * x, wy = w * y, wz = w * z;
		Matrix mat;
		mat.a(0, 0) = 1.0f - (2.0f * (yy + zz));
		mat.a(0, 1) = 2.0f * (xy - wz);
		mat.a(0, 2) = 2.0f * (xz + wy);
		mat.a(1, 0) = 2.0f * (xy + wz);
		mat.a(1, 1) = 1.0f - (2.0f * (xx + zz));
		mat.a(1, 2) = 2.0f * (yz - wx);
		mat.a(2, 0) = 2.0f * (xz - wy);
		mat.a(2, 1) = 2.0f * (yz + wx);
		mat.a(2, 2) = 1.0f - (2.0f * (xx + yy));
		return mat;
	}
};
