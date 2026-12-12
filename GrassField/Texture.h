#pragma once

#include "core.h"
#include "stb_image.h" // STB_IMAGE_IMPLEMENTATION is defined once, in stb_image.cpp
#include <string>
#include <map>
#include <vector>
#include <cmath>

// How a texture's contents should be treated
enum class TextureType
{
	Colour,      // albedo: stored in sRGB, sampled as linear (_SRGB format)
	AlphaTested, // albedo with a cut-out mask in alpha: also keeps its alpha coverage in every mip
	Data         // normal maps, masks: plain numbers, no sRGB conversion
};

class Texture
{
public:
	ID3D12Resource* tex = nullptr;
	int heapOffset = -1;
	unsigned int mipLevels = 1;

	// Mipmaps: each level is half the size of the one before, averaged 2x2 -> 1. The GPU picks the
	// level whose texels are about one pixel on screen, which stops distant textures shimmering
	// (minification aliasing) and is faster too (better cache use).
	void init(Core* core, int width, int height, unsigned char* data, TextureType type)
	{
		bool srgb = (type != TextureType::Data);
		DXGI_FORMAT format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;

		std::vector<std::vector<unsigned char>> mips = buildMipChain(width, height, data, srgb);
		if (type == TextureType::AlphaTested)
		{
			preserveAlphaCoverage(mips, width, height);
		}
		mipLevels = (unsigned int)mips.size();

		D3D12_HEAP_PROPERTIES heapDesc;
		memset(&heapDesc, 0, sizeof(D3D12_HEAP_PROPERTIES));
		heapDesc.Type = D3D12_HEAP_TYPE_DEFAULT;

		D3D12_RESOURCE_DESC textureDesc;
		memset(&textureDesc, 0, sizeof(D3D12_RESOURCE_DESC));
		textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		textureDesc.Width = width;
		textureDesc.Height = height;
		textureDesc.DepthOrArraySize = 1;
		textureDesc.MipLevels = (UINT16)mipLevels;
		textureDesc.Format = format;
		textureDesc.SampleDesc.Count = 1;
		textureDesc.SampleDesc.Quality = 0;
		textureDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		textureDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

		core->device->CreateCommittedResource(&heapDesc, D3D12_HEAP_FLAG_NONE, &textureDesc,
			D3D12_RESOURCE_STATE_COPY_DEST, NULL, IID_PPV_ARGS(&tex));

		upload(core, mips, width, height);

		D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = core->srvHeap.getNextCPUHandle();

		D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
		srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srvDesc.Format = format;
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srvDesc.Texture2D.MipLevels = mipLevels;
		core->device->CreateShaderResourceView(tex, &srvDesc, srvHandle);

		heapOffset = core->srvHeap.used - 1;
	}

	void load(Core* core, std::string filename, TextureType type)
	{
		int width = 0;
		int height = 0;
		int channels = 0;
		unsigned char* texels = stbi_load(filename.c_str(), &width, &height, &channels, 0);
		if (texels == nullptr)
		{
			OutputDebugStringA(("Failed to load texture: " + filename + "\n").c_str());
			return;
		}
		if (channels == 3) {
			channels = 4;
			unsigned char* texelsWithAlpha = new unsigned char[width * height * channels];
			for (int i = 0; i < (width * height); i++) {
				texelsWithAlpha[i * 4] = texels[i * 3];
				texelsWithAlpha[(i * 4) + 1] = texels[(i * 3) + 1];
				texelsWithAlpha[(i * 4) + 2] = texels[(i * 3) + 2];
				texelsWithAlpha[(i * 4) + 3] = 255;
			}
			init(core, width, height, texelsWithAlpha, type);
			delete[] texelsWithAlpha;
		} else if (channels == 4) {
			init(core, width, height, texels, type);
		} else {
			// Greyscale (1 or 2 channels): let stb expand it to RGBA
			stbi_image_free(texels);
			texels = stbi_load(filename.c_str(), &width, &height, &channels, 4);
			init(core, width, height, texels, type);
		}
		stbi_image_free(texels);
	}

