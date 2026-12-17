#pragma once
#pragma once


#include "KdComponent.h"


// 指定したGameObjectを追従するコンポーネント

class KdTransformConstraint : public KdComponent
{
public:

	enum TrackingRule
	{
		All, // 移動、回転、拡縮全て追従
		PositionOnly, // 座標のみ
		RotationOnly, // 回転のみ
		ScaleOnly,    // 拡縮のみ
		LookAt,		  // そのオブジェクトにZ軸を向ける
	};

	virtual void Awake() override;
	virtual void Update() override;

	virtual void Editor_ImGui() override;

	// 保存・読み込み
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	void SetFollowTarget(const std::string& guid);
	
private:
	std::string m_followGameObjectGuid; // 追従するゲームオブジェクトのGuid
	std::shared_ptr<KdGameObject> m_followObject = nullptr; // 追従するGameObject

	TrackingRule m_trackingRule = All;

};
