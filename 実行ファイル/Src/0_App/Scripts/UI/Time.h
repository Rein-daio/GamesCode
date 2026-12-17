#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class KdTextComponent;
class KdGameObject;

/// <summary>
/// 制限時間カウントダウンUIコンポーネント
/// タイムアップ時にPlayerの自爆アニメーションを再生し、
/// 再生終了後、または10秒経過後にリザルトシーンへ遷移する。
/// </summary>
class Time : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Time() = default;
	~Time() override = default;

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
	/// <summary>タイムアップしたかを取得</summary>
	bool IsTimeUp() const { return m_isTimeUp; }

	/// <summary>設定上の初期制限時間を取得</summary>
	float GetRemainingTime() const { return m_initialTime; }

	/// <summary>現在の残り時間（秒）を取得</summary>
	float GetTimeNum() const { return m_currentTime; }

	/// <summary>カウントダウンの一時停止（チュートリアル用）</summary>
	void SetPaused(bool paused) { m_isPaused = paused; }
	bool IsPaused() const { return m_isPaused; }

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultInitialTime = 30.0f;
	static constexpr float kSelfDestructTimeout =3.0f;

	//=========================================================
	// メンバー変数
	//=========================================================
	bool m_isTimeUp = false;
	bool m_isPaused = false;

	// 自爆処理の状態
	bool m_isSelfDestructStarted = false;
	bool m_isResultTransitionReserved = false;
	float m_selfDestructTimer = 0.0f;

	float m_currentTime = 0.0f;
	float m_initialTime = kDefaultInitialTime;

	std::weak_ptr<KdTextComponent> m_text;

	// リザルトシーン
	KdRefAsset m_resultScene;

	// Playerオブジェクト
	KdGameObject* m_playerObj = nullptr;
};