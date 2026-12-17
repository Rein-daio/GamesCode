#include "KdScreenData.h"
#include "KdFramework.h"

#include <DirectXCollision.h>
#include "KdRenderCull.h"
#include "KdFrameGovernor.h"

int g_culledNodeCount;

void KdScreenData::Initialize()
{
	// 各レンダーテクスチャの作成
	m_color = std::make_shared<KdRenderTexture>();
	m_color->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R16G16B16A16_FLOAT, 1, nullptr, DXGI_FORMAT_R24G8_TYPELESS);

	m_normal = std::make_shared<KdRenderTexture>();
	m_normal->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R8G8B8A8_UNORM, 1, nullptr, DXGI_FORMAT_UNKNOWN);

	m_inputColor = std::make_shared<KdRenderTexture>();
	m_inputColor->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R16G16B16A16_FLOAT, 1, nullptr, DXGI_FORMAT_R24G8_TYPELESS);

	m_inputNormal = std::make_shared<KdRenderTexture>();
	m_inputNormal->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R8G8B8A8_UNORM, 1, nullptr, DXGI_FORMAT_UNKNOWN);

	m_metallicRoughness = std::make_shared<KdRenderTexture>();
	m_metallicRoughness->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R8G8B8A8_UNORM, 1, nullptr, DXGI_FORMAT_UNKNOWN);

	m_inputMetallicRoughness = std::make_shared<KdRenderTexture>();
	m_inputMetallicRoughness->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R8G8B8A8_UNORM, 1, nullptr, DXGI_FORMAT_UNKNOWN);

	m_dirLightShadowMap = std::make_shared<KdRenderTexture>();
	m_dirLightShadowMap->CreateRenderTexture(2048, 2048, DXGI_FORMAT_R32_FLOAT, 3, nullptr, DXGI_FORMAT_R32_TYPELESS);
}

void KdScreenData::Resize(int w, int h)
{
	Release();
	Initialize();
}

void KdScreenData::Release()
{
	m_color = nullptr;
	m_normal = nullptr;
	m_inputColor = nullptr;
	m_inputNormal = nullptr;
	m_metallicRoughness = nullptr;
	m_inputMetallicRoughness = nullptr;
	m_dirLightShadowMap = nullptr;
}

