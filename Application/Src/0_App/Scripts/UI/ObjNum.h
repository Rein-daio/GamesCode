#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class KdBreakableComponent;
class KdTextComponent;
class KdSoundComponent;
class KdScene;
class MapSystem;

/// <summary>
/// マップボクセル残存数UIおよび敵機スポーン制御コンポーネント
/// マップ上のボクセル残数を監視・パーセンテージ表示し、
/// 全破壊時のリザルト遷移および敵戦闘機・戦車の定期スポーンを行う
/// </summary>
class ObjNum : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	ObjNum() = default;
	~ObjNum() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void HeavyUpdate() override;
	void LateUpdate() override;

	//=========================================================
	// 公開制御API（チュートリアル用）
	//=========================================================
	/// <summary>敵の自動スポーンのON/OFF</summary>
	void SetEnemySpawnEnabled(bool enabled) { m_enemySpawnEnabled = enabled; }

	/// <summary>全破壊・デバッグキーによるリザルト遷移のON/OFF</summary>
	void SetResultTransitionEnabled(bool enabled) { m_resultTransitionEnabled = enabled; }

	/// <summary>スポーン条件を無視して戦車を1体出す（出せたら true）</summary>
	bool SpawnTutorialEnemy();

	/// <summary>生存している敵の数（破棄済みは数えない）</summary>
	int GetAliveEnemyCount();

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	void RefreshMap();
	//=========================================================
	// ボクセル残数・リザルト遷移
	//=========================================================
	/// <summary>ボクセル残数の更新・UIテキスト反映および全破壊判定</summary>
	void UpdateVoxelScore();

	/// <summary>デバッグ用：スコアを加算して即時リザルトへ遷移</summary>
	void DebugSkipToResult();

	/// <summary>全破壊時：クリアボーナスを加算してリザルトへ遷移</summary>
	void TransitionToResultOnAllBreak();

	//=========================================================
	// 敵スポーン
	//=========================================================
	/// <summary>敵戦闘機（Fighteraircraft）および戦車（Tank）の定期ランダムスポーン</summary>
	void SpawnEnemy();

	/// <summary>戦車を道路上の空き地点にスポーン（スポーンできたらtrue）</summary>
	bool SpawnTank(const std::shared_ptr<KdScene>& scene, const std::shared_ptr<MapSystem>& mapSystem);

	/// <summary>戦闘機をマップ範囲内のランダム座標・固定高度にスポーン</summary>
	void SpawnFighter(const std::shared_ptr<KdScene>& scene, const DirectX::BoundingBox& mapBounds);


private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultInitTimeout = 3.0f; // ボクセル生成待機タイムアウトの初期値
	static constexpr float kDefaultSpawnInterval = 3.0f; // スポーン間隔の初期値（秒）

	//=========================================================
	// メンバ変数
	//=========================================================
	// 参照コンポーネント・オブジェクト
	std::weak_ptr<KdBreakableComponent> m_breakable;     // マップの破壊可能コンポーネント
	std::weak_ptr<KdTextComponent>      m_text;          // 表示用テキストコンポーネント
	KdRefGameObject                     m_scoreObject;   // スコアオブジェクト参照
	KdRefGameObject                     m_timeObject;    // タイムオブジェクト参照
	KdRefAsset                          m_resultScene;   // リザルトシーンアセット
	KdRefPrefab                         m_fighterPrefab; // 敵戦闘機プレハブ
	KdRefPrefab                         m_tankPrefab;    // 敵戦車プレハブ
	KdRefComponent<KdSoundComponent>    m_sound;         // サウンドコンポーネント

	// 状態・統計
	bool  m_isAllBreak = false;              // 全破壊完了フラグ
	bool  m_enemySpawnEnabled = true;       // 敵の自動スポーンを行うか
	bool  m_resultTransitionEnabled = true;       // リザルト遷移を行うか
	bool  m_isInitialized = false;              // 初期化完了フラグ
	bool m_isResultReserved = false; // リザルト遷移を予約済みか
	float m_initTimeout = kDefaultInitTimeout; // ボクセル生成待機タイムアウト
	int   m_currentCount = 0;                  // 現在のボクセル数
	int   m_maxCount = 0;                  // 最大ボクセル数
	float m_remainRatePercent = 0.0f;             // 残存率（％）
	float m_refreshMapTimer = 0.0f;

	// 敵スポーン制御
	std::vector<std::weak_ptr<KdGameObject>> m_enemies;                          // スポーンした敵オブジェクト
	float                                    m_spawnTimer = 0.0f;                 // スポーンタイマー
	float                                    m_spawnInterval = kDefaultSpawnInterval; // スポーン間隔（秒）
};