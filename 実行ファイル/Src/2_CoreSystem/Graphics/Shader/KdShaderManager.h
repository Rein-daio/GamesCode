#pragma once

#include "../KdDirectX.h"

#include "../KdGraphicsStates.h"

#include "BlitShader/KdBlitShader.h"
#include "SkinningShader/KdSkinningShader.h"

#include "KdShader.h"


//==========================================================
//
// シェーダ関係をまとめたクラス
//
//==========================================================
class KdShaderManager
{
public:

	//==============================================================
	//
	// 初期化・解放
	//
	//==============================================================

	// 初期化
	void Init();
	std::shared_ptr<KdShader> LoadShaderFile(const std::string& path, std::string& errorMsg);

	// 解放
	void Release();

	//==========================
	//
	// シェーダ
	//
	//==========================
	// 簡易2D描画シェーダー
	KdBlitShader			m_blitShader;
	KdSkinningShader		m_skinningShader;


	// 
	std::shared_ptr<KdShader> GetShader(const std::string& name)
	{
		auto it = m_shaderMap.find(name);
		if (it == m_shaderMap.end())return nullptr;

		return it->second;
	}
	void AddShader(const std::string& name, std::shared_ptr<KdShader> shader, const std::string& tag = "BuildIn")
	{
		shader->SetName(name);
		shader->SetTag(tag);
		m_shaderMap[name] = shader;
	}

	const std::unordered_map<std::string, std::shared_ptr<KdShader>>& GetShaderMap() const
	{
		return m_shaderMap;
	}

	//==========================
	//
	// その他
	//
	//==========================

private:

	// シェーダーマップ
	std::unordered_map<std::string, std::shared_ptr<KdShader>> m_shaderMap;

	//-------------------------------
	// シングルトン
	//-------------------------------
private:

	KdShaderManager() {}

public:
	static KdShaderManager& GetInstance() {
		static KdShaderManager instance;
		return instance;
	}
};

#define SHADER KdShaderManager::GetInstance()