void KdScreenData::Rendering(const std::vector<KdGameObject*>& gameObjects, const std::shared_ptr<KdRenderTexture>& outputTex)
{
	// 解像度が変わっていたらリサイズ
	if (m_color->GetWidth() != D3D.GetWidth() || m_color->GetHeight() != D3D.GetHeight())
	{
		Resize((int)D3D.GetWidth(), (int)D3D.GetHeight());
	}

	KdRenderSettings& renderSettings = KdRenderSettings::GetInstance();

	// 作業データのクリア
	g_culledNodeCount = 0;
	KdRenderCull::Disable();
	ResetTempData();

	//+++++++++++++++++++++++++++
	// 
	// 描画 前 処理
	// 
	//+++++++++++++++++++++++++++
	for (auto&& gameObj : gameObjects)
	{
		for (auto&& comp : gameObj->GetComponentList())
		{
			comp->PreDraw();
		}
	}


	//+++++++++++++++++++++++++++
	// ライト情報更新
	//+++++++++++++++++++++++++++

	// ライト情報をリセットする
	GRAPHICSDATA.m_cbLight->EditCB().Reset();

	// 環境光
	GRAPHICSDATA.m_cbLight->EditCB().AmbientLight = renderSettings.m_ambientColor;

	// 距離フォグ
	GRAPHICSDATA.m_cbLight->EditCB().DistanceFogColor = renderSettings.m_distanceFogColor;
	GRAPHICSDATA.m_cbLight->EditCB().DistanceFogDensity = renderSettings.m_distanceFogDensity;

	// 影が有効な平行光の記憶用
	KdLightComponent* shadowCasterDirLight = nullptr;

	for (KdLightComponent* light : KdFramework::GetInstance().m_renderingData.m_lights)
	{
		// 平行光の場合
		if (shadowCasterDirLight == nullptr &&
			light->GetCastShadow() &&
			light->GetLightType() == KdLightComponent::LightTypes::Directional)
		{
			shadowCasterDirLight = light;
		}

		// ライトの情報を、定数バッファに書き込む
		light->WriteLightDataToCBuffer();
	}

	// IBLテクスチャセット
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::IBL, renderSettings.m_IBLTex.get());

	//+++++++++++++++++++++++++++
	// 
	// 平行光 シャドウマップ作成描画
	// 
	//+++++++++++++++++++++++++++
	if (shadowCasterDirLight != nullptr)
	{
		GRAPHICSDATA.m_ds_ZEnable_ZWriteEnable->SetToDevice();
		GRAPHICSDATA.m_bs_Copy->SetToDevice();
		GRAPHICSDATA.m_rs_CullBack->SetToDevice();

		// シャドウマップの分割距離設定
		GRAPHICSDATA.m_cbLight->EditCB().DL_CascadeSplits[0] = m_csmSplits[1];
		GRAPHICSDATA.m_cbLight->EditCB().DL_CascadeSplits[1] = m_csmSplits[2];
		GRAPHICSDATA.m_cbLight->EditCB().DL_CascadeSplits[2] = m_csmSplits[3];
		GRAPHICSDATA.m_cbLight->EditCB().DL_CascadeSplits[3] = m_csmSplits[3];

		// カメラのプロジェクション行列取得
		KdMatrix mCamProj = m_camera->GetProjMatrix();
		// カメラのビュー行列取得 (カメラ行列の逆行列)
		KdMatrix mCamView = m_camera->GetCameraMatrix().Invert();

		for (int i = 0; i < m_csmCount; ++i)
		{
			// ※簡易的に、カメラの視錐台を分割して、そのバウンディングボックスを囲む正投影行列を作成する

			// 投影行列から視錐台クラスを作成
			DirectX::BoundingFrustum frustum(mCamProj);
			frustum.Near = m_csmSplits[i];
			frustum.Far = m_csmSplits[i + 1];

			// 視錐台をワールド座標へ変換
			KdMatrix mCamInvView = mCamView.Invert();
			frustum.Transform(frustum, mCamInvView);

			// コーナー座標取得
			KdVector3 corners[8];
			frustum.GetCorners(corners);

			// コーナー座標の中心を算出
			KdVector3 center = { 0,0,0 };
			for (const auto& c : corners)center += c;
			center /= 8.0f;

			// ライトの回転行列
			KdMatrix mLightRot = shadowCasterDirLight->GetGameObject()->GetTransform()->GetWorldMatrix();
			// 平行移動成分を削除(回転のみにする)
			mLightRot.Translation({ 0,0,0 });

			// ライトのビュー行列 (中心からライトの逆方向へ離した位置から見る)
			KdVector3 lightDir = mLightRot.Backward();
			lightDir.Normalize();
			KdVector3 lightPos = center - lightDir * 2000.0f; // 影を落とす物体を網羅するため、かなり離す
			KdMatrix mLightView = DirectX::XMMatrixLookAtLH(lightPos, center, { 0,1,0 });

			// ライトビュー空間でのバウンディングボックスを算出
			KdVector3 minPos = { FLT_MAX, FLT_MAX, FLT_MAX };
			KdVector3 maxPos = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

			for (const auto& c : corners)
			{
				// ライトビュー空間へ変換
				KdVector3 v = c;
				DirectX::XMStoreFloat3(&v, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&v), mLightView));

				minPos.x = std::min(minPos.x, v.x);
				minPos.y = std::min(minPos.y, v.y);
				minPos.z = std::min(minPos.z, v.z);

				maxPos.x = std::max(maxPos.x, v.x);
				maxPos.y = std::max(maxPos.y, v.y);
				maxPos.z = std::max(maxPos.z, v.z);
			}

			// 正投影行列作成
			// ※少し余裕を持たせる
			float margin = 10.0f;
			KdMatrix mLightProj = DirectX::XMMatrixOrthographicOffCenterLH(
				minPos.x - margin, maxPos.x + margin,
				minPos.y - margin, maxPos.y + margin,
				0, maxPos.z + margin // NearZはライト位置(0)から、FarZは視錐台の奥まで
			);

			// 行列合成
			KdMatrix mLightVP = mLightView * mLightProj;

			// このカスケードの描画範囲（ライト空間の箱）。範囲外のノードは Draw 側で描かない
			KdRenderCull::SetBox(mLightView,
				KdVector3(minPos.x - margin, minPos.y - margin, -margin),
				KdVector3(maxPos.x + margin, maxPos.y + margin, maxPos.z + margin));

			// 定数バッファにセット
			GRAPHICSDATA.m_cbLight->EditCB().DL_mLightVP[i] = mLightVP;

			//---------------------------------------------------------
			// 描画
			//---------------------------------------------------------

			// ライトをカメラとして描画するため、カメラにライトの行列を書き込む
			// ※ShadowCasterシェーダーは、カメラの行列(VP)を使って座標変換するため
			GRAPHICSDATA.m_cbPerCamera->EditCB().SetDatas(mLightView.Invert(), mLightProj);
			GRAPHICSDATA.m_cbPerCamera->WriteWorkData();

			// 描画先テクスチャセット (配列のi番目)
			// ※KdDirect3D::SetRenderTargetsはKdTextureを受け取る仕様のため、
			//   生のRTV/DSVを渡す場合は直接Contextのメソッドを使用する
			ID3D11RenderTargetView* rtv = m_dirLightShadowMap->GetRTViewArray()[i].Get();
			ID3D11DepthStencilView* dsv = m_dirLightShadowMap->GetDepth()->GetDSViewArray()[i].Get();
			D3D.GetDevContext()->OMSetRenderTargets(1, &rtv, dsv);

			// ビューポート設定
			D3D.SetViewportFromRTV(rtv);

			// Zバッファクリア
			// ※配列の特定スライスのみクリアする機能はないため、ClearDepthStencilViewを直接呼ぶ
			D3D.GetDevContext()->ClearDepthStencilView(m_dirLightShadowMap->GetDepth()->GetDSViewArray()[i].Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

			// 全オブジェクト描画
			// ※負荷が高いときは遠いカスケードを描かない（そこは影なしになる。深度は上でクリア済み）
			if (i < KdFrameGovernor::ShadowCascadesToDraw(m_csmCount))
			{
				for (auto&& comp : m_drawList)
				{
					comp->Draw(true, KdShader::PassTags::ShadowCaster);
				}
			}
		}

		// シャドウマップの情報をセット
		GRAPHICSDATA.m_cbLight->EditCB().DL_ShadowPower = 1.0f;
		GRAPHICSDATA.m_cbLight->WriteWorkData();

		// Zバッファを、入力テクスチャとしてセット (配列全体)
		D3D.SetRenderTargets({}, nullptr);
		D3D.SetTextureToPS(KdGraphicsData::TextureSlots::DirLightShadowMap, m_dirLightShadowMap->GetDepth().get());
	}

	//+++++++++++++++++++++++++++
	// 
	// 不透明物 描画処理
	// 
	//+++++++++++++++++++++++++++

	// カメラの行列をメインカメラに戻す
	// ※ShadowCaster描画でライトの行列に書き換えているため
	KdRenderCull::Disable();
	if (m_camera)
	{
		m_camera->WriteCameraCBuffer();

		// カメラの視錐台の外にあるノードは描かない（不透明・半透明パス）
		KdRenderCull::SetFrustum(m_camera->GetCameraMatrix().Invert(), m_camera->GetProjMatrix());
	}

	GRAPHICSDATA.m_ds_ZEnable_ZWriteEnable->SetToDevice();
	GRAPHICSDATA.m_bs_Copy->SetToDevice();
	GRAPHICSDATA.m_rs_CullBack->SetToDevice();

	// 描画先テクスチャセット
	D3D.SetRenderTargets(
		{
			m_color.get(),				// RT0：カラーバッファ
			m_normal.get(),				// RT1：法線マップ
			m_metallicRoughness.get()	// RT2：メタリック・ラフネス
		},
		m_color->GetDepth().get());		// Zバッファ

	// RTとZバッファをクリア
	m_color->Clear({ 0.3f, 0.3f, 1.0f, 1.0f });
	m_normal->Clear({ 0.0f, 0.0f, 0.0f, 1.0f });
	m_metallicRoughness->Clear({ 0.0f, 0.0f, 1.0f, 1.0f }); // 青成分(Metallic)0, 緑成分(Roughness)1.0 (全反射なし、完全粗)

	// 描画
	for (auto&& comp : m_drawList)
	{
		comp->Draw(true, KdShader::PassTags::Forward);
	}

	// 各バッファの内容をコピーする
	CopyColorTex();
	CopyNormalTex();
	CopyMetallicRoughnessTex();
