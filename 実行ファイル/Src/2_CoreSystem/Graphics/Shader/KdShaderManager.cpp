#include "KdShaderManager.h"

#include "../KdGraphicsData.h"


std::shared_ptr<KdShader> KdShaderManager::LoadShaderFile(const std::string& path, std::string& errorMsg)
{
	errorMsg.clear();
	const auto file = std::filesystem::path(path).lexically_normal();
	if (file.extension() != ".shader" && file.extension() != ".hlsl")
	{
		errorMsg = "Select a .shader or .hlsl file.";
		return nullptr;
	}
	// This key is also saved as the material's Shader name in UTF-8 JSON.
	// generic_string() uses the Windows code page and breaks Japanese workspace paths.
	const auto key = "File:" + std::filesystem::absolute(file).lexically_normal().generic_u8string();
	if (auto existing = GetShader(key)) return existing;
	auto shader = std::make_shared<KdShader>();
	if (file.extension() == ".shader")
	{
		if (!shader->LoadDefinition(file, errorMsg)) return nullptr;
	}
	else
	{
		shader->LoadShaderAndSetPass(file.parent_path().string(), file.filename().string(), KdShader::Forward, "Default", "VS", "PS");
		if (!shader->GetPass(KdShader::Forward)) { errorMsg = "Cannot load HLSL: " + path; return nullptr; }
	}
	AddShader(key, shader, "Custom");
	shader->SetDisplayFilePath(file);
	return shader;
}

void KdShaderManager::Init()
{

	//============================================
	// シェーダ
	//============================================
	m_blitShader.Initialize();
	m_skinningShader.Initialize();

	// スプライト描画用シェーダーの登録
	{
		auto shader = std::make_shared<KdShader>();
		shader->SetName("SpriteShader");
		shader->LoadShaderAndSetPass("Assets/Shader/UI/", "SpriteShader.hlsl", KdShader::PassTags::Sprite, "Default", "VS", "PS", "");
		AddShader("SpriteShader", shader);
	}

	{
		auto shader = std::make_shared<KdShader>();
		shader->SetName("SDFTextShader");
		shader->LoadShaderAndSetPass("Assets/Shader/UI/", "SDFTextShader.hlsl", KdShader::PassTags::Sprite, "Default", "VS", "PS", "");
		AddShader("SDFTextShader", shader);
	}

	//============================================
	// グラフィックスデータ初期化
	//============================================
	GRAPHICSDATA.Init();
}

void KdShaderManager::Release()
{
	m_blitShader.Release();
	m_skinningShader.Release();

	GRAPHICSDATA.Release();
}
