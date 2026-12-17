#pragma once

#include "KdComponent.h"

#include "Math/KdMath.h"

class KdScreenData;

//=========================================================
// 
//=========================================================
class KdCameraComponent : public KdComponent
{
public:
	enum class CameraType
	{
		Perspective,
		UI
	};
	void SetCameraType(CameraType type) { m_type = type; }
	CameraType GetCameraType() const { return m_type; }
	// 
	std::shared_ptr<KdScreenData> GetScreenData() { return m_screenData; }

	KdCameraComponent();

	virtual void Update() override;

	virtual void Draw() {}

	void WriteCameraCBuffer();

	void SetDebugDisplay(bool enable) { m_debugDisplay = enable; }
	bool GetDebugDisplay() const { return m_debugDisplay; }

	KdMatrix GetCameraMatrix() const;
	KdMatrix GetUIMatrix() const;

	KdMatrix GetProjMatrix() const;
	
	DirectX::BoundingFrustum GetFrustum() const;


	//===============================
	// Serialize / Deserialize
	//===============================
	// JSONデータから、クラスの内容を設定
	virtual void Deserialize(const nlohmann::json& jsonObj) override
	{
		KdComponent::Deserialize(jsonObj);

		KdJsonUtility::GetValue(jsonObj, "FOV", &m_proj_FOV);
		KdJsonUtility::GetArray(jsonObj, "FearAndFar", &m_proj_NearAndFar.x, 2);
		KdJsonUtility::GetValue(jsonObj, "DebugDisplay", &m_debugDisplay);

		
		
	}

	// このクラスの内容をJSONデータ化する
	virtual void Serialize(nlohmann::json& outJson) const override
	{
		KdComponent::Serialize(outJson);

		outJson["FOV"] = m_proj_FOV;
		outJson["FearAndFar"] = KdJsonUtility::CreateArray(&m_proj_NearAndFar.x, 2);
		outJson["DebugDisplay"] = m_debugDisplay;

		
	}

	virtual void Editor_ImGui() override;
	float GetFOV() const { return m_proj_FOV; }

	bool WorldToScreen(const KdVector3& worldPos, KdVector2& outScreen) const;
	KdMatrix GetUIProjMatrix() const;
	

	KdMatrix GetUIViewMatrix() const;
	


private:

	// 射影行列用データ
	float			m_proj_FOV = 60;						// 視野角
	KdVector2		m_proj_NearAndFar = { 0.01f, 5000 };	// 最近接距離と最遠方距離


	// 描画先画面
	std::shared_ptr<KdScreenData> m_screenData;

	bool m_debugDisplay = false;

	CameraType m_type = CameraType::Perspective;
};
