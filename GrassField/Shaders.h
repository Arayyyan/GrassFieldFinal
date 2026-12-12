#pragma once

#include "core.h"
#include "ConstantBuffer.h"
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>

inline std::string readShader(const std::string& filename)
{
	std::ifstream file(filename);
	if (!file.is_open())
	{
		OutputDebugStringA(("Failed to open shader file: " + filename + "\n").c_str());
		return "";
	}
	std::stringstream buffer;
	buffer << file.rdbuf();
	return buffer.str();
}

class Shader
{
public:
	ID3DBlob* vs = nullptr;
	ID3DBlob* ps = nullptr;
	// Pointers, because ConstantBuffer releases its GPU resource in its destructor
	std::vector<ConstantBuffer*> vsConstantBuffers;
	std::vector<ConstantBuffer*> psConstantBuffers;
	std::map<std::string, int> textureBindPoints;

	ID3DBlob* compile(const std::string& filename, const char* entryPoint, const char* target)
	{
		std::string source = readShader(filename);
		ID3DBlob* shader = nullptr;
		ID3DBlob* status = nullptr;
		HRESULT hr = D3DCompile(source.c_str(), strlen(source.c_str()), NULL,
			NULL, NULL, entryPoint, target, 0, 0, &shader, &status);
		if (FAILED(hr))
		{
			if (status)
			{
				OutputDebugStringA((char*)status->GetBufferPointer());
				status->Release();
				status = nullptr;
			}
			return nullptr;
		}
		if (status) { status->Release(); status = nullptr; }
		return shader;
	}

	void reflect(Core* core, ID3DBlob* shader, std::vector<ConstantBuffer*>& buffers)
	{
		if (!shader) return;
		ID3D12ShaderReflection* reflection;
		D3DReflect(shader->GetBufferPointer(), shader->GetBufferSize(), IID_PPV_ARGS(&reflection));
		D3D12_SHADER_DESC desc;
		reflection->GetDesc(&desc);
		for (UINT i = 0; i < desc.ConstantBuffers; i++)
		{
			ID3D12ShaderReflectionConstantBuffer* cb = reflection->GetConstantBufferByIndex(i);
			D3D12_SHADER_BUFFER_DESC cbDesc;
			cb->GetDesc(&cbDesc);
			ConstantBuffer* buffer = new ConstantBuffer();
			buffer->init(core, cbDesc.Size);
			buffer->name = cbDesc.Name;
			for (UINT j = 0; j < cbDesc.Variables; j++)
			{
				ID3D12ShaderReflectionVariable* var = cb->GetVariableByIndex(j);
				D3D12_SHADER_VARIABLE_DESC vDesc;
				var->GetDesc(&vDesc);
				ConstantBufferVariable bufferVariable;
				bufferVariable.offset = vDesc.StartOffset;
				bufferVariable.size = vDesc.Size;
				buffer->constantBufferData.insert({ vDesc.Name, bufferVariable });
			}
			buffers.push_back(buffer);
		}
		for (UINT i = 0; i < desc.BoundResources; i++)
		{
			D3D12_SHADER_INPUT_BIND_DESC bindDesc;
			reflection->GetResourceBindingDesc(i, &bindDesc);
			if (bindDesc.Type == D3D_SIT_TEXTURE)
			{
				textureBindPoints.insert({ bindDesc.Name, bindDesc.BindPoint });
			}
		}
		reflection->Release();
	}

	bool load(Core* core, const std::string& vsFilename, const std::string& psFilename)
	{
		vs = compile(vsFilename, "VS", "vs_5_0");
		ps = compile(psFilename, "PS", "ps_5_0");
		if (!vs || !ps)
		{
			return false;
		}
		reflect(core, vs, vsConstantBuffers);
		reflect(core, ps, psConstantBuffers);
		return true;
	}

	void updateConstant(std::vector<ConstantBuffer*>& buffers, const std::string& bufferName,
		const std::string& variableName, void* data)
	{
		for (int i = 0; i < buffers.size(); i++)
		{
			if (buffers[i]->name == bufferName)
			{
				buffers[i]->update(variableName, data);
				return;
			}
		}
	}

	void updateConstantVS(const std::string& bufferName, const std::string& variableName, void* data)
	{
		updateConstant(vsConstantBuffers, bufferName, variableName, data);
	}

	void updateConstantPS(const std::string& bufferName, const std::string& variableName, void* data)
	{
		updateConstant(psConstantBuffers, bufferName, variableName, data);
	}

	void updateTexturePS(Core* core, std::string name, int heapOffset) {
		UINT bindPoint = textureBindPoints[name];
		D3D12_GPU_DESCRIPTOR_HANDLE handle = core->srvHeap.gpuHandle;
		handle.ptr = handle.ptr + (UINT64)(heapOffset - bindPoint) * (UINT64)core->srvHeap.incrementSize;
		core->getCommandList()->SetGraphicsRootDescriptorTable(2, handle);
	}

	void apply(Core* core) {
		for (int i = 0; i < vsConstantBuffers.size(); i++)
		{
			core->getCommandList()->SetGraphicsRootConstantBufferView(0, vsConstantBuffers[i]->getGPUAddress());
			vsConstantBuffers[i]->next();
		}
		for (int i = 0; i < psConstantBuffers.size(); i++)
		{
			core->getCommandList()->SetGraphicsRootConstantBufferView(1, psConstantBuffers[i]->getGPUAddress());
			psConstantBuffers[i]->next();
		}
	}

	~Shader()
	{
		for (int i = 0; i < vsConstantBuffers.size(); i++) delete vsConstantBuffers[i];
		for (int i = 0; i < psConstantBuffers.size(); i++) delete psConstantBuffers[i];
		if (vs) vs->Release();
		if (ps) ps->Release();
	}
};

class Shaders
{
public:
	std::map<std::string, Shader*> shaders;

	bool load(Core* core, const std::string& name, const std::string& vsFilename, const std::string& psFilename)
	{
		if (shaders.find(name) != shaders.end())
		{
			return true;
		}
		Shader* shader = new Shader();
		if (!shader->load(core, vsFilename, psFilename))
		{
			delete shader;
			return false;
		}
		shaders.insert({ name, shader });
		return true;
	}

	Shader* find(const std::string& name)
	{
		auto it = shaders.find(name);
		if (it == shaders.end()) return nullptr;
		return it->second;
	}

	void updateConstantVS(const std::string& name, const std::string& bufferName, const std::string& variableName, void* data)
	{
		Shader* shader = find(name);
		if (shader) shader->updateConstantVS(bufferName, variableName, data);
	}

	void updateConstantPS(const std::string& name, const std::string& bufferName, const std::string& variableName, void* data)
	{
		Shader* shader = find(name);
		if (shader) shader->updateConstantPS(bufferName, variableName, data);
	}

	void updateTexturePS(Core* core, const std::string& name, const std::string& textureName, int heapOffset)
	{
		Shader* shader = find(name);
		if (shader) shader->updateTexturePS(core, textureName, heapOffset);
	}

	void apply(Core* core, const std::string& name)
	{
		Shader* shader = find(name);
		if (shader) shader->apply(core);
	}

	~Shaders()
	{
		for (auto& pair : shaders)
		{
			delete pair.second;
		}
	}
};
