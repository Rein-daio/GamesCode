#include "KdFramework.h"
#include "Combo.h"
#include "../Character/Player.h"
#include "Component/UI/KdTextComponent.h"

SetClassAssembly(Combo, "Component/Script/UI");

namespace
{
	constexpr int kMinComboToShow = 2; // この数以上のコンボでテキストを表示する
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Combo::Awake()
{
	KdComponent::Awake();
}

void Combo::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// コンボテキストオブジェクトの検索・取得
	auto textObject = scene->Find("Combo");
	if (textObject)
	{
		m_text = textObject->GetComponent<KdTextComponent>();
	}

	// プレイヤーの検索・キャッシュ
	auto playerObject = scene->Find("Player");
	if (playerObject)
	{
		m_player = playerObject->GetComponent<Player>();
	}
}

void Combo::Update()
{
	KdComponent::Update();

	auto text = m_text.lock();
	auto player = m_player.lock();
	if (!text || !player) return;

	const int comboCount = player->GetComboCount();

	// 表示に必要なコンボ数に満たないときはテキストをクリア（非表示）
	if (comboCount < kMinComboToShow)
	{
		text->SetText("");
		return;
	}

	text->SetText(std::to_string(comboCount) + " COMBO!");
}

void Combo::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Combo::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
}

void Combo::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
}

void Combo::PostDeserialize()
{
}

void Combo::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
}