//	m_color->CopyTo(*m_inputColor);
//	m_normal->CopyTo(*m_inputNormal);

	// 各バッファのコピーを、入力テクスチャとしてセット
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Color, m_inputColor.get());
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Normal, m_inputNormal.get());
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::MetallicRoughness, m_inputMetallicRoughness.get());
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Depth, m_inputColor->GetDepth().get());

	//<><><><><><><><><><><><><>
	// Post Process
	//<><><><><><><><><><><><><>

	GRAPHICSDATA.m_ds_ZDisable_ZWriteDisable->SetToDevice();
	GRAPHICSDATA.m_bs_Copy->SetToDevice();

	for (auto&& pp : KdRenderSettings::GetInstance().m_postProcesses)
	{
		if (pp->GetTiming() == KdPostProcessBase::Timings::AfterOpaque)
		{
			pp->Execute(*this);
		}
	}

	//+++++++++++++++++++++++++++
	// 
	// 半透明物 描画処理
	// 
	//+++++++++++++++++++++++++++

	GRAPHICSDATA.m_ds_ZEnable_ZWriteDisable->SetToDevice();
	GRAPHICSDATA.m_bs_Alpha->SetToDevice();

	// 半透明描画用に、メインのレンダーターゲット群を再度セットする
	// ※PostProcess等でRTが外れているか上書きされているため、必ず再セットが必要
	D3D.SetRenderTargets(
		{
			m_color.get(),				// RT0：カラーバッファ
			m_normal.get(),				// RT1：法線マップ
			m_metallicRoughness.get()	// RT2：メタリック・ラフネス
		},
		m_color->GetDepth().get());		// Zバッファ

	// 描画
	for (auto&& comp : m_drawList)
	{
		comp->Draw(false, KdShader::PassTags::Forward);
	}

	// デバッグ描画
	KdDebugDrawer::GetInstance().Draw();

	// 各バッファのコピーを作成
	m_color->CopyTo(*m_inputColor);
	m_normal->CopyTo(*m_inputNormal);
	m_metallicRoughness->CopyTo(*m_inputMetallicRoughness);

	// 各バッファのコピーを、入力テクスチャとしてセット
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Color, m_inputColor.get());
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Normal, m_inputNormal.get());
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::MetallicRoughness, m_inputMetallicRoughness.get());
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Depth, m_inputColor->GetDepth().get());

	//<><><><><><><><><><><><><>
	// Post Process
	//<><><><><><><><><><><><><>

	GRAPHICSDATA.m_ds_ZDisable_ZWriteDisable->SetToDevice();
	GRAPHICSDATA.m_bs_Copy->SetToDevice();

	for (auto&& pp : KdRenderSettings::GetInstance().m_postProcesses)
	{
		if (pp->GetTiming() == KdPostProcessBase::Timings::AfterTransparent)
		{
			pp->Execute(*this);
		}
	}


	KdRenderCull::Disable(); // 以降（2D・出力）はカリングしない

	// 2D(Sprite)描画
	// 描画先を再度カラーバッファへ戻す（ポストプロセスで外れている可能性があるため）
	D3D.SetRenderTargets({ m_color.get() }, nullptr);

	// ステートと定数バッファの設定
	GRAPHICSDATA.m_rs_CullNone->SetToDevice();               // カリング無効
	GRAPHICSDATA.m_ds_ZDisable_ZWriteDisable->SetToDevice(); // Zバッファ無効
	GRAPHICSDATA.m_bs_Alpha->SetToDevice();                  // 半透明は通常合成
	
	// UI用定数バッファ（正投影行列や画面解像度）をシェーダーにセット
	GRAPHICSDATA.m_cbPerUI->SetVS(KdGraphicsData::ConstantBufferSlots::PerUI);
	GRAPHICSDATA.m_cbPerUI->SetPS(KdGraphicsData::ConstantBufferSlots::PerUI);

	for (auto&& comp : m_drawList)
	{
		comp->Draw(false, KdShader::PassTags::Sprite);
	}


	//+++++++++++++++++++++++++++
	// 
	// 出力
	// 
	//+++++++++++++++++++++++++++
	if (outputTex != nullptr)
	{
		// 半透明バッファをバックバッファへコピー(描画)
		KdShaderManager::GetInstance().m_blitShader.Draw(m_color.get(), outputTex.get());
	}


	// 入力テクスチャの解除
	D3D.SetTextureToVS(0, nullptr);
	D3D.SetTextureToPS(0, nullptr);
	D3D.SetTextureToGS(0, nullptr);

	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Color, nullptr);
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::Depth, nullptr);
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::MetallicRoughness, nullptr);
	D3D.SetTextureToPS(KdGraphicsData::TextureSlots::DirLightShadowMap, nullptr);
	


}



