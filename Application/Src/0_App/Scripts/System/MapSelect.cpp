#include "KdFramework.h"
#include "MapSelect.h"
#include "0_App/Scripts/UI/Button.h"
#include "0_App/Scripts/System/GameScene.h"
#include "0_App/Scripts/System/StageScoreRate.h"
#include "KdGameSettings.h"
#include "Component/UI/KdTextComponent.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

SetClassAssembly(MapSelect, "Component/Script/UI");

//=========================================================
// ライフサイクルイベント
//=========================================================
void MapSelect::Start()
{
	KdComponent::Start();

	// 前回の選択（リザルトからタイトルへ戻った時など）を復元。未選択は最初のマップ（Map 1）
	const int selected = GameScene::GetSelectedMapIndex();
	if (selected == GameScene::kMapNotSelected) m_index = 0;
	else if (selected < 0)                      m_index = RandomIndex();                       // -1 = Random
	else                                        m_index = std::clamp(selected, 0, std::max(RandomIndex() - 1, 0));

	m_lastWheel = KdInput::GetInstance().GetMouseState().scrollWheelValue;
	m_wheelAccum = 0;
	m_wheelCooldown = 0.0f;
	Apply();
}

void MapSelect::Update()
{
	KdComponent::Update();

	auto& input = KdInput::GetInstance();

	// ホイールは累積値なので、前回との差を使う（エディタモード中も基準は更新しておく）
	const int wheel = input.GetMouseState().scrollWheelValue;
	const int wheelDelta = wheel - m_lastWheel;
	m_lastWheel = wheel;

	if (m_wheelCooldown > 0.0f) m_wheelCooldown -= KdTime::GetInstance().GetDeltaTime();

	if (KdEditorData::GetInstance().m_editorMode) return;

	int dir = 0;

	// ◀▶ボタン（決定演出の点滅を待たず、クリックした瞬間に反応する）
	if (auto left = m_leftButton.GetComponent())
	{
		if (left->ConsumeClick()) dir = -1;
	}
	if (auto right = m_rightButton.GetComponent())
	{
		if (right->ConsumeClick()) dir = 1;
	}

	// ホイール（奥へ回す=前、手前へ回す=次）。1ノッチごとに1つ、連続して回してもクールダウン中は動かさない
	if (m_wheelCooldown > 0.0f)
	{
		m_wheelAccum = 0; // クールダウン中の回転は捨てる（溜めて後から動かない）
	}
	else
	{
		// 逆方向に回した時は、溜まっていた量を捨てて向きを切り替える
		if ((wheelDelta > 0 && m_wheelAccum < 0) || (wheelDelta < 0 && m_wheelAccum > 0)) m_wheelAccum = 0;
		m_wheelAccum += wheelDelta;

		int wheelDir = 0;
		if (m_wheelAccum >= kWheelNotch)       wheelDir = -1;
		else if (m_wheelAccum <= -kWheelNotch) wheelDir = 1;

		if (wheelDir != 0)
		{
			dir = wheelDir;
			m_wheelAccum = 0;
			m_wheelCooldown = kWheelCooldown;
		}
	}

	// キーボード
	const auto& pressed = input.GetKeyboardTracker().pressed;
	if (pressed.Left || pressed.A) dir = -1;
	if (pressed.Right || pressed.D) dir = 1;

	if (dir != 0) Step(dir);
}

//=========================================================
// 内部処理
//=========================================================
void MapSelect::Step(int dir)
{
	const int count = OptionCount();
	m_index = ((m_index + dir) % count + count) % count;
	Apply();
}

void MapSelect::Apply()
{
	// 最後 = Random（-1）、それ以外 = マップ番号（0〜）
	GameScene::SetSelectedMapIndex(IsRandom(m_index) ? -1 : m_index);

	if (auto label = m_label.GetComponent())
	{
		// 「名前  x得点倍率  現在/総数」。◀▶が無くても選択肢の数がわかる。
		// マップは段階が上がるほど（ベース数・倍率が下がって）倍率が高い。
		// Random は選ばれるマップで倍率が変わるので、全マップ分の最低〜最高を、同じ「x倍率」の形で出す
		// （Random の倍率 = 選ばれたマップの倍率 × Random ボーナス。ボクセルが減る分、厳しいので高い）
		const KdGameSettings& settings = KdGameSettings::Get();
		std::string text = OptionName(m_index);
		char buf[48];
		if (!IsRandom(m_index))
		{
			std::snprintf(buf, sizeof(buf), "  x%.2f",
				settings.ScoreRateForStep(StageScoreRate::StageStep(m_index)));
		}
		else
		{
			const float bonus = StageScoreRate::RandomBonus();
			const int lastMap = std::max(m_mapCount, 1) - 1;
			std::snprintf(buf, sizeof(buf), "  x%.2f-x%.2f",
				settings.ScoreRateForStep(StageScoreRate::StageStep(0)) * bonus,
				settings.ScoreRateForStep(StageScoreRate::StageStep(lastMap)) * bonus);
		}
		text += buf;
		text += "  " + std::to_string(m_index + 1) + "/" + std::to_string(OptionCount());
		label->SetText(text);
	}
}

std::string MapSelect::OptionName(int index) const
{
	if (IsRandom(index)) return "Random";

	const size_t nameIndex = static_cast<size_t>(index);
	if (nameIndex < m_names.size() && !m_names[nameIndex].empty())
	{
		return m_names[nameIndex];
	}
	return "Map " + std::to_string(index + 1);
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void MapSelect::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_leftButton.Editor_ImGui(u8"◀ボタン");
	m_rightButton.Editor_ImGui(u8"▶ボタン");
	m_label.Editor_ImGui(u8"名前表示テキスト");
	ImGui::InputInt(u8"マップ数（Randomは含めない）", &m_mapCount);
	m_mapCount = std::clamp(m_mapCount, 0, 32);
	ImGui::Text(u8"現在: %s", OptionName(m_index).c_str());
}

void MapSelect::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_leftButton.Deserialize("m_left", jsonData);
	m_rightButton.Deserialize("m_right", jsonData);
	m_label.Deserialize("m_label", jsonData);
	m_mapCount = jsonData.value("MapCount", 3);
	m_names = jsonData.value("MapNames", std::vector<std::string>{});
}

void MapSelect::PostDeserialize()
{
	m_leftButton.Link();
	m_rightButton.Link();
	m_label.Link();
}

void MapSelect::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_leftButton.Serialize("m_left", outJson);
	m_rightButton.Serialize("m_right", outJson);
	m_label.Serialize("m_label", outJson);
	outJson["MapCount"] = m_mapCount;
	outJson["MapNames"] = m_names;
}