	~Texture()
	{
		if (tex) tex->Release();
	}

private:
	// sRGB <-> linear. Averaging must happen in linear light, otherwise mips come out too dark.
	static float srgbToLinear(unsigned char c)
	{
		static float table[256];
		static bool built = false;
		if (!built)
		{
			for (int i = 0; i < 256; i++)
			{
				float v = i / 255.0f;
				table[i] = (v <= 0.04045f) ? (v / 12.92f) : powf((v + 0.055f) / 1.055f, 2.4f);
			}
			built = true;
		}
		return table[c];
	}

	static unsigned char linearToSrgb(float v)
	{
		static unsigned char table[4096];
		static bool built = false;
		if (!built)
		{
			for (int i = 0; i < 4096; i++)
			{
				float l = i / 4095.0f;
				float s = (l <= 0.0031308f) ? (l * 12.92f) : ((1.055f * powf(l, 1.0f / 2.4f)) - 0.055f);
				table[i] = (unsigned char)(s * 255.0f + 0.5f);
			}
			built = true;
		}
		int index = (int)(v * 4095.0f + 0.5f);
		if (index < 0) index = 0;
		if (index > 4095) index = 4095;
		return table[index];
	}

	static std::vector<std::vector<unsigned char>> buildMipChain(int width, int height, unsigned char* data, bool srgb)
	{
		std::vector<std::vector<unsigned char>> mips;
		mips.push_back(std::vector<unsigned char>(data, data + (width * height * 4)));
		int w = width;
		int h = height;
		while (w > 1 || h > 1)
		{
			int nw = (w > 1) ? w / 2 : 1;
			int nh = (h > 1) ? h / 2 : 1;
			const std::vector<unsigned char>& src = mips.back();
			std::vector<unsigned char> dst(nw * nh * 4);
			for (int y = 0; y < nh; y++)
			{
				for (int x = 0; x < nw; x++)
				{
					// The 2x2 block in the level above (clamped, for odd or 1-wide sizes)
					int x0 = (x * 2 < w) ? x * 2 : w - 1, x1 = (x * 2 + 1 < w) ? x * 2 + 1 : w - 1;
					int y0 = (y * 2 < h) ? y * 2 : h - 1, y1 = (y * 2 + 1 < h) ? y * 2 + 1 : h - 1;
					const unsigned char* p[4] = { &src[(y0 * w + x0) * 4], &src[(y0 * w + x1) * 4],
						&src[(y1 * w + x0) * 4], &src[(y1 * w + x1) * 4] };
					unsigned char* out = &dst[(y * nw + x) * 4];
					for (int c = 0; c < 3; c++)
					{
						if (srgb)
						{
							float sum = srgbToLinear(p[0][c]) + srgbToLinear(p[1][c]) + srgbToLinear(p[2][c]) + srgbToLinear(p[3][c]);
							out[c] = linearToSrgb(sum * 0.25f);
						}
						else
						{
							out[c] = (unsigned char)((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) / 4);
						}
					}
					out[3] = (unsigned char)((p[0][3] + p[1][3] + p[2][3] + p[3][3] + 2) / 4); // alpha is always linear
				}
			}
			mips.push_back(dst);
			w = nw;
			h = nh;
		}
		return mips;
	}

	// Fraction of texels that pass the alpha test (alpha >= 0.5) after scaling alpha.
	// Works from a histogram of the 256 alpha values, so each try costs 256 steps, not one per texel.
	static float coverage(const std::vector<int>& histogram, int count, float scale)
	{
		int passed = 0;
		for (int a = 0; a < 256; a++)
		{
			if (a * scale >= 127.5f) passed += histogram[a];
		}
		return (float)passed / (float)count;
	}

	static std::vector<int> alphaHistogram(const std::vector<unsigned char>& mip)
	{
		std::vector<int> histogram(256, 0);
		for (size_t i = 3; i < mip.size(); i += 4) histogram[mip[i]]++;
		return histogram;
	}

