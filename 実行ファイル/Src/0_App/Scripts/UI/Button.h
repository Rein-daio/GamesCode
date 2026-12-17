#pragma once

#include "Component/KdScriptComponent.h"
#include <functional>

// 前方宣言
class KdSoundComponent;

/// <summary>
/// UIボタン制御コンポーネント
/// マウスホバー（ON）、通常（OFF）、決定クリック（DECIDE）の状態遷移と
/// 点滅アニメーション、SE再生、コールバック実行を制御する
/// </summary>
class Button : public KdScriptComponent
{
public:
	//=========================================================
	// 型定義
	//=========================================================
	/// <summary>ボタン状態</summary>
	enum class State
	{
		Off,    // 通常（非ホバー）
		On,     // ホバー中
		Decide  // クリック決定演出中
	};

	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Button() = default;
	~Button() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 公開制御・コールバック設定API
	//=========================================================
	/// <summary>ボタン押下決定時に実行されるコールバック関数を設定</summary>
	void SetDecideFunction(std::function<void()> func) { m_decideFunction = func; }

	/// <summary>現在のボタン状態を取得</summary>
	State GetState() const { return m_state; }

	/// <summary>
	/// 前回呼んでから左クリックされたかを返し、フラグを下ろす。
	/// 決定演出(1秒の点滅)を待たずに即反応したいUI（矢印ボタンなど）用
	/// </summary>
	bool ConsumeClick() { const bool clicked = m_clicked; m_clicked = false; return clicked; }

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
	/// <summary>決定演出タイマーの減算と、完了時のコールバック実行</summary>
	void UpdateDecideTimer();

	/// <summary>マウスカーソルとの当たり判定・入力更新</summary>
	void UpdateMouse();

	/// <summary>状態やタイマーに応じたON/OFFオブジェクトの表示切り替え</summary>
	void UpdateButtonVisual();

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultDecideDuration = 1.0f; // 決定演出時間の初期値（秒）

	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefGameObject                  m_onButtonObject;  // ホバー/ON時オブジェクト
	KdRefGameObject                  m_offButtonObject; // 通常/OFF時オブジェクト
	KdRefComponent<KdSoundComponent> m_onButtonSound;   // 決定時SE

	State                 m_state = State::Off;           // 現在の状態
	float                 m_decideTimer = 0.0f;                 // 決定演出用タイマー（秒）
	float                 m_decideDuration = kDefaultDecideDuration; // 決定演出時間（秒）
	std::function<void()> m_decideFunction = nullptr;              // 決定時コールバック
	bool                  m_clicked = false;                // クリックされたか（ConsumeClickで下ろす）
};