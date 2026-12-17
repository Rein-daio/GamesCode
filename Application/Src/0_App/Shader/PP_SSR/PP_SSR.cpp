#include "PP_SSR.h"
#include "1_Framework/KdFrameGovernor.h"

void PP_SSR::Initialize()
{
	m_shader = std::make_shared<KdShader>();
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_SSR", "PP_SSR.hlsl", 0, "SSR", "", "PS", "");
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_SSR", "PP_SSR.hlsl", 1, "Blur", "", "BlurPS", "");

	m_material = m_shader->CreateMaterial();

	m_rt = std::make_shared<KdRenderTexture>();
	m_rt->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R16G16B16A16_FLOAT, 1, nullptr, DXGI_FORMAT_UNKNOWN);
}

void PP_SSR::Execute(KdScreenData& screenData)
{
	if (!m_enable)return;

	// 画面全体で毎ピクセルレイマーチするため重い。フレーム時間が目標(60FPS)を割っている間は絞る
	//   level 0 : そのまま / level 1 : ステップ数を半分以下に / level 2 以上 : 描かない
	const int governorLevel = KdFrameGovernor::Level();
	if (governorLevel >= 2) return;
	const float maxSteps = (governorLevel >= 1) ? std::min(m_maxSteps, 24.0f) : m_maxSteps;

	// 繝代Λ繝｡繝ｼ繧ｿ繧ｻ繝・ヨ
	m_material->SetValue(0, "g_MaxSteps", maxSteps);
	m_material->SetValue(0, "g_StepSize", m_stepSize);
	m_material->SetValue(0, "g_Thickness", m_thickness);

	// 繝・け繧ｹ繝√Ε繧ｻ繝・ヨ
	m_material->SetTexture(0, "g_InputNormalTex", screenData.GetInputNormalTex());
	m_material->SetTexture(0, "g_InputDepthTex", screenData.GetDepthTex());
	m_material->SetTexture(0, "g_InputMetallicRoughnessTex", screenData.GetInputMetallicRoughnessTex());

	// 謠冗判 (SSR -> TempRT)
	// InputColor(t0) 縺ｯ KdBlitShader::Draw 縺ｧ繧ｻ繝・ヨ縺輔ｌ繧・
	m_rt->Clear(Math::Color(0, 0, 0, 0)); // 繧ｯ繝ｪ繧｢ (谿句ワ髦ｲ豁｢)
	KdShaderManager::GetInstance().m_blitShader.Draw(screenData.GetInputColorTex().get(), m_rt.get(), m_material.get(), 0);

	// RTV隗｣髯､ (繝上じ繝ｼ繝蛾亟豁｢)
	D3D.SetRenderTargets({}, nullptr);

	// 繝悶Λ繝ｼ & 蜷域・ (TempRT -> Screen)
	// TempRT(t0) 縺ｯ KdBlitShader::Draw 縺ｧ繧ｻ繝・ヨ縺輔ｌ繧・
	// SceneColor(t4) 繧偵そ繝・ヨ (Pass 1)
	m_material->SetTexture(1, 1, screenData.GetInputNormalTex());		// Normal (t1)
	m_material->SetTexture(1, 2, screenData.GetDepthTex());				// Depth (t2)
	m_material->SetTexture(1, 4, screenData.GetInputColorTex());		// SceneColor (t4)
	KdShaderManager::GetInstance().m_blitShader.Draw(m_rt.get(), screenData.GetColorTex().get(), m_material.get(), 1);

	// 繝・け繧ｹ繝√Ε隗｣髯､ (繝上じ繝ｼ繝蛾亟豁｢)
	D3D.SetTextureToPS(0, nullptr);
	D3D.SetTextureToPS(1, nullptr);
	D3D.SetTextureToPS(2, nullptr);
	D3D.SetTextureToPS(3, nullptr);
	D3D.SetTextureToPS(4, nullptr);

	D3D.SetTextureToVS(0, nullptr);
	D3D.SetTextureToVS(1, nullptr);
	D3D.SetTextureToVS(2, nullptr);
	D3D.SetTextureToVS(3, nullptr);

	D3D.SetTextureToGS(0, nullptr);
	D3D.SetTextureToGS(1, nullptr);
	D3D.SetTextureToGS(2, nullptr);
	D3D.SetTextureToGS(3, nullptr);

	D3D.SetTextureToGS(2, nullptr);
	D3D.SetTextureToGS(3, nullptr);

	// RTV隗｣髯､ (Copy譎ゅ・繝上じ繝ｼ繝蛾亟豁｢)
	D3D.SetRenderTargets({}, nullptr);

	// 繧ｫ繝ｩ繝ｼ繝舌ャ繝輔ぃ繧貞・蜉帷畑縺ｮ繝舌ャ繝輔ぃ縺ｫ繧ｳ繝斐・ (谺｡縺ｮ繝昴せ繝医・繝ｭ繧ｻ繧ｹ縺ｮ縺溘ａ)
	screenData.CopyColorTex();
}

void PP_SSR::Deserialize(const nlohmann::json& jsonObj)
{
	KdPostProcessBase::Deserialize(jsonObj);

	KdJsonUtility::GetValue(jsonObj, "MaxSteps", &m_maxSteps);
	KdJsonUtility::GetValue(jsonObj, "StepSize", &m_stepSize);
	KdJsonUtility::GetValue(jsonObj, "Thickness", &m_thickness);
}

void PP_SSR::Serialize(nlohmann::json& outJson) const
{
	KdPostProcessBase::Serialize(outJson);

	outJson["MaxSteps"] = m_maxSteps;
	outJson["StepSize"] = m_stepSize;
	outJson["Thickness"] = m_thickness;
}

void PP_SSR::Editor_ImGui()
{
	if (ImGui::TreeNode("SSR"))
	{
		KdPostProcessBase::Editor_ImGui();

		ImGui::DragFloat("MaxSteps", &m_maxSteps, 1.0f, 1.0f, 256.0f);
		ImGui::DragFloat("StepSize", &m_stepSize, 0.1f, 0.1f, 10.0f);
		ImGui::DragFloat("Thickness", &m_thickness, 0.01f, 0.01f, 5.0f);

		ImGui::TreePop();
	}
}
