#include "PP_FXAA.h"

void PP_FXAA::Initialize()
{
	m_shader = std::make_shared<KdShader>();

	// FXAA
	m_shader->LoadShaderAndSetPass("Assets/Shader/PP_FXAA", "PP_FXAA.hlsl",
		0, "FXAA",
		"", "PS", "");

	// 繝槭ユ繝ｪ繧｢繝ｫ菴懈・
	m_material = m_shader->CreateMaterial();
}

void PP_FXAA::Execute(KdScreenData& screenData)
{
	if (m_enable == false)return;

	// 繧ｵ繝ｳ繝励Λ繝ｼ繧ｹ繝・・繝郁ｨｭ螳・(s0: Linear Clamp)
	GRAPHICSDATA.m_ss_Linear_Clamp->SetToDevice(0);

	// 豺ｱ蠎ｦ繧ｹ繝・Φ繧ｷ繝ｫ繧ｹ繝・・繝郁ｨｭ螳・(Z繝・せ繝医・Z譖ｸ縺崎ｾｼ縺ｿ辟｡蜉ｹ)
	GRAPHICSDATA.m_ds_ZDisable_ZWriteDisable->SetToDevice();

	// 繝代Λ繝｡繝ｼ繧ｿ險ｭ螳・
	m_material->SetValue<KdVector3>(0, "g_texelSize", { 1.0f / D3D.GetWidth(), 1.0f / D3D.GetHeight(), 0.0f });
	m_material->SetValue<float>(0, "g_fxaaQualitySubpix", m_fxaaQualitySubpix);
	m_material->SetValue<float>(0, "g_fxaaQualityEdgeThreshold", m_fxaaQualityEdgeThreshold);
	m_material->SetValue<float>(0, "g_fxaaQualityEdgeThresholdMin", m_fxaaQualityEdgeThresholdMin);

	// 謠冗判
	// BackBuffer(ColorTex) -> WorkBuffer -> BackBuffer 縺ｨ縺励◆縺・′縲・
	// 繝昴せ繝医・繝ｭ繧ｻ繧ｹ縺ｯ InputColorTex -> ColorTex 縺ｸ縺ｮ譖ｸ縺崎ｾｼ縺ｿ縺悟渕譛ｬ縲・
	// FXAA縺ｯ繧｢繝ｳ繝√お繧､繝ｪ繧｢繧ｹ縺ｪ縺ｮ縺ｧ縲∵怙邨ら噪縺ｪ謠冗判邨先棡縺ｫ蟇ｾ縺励※陦後≧縲・
	
	// 蜈･蜉・ screenData.GetInputColorTex()
	// 蜃ｺ蜉・ screenData.GetColorTex() (逕ｻ髱｢)
	
	KdShaderManager::GetInstance().m_blitShader.Draw(screenData.GetInputColorTex().get(), screenData.GetColorTex().get(), m_material.get());

	// 繧ｫ繝ｩ繝ｼ繝舌ャ繝輔ぃ繧貞・蜉帷畑縺ｮ繝舌ャ繝輔ぃ縺ｫ繧ｳ繝斐・ (谺｡縺ｮ繝昴せ繝医・繝ｭ繧ｻ繧ｹ縺ｮ縺溘ａ)
	screenData.CopyColorTex();

	// 繧ｹ繝・・繝亥ｾｩ蟶ｰ
	GRAPHICSDATA.m_ss_Anisotropic_Wrap->SetToDevice(0);
	GRAPHICSDATA.m_ds_ZEnable_ZWriteEnable->SetToDevice();
}

void PP_FXAA::Editor_ImGui()
{
	KdPostProcessBase::Editor_ImGui();

	ImGui::DragFloat("Subpix", &m_fxaaQualitySubpix, 0.01f, 0.0f, 1.0f);
	ImGui::DragFloat("EdgeThreshold", &m_fxaaQualityEdgeThreshold, 0.001f, 0.0f, 1.0f);
	ImGui::DragFloat("EdgeThresholdMin", &m_fxaaQualityEdgeThresholdMin, 0.001f, 0.0f, 1.0f);
}

