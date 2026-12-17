#pragma once


#include "KdComponent.h"


// 指定したKdModelRendererのノードにTransformを追従させるコンポーネント

class KdNodeConstraint : public KdComponent
{
public:

	enum TrackingRule
	{
		All, // 移動、回転、拡縮全て追従
		PositionOnly, // 座標のみ
		RotationOnly, // 回転のみ
	};

	virtual void Awake() override;
	virtual void Update() override;

	virtual void Editor_ImGui() override {};

	// 保存・読み込み
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

private:
	KdGuid m_followGuid;
	std::string m_followNodeName = "";

	TrackingRule m_trackingRule = All;

};

/*指定したKdModelRendererのノードにTransformを追従させるコンポーネントを作りたくてKdNodeConstraintクラスを作成しました。
追従するKdModelRendererはGuidで、ノード名は文字列で覚えたいと思います。
それらが設定されていたら、Update関数でKdNodeConstraintがアタッチされているGameObjectのTransformを合わせてください。
*/