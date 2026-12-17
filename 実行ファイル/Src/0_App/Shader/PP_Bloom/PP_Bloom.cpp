#include "PP_Bloom.h"

enum
{
	kPass_Downsample = 0,
	kPass_BrightFiltering = 1,
	kPass_Upsample = 2,
	kPass_FinalApply = 3,
};

void PP_Bloom::Initialize()
{
	m_shader = std::make_shared<KdShader>();


	// Downsample
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_Bloom", "PP_Bloom.hlsl",
		kPass_Downsample, "Downsample",
		"", "DownsamplePS", "");

	// BrightFiltering
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_Bloom", "PP_Bloom.hlsl",
		kPass_BrightFiltering, "BrightFiltering",
		"", "BrightFilteringPS", "");

	// Upsample
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_Bloom", "PP_Bloom.hlsl",
		kPass_Upsample, "Upsample",
		"", "UpsamplePS", "");

	// FinalApply
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_Bloom", "PP_Bloom.hlsl",
		kPass_FinalApply, "FinalApply",
		"", "FinalApplyPS", "");

	// マテリアル作成
	m_material = m_shader->CreateMaterial();

	// 作業用テクスチャ作成

	// 高輝度抽出用 (Mip0相当)
	m_highBrightness = std::make_shared<KdRenderTexture>();
	m_highBrightness->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R16G16B16A16_FLOAT, 1, nullptr, DXGI_FORMAT_UNKNOWN);

	// Mip1以降 (自動調整)
	// 解像度が 16px を下回るか、最大回数に達するまで作成
	int divideVal = 2;
	m_actualBlurCount = 0;
	
	for (int i = 0; i < kMaxBlurCount; i++)
	{
		UINT w = D3D.GetWidth() / divideVal;
		UINT h = D3D.GetHeight() / divideVal;

		// 最小解像度チェック (2px) - より広くぼかすために限界まで小さくする
		if (w < 2 || h < 2) break;

		m_rt[i][0] = std::make_shared<KdRenderTexture>();
		m_rt[i][0]->CreateRenderTexture(w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, nullptr, DXGI_FORMAT_UNKNOWN);

		divideVal *= 2;
		m_actualBlurCount++;
	}

}

