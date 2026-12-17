#pragma once

#include "Component/KdScriptComponent.h"
#include <string>
#include <vector>

// 前方宣言
class Button;
class KdTextComponent;

/// <summary>
/// タイトル画面のマップ選択（◀ 名前 ▶ の1行）
/// 選択肢は「マップ数 + Random」で、Random は最後（最大値）。◀▶ボタンのクリック、マウスホイール、
/// 左右キー / A・D のどれでも切り替わる。選んだ値は GameScene に保存され、
/// Play で Game.scene に入った時にそのマップが生成される
/// </summary>
class MapSelect : public KdScriptComponent
{
public:
	MapSelect() = default;
	~MapSelect() override = default;

	void Start() override;
	void Update() override;

	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	/// <summary>選択肢の数（マップ数 + Random）</summary>
	int OptionCount() const { return RandomIndex() + 1; }

	/// <summary>Random の番号（最後 = マップ数）</summary>
	int RandomIndex() const { return m_mapCount > 0 ? m_mapCount : 0; }

	/// <summary>この番号が Random か</summary>
	bool IsRandom(int index) const { return index == RandomIndex(); }

	/// <summary>選択肢を dir（-1 / +1）だけ動かす（端は反対側へ回り込む）</summary>
	void Step(int dir);

	/// <summary>現在の選択を GameScene に保存し、表示を更新する</summary>
	void Apply();

	/// <summary>選択肢の表示名（最後 = Random）</summary>
	std::string OptionName(int index) const;

private:
	KdRefComponent<Button>          m_leftButton;   // ◀ ボタン
	KdRefComponent<Button>          m_rightButton;  // ▶ ボタン
	KdRefComponent<KdTextComponent> m_label;        // 名前表示

	int                      m_mapCount = 3;        // GameScene に登録したマップの数
	std::vector<std::string> m_names;               // マップ名（空や不足分は "Map N"）

	// ホイール：1ノッチ（WHEEL_DELTA=120）で1つだけ動かす。連続して回しても、
	// クールダウンの間は無視するので「1回転で1つ」になる
	static constexpr int   kWheelNotch = 120;   // 1ノッチ分のホイール値
	static constexpr float kWheelCooldown = 0.25f; // 1回動いてから次を受け付けるまでの時間（秒）

	int   m_index = 0;     // 0〜 = マップ(Map 1〜)、最後(RandomIndex) = Random
	int   m_lastWheel = 0;     // 前フレームのホイール累積値
	int   m_wheelAccum = 0;     // まだ1ノッチに満たないホイール量
	float m_wheelCooldown = 0.0f;  // 残りクールダウン（秒）
};