#pragma once

#include "KdFramework.h"

class PP_FXAA : public KdPostProcessBase
{
public:

	virtual std::string GetName() const override { return "FXAA"; }

	virtual Timings GetTiming() override { return Timings::AfterTransparent; }
	virtual int32_t GetPriority() override { return 100; } // 譛蠕後↓螳溯｡後＠縺溘＞縺ｮ縺ｧ蜆ｪ蜈亥ｺｦ鬮倥ａ

	void Initialize() override;

	virtual void Execute(KdScreenData& screenData) override;

	//===============================
	// 
	// Serialize / Deserialize
	// 
	//===============================
	// JSON繝・・繧ｿ縺九ｉ縲√け繝ｩ繧ｹ縺ｮ蜀・ｮｹ繧定ｨｭ螳・
	void Deserialize(const nlohmann::json& jsonObj) override
	{
		KdPostProcessBase::Deserialize(jsonObj);

		KdJsonUtility::GetValue(jsonObj, "QualitySubpix", &m_fxaaQualitySubpix);
		KdJsonUtility::GetValue(jsonObj, "QualityEdgeThreshold", &m_fxaaQualityEdgeThreshold);
		KdJsonUtility::GetValue(jsonObj, "QualityEdgeThresholdMin", &m_fxaaQualityEdgeThresholdMin);
	}

	// 縺薙・繧ｯ繝ｩ繧ｹ縺ｮ蜀・ｮｹ繧谷SON繝・・繧ｿ蛹悶☆繧・
	void Serialize(nlohmann::json& outJson) const override
	{
		KdPostProcessBase::Serialize(outJson);

		outJson["QualitySubpix"] = m_fxaaQualitySubpix;
		outJson["QualityEdgeThreshold"] = m_fxaaQualityEdgeThreshold;
		outJson["QualityEdgeThresholdMin"] = m_fxaaQualityEdgeThresholdMin;
	}


	// ImGui
	virtual void Editor_ImGui() override;

private:

	std::shared_ptr<KdShader>			m_shader;
	std::shared_ptr<KdMaterial>			m_material;

	// 繝代Λ繝｡繝ｼ繧ｿ
	float m_fxaaQualitySubpix = 0.75f;
	float m_fxaaQualityEdgeThreshold = 0.166f;
	float m_fxaaQualityEdgeThresholdMin = 0.0833f;

};
