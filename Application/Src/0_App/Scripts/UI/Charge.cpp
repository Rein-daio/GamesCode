#include "KdFramework.h"
#include "Charge.h"
#include "../Character/Player.h"

SetClassAssembly(Charge, "Component/Script/UI");

//=========================================================
// ライフサイクルイベント
//=========================================================
void Charge::Awake()
{
	KdComponent::Awake();
}

void Charge::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// シーンからPlayerを検索してキャッシュ
	auto playerObject = scene->Find("Player");
	if (playerObject)
	{
		m_player = playerObject->GetComponent<Player>();
	}

	// ゲージフレームの初期スケールXを取得（未設定時はデフォルト値）
	auto frameObject = m_gaugeFrame.GetGameObject();
	if (frameObject)
	{
		if (auto frameTransform = frameObject->GetTransform())
		{
			m_baseScaleX = frameTransform->GetScale().x;
		}
	}
}

void Charge::Update()
{
	KdComponent::Update();

	auto player = m_player.lock();
	if (!player) return;

	auto frameObject = m_gaugeFrame.GetGameObject();
	if (!frameObject) return;

	auto frameTransform = frameObject->GetTransform();
	if (!frameTransform) return;

	// エネルギー比率（0.0〜1.0）に基づいてXスケールを伸縮
	const float energyRatio = player->GetEnergyRatio();
	KdVector3 scale = frameTransform->GetScale();
	scale.x = std::clamp(m_baseScaleX * energyRatio, 0.0f, m_baseScaleX);

	frameTransform->SetScale(scale);
}

void Charge::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Charge::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_gaugeFrame.Editor_ImGui(u8"ゲージフレーム");
	ImGui::DragFloat(u8"基本スケールX", &m_baseScaleX, 0.1f, 0.1f, 100.0f);
}

void Charge::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_gaugeFrame.Deserialize("GaugeFrame", jsonData);
	KdJsonUtility::GetValue(jsonData, "BaseScaleX", &m_baseScaleX);
}

void Charge::PostDeserialize()
{
	m_gaugeFrame.Link();
}

void Charge::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_gaugeFrame.Serialize("GaugeFrame", outJson);
	outJson["BaseScaleX"] = m_baseScaleX;
}
