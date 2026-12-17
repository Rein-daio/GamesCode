#pragma once

#include "Component/KdScriptComponent.h"
#include <cstdint>

// 前方宣言
class KdTextComponent;

/// <summary>
/// スコア管理・表示UIコンポーネント
/// 累計スコアとコンボ倍率を保持し、画面上のUIテキストを更新する
/// また、シーン遷移時（Result画面など）の位置調整を行う
/// </summary>
class Score : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Score() = default;
	~Score() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 公開制御・情報取得API
	//=========================================================
	/// <summary>現在のスコアを取得</summary>
	int64_t GetScoreNum() const { return m_scoreNum; }

	/// <summary>コンボ倍率を設定</summary>
	void SetComboMultiplier(float mul) { m_comboMultiplier = mul; }

	/// <summary>スコアを加算（コンボ倍率が自動適用される）</summary>
	void SetScoreNum(int64_t score)
	{
		// コンボ倍率 × 難易度の得点倍率（ボクセル数が少ないほど高い）
		if (score>0)
		{
			m_scoreNum += static_cast<int64_t>(static_cast<double>(score) * static_cast<double>(m_comboMultiplier) * static_cast<double>(KdGameSettings::Get().GetScoreRate()));

		}
		else
		{
			m_scoreNum += static_cast<int64_t>(static_cast<double>(score)  * static_cast<double>(KdGameSettings::Get().GetScoreRate()));

		}
	}
	void RSetScoreNum()
	{
		m_scoreNum =0;
	}

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	//=========================================================
	// 内部処理
	//=========================================================
	/// <summary>現在のシーンに応じた表示座標の調整</summary>
	void UpdatePositionByScene();

private:
	//=========================================================
	// メンバ変数
	//=========================================================
	int64_t                        m_scoreNum        = 0;    // 累計スコア（オーバーフロー防止のため64bit）
	float                          m_comboMultiplier = 1.0f; // 現在のコンボ倍率
	std::weak_ptr<KdTextComponent> m_text;                   // スコア表示テキストコンポーネント
	std::weak_ptr<KdGameObject>    m_scoreRoot;              // スコアのルートオブジェクト参照
};
