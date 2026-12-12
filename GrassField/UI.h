#pragma once

#include "core.h"
#include "Shaders.h"
#include "PSOManager.h"
#include "Texture.h"
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <cmath>

// Colour for the UI, given as sRGB 0-255 values. Render target is sRGB, 
// so the values are converted to linear here to come out as written.(Code was reused and remade from first assignment)
struct UIColour
{
	float r, g, b, a;
	UIColour(float red = 255, float green = 255, float blue = 255, float alpha = 1.0f)
		: r(toLinear(red)), g(toLinear(green)), b(toLinear(blue)), a(alpha) {}
	static float toLinear(float c)
	{
		float v = c / 255.0f;
		return (v <= 0.04045f) ? (v / 12.92f) : powf((v + 0.055f) / 1.055f, 2.4f);
	}
};

struct UI_VERTEX
{
	float x, y;     
	float u, v;
	float r, g, b, a;
	float mode;      
};

// Text and rectangles drawn on top of the scene. Everything is laid out on a 1280 x 720 virtual
// screen and converted to normalised device coordinates, so it scales with the window.
class UI
{
public:
	static constexpr float Width = 1280.0f;
	static constexpr float Height = 720.0f;

	enum Align { Left, Centre, Right };

	struct Glyph { float x, y, w, h, xoff, yoff, advance; };
	Glyph glyphs[128] = {};
	float fontSize = 48.0f, lineHeight = 56.0f, ascent = 44.0f, atlasW = 1024.0f, atlasH = 512.0f;
	std::string fontTexture;

	static const int maxVertices = 60000;
	ID3D12Resource* vertexBuffers[2] = { nullptr, nullptr }; 
	UI_VERTEX* mapped[2] = { nullptr, nullptr };
	std::vector<UI_VERTEX> vertices;

