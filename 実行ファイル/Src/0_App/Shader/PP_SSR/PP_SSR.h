#pragma once

#include "KdFramework.h"

class PP_SSR : public KdPostProcessBase
{
public:

	std::string GetName() const override { return "SSR"; }

	Timings GetTiming() override { return Timings::AfterOpaque; }
	int32_t GetPriority() override { return 100; }

	void Initialize() override;
	void Execute(KdScreenData& screenData) override;

	//===============================
	// 
	// Serialize / Deserialize
	// 
	//===============================
	// JSON繝・・繧ｿ縺九ｉ縲√け繝ｩ繧ｹ縺ｮ蜀・ｮｹ繧定ｨｭ螳・
	void Deserialize(const nlohmann::json& jsonObj) override;
	// 縺薙・繧ｯ繝ｩ繧ｹ縺ｮ蜀・ｮｹ繧谷SON繝・・繧ｿ蛹悶☆繧・
	void Serialize(nlohmann::json& outJson) const override;

	// ImGui
	void Editor_ImGui() override;

private:

	// 繧ｷ繧ｧ繝ｼ繝繝ｼ
	std::shared_ptr<KdShader> m_shader;
	std::shared_ptr<KdMaterial> m_material;

	// 繝代Λ繝｡繝ｼ繧ｿ
	float m_maxSteps = 64.0f;
	float m_stepSize = 0.5f;
	float m_thickness = 0.5f;
	
	// 菴懈･ｭ逕ｨ繝・け繧ｹ繝√Ε
	std::shared_ptr<KdRenderTexture> m_rt;

};
