#pragma once

#include "../KdShader.h"

//============================================
// 
// ボクセル専用シェーダー
// 
//============================================
class KdVoxelShader : public KdShader
{
public:

	KdVoxelShader();

	~KdVoxelShader()
	{
		Release();
	}

	void Initialize(const std::string& folderPath, const std::string& hlslFilename);

private:
	void Release();
};