	// Averaging alpha blurs a cut-out's edges, and after the 0.5 alpha test the blurred shape is
	// smaller: distant petals would shrink and vanish. For each mip, find the alpha scale that
	// gives the same coverage as the full-size texture (binary search), and apply it.
	static void preserveAlphaCoverage(std::vector<std::vector<unsigned char>>& mips, int width, int height)
	{
		float target = coverage(alphaHistogram(mips[0]), (int)mips[0].size() / 4, 1.0f);
		for (size_t level = 1; level < mips.size(); level++)
		{
			std::vector<int> histogram = alphaHistogram(mips[level]);
			int count = (int)mips[level].size() / 4;
			float lo = 0.0f, hi = 8.0f;
			for (int i = 0; i < 16; i++)
			{
				float mid = (lo + hi) * 0.5f;
				if (coverage(histogram, count, mid) < target) lo = mid; else hi = mid;
			}
			float scale = hi;
			std::vector<unsigned char>& mip = mips[level];
			for (size_t i = 3; i < mip.size(); i += 4)
			{
				float a = mip[i] * scale;
				mip[i] = (unsigned char)((a > 255.0f) ? 255.0f : a);
			}
		}
	}

	// Copies every mip level to the GPU through one upload buffer. Each level's rows must start on
	// a 256-byte boundary (RowPitch) and each level on a 512-byte boundary (Offset):
	// GetCopyableFootprints works out that layout for us.
	void upload(Core* core, std::vector<std::vector<unsigned char>>& mips, int width, int height)
	{
		D3D12_RESOURCE_DESC desc = tex->GetDesc();
		std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(mipLevels);
		std::vector<UINT> numRows(mipLevels);
		std::vector<UINT64> rowSizes(mipLevels);
		UINT64 totalSize = 0;
		core->device->GetCopyableFootprints(&desc, 0, mipLevels, 0, footprints.data(), numRows.data(), rowSizes.data(), &totalSize);

		ID3D12Resource* uploadBuffer;
		D3D12_HEAP_PROPERTIES heapProps = {};
		heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
		D3D12_RESOURCE_DESC bufferDesc = {};
		bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		bufferDesc.Width = totalSize;
		bufferDesc.Height = 1;
		bufferDesc.DepthOrArraySize = 1;
		bufferDesc.MipLevels = 1;
		bufferDesc.SampleDesc.Count = 1;
		bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		core->device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ, NULL, IID_PPV_ARGS(&uploadBuffer));

		unsigned char* mapped = nullptr;
		uploadBuffer->Map(0, NULL, (void**)&mapped);
		int w = width;
		for (unsigned int level = 0; level < mipLevels; level++)
		{
			unsigned int rowBytes = w * 4;
			for (unsigned int row = 0; row < numRows[level]; row++)
			{
				memcpy(mapped + footprints[level].Offset + ((UINT64)row * footprints[level].Footprint.RowPitch),
					&mips[level][(size_t)row * rowBytes], rowBytes);
			}
			w = (w > 1) ? w / 2 : 1;
		}
		uploadBuffer->Unmap(0, NULL);

		core->resetCommandList();
		for (unsigned int level = 0; level < mipLevels; level++)
		{
			D3D12_TEXTURE_COPY_LOCATION src = {};
			src.pResource = uploadBuffer;
			src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			src.PlacedFootprint = footprints[level];
			D3D12_TEXTURE_COPY_LOCATION dst = {};
			dst.pResource = tex;
			dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			dst.SubresourceIndex = level;
			core->getCommandList()->CopyTextureRegion(&dst, 0, 0, 0, &src, NULL);
		}
		Barrier::add(tex, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, core->getCommandList());
		core->runCommandList();
		core->flushGraphicsQueue();
		uploadBuffer->Release();
	}
};

class TextureManager
{
public:
	std::map<std::string, Texture*> textures;

	// Only loads each file once
	void load(Core* core, std::string filename, TextureType type = TextureType::Colour)
	{
		if (textures.find(filename) != textures.end())
		{
			return;
		}
		Texture* texture = new Texture();
		texture->load(core, filename, type);
		textures.insert({ filename, texture });
	}

	// Returns the texture's index in the SRV heap
	int find(std::string filename)
	{
		auto it = textures.find(filename);
		if (it == textures.end())
		{
			return -1;
		}
		return it->second->heapOffset;
	}

	~TextureManager()
	{
		for (auto& pair : textures)
		{
			delete pair.second;
		}
	}
};