	void init(Core* core, TextureManager* textures, const std::string& fontFolder)
	{
		fontTexture = fontFolder + "/font.png";
		textures->load(core, fontTexture, TextureType::Data);
		std::ifstream file(fontFolder + "/font.txt");
		std::string line;
		while (std::getline(file, line))
		{
			std::istringstream in(line);
			std::string kind;
			in >> kind;
			if (kind == "font")
			{
				std::string word;
				in >> word >> fontSize >> word >> lineHeight >> word >> ascent >> word >> word >> word >> atlasW >> atlasH;
			}
			else if (kind == "glyph")
			{
				int code;
				Glyph g;
				in >> code >> g.x >> g.y >> g.w >> g.h >> g.xoff >> g.yoff >> g.advance;
				if (code >= 0 && code < 128) glyphs[code] = g;
			}
		}
		// Upload-heap buffers the CPU writes every frame. Two of them, because the GPU may still be
		// drawing last frame's UI while this frame's is being written.
		for (int i = 0; i < 2; i++)
		{
			D3D12_HEAP_PROPERTIES heapProps = {};
			heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
			D3D12_RESOURCE_DESC desc = {};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			desc.Width = maxVertices * sizeof(UI_VERTEX);
			desc.Height = 1;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.SampleDesc.Count = 1;
			desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
			core->device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
				D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&vertexBuffers[i]));
			vertexBuffers[i]->Map(0, NULL, (void**)&mapped[i]);
		}
	}

	static const D3D12_INPUT_LAYOUT_DESC& layout()
	{
		static const D3D12_INPUT_ELEMENT_DESC elements[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};
		static const D3D12_INPUT_LAYOUT_DESC desc = { elements, 4 };
		return desc;
	}

	void begin() { vertices.clear(); }

	// Two triangles for an axis-aligned quad, in virtual pixels 
	void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, const UIColour& c, float mode)
	{
		if (vertices.size() + 6 > (size_t)maxVertices) return;
		float x0 = (x / Width) * 2.0f - 1.0f, x1 = ((x + w) / Width) * 2.0f - 1.0f;
		float y0 = 1.0f - (y / Height) * 2.0f, y1 = 1.0f - ((y + h) / Height) * 2.0f;
		UI_VERTEX a = { x0, y0, u0, v0, c.r, c.g, c.b, c.a, mode };
		UI_VERTEX b = { x1, y0, u1, v0, c.r, c.g, c.b, c.a, mode };
		UI_VERTEX d = { x0, y1, u0, v1, c.r, c.g, c.b, c.a, mode };
		UI_VERTEX e = { x1, y1, u1, v1, c.r, c.g, c.b, c.a, mode };
		vertices.push_back(a); vertices.push_back(b); vertices.push_back(d);
		vertices.push_back(b); vertices.push_back(e); vertices.push_back(d);
	}

	void rect(float x, float y, float w, float h, const UIColour& c) { quad(x, y, w, h, 0, 0, 0, 0, c, 0.0f); }

	void outline(float x, float y, float w, float h, float thickness, const UIColour& c)
	{
		rect(x, y, w, thickness, c);
		rect(x, y + h - thickness, w, thickness, c);
		rect(x, y, thickness, h, c);
		rect(x + w - thickness, y, thickness, h, c);
	}

	float textWidth(const std::string& text, float size) const
	{
		float width = 0.0f;
		for (char ch : text)
		{
			unsigned char c = (unsigned char)ch;
			if (c < 128) width += glyphs[c].advance;
		}
		return width * (size / fontSize);
	}

	// Text with its top at y. size = height of a line in virtual pixels' worth of em
	void text(const std::string& str, float x, float y, float size, const UIColour& c, Align align = Left, bool bold = false, bool shadow = true)
	{
		if (align == Centre) x -= textWidth(str, size) * 0.5f;
		if (align == Right) x -= textWidth(str, size);
		if (shadow) drawText(str, x + size * 0.06f, y + size * 0.06f, size, UIColour(0, 0, 0, c.a * 0.6f), bold);
		drawText(str, x, y, size, c, bold);
	}

	// Splits text into lines no wider than maxWidth, breaking between words
	std::vector<std::string> wrap(const std::string& str, float size, float maxWidth) const
	{
		std::vector<std::string> lines;
		std::istringstream in(str);
		std::string word, line;
		while (in >> word)
		{
			std::string attempt = line.empty() ? word : line + " " + word;
			if (!line.empty() && textWidth(attempt, size) > maxWidth)
			{
				lines.push_back(line);
				line = word;
			}
			else line = attempt;
		}
		if (!line.empty()) lines.push_back(line);
		return lines;
	}

	void end(Core* core, PSOManager* psos, Shaders* shaders, TextureManager* textures)
	{
		if (vertices.empty()) return;
		int frame = core->frameIndex();
		memcpy(mapped[frame], vertices.data(), vertices.size() * sizeof(UI_VERTEX));
		D3D12_VERTEX_BUFFER_VIEW view;
		view.BufferLocation = vertexBuffers[frame]->GetGPUVirtualAddress();
		view.StrideInBytes = sizeof(UI_VERTEX);
		view.SizeInBytes = (UINT)(vertices.size() * sizeof(UI_VERTEX));
		psos->bind(core, "UI");
		shaders->apply(core, "UI");
		shaders->updateTexturePS(core, "UI", "fontTex", textures->find(fontTexture));
		core->getCommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		core->getCommandList()->IASetVertexBuffers(0, 1, &view);
		core->getCommandList()->DrawInstanced((UINT)vertices.size(), 1, 0, 0);
	}

	~UI()
	{
		for (int i = 0; i < 2; i++)
		{
			if (vertexBuffers[i])
			{
				vertexBuffers[i]->Unmap(0, NULL);
				vertexBuffers[i]->Release();
			}
		}
	}

private:
	void drawText(const std::string& str, float x, float y, float size, const UIColour& c, bool bold)
	{
		float s = size / fontSize;
		float baseline = y + ascent * s;
		for (char ch : str)
		{
			unsigned char code = (unsigned char)ch;
			if (code >= 128) continue;
			const Glyph& g = glyphs[code];
			if (g.w > 0)
			{
				quad(x + g.xoff * s, baseline + g.yoff * s, g.w * s, g.h * s,
					g.x / atlasW, g.y / atlasH, (g.x + g.w) / atlasW, (g.y + g.h) / atlasH, c, bold ? 2.0f : 1.0f);
			}
			x += g.advance * s;
		}
	}
};
