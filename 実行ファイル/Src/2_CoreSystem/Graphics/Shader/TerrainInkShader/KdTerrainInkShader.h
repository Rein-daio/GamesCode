#pragma once
#include "../KdShader.h"

//============================================
//
// 地面(Terrain)専用 インク合成シェーダー
//
// KdStandardShaderと同じ構造。
// TerrainInk.hlsl の BaseColorテクスチャに、
// インクキャンバス(RenderTexture)を合成して描画する。
//
//============================================
class KdTerrainInkShader : public KdShader
{
public:

	KdTerrainInkShader() {}

	~KdTerrainInkShader()
	{
		Release();
	}

	void Initialize(const std::string& folderPath, const std::string& hlslFilename);

private:
	void Release();
};
