#pragma once

#include "Component/KdScriptComponent.h"
#include <vector>
#include <string>

// 前方宣言
class KdSoundComponent;
class MapSystem;

/// <summary>
/// 戦車（敵）制御コンポーネント
/// パトロール・索敵・追跡・攻撃・見失い状態の遷移AI、砲塔水平回転・仰角制御、
/// 履帯アニメーション用移動距離計算、被弾フラッシュ、死亡時ボクセル飛散を制御する
/// </summary>
class Tank : public KdScriptComponent
{
public:
	// ============================================================
	// コンストラクタ / デストラクタ
	// ============================================================
	Tank() = default;
	~Tank() override = default;

	// ============================================================
	// ライフサイクルイベント
	// ============================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	// ============================================================
	// エディタ / シリアライズ
	// ============================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

	// ============================================================
	// 公開制御・情報取得API
	// ============================================================
	/// <summary>ダメージ適用</summary>
	void TakeDamage(int dmg);

	/// <summary>死亡判定フラグ取得</summary>
	bool IsDead() const { return m_isDead; }

	/// <summary>左履帯の積算走行距離を取得（履帯アニメーション用）</summary>
	float GetTrackDistanceL() const { return m_trackDistL; }

	/// <summary>右履帯の積算走行距離を取得（履帯アニメーション用）</summary>
	float GetTrackDistanceR() const { return m_trackDistR; }

	int GetHP() const { return m_hp; }
private:
	// ============================================================
	// 状態列挙型・内部データ構造
	// ============================================================
	enum class State
	{
		Patrol, // 経路パトロール巡回
		Chase,  // プレイヤー追跡
		Attack, // 停止射撃
		Lost,   // 見失い捜索
	};

	struct RoadNode
	{
		KdVector3 pos = {};
		bool      road = false;
	};

	// ============================================================
	// 内部処理関数
	// ============================================================
	/// <summary>SoundManager 上の効果音を操作する（Player::PlaySE と同じ形。参照が無ければ何もしない）</summary>
	void PlaySE(const std::string& name, bool loop = false);
	void StopSE(const std::string& name);
	bool IsPlayingSE(const std::string& name);
	void RefreshPlayer();
	void RefreshScore();
	void UpdateState();
	void MoveAlongPath();

	std::vector<std::pair<int, int>> GetNeighborCells(int x, int y) const;
	void FindNearestGridCell();

	void DriveToward(const Math::Vector3& target, float speedScale);

	// 砲塔・砲・発砲
	void UpdateTurretAndGun();
	void Fire();

	// 履帯
	void AccumulateTrackDistance(const Math::Vector3& prevPos, float prevYaw);

	// ボクセル放出（死亡時）
	void SpawnVoxelExplosion(int count, float radius, float explodePower);

	// ヘルパー
	Math::Vector3 RandomUnitVector() const;

	// ビジュアル：被弾フラッシュ
	void StartFlash();
	void RestoreOriginalMaterialColors();

	// 道路（GroundRoad）走行
	void UpdateRoad();
	void SnapToRoad();
	void DriveAlongRoad(const Math::Vector3& goalPos, float speedScale);

	// モデルのノード情報（GameObject になっていないノードも、モデルデータから取る）
	bool GetModelNodePos(const std::string& nodeName, Math::Vector3& outModelPos) const;
	void RefreshModelNodes();
	Math::Vector3 ModelToWorld(const Math::Vector3& modelPos) const;
	float OwnerScale() const;
	Math::Vector3 ComputeMuzzleWorld() const;

	bool CanAimTarget() const;

	// 最大仰角でも届かない最短水平距離
	float ComputeRequiredDistance() const;

	// 仰角が足りないとき、GroundRoad上を通って safeDist まで3倍速で後退する
	void RetreatAlongRoad(
		const Math::Vector3& threatPos,
		float safeDist);


private:
	// ============================================================
	// メンバ変数
	// ============================================================
	// AI状態
	State m_state = State::Patrol;
	bool  m_isDead = false;

	// 移動制御パラメータ
	float m_moveSpeed = 10.0f; // 前進速度
	float m_nodeReachRadius = 4.0f;  // ウェイポイント到達判定半径
	float m_bodyTurnSpeedDeg = 90.0f; // 車体旋回速度 (度/秒)
	bool  m_pathIsRoad = false; // マップ道路ノードによる経路か

	// 外部オブジェクト参照キャッシュ
	KdGameObject* m_playerObj = nullptr; // プレイヤー
	float         m_findPlayerTimer = 0.0f;    // プレイヤー再探索タイマー
	KdGameObject* m_scoreObj = nullptr; // スコア
	float         m_findScoreTimer = 0.0f;    // スコア再探索タイマー
	KdGameObject* m_pSoundObj = nullptr; // SoundManager 参照を保持

	// 索敵・交戦パラメータ
	float         m_detectRange = 200.0f; // 索敵感知距離
	float         m_fireRange = 100.0f; // 攻撃可能距離
	float         m_attackStopDistance = 50.0f;  // 接近限界距離
	float         m_fireInterval = 3.0f;   // 発射間隔（秒）
	float         m_fireTimer = 0.0f;   // 発射タイマー
	float         m_fireAimToleranceDeg = 5.0f;   // 照準許容誤差角（度）
	float         m_lostDuration = 5.0f;   // 見失い捜索時間（秒）
	float         m_lostTimer = 0.0f;   // 捜索タイマー
	Math::Vector3 m_lastKnownPlayerPos = Math::Vector3::Zero; // 最終目撃座標