void PP_Bloom::Execute(KdScreenData& screenData)
{
	if (m_enable == false)return;

	// サンプラーステート設定 (s0: Linear Clamp)
	// ※シェーダー側で register(s0) を使用するため、スロット0に設定する
	GRAPHICSDATA.m_ss_Linear_Clamp->SetToDevice(0);

	// 深度ステンシルステート設定 (Zテスト・Z書き込み無効)
	// ※Bloomはポストプロセスなので、奥行きに関係なく手前に描画する
	GRAPHICSDATA.m_ds_ZDisable_ZWriteDisable->SetToDevice();

	GRAPHICSDATA.m_bs_Copy->SetToDevice();

	//============================================
	// 1. 高輝度抽出 (Bright Pass) -> m_highBrightness (Mip0)
	//============================================
	m_material->SetValue(kPass_BrightFiltering, "g_BrightThreshold", m_brightThreshold);
	m_material->SetValue(kPass_BrightFiltering, "g_ThresholdKnee", m_thresholdKnee);
	KdShaderManager::GetInstance().m_blitShader.Draw(screenData.GetInputColorTex().get(), m_highBrightness.get(), m_material.get(), kPass_BrightFiltering);

	//============================================
	// 2. ダウンサンプリング (Downsample Chain)
	//============================================
	// Mip0(m_highBrightness) -> Mip1(m_rt[0][0])
	// Mip1 -> Mip2 ...
	
	for (int i = 0; i < m_actualBlurCount; i++)
	{
		KdRenderTexture* srcTex = nullptr;
		KdRenderTexture* dstTex = m_rt[i][0].get();

		if (i == 0)
		{
			srcTex = m_highBrightness.get();
		}
		else
		{
			srcTex = m_rt[i - 1][0].get();
		}

		// テクセルサイズ設定 (ソーステクスチャのサイズ)
		m_material->SetValue<KdVector3>(kPass_Downsample, "g_texelSize", { 1.0f / srcTex->GetWidth(), 1.0f / srcTex->GetHeight(), 0.0f });
		
		KdShaderManager::GetInstance().m_blitShader.Draw(srcTex, dstTex, m_material.get(), kPass_Downsample);
	}

	//============================================
	// 3. アップサンプリング & 合成 (Upsample Chain)
	//============================================
	// 小さいMipから大きいMipへ、ぼかしながら加算していく
	
	// 加算合成
	GRAPHICSDATA.m_bs_Add->SetToDevice();
	
	m_material->SetValue<float>(kPass_Upsample, "g_sampleScale", m_sampleScale);

	for (int i = m_actualBlurCount - 1; i > 0; i--)
	{
		KdRenderTexture* srcTex = m_rt[i][0].get();
		KdRenderTexture* dstTex = m_rt[i - 1][0].get(); // 1つ上のMipレベルに加算

		// テクセルサイズ設定 (ソーステクスチャのサイズ)
		m_material->SetValue<KdVector3>(kPass_Upsample, "g_texelSize", { 1.0f / srcTex->GetWidth(), 1.0f / srcTex->GetHeight(), 0.0f });

		KdShaderManager::GetInstance().m_blitShader.Draw(srcTex, dstTex, m_material.get(), kPass_Upsample);
	}
	
	// 最後: Mip0 (m_highBrightness) への加算は行わず、
	// Mip1 (m_rt[0][0]) を最終的なBloomテクスチャとして画面に加算する。
	// これにより、BrightPassの鋭い輝度がBloomに含まれるのを防ぎ、
	// より柔らかく広がりのあるBloom表現（Unity風）にする。

	//============================================
	// 4. 画面への合成
	//============================================
	
	KdRenderTexture* finalBloomTex = m_rt[0][0].get();

	if (m_DEBUG_ShowBlurOnly == false)
	{
		// 加算合成
		GRAPHICSDATA.m_bs_Add->SetToDevice();
		
		// 最終的なBloom結果 (finalBloomTex) を画面に加算
		// 強度を反映させるため、FinalApplyパスを使用
		m_material->SetValue<float>(kPass_FinalApply, "g_Intensity", m_bloomIntensity);
		KdShaderManager::GetInstance().m_blitShader.Draw(finalBloomTex, screenData.GetColorTex().get(), m_material.get(), kPass_FinalApply);
	}
	// デバッグ表示
	else
	{
		GRAPHICSDATA.m_bs_Copy->SetToDevice();
		
		// Bloom結果をそのまま表示
		m_material->SetValue<float>(kPass_FinalApply, "g_Intensity", m_bloomIntensity);
		KdShaderManager::GetInstance().m_blitShader.Draw(finalBloomTex, screenData.GetColorTex().get(), m_material.get(), kPass_FinalApply);
	}

	// 
	GRAPHICSDATA.m_bs_Copy->SetToDevice();

	// カラーバッファを入力用のバッファにコピー
	screenData.CopyColorTex();

	// サンプラーステートを元に戻す (s0: Anisotropic Wrap)
	GRAPHICSDATA.m_ss_Anisotropic_Wrap->SetToDevice(0);

	// 深度ステンシルステートを元に戻す (Zテスト・Z書き込み有効)
	GRAPHICSDATA.m_ds_ZEnable_ZWriteEnable->SetToDevice();
}

void PP_Bloom::Editor_ImGui()
{
	KdPostProcessBase::Editor_ImGui();

	ImGui::DragFloat(u8"高輝度抽出の閾値", &m_brightThreshold, 0.01f);
	ImGui::DragFloat(u8"Soft Knee", &m_thresholdKnee, 0.01f, 0.0f, 1.0f);
	ImGui::DragFloat(u8"サンプリング半径", &m_sampleScale, 0.01f);
	ImGui::DragFloat(u8"Bloom強度", &m_bloomIntensity, 0.01f);

	ImGui::Checkbox(u8"(デバッグ)ぼかしのみ表示", &m_DEBUG_ShowBlurOnly);
}
