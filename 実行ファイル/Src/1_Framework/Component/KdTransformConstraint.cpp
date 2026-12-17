#include "KdTransformConstraint.h"

#include "KdFramework.h"
#include "KdTransformComponent.h"
#include "imgui/imgui.h"

#include "../KdGameObject.h"

SetClassAssembly(KdTransformConstraint, "Component");

void KdTransformConstraint::Awake()
{
	// このコンポーネントがアタッチされたGameObjectは自身の親子関係を無視する
	GetGameObject()->GetTransform()->SetIgnoreParent(true);
}

void KdTransformConstraint::Update()
{
	// 追従対象がいない場合は検索を試みる
	if (m_followObject == nullptr && !m_followGameObjectGuid.empty())
	{
		auto& collectedObjects = KdFramework::GetInstance().GetScene()->GetCollectedObjects();
		for (auto obj : collectedObjects)
		{
			if (obj->GetGuid().ToString() == m_followGameObjectGuid)
			{
				m_followObject = obj->ToSharedPtr(obj);
				break;
			}
		}
	}

	// 対象がいない場合は何もしない
	if (m_followObject == nullptr) return;

	auto targetTrans = m_followObject->GetTransform();
	auto myTrans = GetGameObject()->GetTransform();

	switch (m_trackingRule)
	{
	case All:
		myTrans->SetWorldMatrix(targetTrans->GetWorldMatrix());
		break;

	case PositionOnly:
		myTrans->SetPosition(targetTrans->GetPosition());
		break;

	case RotationOnly:
		myTrans->SetRotation(targetTrans->GetRotation());
		break;

	case ScaleOnly:
	{
		// 親を無視しているため、ローカル拡大 = ワールド拡大として扱う
		// 対象のワールド行列から拡大抽出
		KdVector3 targetScale = targetTrans->GetWorldMatrix().Scale();
		myTrans->SetLocalScale(targetScale);
	}
		break;

	case LookAt:
	{
		KdVector3 targetPos = targetTrans->GetPosition();
		KdVector3 myPos = myTrans->GetPosition();
		// 距離がほぼゼロならLookAtできないので回避
		if (KdVector3::DistanceSquared(targetPos, myPos) > FLT_EPSILON)
		{
			myTrans->LookAt(targetPos);
		}
	}
		break;
	}
}

void KdTransformConstraint::SetFollowTarget(const std::string& guid)
{
	m_followGameObjectGuid = guid;
	m_followObject = nullptr; // GUID指定時はポインタをクリアして再検索させる
}

void KdTransformConstraint::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	// GUID入力
	if (ImGui::InputText(u8"追従対象Guid", &m_followGameObjectGuid))
	{
		m_followObject = nullptr; // 文字列が変わったらポインタをクリア
	}

	if (ImGui::Button(u8"クリップボードからGuidを貼り付け"))
	{
		m_followGameObjectGuid = ImGui::GetClipboardText();
		m_followObject = nullptr;
	}

	// 追従ルール
	const char* items[] = { "All", "PositionOnly", "RotationOnly", "ScaleOnly", "LookAt" };
	int currentItem = (int)m_trackingRule;
	if (ImGui::Combo(u8"追従ルール", &currentItem, items, IM_ARRAYSIZE(items)))
	{
		m_trackingRule = (TrackingRule)currentItem;
	}

	// 状態表示
	if (m_followObject)
	{
		ImGui::TextColored(ImVec4(0, 1, 0, 1), u8"追従中: %s", m_followObject->GetName().c_str());
	}
	else if (!m_followGameObjectGuid.empty())
	{
		ImGui::TextColored(ImVec4(1, 0, 0, 1), u8"対象が見つかりません");
	}
}

void KdTransformConstraint::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	KdJsonUtility::GetValue(jsonData, "FollowGuid", &m_followGameObjectGuid);
	
	int rule = (int)m_trackingRule;
	KdJsonUtility::GetValue(jsonData, "TrackingRule", &rule);
	m_trackingRule = (TrackingRule)rule;
}

void KdTransformConstraint::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["FollowGuid"] = m_followGameObjectGuid;
	outJson["TrackingRule"] = (int)m_trackingRule;
}
