#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class Button;

/// <summary>
/// ポーズ画面制御コンポーネント
/// F6キー等によるポーズ画面の開閉、ボタンコールバック（再開/終了）、マウスカーソルの表示制御を行う
/// </summary>
class Pouse : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Pouse() = default;
	~Pouse() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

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
	/// <summary>再開/終了ボタンの決定時コールバックを登録</summary>
	void SetButtonFunctions();

	/// <summary>Loadオブジェクトの初期化完了を監視（未完了でUpdateを中断すべき場合はfalse）</summary>
	bool UpdateLoadState();

	/// <summary>ポーズ状態の変化に応じたカーソル表示・マウスモードの切り替え</summary>
	void ApplyPauseCursorState();

	void SetCursorState(bool isVisible);
private:
	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefComponent<Button> m_replayButton; // リトライ/再開ボタン
	KdRefComponent<Button> m_exitButton;   // ゲーム終了ボタン
	KdRefGameObject        m_pauseObject;  // ポーズ画面ルートオブジェクト
	KdGameObject* m_pSoundObj = nullptr;

	bool                   m_isLoaded    = false; // ロード完了フラグ
	bool                   m_isPaused    = false; // ポーズ中フラグ
	bool                   m_wasPaused   = false; // 前フレームのポーズ状態
	bool m_isCursorVisible = true;
	bool m_isPushingPauseKey = false; // ポーズキー押下中フラグ（連続トリガー防止用）
};
