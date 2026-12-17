#pragma once

#include "KdFramework.h"

class PP_Bloom : public KdPostProcessBase
{
public:

	virtual std::string GetName() const override { return "Bloom"; }

	virtual Timings GetTiming() override { return Timings::AfterTransparent; }
	virtual int32_t GetPriority() override { return 0; }

	void Initialize() override;

	virtual void Execute(KdScreenData& screenData) override;

	//===============================
	// 
	// Serialize / Deserialize
	// 
	//===============================
	// JSONデータから、クラスの内容を設定
	void Deserialize(const nlohmann::json& jsonObj) override
	{
		KdPostProcessBase::Deserialize(jsonObj);

		KdJsonUtility::GetValue(jsonObj, "m_brightThreshold", &m_brightThreshold);
		KdJsonUtility::GetValue(jsonObj, "m_thresholdKnee", &m_thresholdKnee);
		KdJsonUtility::GetValue(jsonObj, "m_sampleScale", &m_sampleScale);
		KdJsonUtility::GetValue(jsonObj, "m_bloomIntensity", &m_bloomIntensity);
	}

	// このクラスの内容をJSONデータ化する
	void Serialize(nlohmann::json& outJson) const override
	{
		KdPostProcessBase::Serialize(outJson);

		outJson["m_brightThreshold"] = m_brightThreshold;
		outJson["m_thresholdKnee"] = m_thresholdKnee;
		outJson["m_sampleScale"] = m_sampleScale;
		outJson["m_bloomIntensity"] = m_bloomIntensity;
	}


	// ImGui
	virtual void Editor_ImGui() override;

private:

	static const int kMaxBlurCount = 16;
	int m_actualBlurCount = 0;

	// 設定
	float m_brightThreshold = 0.9f;
	float m_thresholdKnee = 0.5f; // Soft Knee (0.0~1.0)
	float m_sampleScale = 1.0f; // サンプリング半径
	float m_bloomIntensity = 1.0f; // Bloom強度

	// デバッグ用
	bool m_DEBUG_ShowBlurOnly = false;

	// 
	std::shared_ptr<KdShader>			m_shader;

	std::shared_ptr<KdMaterial>			m_material;

	// 作業用テクスチャ
	std::shared_ptr<KdRenderTexture>	m_highBrightness;
	std::shared_ptr<KdRenderTexture>	m_rt[kMaxBlurCount][2];
};
