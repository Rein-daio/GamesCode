#include "KdTerrainInkShader.h"

//----------------------------------------------------------
// 初期化
//
// ※ 現状はForwardパスのみ登録しています。
//    シャドウを落としたい場合は、StandardShader.hlsl の
//    ShadowCasterVS/ShadowCasterPS を TerrainInk.hlsl に
//    コピーしたうえで、KdStandardShader::Initialize と同様に
//    ShadowCasterパスの登録処理をここに追加してください。
//----------------------------------------------------------
void KdTerrainInkShader::Initialize(const std::string& folderPath, const std::string& hlslFilename)
{
	// 通常描画用
	{
		auto pass = std::make_shared<KdShaderPass>();
		pass->m_name = "Default";

		std::vector<char> compiledBuffer;
		std::string errorMsg;

		// 頂点シェーダ
		if (pass->LoadShader(folderPath, hlslFilename, "VS", "vs_5_0", {}, compiledBuffer, errorMsg) == false)
		{
			MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー(TerrainInk)", MB_ICONERROR | MB_OK);
			return;
		}

		// 頂点シェーダー作成
		if (pass->CreateVS(compiledBuffer) == false) return;
		// 頂点入力レイアウト作成 (POSITION/TEXCOORD0/NORMALから自動生成)
		if (pass->CreateInputLayout(compiledBuffer) == false) return;

		// ピクセルシェーダ
		if (pass->LoadShader(folderPath, hlslFilename, "PS", "ps_5_0", {}, compiledBuffer, errorMsg) == false)
		{
			MessageBoxA(NULL, errorMsg.c_str(), "シェーダーコンパイルエラー(TerrainInk)", MB_ICONERROR | MB_OK);
			return;
		}

		// ピクセルシェーダー作成
		if (pass->CreatePS(compiledBuffer) == false) return;

		//
		SetPass(PassTags::Forward, pass);
	}
}

void KdTerrainInkShader::Release()
{
	m_passes.clear();
}
