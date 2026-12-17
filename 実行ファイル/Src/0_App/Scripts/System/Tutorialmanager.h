#pragma once

#include "Component/KdScriptComponent.h"
// 前方宣言
class Player;
class PlayerCamera;
class Time;
class ObjNum;
class MapSystem;
class KdBreakableComponent;
class KdTextComponent;

/// <summary>
/// チュートリアル進行管理コンポーネント（Tutorial.scene 用）
/// 各ステップを「表示文・開始処理・達成条件」の表で管理し、達成すると自動で次へ進む。
/// 最後のステップ完了後、ゲームシーンへ遷移する。
///
/// シーン側の準備:
///   ・このコンポーネントを持つオブジェクトを1つ置く
///   ・KdTextComponent を持つ "TutorialText" オブジェクトを置く
///   ・Game.scene と同じ名前の Player / Timer / ObjNum / Map / PlayerCamera を置く
///   ・Map モデルに Tutorial_Step〜 のマーカーノード（Empty）を含める（Blender で作成済み）
///   ・"TutorialPoint" オブジェクト（光の柱のモデル。当たり判定・Breakable は付けない）を置く
///   ・Game Scene にゲーム本編のシーンアセットを設定する
/// </summary>
class TutorialManager : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	TutorialManager() = default;
	~TutorialManager() override = default;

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
	// ステップ定義
	//=========================================================
	struct Step
	{
		std::string                text;                 // 表示文
		std::string                markerName;           // 目印にするマーカーノード名（空なら無し）
		float                      timeout = 0.0f;       // 0 以外: この秒数で自動的に次へ（保険）
		bool                       needConfirm = false;  // true: 達成後に Space で次へ
		uint32_t                   abilities = 0x7;      // このステップで許可する操作（Player::Ability のフラグ。0x7 = 全て）
		std::function<void()>      onEnter;              // 開始時に1回
		std::function<bool(float)> isDone;               // 毎フレーム。true で達成
	};

	//=========================================================
	// 内部処理
	//=========================================================
	/// <summary>シーン内の参照を集め、チュートリアル用にゲームの進行を止める（揃うまで毎フレーム試す）</summary>
	bool EnsureSetup();

	/// <summary>ステップ表を組み立てる</summary>
	void BuildSteps();

	/// <summary>次のステップへ。最後なら本編へ遷移</summary>
	void AdvanceStep();

	/// <summary>指定ステップへ移る</summary>
	void EnterStep(int index);

	/// <summary>マーカーノードのワールド座標を取得（見つからなければ false）</summary>
	bool FindMarker(const std::string& name, KdVector3& outPos) const;

	/// <summary>現在のステップの目印を描画（光の柱＋地面の輪）</summary>
	void DrawMarker() const;

	/// <summary>TutorialPoint（光の柱）を現在のマーカー位置へ移動して表示／非表示を切り替える</summary>
	void UpdatePointObject();

	/// <summary>ゲーム本編へ遷移</summary>
	void FinishTutorial();

	/// <summary>プレイヤー位置（取得できなければ false）</summary>
	bool GetPlayerPos(KdVector3& outPos) const;

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kStepInterval = 0.8f;   // 達成から次のステップへ移るまでの間（秒）
	static constexpr float kMarkerWaitTime = 3.0f;   // マーカーを探し続ける時間（秒）
	static constexpr float kMoveReachRadius = 30.0f;  // ステップ1: マーカーに着いたとみなす水平距離
	static constexpr float kCameraTurnDeg = 60.0f;  // ステップ2: カメラを回すべき角度
	static constexpr float kCollapseRadius = 35.0f;  // ステップ4: 崩壊判定に使う球の半径
	static constexpr float kCollapseRatio = 0.5f;   // ステップ4: 生存ボクセルがこの割合以下で達成
	static constexpr int   kFallbackBreakCount = 30;     // マーカーが無い場合に必要な破壊ボクセル数
	static constexpr int   kComboGoal = 3;      // ステップ5: 目標コンボ数
	static constexpr float kGrantEnergy = 4.0f;   // ステップ6: 爆撃を撃てるよう与えるエネルギー
	static constexpr float kEnemyRetryInterval = 1.0f;   // ステップ7: 敵スポーンの再試行間隔
	static constexpr float kMarkerBeamHeight = 80.0f;  // マーカーの光の柱の高さ
	static constexpr int   kMarkerRingSegments = 32;     // マーカーの輪の分割数

	//=========================================================
	// メンバ変数
	//=========================================================
	// 参照（Name で検索）
	std::weak_ptr<Player>               m_player;
	std::weak_ptr<PlayerCamera>         m_camera;
	std::weak_ptr<Time>                 m_time;
	std::weak_ptr<ObjNum>               m_objNum;
	std::weak_ptr<MapSystem>            m_mapSystem;
	std::weak_ptr<KdBreakableComponent> m_breakable;
	std::weak_ptr<KdTextComponent>      m_text;
	KdGameObject* m_point = nullptr; // "TutorialPoint"（光の柱。無くても動く）
	bool                                m_isSetup = false;

	// 進行
	std::vector<Step> m_steps;
	int   m_stepIndex = -1;
	float m_stepTimer = 0.0f;
	bool  m_stepDone = false;
	bool  m_finished = false;
	bool  m_prevEnter = false;
	bool  m_prevSpace = false;

	// ステップごとの作業用データ
	KdVector3 m_markerPos = {};
	bool      m_hasMarker = false;
	float     m_cameraStartDeg = 0.0f;
	bool      m_sawRing = false;
	bool      m_sawLaser = false;
	int       m_baseCount = -1;   // ステップ4: 開始時の生存ボクセル数
	int       m_fallbackStart = -1;   // ステップ4（マーカー無し）: 開始時の全体ボクセル数
	bool      m_enemySpawned = false;
	float     m_enemyRetry = 0.0f;

	// 設定
	KdRefAsset m_gameScene; // 完了後に遷移するゲーム本編

};