	// 仰角不足による後退
	bool m_isRetreating = false; // 後退中か（発砲禁止・ヒステリシス用）

	bool  m_nodesReady = false;
	float m_nodesTimer = 0.0f;
	Math::Vector3 m_turretNodePos = Math::Vector3::Zero;   // モデル座標での位置（初期姿勢）
	Math::Vector3 m_pivotNodePos = Math::Vector3::Zero;
	// 砲塔・砲耳のノードの「初期の回転」（ノードの回転は、これに上乗せする）
	Math::Quaternion m_turretRestRot = Math::Quaternion::Identity;
	Math::Quaternion m_gunRestRot = Math::Quaternion::Identity;

	Math::Vector3 m_muzzleNodePos = Math::Vector3::Zero;
	float         m_barrelLength = 3.8f; // GunPivot → MuzzleTip の距離（モデル座標）
	// 砲身がモデル上で向いている水平方向（GunPivot → MuzzleTip から自動で求める。未取得の間は -Z）
	Math::Vector3 m_barrelDirModel = Math::Vector3(0.0f, 0.0f, -1.0f);
	int           m_turretNodeIndex = -1;
	int           m_gunPivotNodeIndex = -1;

	// 砲塔が GameObject として見つからないとき用の「仮想の砲塔の向き」
	Math::Quaternion m_virtualTurretRot = Math::Quaternion::Identity;
	bool             m_virtualTurretInit = false;

	// 砲塔（水平回転）
	float m_turretTurnSpeedDeg = 60.0f;  // 砲塔旋回速度 (度/秒)
	float m_aimErrorRad = 3.14159265f;      // 砲塔の向きの誤差（水平）
	float m_aimPitchErrorRad = 3.14159265f; // 砲身の仰角の誤差（発砲判定用）

	// 砲身（仰角）
	float            m_gunMinPitchDeg = -8.0f; // 最低仰角（度。マイナスは俯角）
	float            m_gunMaxPitchDeg = 60.0f; // 最大仰角（度）
	float            m_gunTurnSpeedDeg = 25.0f; // 仰角角速度 (度/秒)
	float            m_gunPitchSign = 1.0f;  // ピッチ回転方向符号
	float            m_currentPitchRad = 0.0f;  // 現在ピッチ角（rad）
	float            m_recoilPitchRad = 0.0f;   // 発砲の反動で砲口が跳ね上がる量（rad。時間で減衰）

	// 砲身ノードの「見た目」の仰角の付け方（モデルのノード軸に合わせる。発射方向には影響しない）
	int              m_gunVisualAxis = 0;       // 0:X 1:Y 2:Z（モデルのノードのローカル軸）
	bool             m_gunVisualInvert = false; // 上下が逆なら反転
	bool             m_gunVisualBeforeRest = false; // 初期回転の前に掛ける（通常は false）
	Math::Quaternion m_aimRot = Math::Quaternion::Identity;
	float            m_muzzleFallbackOffset = 3.0f;  // マズル未設定時オフセット

	// 砲弾プレハブ参照
	KdRefPrefab m_shellPrefab;

	// ステータス・破片
	int   m_hp = 100;
	int   m_voxelDropCount = 50;   // 撃破時放出ボクセル数
	float m_voxelDropRadius = 6.0f; // 放出開始半径
	float m_voxelExplodePower = 8.0f; // 破片初速係数

	// 被弾フラッシュ
	bool                   m_isFlashing = false;
	bool                   m_materialsInstantiated = false;
	float                  m_flashDuration = 10.0f;
	float                  m_flashTimer = 0.0f;
	KdVector4              m_flashColor = { 1.0f, 0.2f, 0.2f, 1.0f };
	std::vector<KdVector4> m_originalColors;

	// 履帯アニメーション制御
	float m_trackHalfWidth = 1.78f; // 車体中心〜履帯中心幅
	float m_trackDistL = 0.0f;  // 左履帯走行距離
	float m_trackDistR = 0.0f;  // 右履帯走行距離

	// デバッグ・道路走行グリッド
	float                              m_debugDistToPlayer = 0.0f;
	std::vector<std::vector<RoadNode>> m_roadGrid;
	int                                m_pointX = 0;
	int                                m_pointY = 0;
	int                                m_gridWidth = 20;
	int                                m_gridHeight = 20;
	int                                m_prevPointX = -1; // 1つ前に通ったセル（引き返し防止）
	int                                m_prevPointY = -1;

	MapSystem* m_mapSystem = nullptr;
	bool        m_roadReady = false;
	float       m_roadFindTimer = 0.0f;
	float       m_roadHeightOffset = 0.0f;        // 路面からの高さ補正
	bool        m_usePathFromMap = true;        // マップ上の経路ノードを巡回ルートに使う
	std::string m_pathPointPattern = "TankPoint"; // 経路ノード名パターン

	const float kAttackDistanceMargin = 20.0f;
	float m_moveSeThreshold = 0.05f;
};