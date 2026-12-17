#pragma once
#include "../KdShader.h"

//============================================
//
// インクデカール描画専用シェーダー
//
// インクキャンバス(RenderTexture)へ円形のインクを
// 焼き込むためだけの、最小構成のシェーダーです。
// KdVoxelShaderと同じ構造で実装しています。
//
//============================================
class KdInkDecalShader : public KdShader
{
public:

	KdInkDecalShader() {}

	~KdInkDecalShader()
	{
		Release();
	}

	// folderPath   … hlslファイルが置いてあるフォルダ
	// hlslFilename … hlslファイル名 (例: "InkDecal.hlsl")
	void Initialize(const std::string& folderPath, const std::string& hlslFilename);

private:
	void Release();
};
