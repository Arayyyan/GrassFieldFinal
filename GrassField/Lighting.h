#pragma once

#include "Maths.h"
#include "Shaders.h"
#include <string>

// Matches the sun and ambient variables of "cbuffer lightBuffer" in the pixel shaders.
// Everything is a float4 so the C++ and HLSL layouts can't drift apart (HLSL packs
// constant buffers into 16-byte registers).
// Colours are linear: the sRGB render target converts them for display.
class Lighting
{
public:
	Vec4 sunDirection;  // xyz: unit vector pointing TOWARDS the sun
	Vec4 sunColour;     // rgb: colour * intensity
	Vec4 skyAmbient;    // light from above (hemisphere lighting)
	Vec4 groundAmbient; // light bounced from below

	void sunset()
	{
		Vec3 d = Vec3(0.25f, 0.12f, 1.0f).normalize(); // low in the sky, ~7 degrees up
		sunDirection = Vec4(d.x, d.y, d.z, 0.0f);
		sunColour = Vec4(2.2f, 1.2f, 0.6f, 0.0f);
		skyAmbient = Vec4(0.18f, 0.2f, 0.35f, 0.0f);
		groundAmbient = Vec4(0.12f, 0.08f, 0.05f, 0.0f);
	}

	// The constant buffer ring moves to a fresh slot after every draw,
	// so this must be called before EVERY draw that uses the shader
	void apply(Shaders* shaders, const std::string& shaderName)
	{
		shaders->updateConstantPS(shaderName, "lightBuffer", "sunDirection", &sunDirection);
		shaders->updateConstantPS(shaderName, "lightBuffer", "sunColour", &sunColour);
		shaders->updateConstantPS(shaderName, "lightBuffer", "skyAmbient", &skyAmbient);
		shaders->updateConstantPS(shaderName, "lightBuffer", "groundAmbient", &groundAmbient);
	}
};
