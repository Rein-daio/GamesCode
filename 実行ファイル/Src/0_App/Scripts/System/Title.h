#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class Button;
class KdSoundComponent;

/// <summary>
/// タイトル画面制御コンポーネント
/// スタート/終了ボタンの入力制御およびBGM再生、ゲームシーンへの遷移を制御する
/// </summary>
class Title : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Title() = default;
	~Title() override = default;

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
	/// <summary>スタート/終了ボタンの決定時コールバックを登録</summary>
	void SetButtonFunctions();
	void RefreshScore();
private:
	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefComponent<Button>           m_startButton; // ゲーム開始ボタン
	KdRefComponent<Button>           m_exitButton;  // ゲーム終了ボタン
	KdRefAsset                       m_gameScene;   // ゲームシーンアセット参照
	KdRefComponent<Button>           m_tutorialButton; // チュートリアルボタン（未設定なら無効）
	KdRefAsset                       m_tutorialScene;  // チュートリアルシーンアセット参照
	KdRefComponent<KdSoundComponent> m_sound;       // タイトルBGM用サウンドコンポーネント
	float         m_findScoreTimer = 0.0f;    // スコア再探索タイマー
	bool isScore = false; // スコアをが見つからなかったときもう捜索しない
	KdGameObject* m_scoreObj = nullptr; // スコア
	bool isStart = false;
};