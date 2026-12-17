#pragma once

#include "Component/KdComponent.h"
#include "Component/KdModelRendererComponent.h"
#include "Component/KdCameraComponent.h"

class KdPostProcessBase;

//=========================================================
// 
// １画面ぶんの描画データ
// 
//=========================================================
class KdScreenData
{
public:
	//-------------------------
	// 情報
	//-------------------------
	// 画面の幅
	uint32_t GetScreenWidth() const { return m_color->GetWidth(); }
	// 画面の高さ
	uint32_t GetScreenHeight() const { return m_color->GetHeight(); }
	// 画面のアスペクト比
	float GetScreenAspect() const { return (float)GetScreenWidth() / (float)GetScreenHeight(); }

	// カラーテクスチャ
	const std::shared_ptr<KdRenderTexture>& GetColorTex() { return m_color; }
	const std::shared_ptr<KdRenderTexture>& GetInputColorTex() { return m_inputColor; }
	// Zバッファ
	const std::shared_ptr<KdTexture>& GetDepthTex() { return m_color->GetDepth(); }
	// 画面の法線マップ
	const std::shared_ptr<KdRenderTexture>& GetNormalTex() { return m_normal; }
	const std::shared_ptr<KdRenderTexture>& GetInputNormalTex() { return m_inputNormal; }
	// 平行光源用シャドウマップ
	const std::shared_ptr<KdRenderTexture>& GetDirLightShadowMapTex() { return m_dirLightShadowMap; }
	// メタリック・ラフネス
	const std::shared_ptr<KdRenderTexture>& GetMetallicRoughnessTex() { return m_metallicRoughness; }
	const std::shared_ptr<KdRenderTexture>& GetInputMetallicRoughnessTex() { return m_inputMetallicRoughness; }

	//-------------------------
	// 描画時 一時使用データ
	//-------------------------

	KdCameraComponent* m_camera;

	// 不透明3D描画リスト
	std::vector<KdRendererComponent*>		m_drawList;


	// 描画時一時使用データのリセット
	void ResetTempData()
	{
		m_drawList.clear();
	}

	// 初期設定
	void Initialize();

	void Resize(int w, int h);

	void Release();

	//******************
	// 描画を実行
	//******************
	void Rendering(const std::vector<KdGameObject*>& gameObjects, const std::shared_ptr<KdRenderTexture>& outputTex);

	// ColorTexをInputColorTexにコピーする
	void CopyColorTex()
	{
		m_color->CopyTo(*m_inputColor);
	}
	void CopyNormalTex()
	{
		m_normal->CopyTo(*m_inputNormal);
	}
	void CopyMetallicRoughnessTex()
	{
		m_metallicRoughness->CopyTo(*m_inputMetallicRoughness);
	}

private:

	// カラーバッファ & Zバッファ
	std::shared_ptr<KdRenderTexture> m_color;
	// 法線マップ
	std::shared_ptr<KdRenderTexture> m_normal;

	// m_colorを入力用にコピーしたもの
	std::shared_ptr<KdRenderTexture> m_inputColor;
	// m_normalを入力用にコピーしたもの
	std::shared_ptr<KdRenderTexture> m_inputNormal;

	// メタリック・ラフネス
	std::shared_ptr<KdRenderTexture> m_metallicRoughness;
	// m_metallicRoughnessを入力用にコピーしたもの
	std::shared_ptr<KdRenderTexture> m_inputMetallicRoughness;

	// 平行光用シャドウマップ
	std::shared_ptr<KdRenderTexture> m_dirLightShadowMap;

public:
	// CSM設定
	std::array<float, 4> m_csmSplits = { 0.01f, 20.0f, 100.0f, 500.0f };
	int m_csmCount = 3;
};
