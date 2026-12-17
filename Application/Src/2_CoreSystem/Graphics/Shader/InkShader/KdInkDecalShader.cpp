#include "KdInkDecalShader.h"

//----------------------------------------------------------
// 初期化
// ・シャドウキャスターパスは不要(キャンバスへの直接描画のため)
//   なので、Forwardパスのみ登録します。
//----------------------------------------------------------
void KdInkDecalShader::Initialize(const std::string& folderPath, const std::string& hlslFilename)
{
	auto pass = std::make_shared<KdShaderPass>();
	pass->m_name = "Default";

	std::vector<char> compiledBuffer;
	std::string errorMsg;

	// 頂点シェーダ
	if (pass->LoadShader(folderPath, hlslFilename, "VS", "vs_5_0", {}, compiledBuffer, errorMsg) == false)
	{
		MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー(InkDecal)", MB_ICONERROR | MB_OK);
		return;
	}

	// 頂点シェーダー作成
	if (pass->CreateVS(compiledBuffer) == false) return;
	// 頂点入力レイアウト作成 (POSITION/TEXCOORD0/COLOR0から自動生成)
	if (pass->CreateInputLayout(compiledBuffer) == false) return;

	// ピクセルシェーダ
	if (pass->LoadShader(folderPath, hlslFilename, "PS", "ps_5_0", {}, compiledBuffer, errorMsg) == false)
	{
		MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー(InkDecal)", MB_ICONERROR | MB_OK);
		return;
	}

	// ピクセルシェーダー作成
	if (pass->CreatePS(compiledBuffer) == false) return;

	//
	SetPass(PassTags::Forward, pass);
}

void KdInkDecalShader::Release()
{
	m_passes.clear();
}
